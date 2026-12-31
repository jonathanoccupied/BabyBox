"""Private audio previews from immutable device packages. No assistant or search integration."""
from array import array
from contextlib import closing
from itertools import islice
import re
import sqlite3
import sys
from threading import Lock, Thread
from time import monotonic, sleep, time
import unicodedata

import requests

from encoding import FPS, JPEG_LIMIT, MAX_SECONDS, PCM_BYTES, RATE

# A legacy worker cannot resume segments. Hide partial previews from it by marking
# only the per-asset retry budget exhausted. The shared budget stays authoritative.
MIRROR = """UPDATE audio_cards SET transcript=m.transcript,attempts=m.attempts,
    after=CASE WHEN m.transcript IS NULL THEN m.lease ELSE audio_cards.after END
    FROM voice_mirror m WHERE audio_cards.asset=m.asset AND
    (audio_cards.transcript IS NOT m.transcript OR audio_cards.attempts!=m.attempts
     OR (m.transcript IS NULL AND audio_cards.after!=m.lease))"""
MIRROR_KEY = MIRROR + " AND m.digest=? AND m.start=? AND m.end=? AND m.duration=?"

SCHEMA = """
CREATE TABLE IF NOT EXISTS audio_cards (
    asset TEXT PRIMARY KEY, owner BLOB, peaks TEXT, transcript TEXT,
    attempts INTEGER NOT NULL DEFAULT 0, after INTEGER NOT NULL DEFAULT 0
);
INSERT OR IGNORE INTO audio_cards (asset)
    SELECT asset FROM videos JOIN details ON video=id WHERE kind IN ('music','voice');
CREATE TABLE IF NOT EXISTS voice_previews (
    digest TEXT NOT NULL, start REAL NOT NULL, end REAL NOT NULL, duration REAL NOT NULL,
    transcript TEXT, attempts INTEGER NOT NULL DEFAULT 0, retry_after INTEGER NOT NULL DEFAULT 0,
    completed INTEGER NOT NULL DEFAULT 0, prefix TEXT NOT NULL DEFAULT '',
    PRIMARY KEY(digest,start,end,duration)
) WITHOUT ROWID;
CREATE VIEW IF NOT EXISTS voice_assets AS
    SELECT v.asset,d.digest,d.start,d.end,min(v.seconds,d.end-d.start) AS duration
    FROM videos v JOIN details d ON d.video=v.id WHERE d.kind='voice';
-- Migrate successful previews first, including silence. Prefer words if old copies disagree.
INSERT INTO voice_previews (digest,start,end,duration,transcript,attempts,retry_after)
    SELECT digest,start,end,duration,transcript,tried,lease FROM (
        SELECT digest,start,end,duration,transcript,max(attempts) OVER clip AS tried,max(after) OVER clip AS lease
        FROM voice_assets JOIN audio_cards USING(asset)
        WINDOW clip AS (PARTITION BY digest,start,end,duration)
    ) WHERE transcript IS NOT NULL ORDER BY length(transcript) DESC
    ON CONFLICT(digest,start,end,duration) DO UPDATE SET
        transcript=CASE WHEN coalesce(voice_previews.transcript,'')='' THEN excluded.transcript
                        ELSE voice_previews.transcript END,prefix='',
        attempts=CASE WHEN voice_previews.completed>0 THEN voice_previews.attempts
                      ELSE max(voice_previews.attempts,excluded.attempts) END,
        retry_after=max(voice_previews.retry_after,excluded.retry_after)
    WHERE voice_previews.transcript IS NULL OR (voice_previews.transcript='' AND excluded.transcript!='')
       OR (voice_previews.completed=0 AND excluded.attempts>voice_previews.attempts);
-- Merge failures recorded during rollback, never the artificial block on partial previews.
INSERT INTO voice_previews (digest,start,end,duration,attempts,retry_after)
    SELECT digest,start,end,duration,max(attempts),max(after)
    FROM voice_assets JOIN audio_cards USING(asset) WHERE transcript IS NULL AND attempts>0
    GROUP BY digest,start,end,duration
    ON CONFLICT(digest,start,end,duration) DO UPDATE SET
        attempts=max(voice_previews.attempts,excluded.attempts),
        retry_after=max(voice_previews.retry_after,excluded.retry_after)
    WHERE voice_previews.transcript IS NULL AND voice_previews.completed=0
      AND (excluded.attempts>voice_previews.attempts OR excluded.retry_after>voice_previews.retry_after);
CREATE VIEW IF NOT EXISTS voice_mirror AS
    SELECT v.*,p.transcript,
        CASE WHEN p.transcript IS NULL AND p.completed>0 THEN 3 ELSE p.attempts END AS attempts,
        p.retry_after AS lease
    FROM voice_assets v JOIN voice_previews p USING(digest,start,end,duration);
DROP TRIGGER IF EXISTS inherit_voice_preview;
CREATE TRIGGER IF NOT EXISTS inherit_voice_state AFTER INSERT ON audio_cards
    WHEN NEW.transcript IS NULL BEGIN
    """ + MIRROR + """ AND m.asset=NEW.asset;
END;
-- The old waveform worker resets its local retry time while filling a new duplicate.
CREATE TRIGGER IF NOT EXISTS preserve_voice_lease AFTER UPDATE OF peaks ON audio_cards
    WHEN OLD.peaks IS NULL AND NEW.peaks IS NOT NULL AND NEW.transcript IS NULL
         AND OLD.attempts>0 AND NEW.after<OLD.after BEGIN
    """ + MIRROR + """ AND m.asset=NEW.asset;
END;
""" + MIRROR + """;
"""
# Match the original and exact trim boundaries, plus the unpadded duration used by samples().
# Visibility and pairing still belong to a specific video and asset, never to this cache.
AUDIO = """SELECT v.id, v.asset, v.seconds, d.kind, d.mime, d.end-d.start AS length,
           d.digest, d.start, d.end, min(v.seconds,d.end-d.start) AS duration,
           a.peaks, coalesce(p.transcript,a.transcript) AS transcript,
           coalesce(p.attempts,a.attempts) AS attempts, p.completed, p.prefix
           FROM audio_cards a JOIN videos v USING(asset) JOIN details d ON d.video=v.id
           LEFT JOIN voice_previews p ON d.kind='voice' AND p.digest=d.digest
             AND p.start=d.start AND p.end=d.end AND p.duration=min(v.seconds,d.end-d.start)
           WHERE d.kind IN ('music','voice') """
CLAIMED = """ WHERE digest=? AND start=? AND end=? AND duration=?
              AND attempts=? AND transcript IS NULL"""
FORMATS = {"audio/wav":"WAV", "audio/mpeg":"MP3", "audio/flac":"FLAC", "audio/ogg":"OGG",
           "audio/webm":"WEBM", "audio/aac":"AAC", "audio/mp4":"M4A", "audio/aiff":"AIFF"}
BINS = 48
PREVIEW_CHARS = 64
PREVIEW_SEGMENTS = 5


def samples(row):
    # Published packets round up to a whole frame. The last frame can be padded.
    count = round(min(row["seconds"],row["length"]) * RATE)
    if not 0 < count <= MAX_SECONDS * RATE:
        raise ValueError("Invalid audio duration")
    return count


def packets(path, count):
    with path.open("rb") as stream:
        while count:
            size = int.from_bytes(stream.read(4),"little")
            if not 0 < size <= JPEG_LIMIT:
                raise ValueError("Invalid audio frame")
            pcm = stream.read(PCM_BYTES)
            if len(pcm) != PCM_BYTES or len(stream.read(size)) != size:
                raise ValueError("Short audio frame")
            length = min(count,PCM_BYTES//2)
            yield pcm[:length*2]
            count -= length


def waveform(path, count):
    """Measure absolute PCM peaks in 48 equal windows without buffering a whole track."""
    levels = bytearray(BINS)
    offset = 0
    for pcm in packets(path,count):
        values = array("h",pcm)
        if sys.byteorder != "little":
            values.byteswap()
        start = 0
        while start < len(values):
            index = (offset+start)*BINS//count
            end = min(len(values), ((index+1)*count+BINS-1)//BINS-offset)
            part = values[start:end]
            peak = max(max(part),-min(part))
            levels[index] = max(levels[index],min(255,peak>>7))
            start = end
        offset += len(values)
    return levels.hex()


def preview(row):
    text = row["transcript"] if row["kind"] == "voice" else ""
    return dict(ms=max(1,round(samples(row)*1000/RATE)), format=FORMATS.get(row["mime"],"PCM"),
                peaks=row["peaks"], text=(text or "")[:PREVIEW_CHARS])


def segments(path, count):
    # The common flash client accepts up to five seconds. Prefer a quiet
    # inter-word boundary in the last second and carry the remainder forward.
    frames = []
    for frame in packets(path,count):
        frames.append(frame)
        if len(frames) == 5*FPS:
            cut = min(range(4*FPS,5*FPS+1),
                      key=lambda i: sum(abs(x) for x in array("h",frames[i-1][-640:]))-i)
            yield b"".join(frames[:cut])
            frames = frames[cut:]
    if frames:
        yield b"".join(frames)


def check_asr(response, **kwargs):
    # A no-speech segment (20000003) contributes no text, preserving prior words.
    status = response.headers.get("X-Api-Status-Code")
    if response.status_code != 200 or status not in ("20000000","20000003"):
        response.close()
        raise ValueError("ASR unavailable")


def transcript(path,count,*,completed=0,text="",checkpoint=None):
    import voice
    with requests.Session() as session:
        session.trust_env = False
        session.hooks["response"].append(check_asr)
        pending = islice(segments(path,count),completed,PREVIEW_SEGMENTS)
        block = next(pending,None) if len(text)<PREVIEW_CHARS and completed<PREVIEW_SEGMENTS else None
        i = completed
        while block is not None:
            if i > completed:
                sleep(.4)
            deadline = monotonic()+12
            part = voice.recognize(block, session=session, deadline=deadline)
            if monotonic() >= deadline or not isinstance(part,str):
                raise ValueError("ASR unavailable")
            clean = "".join(c for c in part if not unicodedata.category(c).startswith("C"))
            text = (text + clean.strip())[:PREVIEW_CHARS]
            i += 1
            if len(text) == PREVIEW_CHARS:
                break
            # Only checkpoint nonterminal segments. Commit the last part and the
            # finished preview together, including on the final retry.
            try:
                block = next(pending,None)
            except (ValueError, OSError):
                if checkpoint:
                    checkpoint(i,text,False)
                raise
            if checkpoint and block is not None:
                checkpoint(i,text,False)
        if checkpoint:
            checkpoint(i,text,True)
    return text


class AudioCards:
    def __init__(self, catalog):
        self.root = catalog.root
        self.connect = catalog.connect
        self.analyzing = Lock()
        self.speech = False

    def _one(self, condition, args=()):
        with closing(self.connect()) as db:
            return db.execute(AUDIO+condition,args).fetchone()

    def _path(self, row):
        if not row or not re.fullmatch("[0-9a-f]{32}",row["asset"]):
            raise KeyError
        path = self.root / (row["asset"]+".bin")
        if path.is_symlink() or not path.is_file():
            raise KeyError
        return path

    def _fill(self, row):
        if row["peaks"] is not None:
            return
        with self.analyzing:
            current = self._one("AND v.asset=?", (row["asset"],))
            if current and current["peaks"] is None:
                peaks = waveform(self._path(current),samples(current))
                with closing(self.connect()) as db, db:
                    db.execute("""UPDATE audio_cards SET peaks=?,
                               after=CASE WHEN attempts>0 THEN after ELSE 0 END WHERE asset=?""",
                               (peaks,row["asset"]))

    def _get(self, condition, args, include_status):
        row = self._one(condition,args)
        self._path(row)
        if row["peaks"] is None:
            self._fill(row)
            # Recheck ownership and visibility after expensive analysis.
            row = self._one(condition,args)
            self._path(row)
        result = preview(row)
        if include_status:
            result["done"] = row["kind"] != "voice" or row["transcript"] is not None
        return result

    def published(self, ident, asset, *, include_status=False):
        return self._get("AND v.id=? AND v.asset=? AND v.id IN (SELECT id FROM visible)",
                         (ident,asset),include_status)

    def backup(self, key, owner, *, include_status=False):
        return self._get("AND d.kind='voice' AND d.origin=? AND a.owner=?",
                         ("device-recording:"+key,owner),include_status)

    def cards(self, entries):
        """Only the authenticated parental library gets a list of private previews."""
        with closing(self.connect()) as db:
            info = {}
            for row in db.execute(AUDIO+"AND a.peaks IS NOT NULL"):
                pending = (self.speech and row["kind"] == "voice" and
                           row["transcript"] is None and row["attempts"] < 3)
                info[row["id"]] = {"audio":preview(row), "audioPending":pending}
        return [{**row,**info.get(row["id"],{})} for row in entries]

    def prepare(self):
        row = self._one("AND a.peaks IS NULL AND a.after<=? ORDER BY d.kind='voice' DESC,v.id DESC LIMIT 1",
                        (int(time()),))
        if not row:
            return False
        try:
            self._fill(row)
        except (OSError, ValueError, KeyError):
            with closing(self.connect()) as db, db:
                db.execute("UPDATE audio_cards SET after=? WHERE asset=? AND peaks IS NULL",
                           (int(time())+3600,row["asset"]))
        return True

    def _claim(self):
        # Serialize selection and reservation across connections, never the ASR request.
        with closing(self.connect()) as db, db:
            db.execute("BEGIN IMMEDIATE")
            now = int(time())
            row = db.execute(AUDIO+"""AND d.kind='voice' AND a.peaks IS NOT NULL
                AND a.transcript IS NULL AND p.transcript IS NULL
                AND coalesce(p.attempts,a.attempts)<3 AND a.after<=? AND coalesce(p.retry_after,0)<=?
                ORDER BY v.id DESC LIMIT 1""",(now,now)).fetchone()
            if not row:
                return None
            key = (row["digest"],row["start"],row["end"],row["duration"])
            claim = (*key,row["attempts"]+1)
            # Allow all five 12-second requests to finish before a takeover after a crash.
            retry = now + max(90,60*10**row["attempts"])
            db.execute("""INSERT INTO voice_previews (digest,start,end,duration,attempts,retry_after)
                       VALUES (?,?,?,?,?,?) ON CONFLICT(digest,start,end,duration) DO UPDATE SET
                       attempts=excluded.attempts,retry_after=excluded.retry_after""",(*claim,retry))
            db.execute(MIRROR_KEY,key)
            return row,claim

    def transcribe(self):
        job = self._claim()
        if not job:
            return False
        row,claim = job

        def checkpoint(completed,text,final):
            # Only retain the bounded, sanitized preview. Partial text stays private until complete.
            prefix,output = ("",text) if final else (text,None)
            with closing(self.connect()) as db, db:
                if not db.execute("UPDATE voice_previews SET completed=?,prefix=?,transcript=?"+CLAIMED,
                                  (completed,prefix,output,*claim)).rowcount:
                    raise ValueError("Voice preview claim expired")
                db.execute(MIRROR_KEY,claim[:4])

        try:
            transcript(self._path(row),samples(row),completed=row["completed"] or 0,
                       text=row["prefix"] or "",checkpoint=checkpoint)
        except (OSError, ValueError, LookupError, TypeError, RecursionError, requests.RequestException):
            print("Voice preview deferred")
        return True

    @staticmethod
    def _run(task, interval):
        while True:
            try:
                pending = task()
            except (sqlite3.Error, OSError, ValueError):
                print("Audio preview worker unavailable")
                pending = False
            sleep(interval if pending else 2)

    def start(self, *, speech=False):
        self.speech = speech
        Thread(target=self._run,args=(self.prepare,.05),name="waveforms",daemon=True).start()
        if speech:
            Thread(target=self._run,args=(self.transcribe,1),name="voice-preview",daemon=True).start()
