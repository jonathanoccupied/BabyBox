"""Copy Studio originals into a private, incremental photo-share archive."""
import argparse
from contextlib import closing, contextmanager
from datetime import datetime, timedelta
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import secrets
import shutil
import sqlite3
import stat
import sys
import time

INDEX = ".mosaico-index.json"
FORMAT = "mosaico-originals-v1"
FOLDERS = {"video": "视频", "voice": "音频", "music": "音乐", "recording": "语音备份数据"}
EXTENSIONS = {
    "video/mp4": "mp4", "video/webm": "webm", "audio/wav": "wav", "audio/mpeg": "mp3",
    "audio/flac": "flac", "audio/ogg": "ogg", "audio/aac": "aac", "audio/aiff": "aiff",
    "audio/webm": "webm", "audio/mp4": "m4a", "application/octet-stream": "bin",
}
QUERY = """
SELECT v.id, v.name, d.kind, d.digest, d.mime, d.start, d.end,
       h.video IS NULL AS enabled,
       d.origin GLOB 'device-recording:*' AS recording
FROM videos v LEFT JOIN details d ON d.video = v.id LEFT JOIN hidden h ON h.video = v.id
WHERE d.kind IS NULL OR d.kind != 'image' ORDER BY v.id
"""
DIRECTORY = os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW
READ = os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK
CHUNK = 1024 * 1024


def query(uri):
    with closing(sqlite3.connect(uri, uri=True, timeout=15)) as db:
        db.row_factory = sqlite3.Row
        db.execute("PRAGMA trusted_schema=OFF")
        return db.execute(QUERY).fetchall()


def quiet_state(path):
    for suffix in ("-wal", "-journal", "-shm"):
        try:
            with regular(None, path.with_name(path.name + suffix)) as sidecar:
                if suffix != "-shm" and os.fstat(sidecar.fileno()).st_size:
                    raise OSError("active SQLite journal")
        except FileNotFoundError:
            continue
    with regular(None, path) as database:
        if database.read(16) != b"SQLite format 3\x00":
            raise ValueError("invalid SQLite header")
        info = os.fstat(database.fileno())
    return info.st_ino, info.st_size, info.st_mtime_ns, info.st_ctime_ns


def catalog(source):
    path = source / "catalog.sqlite3"
    if any(path.with_name(path.name + end).is_symlink() for end in ("", "-shm", "-wal", "-journal")):
        raise ValueError("unsafe database")
    uri = path.absolute().as_uri() + "?mode=ro"
    try:
        return query(uri)
    except sqlite3.OperationalError as error:
        code = getattr(error, "sqlite_errorcode", 0) & 255
        if code not in (sqlite3.SQLITE_READONLY, sqlite3.SQLITE_CANTOPEN):
            raise
    # An idle WAL database can have no sidecars. SQLite then tries to create
    # them even in mode=ro. Only accept a quiescent, unchanged main database.
    before = quiet_state(path)
    rows = query(uri + "&immutable=1")
    if quiet_state(path) != before:
        raise OSError("database changed")
    return rows


@contextmanager
def directory(path, parent=None):
    fd = os.open(path, DIRECTORY, dir_fd=parent)
    try:
        yield fd
    finally:
        os.close(fd)


@contextmanager
def regular(folder, name):
    with os.fdopen(os.open(name, READ, dir_fd=folder), "rb") as handle:
        if not stat.S_ISREG(os.fstat(handle.fileno()).st_mode):
            raise ValueError("not a regular file")
        yield handle


@contextmanager
def staging(folder, write):
    name = ".mosaico-" + secrets.token_hex(16) + ".tmp"
    fd = os.open(name, os.O_EXCL | os.O_CREAT | os.O_WRONLY, 0o600, dir_fd=folder)
    try:
        with os.fdopen(fd, "wb") as output:
            write(output)
            output.flush()
            os.fsync(output.fileno())
        yield name
    finally:
        try:
            os.unlink(name, dir_fd=folder)
        except FileNotFoundError:
            pass  # The index was already moved into place.


def checksum(folder, name):
    digest = hashlib.sha256()
    with regular(folder, name) as handle:
        for chunk in iter(lambda: handle.read(CHUNK), b""):
            digest.update(chunk)
    return digest.hexdigest()


def destination(row):
    if not re.fullmatch(r"[a-f0-9]{64}", row["digest"]) or row["id"] < 1:
        raise ValueError("invalid identity")
    category = "recording" if row["kind"] == "voice" and row["recording"] else row["kind"]
    return FOLDERS[category], row["digest"], "." + EXTENSIONS[row["mime"]]


def slot(folder, path, digest, extension, rows, previous):
    ids = {row["id"] for row in rows}
    for old in previous:
        if old["id"] not in ids:
            continue
        if not isinstance(old["path"], str):
            raise ValueError("invalid path")
        category, name = old["path"].split("/")
        if (category not in FOLDERS.values() or not re.fullmatch(
                r'[0-9a-f]{12}-[0-9]{6,19}-[^/\\:\x00-\x1f]+\.[a-z0-9]+', name)):
            raise ValueError("invalid indexed path")
        if category != path or not name.endswith(extension):
            continue
        # When a shared clip diverges, retain the old original for the other clips.
        if old["sha256"] != digest and any(p["path"] == old["path"] and p["id"] not in ids
                                           for p in previous):
            continue
        try:
            info = os.stat(name, dir_fd=folder, follow_symlinks=False)
        except FileNotFoundError:
            return name, None, False
        if not stat.S_ISREG(info.st_mode) or info.st_nlink != 1:
            continue
        actual = checksum(folder, name)
        if actual == digest:
            owner = old.get("inode", info.st_ino)
            return name, info.st_ino if owner == info.st_ino else None, True
        if old.get("inode") == info.st_ino or ("inode" not in old and actual == old["sha256"]):
            return name, info.st_ino, False
    return None


def new_slot(folder, row, digest, extension):
    prefix = f"{digest[:12]}-{row['id']:06d}-"
    names = os.listdir(folder)
    for name in names:
        if (name.startswith(prefix) and name.endswith(extension)
                and re.fullmatch(r'[^/\\:\x00-\x1f]+', name)):
            info = os.stat(name, dir_fd=folder, follow_symlinks=False)
            if stat.S_ISREG(info.st_mode) and checksum(folder, name) == digest:
                # A matching file from an interrupted run can be used but never overwritten.
                return name, None, True
    title = re.sub(r'[\x00-\x1f\x7f/\\:*?"<>|]', "_", row["name"]).strip(" .")[:48]
    stem = f"{prefix}{title or 'media'}"
    name = stem + extension
    if name in names:
        name = stem + "-" + secrets.token_hex(4) + extension
    return name, None, False


def install(source, folder, digest, name, inode):
    with regular(source, digest + ".source") as original:
        with staging(folder, lambda out: shutil.copyfileobj(original, out, CHUNK)) as temporary:
            if checksum(folder, temporary) != digest:
                raise ValueError("checksum mismatch")
            if inode is None:
                os.link(temporary, name, src_dir_fd=folder, dst_dir_fd=folder, follow_symlinks=False)
            else:
                info = os.stat(name, dir_fd=folder, follow_symlinks=False)
                if not stat.S_ISREG(info.st_mode) or info.st_ino != inode or info.st_nlink != 1:
                    raise ValueError("destination changed")
                os.replace(temporary, name, src_dir_fd=folder, dst_dir_fd=folder)
            os.fsync(folder)
            return os.stat(name, dir_fd=folder, follow_symlinks=False).st_ino


def save_group(source, target, key, rows, previous):
    path, digest, extension = key
    with directory(path, target) as folder:
        location = slot(folder, path, digest, extension, rows, previous)
        name, inode, ready = location or new_slot(folder, rows[0], digest, extension)
        if not ready:
            inode = install(source, folder, digest, name, inode)
    return [{
        "id": row["id"], "name": row["name"], "kind": row["kind"], "mime": row["mime"],
        "start": row["start"], "end": row["end"], "enabled": bool(row["enabled"]),
        "sha256": digest, "path": path + "/" + name, "inode": inode,
    } for row in rows], not ready


def read_index(target):
    try:
        with regular(target, INDEX) as handle:
            index = json.load(handle)
    except FileNotFoundError:
        return {"synced_at": None, "items": []}
    if not isinstance(index, dict) or index.get("format") != FORMAT:
        raise ValueError("unexpected index")
    if not isinstance(index["items"], list) or type(index["synced_at"]) is not int:
        raise ValueError("invalid index")
    if any(not isinstance(item, dict) or type(item["id"]) is not int
           or (item.get("inode") is not None and type(item["inode"]) is not int)
           for item in index["items"]):
        raise ValueError("invalid index item")
    return index


def publish(target, items):
    index = {"format": FORMAT, "synced_at": int(time.time()), "items": items}
    data = json.dumps(index, ensure_ascii=False, allow_nan=False, indent=2).encode()
    with staging(target, lambda out: out.write(data)) as temporary:
        os.replace(temporary, INDEX, src_dir_fd=target, dst_dir_fd=target)
        os.fsync(target)


def synchronize(source, target):
    with directory(source) as src, directory(target) as dest:
        fcntl.flock(dest, fcntl.LOCK_EX | fcntl.LOCK_NB)
        previous = read_index(dest)["items"]
        for folder in FOLDERS.values():
            try:
                os.mkdir(folder, 0o700, dir_fd=dest)
            except FileExistsError:
                pass  # The open below verifies the type without following links.
            with directory(folder, dest):
                pass
        rows = catalog(source)
        groups = {}
        for row in rows:
            groups.setdefault(destination(row), []).append(row)
        items = []
        copied = 0
        for key, group in groups.items():
            try:
                entries, created = save_group(src, dest, key, group, previous)
                items.extend(entries)
                copied += created
            except (OSError, TypeError, ValueError, KeyError) as error:
                print(f"Backup item {group[0]['id']} failed: {type(error).__name__}", file=sys.stderr, flush=True)
        if len(items) != len(rows):
            raise ValueError("incomplete copy")
        publish(dest, sorted(items, key=lambda entry: entry["id"]))
        print(f"Backup OK: items={len(items)} copied={copied}", flush=True)


def positive(value):
    number = int(value)
    if number <= 0:
        raise argparse.ArgumentTypeError("seconds must be positive")
    return number


def clock(value):
    if not re.fullmatch(r"(?:[01][0-9]|2[0-3]):[0-5][0-9]", value):
        raise argparse.ArgumentTypeError("expected HH:MM")
    return datetime.strptime(value, "%H:%M").time()


def wait_until_due(target, daily):
    with directory(target) as fd:
        stamp = read_index(fd)["synced_at"]
    if stamp is None:
        return 0
    now = time.time()
    boundary = datetime.combine(datetime.fromtimestamp(now).date(), daily)
    if boundary.timestamp() > now:
        boundary -= timedelta(days=1)
    if stamp < boundary.timestamp():
        return 0
    return max(1, (boundary + timedelta(days=1)).timestamp() - now)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=Path("/media/xiaote"))
    parser.add_argument("--target", type=Path, default=Path("/backup"))
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--interval", type=positive, metavar="SECONDS")
    mode.add_argument("--daily", type=clock, metavar="HH:MM")
    mode.add_argument("--check", type=positive, metavar="MAX_AGE_SECONDS")
    args = parser.parse_args(argv)
    while True:
        try:
            if args.check:
                with directory(args.target) as target:
                    stamp = read_index(target)["synced_at"]
                return 0 if stamp and 0 <= time.time() - stamp <= args.check else 1
            if args.daily:
                delay = wait_until_due(args.target, args.daily)
                if delay:
                    time.sleep(delay)
                    continue
            synchronize(args.source, args.target)
            if args.daily:
                continue
            status = 0
        except (OSError, ValueError, TypeError, KeyError, sqlite3.Error) as error:
            print(f"Backup failed: {type(error).__name__}", file=sys.stderr, flush=True)
            status = 1
        if not args.interval and not args.daily:
            return status
        time.sleep(args.interval or 900)


if __name__ == "__main__":
    sys.exit(main())
