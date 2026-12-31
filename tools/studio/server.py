"""LAN-only HTTPS services for one family and one paired toy."""
from admins import Admins
from recording_policy import RecordingPolicy
from collections import deque
import hashlib
import hmac
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import re
import shutil
import ssl
import tempfile
import sys
from threading import BoundedSemaphore, Lock, Thread
from time import monotonic
from urllib.parse import parse_qs, urlsplit

from agent import Agent, MAX_SECONDS, Unavailable, connection_alive, unique
from catalog import Catalog, MAX_RECORDING_BYTES
from images import IMAGE_LIMIT
from learning import Learning
from studio_config import lan_ip, reserve_bytes
import voice
import tts
from voice_lab import VoiceLab
from providers import ai_provider, asr_provider
from dialogue import Assistant, DeviceTools, Doubao, credential
from replies import ReplyCache, REPLY_MIN, REPLY_MAX, ReplyUnavailable

MAX_VIDEO = 4 * 1024 ** 3
# 108,000 packets at up to 199812 bytes plus space for other NAS services.
RESERVE = reserve_bytes(os.environ.get("BABYBOX_RESERVE_GIB","30"))
STATIC = {"/setup.js":"text/javascript", "/styles.css":"text/css", "/app.js":"text/javascript", "/learning.js":"text/javascript", "/video-trim.js":"text/javascript"}
ROOT = Path(__file__).resolve().parent
ART = ROOT.parents[1]/"components/app_hello/ui/art"
ICONS = {f"/assets/{name}.png": ART / f"{name}.png" for name in
         ("cub", "television", "headset", "microphone", "reading-book", "train")}


class Application:
    def __init__(self, private, catalog, intent, replies=None):
        self.private = private
        self.library = catalog
        self.learning = Learning(catalog.root)
        self.agent = Agent(private, catalog)
        self.speech = VoiceLab(private, catalog.root, self.agent.model)
        self.captions = voice.PartialASR()
        self.intent = intent
        self.replies = replies
        self.conversation_owner = None
        self.convert = BoundedSemaphore(1)
        self.recognizing = Lock()
        self.recording = Lock()
        self.recording_policy = RecordingPolicy(catalog.root)
        self.history = {}
        self.lock = Lock()
        self.admins = Admins(private)

    def pairing(self):
        try:
            digest = (self.private/'paired').read_text(encoding='ascii').strip()
        except (FileNotFoundError, UnicodeError):
            return None
        return bytes.fromhex(digest) if re.fullmatch("[0-9a-f]{64}", digest) else None

    def paired(self, token):
        if not re.fullmatch("[0-9a-f]{64}", token):
            return False
        digest = self.pairing()
        return digest is not None and hmac.compare_digest(hashlib.sha256(bytes.fromhex(token)).digest(), digest)

    def allow(self, peer, group, limit, charge=True):
        with self.lock:
            now = monotonic()
            if len(self.history)>512:
                self.history={k:v for k,v in self.history.items() if v and v[-1]>now-60}
            events=self.history.setdefault((peer,group),deque())
            while events and events[0]<now-60:
                events.popleft()
            if len(events)>=limit:
                return False
            if charge:
                events.append(now)
            return True


class HTTP(ThreadingHTTPServer):
    local_only = False
    request_queue_size = 16
    tls = None

    def __init__(self,*args):
        super().__init__(*args)
        self.slots = BoundedSemaphore(20)

    def process_request(self, request, client_address):
        if not self.slots.acquire(False):
            return self.shutdown_request(request)
        super().process_request(request,client_address)

    def process_request_thread(self, request, client_address):
        try:
            request.settimeout(8)
            if self.tls:
                request=self.tls.wrap_socket(request,server_side=True)
            request.settimeout(40)
            super().process_request_thread(request,client_address)
        except (ssl.SSLError, OSError):
            request.close()
        finally:
            self.slots.release()

    def handle_error(self, request, client_address):
        print('Request interrupted',flush=True)


class Handler(BaseHTTPRequestHandler):
    def log_message(self,*args):
        pass  # Never persist request metadata, titles, speech or tokens.

    def reply(self,status=200,body=b'',mime='application/json',*,interval=None,asset=None):
        size=body.stat().st_size if isinstance(body,Path) else len(body)
        self.send_response(status)
        if interval:
            first,last=interval
            self.send_header("Accept-Ranges","bytes")
            if status==206:
                self.send_header("Content-Range",f"bytes {first}-{last}/{size}")
            size=last-first+1
        if asset:
            self.send_header("X-Toy-Asset", asset)
        if status==401:
            self.send_header('WWW-Authenticate','Basic realm="BabyBox"')
        self.send_header('Content-Type',mime)
        self.send_header('Content-Length',str(size))
        self.send_header('Cache-Control','no-store')
        self.send_header('X-Content-Type-Options','nosniff')
        self.send_header('Referrer-Policy','no-referrer')
        self.send_header('Content-Security-Policy',"default-src 'self'; script-src 'self'; media-src 'self' blob:; style-src 'self' 'unsafe-inline'; img-src 'self' blob:; frame-ancestors 'none'; base-uri 'none'")
        self.end_headers()
        if isinstance(body,Path):
            with body.open('rb') as stream:
                if interval:
                    stream.seek(first)
                while size>0:
                    chunk=stream.read(min(size,65536))
                    if not chunk:
                        raise ConnectionError("Short read")
                    self.wfile.write(chunk)
                    size-=len(chunk)
        else:
            self.wfile.write(body)

    def respond(self,data):
        self.reply(200,json.dumps(data,ensure_ascii=False).encode())

    def authorized(self):
        if self.server.is_toy:
            return self.app.paired(self.headers.get('X-Toy-Key',''))
        headers = self.headers.get_all('Authorization', [])
        return len(headers) == 1 and self.app.admins.accepts(headers[0])

    def dispatch(self):
        self.close_connection = True
        self.protocol_version = "HTTP/1.0"
        self.app=self.server.app
        self.peer=self.client_address[0]
        self.target=urlsplit(self.path)
        if not self.app.allow(self.peer,'requests',600):
            return self.reply(429)
        if self.headers.get_all('Host',[])!=[self.server.host]:
            return self.reply(403)
        if self.headers.get('Transfer-Encoding') or len(self.headers.get_all('Content-Length',[]))>1:
            return self.reply(400)
        if not self.app.allow(self.peer,"login",20,charge=False):
            return self.reply(429)
        if not self.authorized():
            if not self.app.allow(self.peer,'login',20):
                return self.reply(429)
            code=403 if self.server.is_toy else 401
            return self.reply(code)
        try:
            self.size=int(self.headers.get('Content-Length','0'))
            if self.size<0:
                return self.reply(400)
            if self.server.is_toy:
                return self.toy()
            return self.parent()
        except KeyError:
            return self.reply(404)
        except (ValueError,TypeError,OverflowError):
            return self.reply(400)
        except (ConnectionError,TimeoutError):
            self.close_connection=True
        except Exception as error:
            print('Request failed',type(error).__name__)
            self.close_connection=True
            return self.reply(503)

    do_GET=do_PUT=do_PATCH=do_POST=dispatch

    def owner(self):
        return hashlib.sha256(bytes.fromhex(self.headers['X-Toy-Key'])).digest()

    def agent(self):
        if self.headers.get_all("Content-Type", []) != ["application/json"]:
            return self.reply(415)
        if len(self.headers.get_all("X-Toy-Key", [])) != 1:
            return self.reply(403)
        if not self.size or self.size > 4096:
            return self.reply(413)
        if not self.app.allow(self.peer, "agent", 30):
            return self.reply(429)
        deadline = monotonic() + MAX_SECONDS
        self.connection.settimeout(MAX_SECONDS)
        body = self.rfile.read(self.size)
        if len(body) != self.size:
            return self.reply(400)
        try:
            data = json.loads(body.decode("utf-8"), object_pairs_hook=unique)
            def active():
                return self.authorized() and connection_alive(self.connection)

            result = self.app.agent.turn(self.owner(), data, authorized=active, deadline=deadline)
        except PermissionError:
            return self.reply(403)
        except Unavailable:
            return self.reply(503)
        except RecursionError:
            return self.reply(400)
        return self.reply(200, json.dumps(result,ensure_ascii=False,separators=(",",":")).encode())

    def partial(self):
        if self.headers.get_all("Content-Type", []) != ["application/octet-stream"]:
            return self.reply(415)
        if len(self.headers.get_all("X-Toy-Key", [])) != 1:
            return self.reply(403)
        if self.size > 160000:
            return self.reply(413)
        if not self.size or self.size % 2 or not re.fullmatch("[0-9]+", self.headers["Content-Length"]):
            return self.reply(400)
        if not self.app.allow(self.owner(), "partial", 96):
            return self.reply(429)
        final = self.headers.get_all("X-Toy-Final", [])
        if final and final != ["1"]:
            return self.reply(400)
        # Each incoming block renews only the idle timer. Upload and decoding
        # share one absolute deadline, even for a slow trickle of valid PCM.
        started = monotonic()
        deadline = started + (voice.FINAL_SECONDS if final else voice.PARTIAL_SECONDS)
        idle_until = started + voice.PARTIAL_SECONDS
        samples = bytearray()
        while len(samples) < self.size:
            cutoff = min(deadline, idle_until)
            remaining = cutoff - monotonic()
            if remaining <= 0:
                return self.reply(408)
            self.connection.settimeout(remaining)
            try:
                block = self.rfile.read1(self.size - len(samples))
            except TimeoutError:
                return self.reply(408)
            received = monotonic()
            if received >= cutoff:
                return self.reply(408)
            if not block:
                return self.reply(400)
            samples.extend(block)
            idle_until = received + voice.PARTIAL_SECONDS
        if not self.authorized():
            return self.reply(403)
        # Old firmware sends previews and whole utterances on the same route.
        # Consume the authenticated body first so the client receives a normal reply.
        if (not final and asr_provider(self.app.private) == "doubao"
                and os.getenv("BABYBOX_CLOUD_PREVIEWS") != "1"):
            return self.reply(200, b'{"text":""}')
        text = self.app.captions.transcribe(bytes(samples), deadline)
        if not self.authorized():
            return self.reply(403)
        if text is None:
            return self.reply(503)
        # Only opt in after a complete, authenticated request body was consumed.
        self.connection.settimeout(3)
        if self.request_version == "HTTP/1.1" and self.headers.get("Connection", "").lower() == "keep-alive":
            self.close_connection = False
            self.protocol_version = "HTTP/1.1"
        return self.reply(200, json.dumps({"text":text}, ensure_ascii=False, separators=(",",":")).encode())

    def audio_info(self, asset, recording):
        if len(self.headers.get_all("X-Toy-Key", [])) != 1:
            return self.reply(403)
        if not self.app.allow(self.peer,"audio_info",300):
            return self.reply(429)
        cards = self.app.library.audio
        # Previous firmware validates exactly four fields.
        status = self.headers.get_all("X-Toy-Audio", []) == ["2"]
        info = (cards.backup(recording[1], self.owner(), include_status=status) if recording else
                cards.published(int(asset[1]), asset[2], include_status=status))
        if not self.authorized():
            return self.reply(403)
        return self.reply(200,json.dumps(info,ensure_ascii=False,separators=(",",":")).encode())

    def lesson(self):
        if len(self.headers.get_all("X-Toy-Key", [])) != 1:
            return self.reply(403)
        if self.command == "GET":
            if self.size:
                return self.reply(400)
            if not self.app.allow(self.owner(), "deck", 45):
                return self.reply(429)
            packet = self.app.learning.packet(self.owner())
            if not packet or len(packet) > 512 * 1024:
                return self.reply(503)
            if not self.authorized():
                return self.reply(403)
            return self.reply(200, packet, "application/octet-stream")
        if self.headers.get_all("Content-Type", []) != ["application/json"]:
            return self.reply(415)
        if not (0 < self.size <= 512):
            return self.reply(413)
        if not self.app.allow(self.owner(), "result", 90):
            return self.reply(429)
        self.connection.settimeout(5)
        body = self.rfile.read(self.size)
        if len(body) != self.size:
            return self.reply(400)
        data = json.loads(body.decode("utf-8"), object_pairs_hook=unique)
        if not self.authorized():
            return self.reply(403)
        if not self.app.learning.record(self.owner(), data):
            return self.reply(409)
        return self.reply(200, b"ok", "text/plain")

    def speak(self):
        if not 0 < self.size <= 256:
            return self.reply(413)
        if self.headers.get_all("Content-Type", []) != ["text/plain"]:
            return self.reply(415)
        if len(self.headers.get_all("X-Toy-Key", [])) != 1:
            return self.reply(403)
        if not self.app.allow(self.owner(), "speech", 30):
            return self.reply(429)
        self.connection.settimeout(6)
        raw = self.rfile.read(self.size)
        text = raw.decode("utf-8")
        if len(raw) != self.size or not text.strip() or len(text) > 60 or not text.isprintable():
            return self.reply(400)
        if not self.authorized():
            return self.reply(403)
        try:
            pcm = self.app.speech.synthesize(text)
        except (ValueError, OSError, RuntimeError):
            return self.reply(503)
        if not self.authorized():
            return self.reply(403)
        if not pcm or len(pcm) % 2 or len(pcm) > 640000:
            return self.reply(503)
        return self.reply(200, pcm, "application/octet-stream")

    def toy(self):
        if self.command == "GET" and self.path == "/recordings/permission":
            with self.app.recording:
                ok = self.app.recording_policy.status(self.owner())["enabled"]
            return self.reply(200,b"allow" if ok else b"deny","text/plain")
        if self.command == "POST" and self.path == "/speak":
            return self.speak()
        if (self.command, self.path) in (("GET", "/learn/deck"), ("POST", "/learn/result")):
            return self.lesson()
        if self.command == "POST" and self.path == "/partial":
            return self.partial()
        if self.command == "POST" and self.path == "/agent":
            return self.agent()
        fast=self.headers.get('X-Toy-Media')=='mjpeg20'
        if self.command=='GET' and self.target.path=='/sync':
            images = self.headers.get_all("X-Toy-Catalog", []) == ["2"]
            return self.respond(self.app.library.sync_snapshot(fast=fast, images=images))
        audio = re.fullmatch(r"/audio/([1-9][0-9]{0,9})/([0-9a-f]{32})",self.path)
        info = re.fullmatch(r"/recordings/([0-9a-f]{32})/info",self.path)
        if self.command == "GET" and (audio or info):
            return self.audio_info(audio,info)
        thumb = re.fullmatch('/thumb/([1-9][0-9]{0,9})/([0-9a-f]{32})', self.target.path)
        if self.command == "GET" and thumb:
            packet = self.app.library.preview_packet(int(thumb[1]), thumb[2])
            return self.reply(200, packet, 'application/octet-stream', asset=thumb[2])
        snapshot=re.fullmatch('/sync/([1-9][0-9]{0,9})/([0-9a-f]{32})',self.target.path)
        if self.command=='GET' and snapshot:
            path=self.app.library.sync_asset(int(snapshot[1]),snapshot[2],fast=fast)
            return self.reply(200,path,'application/octet-stream',asset=path.stem)
        match=re.fullmatch('/play/([1-9][0-9]{0,9})',self.target.path)
        if match and self.command=='GET':
            ident=int(match[1])
            if REPLY_MIN<=ident<=REPLY_MAX:
                if not self.app.replies or self.app.conversation_owner!=self.owner():
                    return self.reply(404)
                try:
                    audio=self.app.replies.fetch(ident)
                except ReplyUnavailable:
                    return self.reply(503)
                if not self.authorized() or self.app.conversation_owner!=self.owner():
                    return self.reply(403)
                self.reply(200,audio,'application/octet-stream')
                print('Assistant audio served')
                return
            path=self.app.library.stream(ident,fast=fast)
            return self.reply(200,path,'application/octet-stream',asset=path.stem)
        recording = re.fullmatch(r"/recordings/([0-9a-f]{32})", self.path)
        if recording and self.command == "POST":
            return self.recording(recording[1])
        if self.app.intent is None or self.command!='POST' or self.target.path!='/recognize':
            return self.reply(404)
        if self.size>160000:
            return self.reply(413)
        if not self.size or self.size%2:
            return self.reply(400)
        if not self.app.allow(self.peer,'speech',15):
            return self.reply(429)
        deadline=monotonic()+4.05
        pcm=self.rfile.read(self.size)
        if len(pcm)!=self.size:
            return self.reply(400)
        if not self.app.recognizing.acquire(timeout=max(0,deadline-monotonic())):
            return self.reply(200,b'12 0','text/plain')
        try:
            if not self.authorized():
                return self.reply(403)
            command,clip=self.recognize(pcm,deadline)
            if not self.authorized():
                return self.reply(403)
        except Exception as error:
            print('Speech service unavailable',type(error).__name__)
            # A legacy toy treats HTTP failures as permission to act on an
            # offline guess, including RECORD. Send an explicit no-op instead.
            if isinstance(self.app.intent, Assistant):
                return self.reply(200,b'12 0','text/plain')
            return self.reply(503)
        finally:
            self.app.recognizing.release()
        return self.reply(200,f'{command} {clip}'.encode(),'text/plain')

    def recording(self, key):
        if len(self.headers.get_all("X-Toy-Key", [])) != 1:
            return self.reply(403)
        if self.headers.get_all("Content-Type", []) != ["application/octet-stream"]:
            return self.reply(415)
        if self.size > MAX_RECORDING_BYTES:
            return self.reply(413)
        if not self.size or self.size % 2 or not re.fullmatch("[0-9]+", self.headers["Content-Length"]):
            return self.reply(400)
        if not self.app.recording_policy.status(self.owner())["enabled"]:
            return self.reply(403)
        if not self.app.allow(self.peer, "recording", 30):
            return self.reply(429)
        pcm = self.rfile.read(self.size)
        if len(pcm) != self.size:
            return self.reply(400)
        # Never hold a write lock while waiting for an upload or sending a reply.
        with self.app.recording:
            if not self.authorized() or not self.app.recording_policy.status(self.owner())["enabled"]:
                status = 403
            else:
                try:
                    saved = self.app.library.save_recording(key, pcm, RESERVE, owner=self.owner())
                    status = 200 if saved else 409
                except BufferError:
                    status = 507
        return self.reply(status, b'{"saved":true}' if status == 200 else b"")

    def recognize(self,pcm,deadline):
        owner=self.owner()
        if self.app.conversation_owner!=owner:
            if self.app.conversation_owner is not None and isinstance(self.app.intent, Assistant):
                self.app.intent.reset()
                self.app.replies=ReplyCache()
                self.app.intent.replies=self.app.replies
            self.app.conversation_owner=owner
        if monotonic()>=deadline:
            return 12,0
        text=voice.recognize(pcm)
        if not self.authorized() or monotonic()>=deadline:
            return 12,0
        if isinstance(self.app.intent, Assistant):
            return self.app.intent.decide(text,deadline=deadline,current=self.authorized)
        return self.app.intent.decide(text)

    def parent(self):
        path=self.target.path
        db=self.app.library
        if self.command=='GET':
            if path=='/':
                return self.reply(200,ROOT/'index.html','text/html; charset=utf-8')
            if self.path == '/api/recording-backup' and not self.server.local_only:
                with self.app.recording:
                    value = self.app.recording_policy.status(self.app.pairing())
                return self.respond(value)
            if path == '/api/setup':
                if self.server.local_only:
                    return self.respond(dict(ai="off", voice="off", asr="off", paired=False, demo=True))
                return self.respond(dict(ai=ai_provider(self.app.private), voice=tts.provider(),
                    asr=asr_provider(self.app.private), paired=self.app.pairing() is not None,
                    sound=self.app.speech.settings(), demo=os.environ.get('BABYBOX_DEMO') == '1'))
            if path in ICONS:
                return self.reply(200, ICONS[path], 'image/png')
            if path in STATIC:
                return self.reply(200,ROOT/path[1:],STATIC[path]+'; charset=utf-8')
            source=re.fullmatch('/api/source/([1-9][0-9]{0,9})',path)
            if source:
                return self.preview(*db.source(int(source[1])))
            if path == '/api/learning':
                if not self.app.allow(self.peer, "learning", 60):
                    return self.reply(429)
                owner = self.app.pairing()
                report = self.app.learning.summary(owner)
                if owner != self.app.pairing():
                    return self.reply(409)
                return self.respond(report)
            if path=='/api/videos':
                return self.respond(db.audio.cards(db.manage()))
            thumb=re.fullmatch('/api/thumb/([1-9][0-9]{0,9})',path)
            if thumb:
                return self.reply(200,db.thumb(int(thumb[1])),'image/jpeg')
        if self.headers.get('X-BabyBox-Studio')!='1':
            return self.reply(403)
        if self.headers.get('Origin','https://'+self.server.host)!='https://'+self.server.host:
            return self.reply(403)
        if self.command == 'PUT' and self.path == '/api/recording-backup' and not self.server.local_only:
            if self.headers.get_all("X-BabyBox-Studio") != ["1"] or self.headers.get_all("Content-Type") != ["application/json"]:
                return self.reply(400)
            if not 0 < self.size <= 200:
                return self.reply(413)
            data=json.loads(self.rfile.read(self.size).decode(), object_pairs_hook=unique)
            with self.app.recording:
                owner=self.app.pairing()
                value=self.app.recording_policy.save(owner,data)
                if owner!=self.app.pairing():
                    value=None
            return self.respond(value) if value is not None else self.reply(409)
        if path.startswith("/api/voice/") and not self.server.local_only:
            return self.voice_controls(path)
        if self.command=='PUT' and path=='/api/videos':
            return self.upload()
        clip=re.fullmatch('/api/clip/([1-9][0-9]{0,9})',path)
        if self.command=='POST' and clip:
            return self.cut(int(clip[1]))
        edit=re.fullmatch('/api/videos/([1-9][0-9]{0,9})',path)
        if self.command=='PATCH' and edit:
            if self.size>8192:
                return self.reply(413)
            value=json.loads(self.rfile.read(self.size))
            if not isinstance(value,dict) or 'name' not in value:
                return self.reply(400)
            return self.respond(db.update(int(edit[1]),value['name'],value.get('tags',''),value.get('enabled')))
        self.reply(404)

    def voice_controls(self,path):
        # Parent auth, host, origin and CSRF header verified in dispatch/parent.
        if self.path != path or self.headers.get_all("X-BabyBox-Studio") != ["1"]:
            return self.reply(400)
        if not self.app.allow(self.peer,"voice-controls",30):
            return self.reply(429)
        lab = self.app.speech
        if self.command=="PUT" and path=="/api/voice/preset":
            if self.headers.get_all("Content-Type") != ["application/json"]:
                return self.reply(415)
            if not 0 < self.size <= 128:
                return self.reply(413)
            body = json.loads(self.rfile.read(self.size).decode(), object_pairs_hook=unique)
            if not isinstance(body,dict) or set(body) not in (
                    {"preset","previous"},{"preset","previous","speaker","previousSpeaker"}):
                return self.reply(400)
            if not lab.save(body["previous"],body["preset"],body.get("previousSpeaker"),body.get("speaker")):
                return self.reply(409)
            return self.respond(lab.settings())
        if self.command != "POST":
            return self.reply(404)
        if self.size:
            return self.reply(400)
        check = re.fullmatch(r"/api/voice/check/(asr|ai|voice)",path)
        if check:
            return self.respond(lab.check(check[1]))
        preview = re.fullmatch(r"/api/voice/preview/(gentle|bright|calm)"
                               r"(?:/(ducks|numbers|question|tones)(?:/([a-z0-9_-]{1,21}))?)?",path)
        if preview:
            return self.reply(200,lab.preview(preview[1],preview[2] or "ducks",preview[3]),"audio/wav")
        return self.reply(404)

    def preview(self,path,mime):
        size=path.stat().st_size
        requested=self.headers.get("Range")
        if not requested:
            return self.reply(200,path,mime,interval=(0,size-1))
        match=re.fullmatch(r"bytes=([0-9]{0,16})-([0-9]{0,16})",requested)
        if not match or not any(match.groups()):
            return self.reply(416)
        first=int(match[1]) if match[1] else max(0,size-int(match[2]))
        last=min(size-1,int(match[2])) if match[1] and match[2] else size-1
        if not 0<=first<=last<size:
            return self.reply(416)
        return self.reply(206,path,mime,interval=(first,last))

    def cut(self,ident):
        if not 0<self.size<=8192:
            return self.reply(413)
        v=json.loads(self.rfile.read(self.size))
        if not isinstance(v,dict) or not all(key in v for key in ('name','start','end')):
            return self.reply(400)
        if not self.app.convert.acquire(False):
            return self.reply(409)
        db=self.app.library
        try:
            if shutil.disk_usage(db.root).free < RESERVE:
                return self.reply(507)
            path,mime=db.source(ident)
            if mime.startswith("image/") or v.get("kind") == "image":
                return self.reply(400)
            self.respond(db.add(path,v['name'],v.get('tags',''),kind=v.get('kind','video'),
                                start=v['start'],end=v['end'],parent=ident))
        finally:
            self.app.convert.release()

    def upload(self):
        if not 0<self.size<=MAX_VIDEO:
            return self.reply(413)
        db=self.app.library
        values=parse_qs(self.target.query,max_num_fields=5)
        if any(len(v)!=1 for v in values.values()) or 'name' not in values:
            return self.reply(400)
        if not self.app.convert.acquire(False):
            return self.reply(409)
        try:
            if values.get("kind") == ["image"] and self.size > IMAGE_LIMIT:
                return self.reply(413)
            if shutil.disk_usage(db.root).free < 2*self.size+RESERVE:
                return self.reply(507)
            with tempfile.NamedTemporaryFile(dir=db.root) as f:
                left=self.size
                while left:
                    data=self.rfile.read(min(left,256*1024))
                    if not data:
                        return self.reply(400)
                    f.write(data)
                    left-=len(data)
                f.flush()
                entry=db.add(Path(f.name),values['name'][0],values.get('tags',[''])[0],
                             kind=values.get('kind',['video'])[0],start=float(values.get('start',[0])[0]),
                             end=float(values['end'][0]) if 'end' in values else None)
            self.respond(entry)
        finally:
            self.app.convert.release()


def create_app(private,catalog):
    # Existing toys on the previous firmware still send /recognize. An installation
    # without both provider keys never accepts voice input or loads the embedding model.
    if os.environ.get("STUDIO_MEDIA_ONLY")=="1":
        return Application(private,catalog,None)
    if not all((private/name).is_file() for name in ("speech","ark")):
        return Application(private,catalog,None)
    from intent import Intent
    engine=Intent(catalog)
    replies=ReplyCache()
    assistant=Assistant(DeviceTools(engine),Doubao(credential()),replies)
    return Application(private,catalog,assistant,replies)


def tls_context(private):
    tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    tls.minimum_version = ssl.TLSVersion.TLSv1_2
    tls.load_cert_chain(private/'server.crt', private/'server.key')
    return tls


def serve_local(path):
    """A parent-only demo. Never reuse the container's wildcard listeners."""
    private, media = path/'private', path/'media'
    if not path.is_absolute() or any(entry.is_symlink() for entry in (path, private, media)):
        raise ValueError("Expected a local state directory without symlinks")
    tls = tls_context(private)
    with HTTP(('127.0.0.1', 8845), Handler) as http:
        catalog = Catalog(media)
        http.tls = tls
        http.app = Application(private, catalog, None)
        http.local_only = True
        http.is_toy = False
        http.host = '127.0.0.1:8845'
        catalog.audio.start(speech=False)
        print(f"BabyBox Studio  https://{http.host}  •  Ctrl+C to stop", flush=True)
        http.serve_forever()


def serve():
    address=lan_ip()
    private=Path('/run/xiaote')
    tls=tls_context(private)
    catalog=Catalog(Path('/media/xiaote'))
    app=create_app(private,catalog)
    catalog.audio.start(speech=os.environ.get("STUDIO_VOICE_TRANSCRIPTS")=="1" and asr_provider(private)!="off")
    print('BabyBox ready. Legacy voice',app.intent is not None)
    for port in (8844,8845):
        http=HTTP(('0.0.0.0',port),Handler)
        http.tls=tls
        http.app=app
        http.is_toy=port==8844
        http.host=f'{address}:{port}'
        if http.is_toy:
            Thread(target=http.serve_forever,daemon=True).start()
        else:
            http.serve_forever()


if __name__=='__main__':
    if "BABYBOX_LOCAL_DIR" in os.environ:
        try:
            serve_local(Path(os.environ["BABYBOX_LOCAL_DIR"]))
        except KeyboardInterrupt:
            print("BabyBox Studio stopped")
        except (OSError, ValueError) as err:
            sys.exit(f"BabyBox • {err}")
    else:
        serve()
