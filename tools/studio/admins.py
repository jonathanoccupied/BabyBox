"""Studio HTTP Basic accounts. Only salted scrypt verifiers go on disk."""
import base64
import binascii
import hashlib
import hmac
import re
import secrets
from threading import Lock

NAME = re.compile(r"[a-zA-Z0-9_.-]{1,64}")
LINE = re.compile(r"([a-zA-Z0-9_.-]{1,64}):([a-f0-9]{32}):([a-f0-9]{64})")


def derive(password, salt):
    return hashlib.scrypt(password, salt=salt, n=2**17, r=8, p=1,
                          maxmem=192 * 1024 * 1024, dklen=32)


def record(name, password):
    if not NAME.fullmatch(name) or not password.isprintable() or not 1 <= len(password.encode()) <= 512:
        raise ValueError("invalid administrator name or password")
    salt = secrets.token_bytes(16)
    return f"{name}:{salt.hex()}:{derive(password.encode(), salt).hex()}\n"


def read_accounts(private):
    try:
        lines = (private / "admins").read_text(encoding="ascii").splitlines()
    except FileNotFoundError:
        # Existing private installations can migrate by provisioning admins first.
        password = (private / "parent").read_text().strip()
        return {"parent": (None, password.encode())} if password else {}
    accounts = {}
    for line in lines:
        match = LINE.fullmatch(line)
        if not match or match[1] in accounts:
            raise ValueError("invalid administrator file")
        accounts[match[1]] = (bytes.fromhex(match[2]), bytes.fromhex(match[3]))
    return accounts


class Admins:
    def __init__(self, private):
        self.accounts = read_accounts(private)
        if not self.accounts:
            raise ValueError("no administrator configured")
        self.key = secrets.token_bytes(32)
        self.cache = {}
        self.lock = Lock()

    def accepts(self, header):
        if len(header) > 1024 or header[:6].lower() != "basic ":
            return False
        try:
            raw = base64.b64decode(header[6:], validate=True)
            user, _, password = raw.partition(b":")
            account = self.accounts.get(user.decode("ascii"))
        except (ValueError, binascii.Error):
            return False
        if not account or not 1 <= len(password) <= 512:
            return False
        salt, expected = account
        if salt is None:
            return hmac.compare_digest(password, expected)
        # Bound KDF memory and retain just one process-keyed proof per valid user.
        proof = hmac.digest(self.key, raw, "sha256")
        with self.lock:
            if hmac.compare_digest(self.cache.get(user, b""), proof):
                return True
            if not hmac.compare_digest(derive(password, salt), expected):
                return False
            self.cache = {**self.cache, user: proof}
            return True


if __name__ == "__main__":
    from getpass import getpass
    import sys

    if not sys.argv[1:] or len(set(sys.argv[1:])) != len(sys.argv[1:]):
        raise SystemExit("Supply distinct account names. Redirect output to a private file.")
    if sys.stdout.isatty():
        raise SystemExit("Redirect output to a private file.")
    print("".join(record(name, getpass(name + ": ")) for name in sys.argv[1:]), end="")
