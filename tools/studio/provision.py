"""One-time HTTPS credential delivery for a previously USB-paired BabyBox.

Run prepare before building the application. The public header is the only input
to the firmware build. Run serve only while the paired toy is requesting setup.
"""
import argparse
import hashlib
import hmac
from http.server import BaseHTTPRequestHandler, HTTPServer
import ipaddress
import json
import os
from pathlib import Path
import re
import socket
import ssl
import subprocess
import sys
import tempfile
from threading import Timer
from time import monotonic

PROJECT = Path(__file__).resolve().parents[2]
BUILD = PROJECT / "build-local"
CONF = BUILD / "dev.conf"
NAME = "xiaote.setup"
PORT = 8846
WINDOW_SECONDS = 120
PRIVATE = tuple(ipaddress.ip_network(cidr) for cidr in ("10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16"))
NAMES = ("setup.key", "setup.crt", "setup.h")


def private_address(ip):
    value = ipaddress.IPv4Address(ip)
    if not any(value in net for net in PRIVATE):
        raise ValueError("Private IPv4 address required")
    return str(value)


def header(ip, certificate):
    return ("#pragma once\n#define SETUP_HOST " + json.dumps(ip)
            + "\n#define SETUP_CERT " + json.dumps(certificate) + "\n")


def configuration(folder):
    key, cert, public = (folder / name for name in NAMES)
    if any(f.is_symlink() or not f.is_file() for f in (key, cert, public)):
        raise ValueError("Incomplete setup")
    if key.stat().st_mode & 0o077:
        raise ValueError("Private key permissions must be 0600")
    content = public.read_text(encoding="ascii")
    match = re.search(r'^#define SETUP_HOST "([0-9.]+)"$', content, re.M)
    if not match:
        raise ValueError("Invalid setup address")
    ip = private_address(match[1])
    if content != header(ip, cert.read_text(encoding="ascii")):
        raise ValueError("Mismatched setup header")
    tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    tls.minimum_version = ssl.TLSVersion.TLSv1_2
    tls.load_cert_chain(cert, key, password=b"")
    return ip, tls


def prepare(folder, ip):
    ip = private_address(ip)
    folder.mkdir(parents=True, exist_ok=True, mode=0o700)
    if folder.is_symlink():
        raise ValueError("Unsafe build directory")
    if any(os.path.lexists(folder / name) for name in NAMES):
        if configuration(folder)[0] != ip:
            raise ValueError("Another setup already exists")
        return
    with tempfile.TemporaryDirectory(dir=folder) as work:
        temp = Path(work)
        key, cert, public = (temp / name for name in NAMES)
        subprocess.run([
            "openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-sha256",
            "-days", "730", "-subj", "/CN=" + NAME, "-addext", "subjectAltName=DNS:" + NAME,
            "-keyout", key, "-out", cert
        ], check=True, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
           timeout=30)
        public.write_text(header(ip, cert.read_text(encoding="ascii")), encoding="ascii")
        for path in (key, cert, public):
            path.chmod(0o600)
        configuration(temp)
        # Publish the header last. Hard links never replace an existing file.
        for name in NAMES:
            os.link(temp / name, folder / name)


def pair_digest(log):
    if log.suffix.lower() != ".json" or not log.is_file():
        raise ValueError("USB JSON log required")
    with log.open("r", encoding="utf-8") as stream:
        matches = {bytes.fromhex(value) for line in stream for value in re.findall(
            r"(?<![A-Za-z0-9_])pair_sha256=([0-9A-Fa-f]{64})(?![A-Za-z0-9_])", line)}
    if len(matches) != 1:
        raise ValueError("Exactly one distinct USB pairing fingerprint required")
    return matches.pop()


def payload(path):
    fields = {"DOUBAO_SPEECH_KEY": "speech", "VOLCENGINE_API_KEY": "ark"}
    values = {}
    with path.open(encoding="utf-8") as file:
        for line in file:
            name, _, value = line.partition("=")
            field = fields.get(name.strip())
            if not field:
                continue
            value = value.strip()
            if len(value) >= 2 and value[0] in "\"'" and value[-1] == value[0]:
                value = value[1:-1]
            if field in values or not re.fullmatch(r"[!-~]{1,127}", value):
                raise ValueError("Invalid credential field")
            values[field] = value
    if len(values) != len(fields):
        raise ValueError("Missing credentials")
    result = {"speech": values["speech"], "ark": values["ark"]}
    return bytearray(json.dumps(result, separators=(",", ":")), "ascii")


class SetupHandler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def send_error(self, code, message=None, explain=None):
        self.respond(code)

    def respond(self, status, content=b""):
        self.send_response_only(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Cache-Control", "no-store")
        self.send_header("Connection", "close")
        self.send_header("Content-Length", str(len(content)))
        self.end_headers()
        self.close_connection = True
        if content:
            self.wfile.write(content)
            self.wfile.flush()

    def do_GET(self):
        if self.path != "/setup" or self.headers.get("Transfer-Encoding") or self.headers.get("Content-Length", "0") != "0":
            return self.respond(404)
        tokens = self.headers.get_all("X-Toy-Key", [])
        if len(tokens) != 1 or not re.fullmatch("[a-f0-9]{64}", tokens[0]):
            return self.respond(403)
        digest = hashlib.sha256(bytes.fromhex(tokens[0])).digest()
        if not hmac.compare_digest(digest, self.server.digest):
            return self.respond(403)
        if self.server.claimed or monotonic() >= self.server.deadline:
            return self.respond(410)
        # Consume the single opportunity before sending any credential bytes.
        self.server.claimed = True
        self.respond(200, self.server.body)
        self.server.delivered = True


def interrupt(conn):
    try:
        conn.shutdown(socket.SHUT_RDWR)
    except OSError:
        pass  # Socket already closed.


class SetupServer(HTTPServer):
    """One serial TLS connection at a time, with an absolute connection deadline."""
    allow_reuse_address = False
    claimed = False
    delivered = False

    def finish_request(self, request, client_address):
        remaining = min(4.0, self.deadline - monotonic())
        if remaining <= 0:
            return
        request.settimeout(remaining)
        with self.tls.wrap_socket(request, server_side=True, do_handshake_on_connect=False) as conn:
            timer = Timer(remaining, interrupt, args=(conn,))
            timer.start()
            try:
                conn.do_handshake()
                super().finish_request(conn, client_address)
            finally:
                timer.cancel()

    def handle_error(self, request, client_address):
        # TLS failures and malformed requests must not generate request logs.
        pass


def make_server(folder, log, conf):
    ip, tls = configuration(folder)
    digest = pair_digest(log)
    body = payload(conf)
    try:
        server = SetupServer((ip, PORT), SetupHandler)
    except OSError:
        body[:] = bytes(len(body))
        raise
    server.tls, server.digest, server.body = tls, digest, body
    return server


def run_once(server, window=WINDOW_SECONDS):
    server.deadline = monotonic() + min(WINDOW_SECONDS, window)
    try:
        while not server.claimed:
            server.timeout = server.deadline - monotonic()
            if server.timeout <= 0:
                break
            server.handle_request()
    finally:
        server.server_close()
        server.body[:] = bytes(len(server.body))


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("prepare").add_argument("--ip", required=True)
    commands.add_parser("serve").add_argument("--log", type=Path, required=True)
    args = parser.parse_args(argv)
    try:
        if args.command == "prepare":
            prepare(BUILD, args.ip)
            print("Setup certificate and public header ready.")
            return 0
        server = make_server(BUILD, args.log, CONF)
        print("Waiting for the USB-paired toy for up to 120 seconds.", flush=True)
        run_once(server)
        if server.delivered:
            print("Setup response sent. Listener closed.")
            return 0
        print("Setup did not complete. Listener closed.", file=sys.stderr)
    except (OSError, ValueError, subprocess.SubprocessError):
        print("Setup failed. Check local IP, existing setup files, USB log and credential configuration.",
              file=sys.stderr)
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
