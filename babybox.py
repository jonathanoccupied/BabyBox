"""Start a private BabyBox Studio with Docker Compose or as a local Python demo."""
import argparse
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import secrets
import shutil
import ssl
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parent
STUDIO = ROOT / "tools/studio"
HEADER = ROOT / "build-local/studio.h"
sys.path.insert(0, str(STUDIO))
from admins import record
from provision import pair_digest, private_address


def parse(args=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--local", action="store_true", help="run a foreground demo without Docker on this computer only")
    parser.add_argument("--state", type=Path, default=Path.home()/".babybox")
    parser.add_argument("--lan", metavar="IP", help="bind only to this private LAN address")
    parser.add_argument("--pair", type=Path, metavar="USB.json")
    parser.add_argument("--firmware-header", action="store_true", help="write a local-only studio.h")
    parser.add_argument("--offline-voice", action="store_true", help="install Vosk + Piper")
    parser.add_argument("--preset", choices=("gentle","bright","calm"),
                        help="lock a local preset, overriding both the deployment and the saved choice")
    parser.add_argument("--asr", choices=("off","vosk","doubao"), help="speech recognition")
    parser.add_argument("--voice", choices=("espeak","piper","doubao"), help="dynamic speech only")
    parser.add_argument("--cache", type=Path, help="existing model downloads")
    parser.add_argument("--prepare-only", action="store_true", help="prepare files without starting Studio")
    parser.add_argument("--stop", action="store_true", help="stop, keeping files and media")
    return parser.parse_args(args)


def exclusive(path, text):
    if path.is_symlink():
        raise ValueError("Refusing symlink")
    if path.exists():
        if path.read_text(encoding="utf-8") != text:
            raise ValueError(f"Existing {path.name} differs. Back up your installation before changing it.")
        return
    with path.open("x",encoding="utf-8",newline="\n") as out:
        out.write(text)


def initialize(path, ip, *, local=False):
    # Move the whole installation into place only after every credential is valid.
    path.parent.mkdir(parents=True, mode=0o700, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=path.parent) as folder:
        stage = Path(folder)/"new"
        private = stage/"private"
        stage.mkdir(mode=0o700)
        private.mkdir(mode=0o700)
        openssl = shutil.which("openssl")
        if local and not openssl:
            raise ValueError("Install openssl to start the local demo")
        prefix = [openssl] if openssl else [
            "docker","run","--rm","--network=none","-v",f"{private}:/work",
            "-w","/work","python:3.12.13-slim-bookworm","openssl"]
        conf = ("[req]\ndistinguished_name=dn\nx509_extensions=ext\nprompt=no\n"
                "[dn]\nCN=xiaote.home\n[ext]\nsubjectAltName=DNS:xiaote.home,IP:" + ip +
                "\nbasicConstraints=critical,CA:TRUE\nkeyUsage=critical,digitalSignature,keyEncipherment,keyCertSign\n")
        exclusive(private/"tls.cnf",conf)
        subprocess.run([*prefix,"req","-x509","-newkey","rsa:2048","-nodes","-sha256",
                        "-config","tls.cnf","-days","730","-keyout","server.key","-out","server.crt"],
                       cwd=private, check=True, stderr=subprocess.PIPE, timeout=180)
        (private/"server.key").chmod(0o600)
        password = secrets.token_urlsafe(24)
        exclusive(private/"admins",record("parent",password))
        exclusive(stage/"password.txt",password+"\n")
        exclusive(stage/"address",ip+"\n")
        stage.rename(path)


def prepare(args,path,ip):
    if path.is_symlink() or (path/"private").is_symlink():
        raise ValueError("Refusing symlink")
    if not path.exists():
        initialize(path,ip,local=args.local)
    exclusive(path/"address",ip+"\n")
    private = path/"private"
    if not all((private/f).is_file() for f in ("admins","server.key","server.crt")):
        raise ValueError("Incomplete installation. Restore your backup.")
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(private/"server.crt",private/"server.key",password=b"")
    cert = (private/"server.crt").read_text(encoding="ascii")
    if args.pair:
        exclusive(private/"paired",pair_digest(args.pair).hex()+"\n")
    if args.firmware_header:
        HEADER.parent.mkdir(mode=0o700,exist_ok=True)
        if (HEADER.parent/"setup.h").exists():
            raise ValueError("Separate legacy setup.h from Studio builds")
        exclusive(HEADER, "#pragma once\n#define STUDIO_HOST " + json.dumps(ip)
                  + "\n#define STUDIO_CERT " + json.dumps(cert) + "\n#define STUDIO_AGENT 1\n")
    flags = (["--asr"] if args.asr == "vosk" else []) + (["--piper"] if args.voice == "piper" else [])
    if flags:
        cache = ["--cache",str(args.cache)] if args.cache else []
        subprocess.run([sys.executable,str(ROOT/"tools/models.py"),"--dir",str(private),
                        *flags,*cache],check=True)
    print("TLS SHA256",hashlib.sha256(ssl.PEM_cert_to_DER_cert(cert)).hexdigest())
    print("parent •",path/"password.txt")


def compose(args,env):
    project = "babybox-lan" if args.lan else "babybox-demo"
    cmd = ["docker","compose","--env-file",os.devnull,"-p",project,"-f",str(STUDIO/"compose.yml")]
    if args.stop:
        subprocess.run([*cmd,"stop"],env=env,check=True)
        return
    subprocess.run([*cmd,"build","studio"],env=env,check=True)
    if env["BABYBOX_UID"] != "1000":
        # Only adjust ownership of an empty volume, never recursively chown existing media.
        subprocess.run([*cmd,"run","--rm","--no-deps","--user","0","--cap-add","CHOWN",
                        "--entrypoint","python","studio","-c",
                        "import os; p='/media/xiaote'; "
                        "os.listdir(p) or os.chown(p,"+env["BABYBOX_UID"]+","+env["BABYBOX_GID"]+")"],
                       env=env,check=True)
    subprocess.run([*cmd,"up","-d","--no-build","--wait","--wait-timeout","120"],env=env,check=True)


def launch_local(args):
    if (args.lan is not None or args.pair or args.firmware_header or args.offline_voice
            or args.preset or args.asr or args.voice or args.cache or args.stop):
        raise ValueError("--local runs a standalone demo only. Stop it with Ctrl+C.")
    if os.name != "posix":
        raise ValueError("Use Docker Compose on Windows, or run --local inside Linux")
    path = args.state.expanduser().resolve()/"local"
    if path.is_relative_to(ROOT):
        raise ValueError("Store credentials outside the source tree")
    tools = ("openssl",) if args.prepare_only else ("openssl", "ffmpeg", "ffprobe")
    for tool in tools:
        if not shutil.which(tool):
            raise ValueError(f"Install {tool} to start the local demo")
    if not args.prepare_only and any(importlib.util.find_spec(pkg) is None for pkg in ("pyvips", "requests")):
        raise ValueError("Install local dependencies with python -m pip install -r tools/studio/requirements-local.txt")
    old = os.umask(0o077)
    try:
        prepare(args, path, "127.0.0.1")
        if args.prepare_only:
            return
        env = dict(os.environ, BABYBOX_LOCAL_DIR=str(path), BABYBOX_DEMO="1",
                   STUDIO_LAN_IP="127.0.0.1", STUDIO_VOICE_TRANSCRIPTS="0",
                   BABYBOX_ASR="off", BABYBOX_AI_PROVIDER="off", BABYBOX_VOICE="espeak", BABYBOX_VOICE_PRESET="",
                   BABYBOX_RESERVE_GIB=os.environ.get("BABYBOX_RESERVE_GIB", "2"))
        # Replace the launcher so Ctrl+C shuts down the sole process and listener.
        sys.stdout.flush()
        os.execve(sys.executable, [sys.executable, "-u", str(STUDIO/"server.py")], env)
    finally:
        os.umask(old)


def voice_options(args):
    """Explicit flags win. The empty preset leaves per-engine Studio choices unlocked."""
    if args.stop:
        return argparse.Namespace(**{**vars(args), "preset":"", "asr":"off", "voice":"espeak"})
    if args.offline_voice and (args.asr or args.voice):
        raise ValueError("Choose --offline-voice or individual --asr and --voice options")
    asr = "vosk" if args.offline_voice else args.asr or os.getenv("BABYBOX_ASR") or "off"
    voice = "piper" if args.offline_voice else args.voice or os.getenv("BABYBOX_VOICE") or "espeak"
    preset = args.preset or os.getenv("BABYBOX_VOICE_PRESET") or ""
    if asr not in ("off","vosk","doubao") or voice not in ("espeak","piper","doubao"):
        raise ValueError("Check BABYBOX_ASR and BABYBOX_VOICE or set --asr and --voice")
    if preset not in ("", "gentle","bright","calm"):
        raise ValueError("Choose gentle, bright or calm for BABYBOX_VOICE_PRESET")
    if (asr == "doubao" and not args.asr) or (voice == "doubao" and not args.voice):
        raise ValueError("Cloud speech requires explicit --asr doubao or --voice doubao")
    if "doubao" in (asr, voice) and not args.lan:
        raise ValueError("Cloud speech is unavailable in the demo")
    if voice == "doubao" and preset:
        raise ValueError("Local presets do not apply to Doubao. Unset BABYBOX_VOICE_PRESET")
    return argparse.Namespace(**{**vars(args), "asr":asr, "voice":voice, "preset":preset})


def launch(args):
    if args.local:
        return launch_local(args)
    if not args.lan and (args.pair or args.firmware_header):
        raise ValueError("--pair and --firmware-header require --lan IP")
    args = voice_options(args)
    ip = private_address(args.lan) if args.lan else "127.0.0.1"
    mode = "lan" if args.lan else "demo"
    path = args.state.expanduser().resolve()/mode
    if path.is_relative_to(ROOT):
        raise ValueError("Store credentials outside the source tree")
    linux = sys.platform.startswith("linux")
    uid, gid = (os.getuid(),os.getgid()) if linux else (1000,100)
    root = uid == 0
    if root:
        uid, gid = 65532, 65532
    env = dict(os.environ, STUDIO_LAN_IP=ip, BABYBOX_PRIVATE_DIR=str(path/"private"),
               BABYBOX_DEMO="0" if args.lan else "1", STUDIO_MEDIA_VOLUME="babybox_"+mode+"_media",
               BABYBOX_UID=str(uid), BABYBOX_GID=str(gid),
               STUDIO_TARGET="offline" if args.asr=="vosk" or args.voice=="piper" else "media",
               BABYBOX_VOICE_PRESET=args.preset, BABYBOX_VOICE=args.voice, BABYBOX_ASR=args.asr,
               BABYBOX_AI_PROVIDER=os.environ.get("BABYBOX_AI_PROVIDER") or "off")
    if not args.stop:
        old = os.umask(0o077)
        try:
            prepare(args,path,ip)
            if root and not args.prepare_only:
                # The parent remains root-only. Grant only a container group read access.
                private = path/"private"
                for entry in [private,*private.rglob("*")]:
                    if entry.is_symlink() or (entry.is_file() and entry.stat().st_nlink != 1):
                        raise ValueError("Unexpected link in private data")
                    os.chown(entry,0,gid,follow_symlinks=False)
                    entry.chmod(0o750 if entry.is_dir() else 0o640)
        finally:
            os.umask(old)
    if not args.prepare_only:
        compose(args,env)
        if not args.stop:
            print(f"BabyBox Studio  https://{ip}:8845")


if __name__=="__main__":
    try:
        launch(parse())
    except (OSError, ValueError, subprocess.SubprocessError) as err:
        sys.exit(f"BabyBox • {err}")
