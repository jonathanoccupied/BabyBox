"""Parent opt-in for device message backups. Calls are serialized by Application.recording."""
from hashlib import sha256
import json
import os
from pathlib import Path
import secrets
from tempfile import NamedTemporaryFile


class RecordingPolicy:
    def __init__(self, root):
        self.path = Path(root) / ".recording-backup"
        # A tab from an older installation or server process must refresh before saving.
        self.session = secrets.token_bytes(32)

    def status(self, owner):
        if not owner:
            return {"paired":False, "enabled":False, "revision":None}
        if self.path.is_symlink():
            raise OSError("Unexpected backup settings link")
        try:
            if self.path.stat().st_size > 512:
                raise ValueError("Backup setting is too large")
            record = self.path.read_bytes()
        except FileNotFoundError:
            record = b"{}"
        choice = json.loads(record)
        if not isinstance(choice, dict):
            raise ValueError("Invalid backup setting")
        revision = sha256(self.session + owner + record).hexdigest()
        allowed = choice.get("owner") == owner.hex() and choice.get("enabled") is True
        return {"paired":True, "enabled":allowed, "revision":revision}

    def save(self, owner, data):
        if (not isinstance(data, dict) or set(data) != {"revision","enabled"} or
                type(data["enabled"]) is not bool or type(data["revision"]) is not str):
            raise ValueError("Invalid backup choice")
        if not owner or self.status(owner)["revision"] != data["revision"]:
            return None
        choice = dict(owner=owner.hex(),enabled=data["enabled"],nonce=secrets.token_hex(16))
        with NamedTemporaryFile(dir=self.path.parent,delete=False) as out:
            stage = Path(out.name)
            try:
                out.write(json.dumps(choice).encode("ascii"))
                out.flush()
                os.fsync(out.fileno())
                out.close()
                stage.replace(self.path)
                # Paired Studio runs on Linux. Acknowledge a permission
                # change only after the directory entry is durable too.
                if hasattr(os, "O_DIRECTORY"):
                    folder = os.open(self.path.parent, os.O_RDONLY | os.O_DIRECTORY)
                    try:
                        os.fsync(folder)
                    finally:
                        os.close(folder)
            finally:
                stage.unlink(missing_ok=True)
        return self.status(owner)
