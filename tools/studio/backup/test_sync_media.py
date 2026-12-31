import contextlib
from datetime import datetime
import fcntl
import hashlib
import io
import json
from pathlib import Path
import sqlite3
import subprocess
import sys
import tempfile
import time
import unittest
from unittest.mock import patch

import sync_media as sync


class MediaBackupTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.src = Path(temp.name) / "source"
        self.src.mkdir()
        self.dest = Path(temp.name) / "output"
        self.dest.mkdir()
        self.db = sqlite3.connect(self.src / "catalog.sqlite3")
        self.addCleanup(self.db.close)
        self.db.executescript("""
            PRAGMA journal_mode=WAL;
            CREATE TABLE videos(id INTEGER PRIMARY KEY, name TEXT);
            CREATE TABLE hidden(video INTEGER);
            CREATE TABLE details(video INTEGER PRIMARY KEY, kind TEXT, digest TEXT, mime TEXT,
                start REAL, end REAL, origin TEXT, provenance TEXT DEFAULT 'secret provenance');
            CREATE TABLE audio_cards(transcript TEXT);
            INSERT INTO audio_cards VALUES ('private transcript');
        """)
        self.flags = ["--source", str(self.src), "--target", str(self.dest)]
        self.index = self.dest / ".mosaico-index.json"

    def add(self, kind="video", mime="video/mp4", name="妈妈", origin=None, data=b"video"):
        digest = hashlib.sha256(data).hexdigest()
        path = self.src / (digest + ".source")
        path.write_bytes(data)
        with self.db:
            row_id = self.db.execute("INSERT INTO videos(name) VALUES (?)", (name,)).lastrowid
            self.db.execute("""INSERT INTO details(video,kind,digest,mime,start,end,origin)
                            VALUES (?,?,?,?,1.25,2.5,?)""", (row_id, kind, digest, mime, origin))
        return path

    def run_once(self, expected=0):
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf), contextlib.redirect_stderr(buf):
            self.assertEqual(sync.main(self.flags), expected, buf.getvalue())
        return buf.getvalue()

    def items(self):
        return json.loads(self.index.read_text())["items"]

    def test_cli_wal_four_categories_hidden_voice_and_privacy(self):
        self.add(origin="device-capture:secret")
        self.add("music", "audio/flac", data=b"flac")
        self.add("music", "audio/mpeg", data=b"mp3")
        self.add("voice", "audio/wav", data=b"voice")
        self.add("voice", "audio/wav", origin="device-recording:private-key", data=b"device")
        self.add("image", "image/jpeg", data=b"jpeg")
        with self.db:
            self.db.execute("INSERT INTO hidden VALUES (5)")
        result = subprocess.run([sys.executable, "-B", sync.__file__, *self.flags],
                                capture_output=True, text=True, timeout=15)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertNotIn("妈妈", result.stdout + result.stderr)
        self.assertNotIn("private", self.index.read_text())
        self.assertNotIn("secret", self.index.read_text())
        items = self.items()
        self.assertEqual([i["id"] for i in items], [1, 2, 3, 4, 5])
        self.assertFalse(items[-1]["enabled"])
        paths = [self.dest / i["path"] for i in items]
        self.assertEqual([p.parent.name for p in paths], ["视频", "音乐", "音乐", "音频", "语音备份数据"])
        self.assertEqual([p.suffix for p in paths], [".mp4", ".flac", ".mp3", ".wav", ".wav"])
        self.assertEqual([p.read_bytes() for p in paths], [b"video", b"flac", b"mp3", b"voice", b"device"])
        for entry, path in zip(items, paths):
            self.assertEqual(entry["sha256"], hashlib.sha256(path.read_bytes()).hexdigest())
            self.assertEqual((entry["start"], entry["end"]), (1.25, 2.5))
            self.assertIn("妈妈", path.name)

    def test_new_clips_rename_repeat_and_user_file_preserved(self):
        self.add()
        self.run_once()
        path = self.dest / self.items()[0]["path"]
        stat = path.stat()
        with self.db:
            self.db.execute("UPDATE videos SET name='changed'")
        self.add(name="another clip")
        self.add(name="another video", data=b"new")
        self.run_once()
        a, b, c = self.items()
        self.assertEqual(a["name"], "changed")
        self.assertEqual(a["path"], b["path"])
        self.assertNotEqual(a["path"], c["path"])
        self.assertEqual((path.stat().st_ino, path.stat().st_mtime_ns), (stat.st_ino, stat.st_mtime_ns))
        path.write_bytes(b"corrupt")
        self.run_once()
        self.assertEqual(path.read_bytes(), b"video")
        self.assertEqual(len(list(path.parent.iterdir())), 2)
        replacement = path.parent / "user-file"
        replacement.write_bytes(b"user edit")
        replacement.replace(path)
        self.run_once()
        self.assertEqual(path.read_bytes(), b"user edit")
        self.assertEqual((self.dest / self.items()[0]["path"]).read_bytes(), b"video")
        self.run_once()
        self.assertEqual(len(list(path.parent.iterdir())), 3)

    def change_source(self, row_id, data):
        digest = hashlib.sha256(data).hexdigest()
        (self.src / (digest + ".source")).write_bytes(data)
        with self.db:
            self.db.execute("UPDATE details SET digest=? WHERE video=?", (digest, row_id))

    def test_daily_atomic_replacement_and_no_deletion(self):
        self.add()
        self.run_once()
        path = self.dest / self.items()[0]["path"]
        old = path.stat().st_ino
        self.change_source(1, b"new video")
        self.run_once()
        self.assertNotEqual(old, path.stat().st_ino)
        self.assertEqual(path.read_bytes(), b"new video")
        self.assertEqual(self.dest / self.items()[0]["path"], path)
        self.assertIn("copied=0", self.run_once())
        self.assertEqual(len(list(path.parent.iterdir())), 1)
        with self.db:
            self.db.execute("DELETE FROM videos")
        self.run_once()
        self.assertEqual(path.read_bytes(), b"new video")

    def test_shared_clips_split_protects_unchanged_file(self):
        self.add()
        self.add(name="other")
        self.run_once()
        path = self.dest / self.items()[0]["path"]
        self.change_source(1, b"new video")
        self.run_once()
        a, b = self.items()
        self.assertEqual(path.read_bytes(), b"video")
        self.assertEqual(path, self.dest / b["path"])
        self.assertEqual((self.dest / a["path"]).read_bytes(), b"new video")
        self.assertEqual(len(list(path.parent.iterdir())), 2)

    def test_daily_start_restart_catchup_and_retry(self):
        self.add()
        def run(day, hour):
            now = datetime(2026, 12, day, hour).timestamp()
            with patch.object(sync.time, "time", return_value=now), \
                    patch.object(sync.time, "sleep", side_effect=KeyboardInterrupt) as sleep:
                with self.assertRaises(KeyboardInterrupt):
                    sync.main(self.flags + ["--daily", "03:00"])
            return sleep.call_args.args[0]
        self.assertEqual(run(27, 8), 19 * 3600)
        original = self.index.stat().st_ino
        self.assertEqual(run(27, 11), 16 * 3600)
        self.assertEqual(run(28, 2), 3600)
        self.assertEqual(self.index.stat().st_ino, original)
        self.assertEqual(run(28, 3), 24 * 3600)
        self.assertNotEqual(self.index.stat().st_ino, original)
        self.add(data=b"changed").write_bytes(b"invalid")
        self.assertEqual(run(29, 5), 900)
        self.assertEqual(len(self.items()), 1)
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
            sync.main(self.flags + ["--daily", "25:00"])

    def test_forged_index_path_cannot_target_user_files(self):
        self.add()
        self.run_once()
        path = self.dest / self.items()[0]["path"]
        outside = self.dest / "user.mp4"
        path.rename(outside)
        index = json.loads(self.index.read_text())
        for invalid in ("视频/../user.mp4", str(outside), "音乐/user.mp4"):
            index["items"][0]["path"] = invalid
            self.index.write_text(json.dumps(index))
            self.change_source(1, b"new video")
            self.run_once(1)
            self.assertEqual(outside.read_bytes(), b"video")

    def test_never_adopt_unmanaged_file_or_unindexed_user_replacement(self):
        source = self.add()
        folder = self.dest / "视频"
        folder.mkdir()
        unmanaged = folder / (source.name[:12] + "-000001-妈妈.mp4")
        unmanaged.write_bytes(b"video")
        self.run_once()
        self.run_once()
        self.change_source(1, b"new video")
        self.run_once()
        self.assertEqual(unmanaged.read_bytes(), b"video")
        self.assertEqual((self.dest / self.items()[0]["path"]).read_bytes(), b"new video")

    def test_missing_managed_file_reinstated_without_name_change(self):
        self.add()
        self.run_once()
        path = self.dest / self.items()[0]["path"]
        path.unlink()
        with self.db:
            self.db.execute("UPDATE videos SET name='changed'")
        self.run_once()
        self.assertEqual(path.read_bytes(), b"video")

    def test_names_links_and_digest_are_untrusted(self):
        self.add(name="../..//\\:?<>*\n" + "猫" * 200)
        self.run_once()
        path = self.dest / self.items()[0]["path"]
        self.assertEqual(path.resolve().parent, self.dest.resolve() / "视频")
        self.assertNotRegex(path.name, r'[\\:*?<>\n]')
        path.unlink()
        path.symlink_to(self.index)
        self.run_once()
        self.assertTrue(path.is_symlink())
        self.assertEqual((self.dest / self.items()[0]["path"]).read_bytes(), b"video")
        with self.db:
            self.db.execute("UPDATE details SET digest='../other'")
        self.run_once(1)

    def test_forbidden_links_and_index_collision(self):
        src = self.add()
        src.unlink()
        src.symlink_to(self.src / "catalog.sqlite3")
        self.run_once(1)
        src.unlink()
        self.add()
        folder = self.dest / "视频"
        if folder.exists():
            folder.rmdir()
        folder.symlink_to(self.src)
        self.run_once(1)
        self.assertEqual(list(self.src.glob("*.mp4")), [])
        folder.unlink()
        self.index.write_text("user document")
        self.run_once(1)
        self.assertEqual(self.index.read_text(), "user document")

    def test_failed_copy_leaves_last_success_and_retries_other_items(self):
        self.run_once()
        previous = self.index.read_bytes()
        src = self.add(name="private title")
        src.write_bytes(b"corrupt")
        self.add(data=b"another")
        self.assertNotIn("private", self.run_once(1))
        self.assertEqual(self.index.read_bytes(), previous)
        self.assertEqual([p.read_bytes() for p in (self.dest / "视频").iterdir()], [b"another"])
        src.write_bytes(b"video")
        self.run_once()
        self.assertEqual(len(self.items()), 2)

    def test_health_loop_and_no_stale_timestamp(self):
        self.assertEqual(sync.main(self.flags + ["--check", "7500"]), 1)
        self.add()
        with patch.object(sync.time, "sleep", side_effect=KeyboardInterrupt) as sleep:
            with self.assertRaises(KeyboardInterrupt):
                sync.main(self.flags + ["--interval", "3600"])
        sleep.assert_called_once_with(3600)
        self.assertEqual(sync.main(self.flags + ["--check", "7500"]), 0)
        with patch.object(sync.time, "time", return_value=time.time() + 7600):
            self.assertEqual(sync.main(self.flags + ["--check", "7500"]), 1)

    def test_no_writer_during_existing_sync_and_read_only_mount(self):
        self.add()
        self.db.close()
        self.src.chmod(0o500)
        self.addCleanup(self.src.chmod, 0o700)
        with sync.directory(self.dest) as fd:
            fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
            self.run_once(1)
            self.assertFalse(self.index.exists())
        self.run_once()
        self.assertEqual(len(self.items()), 1)

    def test_wrong_db_and_nonpositive_interval_rejected(self):
        self.db.close()
        dbfile = self.src / "catalog.sqlite3"
        dbfile.rename(self.src / "elsewhere")
        self.run_once(1)
        dbfile.symlink_to(self.src / "elsewhere")
        self.run_once(1)
        with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit) as caught:
            sync.main(self.flags + ["--interval", "0"])
        self.assertEqual(caught.exception.code, 2)

    def test_daemon_retries_without_disclosing_media(self):
        path = self.add(name="private title")
        path.write_bytes(b"corrupt")
        attempts = []
        def after_run(interval):
            attempts.append(interval)
            if len(attempts) == 1:
                self.assertFalse(self.index.exists())
                path.write_bytes(b"video")
            else:
                raise KeyboardInterrupt
        log = io.StringIO()
        with patch.object(sync.time, "sleep", after_run), contextlib.redirect_stderr(log):
            with self.assertRaises(KeyboardInterrupt):
                sync.main(self.flags + ["--interval", "1"])
        self.assertEqual(attempts, [1, 1])
        self.assertNotIn("private title", log.getvalue())
        self.assertEqual(len(self.items()), 1)

    def test_cantopen_on_readonly_volume_requires_readable_idle_database(self):
        self.add()
        self.db.close()
        db = self.src / "catalog.sqlite3"
        real = sync.query
        def cantopen(uri):
            if "immutable" in uri:
                return real(uri)
            error = sqlite3.OperationalError("unable to open database file")
            error.sqlite_errorcode = sqlite3.SQLITE_CANTOPEN
            raise error
        with patch.object(sync, "query", side_effect=cantopen) as query:
            self.run_once()
            self.assertEqual(len(self.items()), 1)
            for suffix in ("-wal", "-journal"):
                sidecar = self.src / (db.name + suffix)
                sidecar.write_bytes(b"active")
                query.reset_mock()
                self.run_once(1)
                self.assertEqual(query.call_count, 1)
                sidecar.unlink()
            query.reset_mock()
            with patch.object(sync.os, "open", side_effect=PermissionError):
                with self.assertRaises(PermissionError):
                    sync.catalog(self.src)
            self.assertEqual(query.call_count, 1)
            db.unlink()
            query.reset_mock()
            self.run_once(1)
            self.assertEqual(query.call_count, 1)

    def test_readonly_quiet_database_fallback(self):
        self.add()
        self.db.close()
        real = sqlite3.connect
        def connect(address, **options):
            if "immutable" not in address:
                error = sqlite3.OperationalError("readonly")
                error.sqlite_errorcode = sqlite3.SQLITE_READONLY
                raise error
            return real(address, **options)
        with patch.object(sqlite3, "connect", connect):
            self.run_once()
            self.assertEqual(len(self.items()), 1)
            (self.src / "catalog.sqlite3-wal").write_bytes(b"live")
            self.run_once(1)


if __name__ == "__main__":
    unittest.main()
