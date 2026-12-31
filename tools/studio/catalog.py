"""Local media catalog, streaming conversion and child-friendly retrieval for the family server."""
from contextlib import closing
from datetime import datetime, timezone, timedelta
from io import BytesIO
from pathlib import Path
import heapq
import math
import os
import re
import sqlite3
import hashlib
import shutil
import tempfile
import json
import unicodedata
import uuid
import wave

from encoding import FILTER, JPEG_LIMIT, PCM_BYTES, RATE, audio_packets, jpeg_frames, convert, inspect_source, bounds
from images import audio_cover, preview, still
import audio_info


MAX_RECORDING_BYTES = 20 * RATE * 2


def recording_wav(pcm):
    output = BytesIO()
    with wave.open(output, "wb") as sound:
        sound.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        sound.writeframes(pcm)
    return output.getvalue()


def export_recording(folder, asset, pcm):
    # The device already supplies our native PCM. A subprocess round trip
    # through timestamp-based trimming can drop very short messages.
    cover = audio_cover("voice", asset)
    (folder / "cover.jpg").write_bytes(cover)
    with (folder / "data.bin").open("xb") as output:
        seconds = audio_packets(BytesIO(pcm), output, cover)
    duration = len(pcm) / (RATE * 2)
    return "audio/wav", duration, 0, duration, seconds


def silent_packet(jpeg):
    if not 0 < len(jpeg) <= JPEG_LIMIT or not jpeg.startswith(b"\xff\xd8") or not jpeg.endswith(b"\xff\xd9"):
        raise ValueError("预览图无效")
    return len(jpeg).to_bytes(4, "little") + bytes(PCM_BYTES) + jpeg


def export(path, folder, kind, asset, start, end):
    target, cover = folder / "data.bin", folder / "cover.jpg"
    if kind == "image":
        if start != 0 or end is not None:
            raise ValueError("图片不支持时间剪辑")
        jpeg, mime = still(path)
        target.write_bytes(silent_packet(jpeg))
        cover.write_bytes(jpeg)
        return mime, 0, 0, 0, 0
    audio, mime, duration = inspect_source(path, kind)
    start, end = bounds(duration, start, end)
    art = None
    if kind == "video":
        convert(path, folder / "data.fast", None, kind, start, end, audio, fast=True)
    else:
        art = audio_cover(kind, asset)
        cover.write_bytes(art)
    seconds = convert(path, target, cover, kind, start, end, audio, audio_cover=art)
    return mime, duration, start, end, seconds


SCHEMA = """
CREATE TABLE IF NOT EXISTS videos (
    id INTEGER PRIMARY KEY, name TEXT NOT NULL, tags TEXT NOT NULL, seconds REAL NOT NULL,
    asset TEXT NOT NULL UNIQUE, plays INTEGER NOT NULL DEFAULT 0
);
CREATE INDEX IF NOT EXISTS popularity ON videos(plays DESC, id DESC);
CREATE TABLE IF NOT EXISTS terms (
    term TEXT NOT NULL, video INTEGER NOT NULL REFERENCES videos(id) ON DELETE CASCADE,
    weight INTEGER NOT NULL, PRIMARY KEY (term,video)
) WITHOUT ROWID;
CREATE INDEX IF NOT EXISTS per_video ON terms(video);
CREATE TABLE IF NOT EXISTS hidden (
    video INTEGER PRIMARY KEY REFERENCES videos(id) ON DELETE CASCADE
);
CREATE TABLE IF NOT EXISTS details (
    video INTEGER PRIMARY KEY REFERENCES videos(id) ON DELETE CASCADE,
    kind TEXT NOT NULL, digest TEXT NOT NULL, mime TEXT NOT NULL, duration REAL NOT NULL,
    start REAL NOT NULL, end REAL NOT NULL, origin TEXT UNIQUE, provenance TEXT NOT NULL
);
CREATE VIEW IF NOT EXISTS visible AS SELECT * FROM videos WHERE id NOT IN (SELECT video FROM hidden);
CREATE VIEW IF NOT EXISTS managed AS SELECT id,name,tags,seconds,
    id NOT IN (SELECT video FROM hidden) AS enabled FROM videos;
"""
FIELDS = "id,name,tags,seconds"
MANAGED = """SELECT m.*,coalesce(d.kind,'video') AS kind,d.digest IS NOT NULL AS source,
    d.duration,coalesce(d.start,0) AS start,d.end,d.origin FROM managed m LEFT JOIN details d ON d.video=m.id"""
ALIASES = {
    "火车": ("小火车", "呜呜车", "呜呜呜", "火车车", "铁皮车", "咔嚓车", "火扯", "列车", "train"),
    "挖掘机": ("挖挖机", "挖土机", "挖掘鸡", "挖机", "挖挖车", "挖土车", "挖掘车"),
    "狗": ("小狗狗", "小狗", "汪汪狗", "汪汪", "狗狗", "旺旺", "小汪", "dog"),
    "猫": ("小猫咪", "猫咪", "喵喵", "咪咪", "小猫", "猫猫", "cat"),
    "小鸭": ("鸭鸭", "鸭子", "嘎嘎", "鸭宝宝"),
    "恐龙": ("恐隆", "恐笼", "大恐龙", "恐龙龙", "恐龙宝宝"),
    "飞机": ("灰机", "飞飞", "大飞机", "小飞机", "飞鸡"),
    "汽车": ("小汽车", "小车车", "嘀嘀车", "滴滴车", "车车", "汽扯"),
    "公交车": ("巴士", "公共汽车", "公共汽扯", "公交汽车"),
    "救护车": ("救护扯", "救人车", "救护汽车"),
    "消防车": ("救火车", "消防扯", "灭火车"),
    "兔子": ("小白兔", "小兔兔", "小兔子", "兔兔"),
    "小熊": ("熊熊", "小熊熊", "小雄"),
    "海豚": ("海屯", "海豚宝宝"),
    "爸爸": ("粑粑", "爸比", "爹地"),
    "妈妈": ("妈咪", "麻麻"),
}
WORDS = {word: key for key, values in ALIASES.items() for word in values}
MATCH_ALIAS = re.compile("|".join(sorted(WORDS, key=len, reverse=True)))
# Strip the assistant address only at the start. Keep standalone titles
# and names that follow the request, e.g. “我想看小熊”.
ADDRESS = re.compile(r"^(?:你好小特|小特小特|小特(?=我|请|帮我|给我|看|听|播放|放|来|再|暂停|继续|录音|留言))")
LEAD = re.compile(r"^(?:我想要|我想|我还要|我要|想要|帮我|给我|请|再来|来一段|来个|放一个|看一个|再看|我|想|要看|看|听|播放|放|一个|那个|这个|一下|有关|关于)+")
TAIL = re.compile(r"(?:动画片|动画|的视频|视频|的故事|那个|这个|一遍|一下|好吗|好不好|可以吗|呀|吧|呢|吗|啦|啊|哇|了|的)+$")


def clean(text, maximum, *, required=False):
    if not isinstance(text, str) or len(text) > maximum or "\0" in text:
        raise ValueError(f"请输入不超过 {maximum} 个字符的文字")
    value = " ".join(text.split())
    if required and not value:
        raise ValueError("请填写素材名称")
    return value


def normalized(text):
    text = unicodedata.normalize("NFKC", text).casefold()
    text = "".join(c for c in text if c.isalnum())
    return MATCH_ALIAS.sub(lambda m: WORDS[m[0]], text)


def tokens(text):
    return {text[i:i + n] for n in (1, 2, 3) for i in range(len(text) + 1 - n)}


def index_video(db, ident, name, tags):
    db.execute("DELETE FROM terms WHERE video=?", (ident,))
    title = tokens(normalized(name))
    others = tokens(normalized(tags)) - title
    db.executemany("INSERT INTO terms VALUES (?,?,?)",
                   ((word, ident, len(word) ** 2 * (2 if word in title else 1)) for word in title | others))


def relevance(row, query, grams):
    name, tags = normalized(row["name"]), normalized(row["tags"])
    if query == name:
        return 1.0
    if query in name:
        return 0.96
    if query in tags:
        return 0.91
    count = sum(len(g) ** 2 * (1 if g in name else .9 if g in tags else 0) for g in grams)
    coverage = count / sum(len(g) ** 2 for g in grams)
    return round(min(.89, .85 * math.sqrt(coverage)), 4) if len(query) > 2 and coverage >= .09 else 0.0


def original(path, folder):
    """Store source bytes once even if a parent makes several edits."""
    digest=hashlib.sha256()
    with path.open('rb') as f:
        while chunk:=f.read(1024*1024):
            digest.update(chunk)
    key=digest.hexdigest()
    dest=folder/(key+'.source')
    if not dest.exists():
        with tempfile.NamedTemporaryFile(dir=folder) as f:
            with path.open('rb') as src:
                shutil.copyfileobj(src,f)
            f.flush()
            try:
                os.link(f.name,dest)
            except FileExistsError:
                pass
    return key


class Catalog:
    """Thread-safe, per-request SQLite connections. Originals are immutable and shared by content digest."""

    def __init__(self, root: Path):
        self.root = Path(root).resolve()
        self.root.mkdir(parents=True, exist_ok=True, mode=0o700)
        self.db_path = self.root / "catalog.sqlite3"
        with closing(self.connect()) as db:
            db.execute("PRAGMA journal_mode=WAL")
            db.executescript(SCHEMA + audio_info.SCHEMA)
        self.audio = audio_info.AudioCards(self)

    def connect(self):
        db = sqlite3.connect(self.db_path, timeout=15)
        db.row_factory = sqlite3.Row
        return db

    def add(self,path: Path,name: str,tags: str,*,kind="video",start=0,end=None,
            enabled=True,origin=None,provenance=None,parent=None):
        name,tags=clean(name,100,required=True),clean(tags,500)
        asset=uuid.uuid4().hex
        with tempfile.TemporaryDirectory(dir=self.root) as staging:
            folder = Path(staging)
            media = export(path, folder, kind, asset, start, end)
            return self._publish(path, folder, kind, asset, media, name, tags, enabled, origin, provenance, parent)

    def save_recording(self, key, pcm, reserve, *, owner=None):
        """Called under the recording lock. A retry must preserve all parental edits."""
        if not re.fullmatch(r"[0-9a-f]{32}", key) or not 0 < len(pcm) <= MAX_RECORDING_BYTES or len(pcm) % 2:
            raise ValueError("录音格式无效")
        origin = "device-recording:" + key
        wav = recording_wav(pcm)
        existing = self.migrated(origin)
        if existing:
            path, mime = self.source(existing["id"])
            if mime != "audio/wav" or path.stat().st_size != len(wav) or path.read_bytes() != wav:
                return False
            # Older backups have no trusted pairing. Only an exact replay of
            # both the opaque key and original audio can establish ownership.
            with closing(self.connect()) as db, db:
                return bool(db.execute("""UPDATE audio_cards SET owner=? WHERE
                    asset=(SELECT asset FROM videos WHERE id=?) AND (owner IS NULL OR owner=?)""",
                    (owner,existing["id"],owner)).rowcount)
        if shutil.disk_usage(self.root).free < reserve + 4 * 1024 ** 2:
            raise BufferError("录音空间不足")
        asset = uuid.uuid4().hex
        now = datetime.now(timezone(timedelta(hours=8)))
        name = now.strftime("小特留言 %Y-%m-%d %H:%M:%S")
        with tempfile.TemporaryDirectory(dir=self.root) as staging:
            folder = Path(staging)
            path = folder / "message.wav"
            path.write_bytes(wav)
            media = export_recording(folder, asset, pcm)
            self._publish(path, folder, "voice", asset, media, name, "", False, origin, None, None, owner=owner)
        return True

    def _publish(self, path, folder, kind, asset, media, name, tags, enabled, origin, provenance, parent, *, owner=None):
        mime, duration, start, end, seconds = media
        digest=original(path,self.root)
        dest,thumb=self.root/(asset+".bin"),self.root/(asset+".jpg")
        try:
            (folder / "data.bin").replace(dest)
            (folder / "cover.jpg").replace(thumb)
            if kind=="video":
                (folder / "data.fast").replace(dest.with_suffix(".fast"))
            with closing(self.connect()) as db, db:
                cursor=db.execute("INSERT INTO videos (name,tags,seconds,asset) VALUES (?,?,?,?)",
                                  (name,tags,seconds,asset))
                ident=cursor.lastrowid
                db.execute("INSERT INTO details VALUES (?,?,?,?,?,?,?,?,?)",
                    (ident,kind,digest,mime,duration,start,end,origin,json.dumps(provenance or {},ensure_ascii=False)))
                if kind in ("music","voice"):
                    db.execute("INSERT INTO audio_cards (asset,owner) VALUES (?,?)",(asset,owner))
                if parent is not None:
                    # Evaluate publication permission inside the same write transaction.
                    enabled=enabled and db.execute("SELECT 1 FROM visible WHERE id=?",(parent,)).fetchone()
                if not enabled:
                    db.execute("INSERT INTO hidden VALUES (?)",(ident,))
                index_video(db,ident,name,tags)
                return dict(db.execute(MANAGED+" WHERE m.id=?",(ident,)).fetchone())
        except (OSError,sqlite3.Error):
            dest.unlink(missing_ok=True)
            dest.with_suffix(".fast").unlink(missing_ok=True)
            thumb.unlink(missing_ok=True)
            raise
    def source(self,ident):
        with closing(self.connect()) as db:
            row=db.execute("SELECT digest,mime FROM details WHERE video=?",(ident,)).fetchone()
        if not row or not re.fullmatch(r"[0-9a-f]{64}",row["digest"]):
            raise KeyError(ident)
        path=self.root/(row["digest"]+".source")
        if not path.is_file() or path.is_symlink():
            raise KeyError(ident)
        return path,row["mime"]

    def revoke(self,ident):
        with closing(self.connect()) as db, db:
            db.execute("INSERT OR IGNORE INTO hidden SELECT id FROM videos WHERE id=?",(ident,))

    def migrated(self,origin):
        with closing(self.connect()) as db:
            row=db.execute(MANAGED+" WHERE d.origin=?",(origin,)).fetchone()
        return dict(row) if row else None

    def update(self, id: int, name: str, tags: str, enabled=None):
        if enabled is not None and type(enabled) is not bool:
            raise ValueError("请选择是否允许点播")
        name, tags = clean(name, 100, required=True), clean(tags, 500)
        with closing(self.connect()) as db, db:
            if not db.execute("UPDATE videos SET name=?,tags=? WHERE id=?", (name, tags, id)).rowcount:
                raise KeyError(id)
            index_video(db, id, name, tags)
            if enabled is True:
                db.execute("DELETE FROM hidden WHERE video=?", (id,))
            elif enabled is False:
                db.execute("INSERT OR IGNORE INTO hidden VALUES (?)", (id,))
            return dict(db.execute(MANAGED+" WHERE m.id=?", (id,)).fetchone())

    def manage(self):
        with closing(self.connect()) as db:
            return [dict(row) for row in db.execute(MANAGED+" ORDER BY m.id DESC")]

    def list(self):
        with closing(self.connect()) as db:
            return [dict(row) for row in db.execute(f"SELECT {FIELDS} FROM visible ORDER BY id DESC")]

    def latest(self,kind="video"):
        with closing(self.connect()) as db:
            row = db.execute(f"""SELECT {FIELDS} FROM visible LEFT JOIN details ON id=video
                WHERE coalesce(kind,'video')=? ORDER BY id DESC LIMIT 1""",(kind,)).fetchone()
            return dict(row) if row else None

    def candidates(self, identifiers):
        ids = tuple(identifiers)
        if not ids or len(ids) > 30 or any(type(i) is not int or not 0 < i <= 0x7fffffff for i in ids):
            return {}
        marks = ",".join("?" for _ in ids)
        with closing(self.connect()) as db:
            matches = db.execute(f"SELECT {FIELDS} FROM visible WHERE id IN ({marks})", ids)
            return {row["id"]: dict(row) for row in matches}

    def _path(self, ident, suffix):
        with closing(self.connect()) as db, db:
            source = "visible" if suffix == ".bin" else "videos"
            row = db.execute(f"SELECT asset FROM {source} WHERE id=?", (ident,)).fetchone()
            if not row or not re.fullmatch(r"[0-9a-f]{32}", row["asset"]):
                raise KeyError(ident)
            path = self.root / (row["asset"] + suffix)
            if not path.is_file() or path.is_symlink():
                raise KeyError(ident)
            if suffix == ".bin":
                db.execute("UPDATE videos SET plays=plays+1 WHERE id=?", (ident,))
            return path

    def prepare_video(self, ident):
        """Backfill sidecars from a published original. Never rewrite the old export."""
        with closing(self.connect()) as db:
            row=db.execute("""SELECT asset,start,end FROM visible JOIN details ON video=id
                WHERE id=? AND kind='video'""",(ident,)).fetchone()
        if not row or not re.fullmatch(r"[0-9a-f]{32}",row["asset"]):
            return False
        dest=self.root/(row["asset"]+".bin")
        if dest.with_suffix(".fast").exists():
            return False
        path,_=self.source(ident)
        audio,_,duration=inspect_source(path,"video")
        start,end=bounds(duration,row["start"],row["end"])
        with tempfile.TemporaryDirectory(dir=self.root) as folder:
            for suffix in (".lite",".fast"):
                target=dest.with_suffix(suffix)
                if target.exists():
                    continue
                temp=Path(folder)/target.name
                convert(path,temp,None,"video",start,end,audio,fast=suffix==".fast")
                # Publish only closed, complete files and never replace an existing one.
                os.link(temp,target)
        return True

    def prepare_wifi(self, ident):
        """Create a low-bandwidth 20 fps sidecar for a pre-existing video."""
        with closing(self.connect()) as db:
            row=db.execute("""SELECT asset,start,end FROM visible JOIN details ON video=id
                WHERE id=? AND kind='video'""",(ident,)).fetchone()
        if not row or not re.fullmatch(r"[0-9a-f]{32}",row["asset"]):
            return False
        target=self.root/(row["asset"]+".wifi")
        if target.exists():
            return False
        path,_=self.source(ident)
        audio,_,duration=inspect_source(path,"video")
        start,end=bounds(duration,row["start"],row["end"])
        with tempfile.TemporaryDirectory(dir=self.root) as folder:
            temp=Path(folder)/"new.wifi"
            convert(path,temp,None,"video",start,end,audio,fast=True)
            os.link(temp,target)
        return True

    @staticmethod
    def rendition(path,fast):
        for suffix in ((".wifi",".fast",".lite") if fast else (".lite",)):
            variant=path.with_suffix(suffix)
            if variant.is_file() and not variant.is_symlink():
                return variant
        return path

    def sync_snapshot(self,*,fast=False,images=False):
        """Send enabled metadata only. An interrupted refresh never increments plays."""
        kinds = {"video":2, "music":3, "voice":4, "image":23}
        result = []
        with closing(self.connect()) as db:
            rows = db.execute("""SELECT id,name,tags,asset,coalesce(kind,'video') kind FROM visible
                LEFT JOIN details ON video=id WHERE id < 1610612736
                AND (? OR coalesce(kind,'video') != 'image')
                ORDER BY plays DESC,id DESC LIMIT 256""", (images,))
            for row in rows:
                asset = row["asset"]
                if not re.fullmatch("[a-f0-9]{32}", asset) or row["kind"] not in kinds:
                    continue
                path = self.root / (asset+".bin")
                if path.is_file() and not path.is_symlink():
                    path=self.rendition(path,fast)
                    result.append(dict(id=row["id"], kind=kinds[row["kind"]], name=row["name"][:100],
                                       tags=row["tags"][:100], asset=asset, bytes=path.stat().st_size))
        return result

    def sync_asset(self, ident, asset,*,fast=False):
        with closing(self.connect()) as db:
            if not db.execute("SELECT 1 FROM visible WHERE id=? AND asset=?", (ident,asset)).fetchone():
                raise KeyError(ident)
        path = self.root / (asset+".bin")
        if not re.fullmatch("[a-f0-9]{32}",asset) or not path.is_file() or path.is_symlink():
            raise KeyError(ident)
        return self.rendition(path,fast)

    def preview_packet(self, ident, asset):
        """Read only a bounded cover. No original bytes, voice PCM or play count."""
        package = self.sync_asset(ident, asset)
        cover = package.with_suffix(".jpg")
        if cover.is_symlink():
            raise KeyError(ident)
        if cover.is_file():
            with cover.open("rb") as stream:
                return silent_packet(preview(stream.read(JPEG_LIMIT + 1)))
        # Previous releases did not store cover art for music and voice.
        with closing(self.connect()) as db:
            row = db.execute("SELECT kind FROM details WHERE video=?", (ident,)).fetchone()
        if row and row["kind"] in ("music", "voice"):
            return silent_packet(audio_cover(row["kind"], asset))
        with package.open("rb") as stream:
            size = int.from_bytes(stream.read(4), "little")
            if not 0 < size <= JPEG_LIMIT:
                raise KeyError(ident)
            stream.seek(PCM_BYTES, 1)
            jpeg = stream.read(size)
            if len(jpeg) != size:
                raise KeyError(ident)
            return silent_packet(preview(jpeg))

    def thumb(self, id: int):
        return self._path(id, ".jpg")

    def stream(self, id: int,*,fast=False):
        return self.rendition(self._path(id, ".bin"),fast)

    def search(self, query: str, limit: int = 6, kind="video"):
        """Return ranked metadata for the AI search_videos tool. Empty requests use popularity."""
        if type(limit) is not int or not 1 <= limit <= 30:
            raise ValueError("最多可返回 30 个结果")
        term = TAIL.sub("", LEAD.sub("", ADDRESS.sub("", normalized(clean(query, 256)))))
        with closing(self.connect()) as db:
            if not term:
                rows = db.execute(f"""SELECT {FIELDS} FROM visible LEFT JOIN details ON id=video
                    WHERE coalesce(kind,'video')=? ORDER BY plays DESC,id DESC LIMIT ?""",(kind,limit))
                return [dict(row, score=round(1 / rank, 4)) for rank, row in enumerate(rows, 1)]
            grams = tokens(term)
            marks = ",".join("?" for _ in grams)
            rows = db.execute(f"""SELECT {FIELDS} FROM visible JOIN (
                SELECT video,SUM(weight) relevance FROM terms
                WHERE video NOT IN (SELECT video FROM hidden)
                AND coalesce((SELECT kind FROM details d WHERE d.video=terms.video),'video')=?
                AND term IN ({marks})
                GROUP BY video ORDER BY relevance DESC,video DESC LIMIT 200
                ) ON id=video ORDER BY relevance DESC,plays DESC,id DESC""", (kind,*grams))
            ranked = (dict(row, score=relevance(row, term, grams)) for row in rows)
            return heapq.nlargest(limit, (row for row in ranked if row["score"]), key=lambda row: row["score"])
