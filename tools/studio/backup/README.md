# BabyBox · Back up original media

**English** · [简体中文](README.zh-CN.md)

Run the backup in a separate Linux container with the Python 3.12 standard library. Mount the Studio media volume read-only at `/media/xiaote`. Mount a dedicated, existing destination directory at `/backup` with read and write access. **Keep the secrets directory out of this container.** The destination filesystem must support directory locks, hard links and atomic renames.

```sh
TZ=Asia/Shanghai python -B sync_media.py --daily 03:00
python -B sync_media.py --check 93600  # Exit 0 if the last complete backup was at most 26 hours ago
python -B sync_media.py                # Run one backup immediately
python -B -m unittest -v test_sync_media.py
```

Set the container time zone to `Asia/Shanghai` and make sure the image includes the corresponding time zone data. Without a record of a successful backup, the script runs immediately. It then runs daily at 03:00 local time. On restart it catches up on the most recent missed run only. If a run fails, it keeps the index from the last complete backup and retries after 15 minutes. Use `--source` and `--target` to override the mount paths.

Each run reads one snapshot of the SQLite catalog, including unpublished items. The folder names below match the names on disk.

| Directory | Contents |
| --- | --- |
| 视频 | Original videos, including uploads from the device |
| 音频 | Ordinary voice clips |
| 音乐 | Original music files |
| 语音备份数据 | Device recordings with a source starting with `device-recording:` |

Within a directory, the script verifies identical originals with SHA-256 and reuses the same copy. Each file keeps its name from the first backup. The destination's `.mosaico-index.json` records renames, trim points in seconds and whether each item is enabled. The `synced_at` field stores the Unix timestamp in seconds of the last complete backup. Keep this index. The script uses it to identify files it owns and schedule the next run.

Each run skips unchanged files and restores missing originals. If a managed file is damaged in place or the source changes, the script verifies a fresh copy before atomically replacing the file. When several clips share one original, a changed clip gets its own copy so the others keep their original. Deleting the source leaves the backup intact. The script never overwrites unregistered files, user replacements with a different inode or symbolic links. Avoid editing managed files in place. Changing the contents of the same inode counts as corruption.

This backup lets you restore original audio and video and inspect clip metadata. It excludes images, playback caches, transcripts, secrets, device pairing and other database state.

For Compose, set `STUDIO_MEDIA_VOLUME` and `BABYBOX_BACKUP_DIR`. The latter must point to an existing, separate backup directory with restricted permissions.
