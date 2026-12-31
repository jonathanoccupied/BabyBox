"""Stage the committed BabyBox application inside an independent ESP-Mosaico SDK."""
import argparse
import os
from pathlib import Path, PurePosixPath
from shutil import copyfileobj
import subprocess
import sys
import tarfile
from tempfile import TemporaryDirectory, TemporaryFile

APP = Path(__file__).resolve().parents[1]
PROJECT = Path("projects/babybox")
UPSTREAM = "https://github.com/esp-mosaico/"
PINS = (
    (".", UPSTREAM+"esp-mosaico-vibe.git", "1fbf0f704e8a30d2acdc7d4416d5895cfc96dd45"),
    ("submodule/esp-mosaico-bsp", UPSTREAM+"esp-mosaico-bsp.git", "5f88b91e1be055d1d3674364123b2779a1758377"),
    ("submodule/esp-mosaico-utils", UPSTREAM+"esp-mosaico-utils.git", "f58f4f9e5363f908b17a8e1ea8fdf4dd77561ef1"),
)
MARKER = ".git/babybox-source-tree"


def git(root, *args, output=subprocess.PIPE):
    """Keep Git diagnostics local. They can contain private paths and proxy settings."""
    env = {k:v for k,v in os.environ.items() if k not in {
        'GIT_DIR', 'GIT_WORK_TREE', 'GIT_INDEX_FILE', 'GIT_COMMON_DIR'}}
    result = subprocess.run(
        ["git", "-c", "core.hooksPath="+os.devnull, "-c", "submodule.recurse=false", *args],
        cwd=root, env={**env, "GIT_TERMINAL_PROMPT":"0"}, timeout=600,
        check=False, stdout=output, stderr=subprocess.PIPE)
    if result.returncode:
        raise ValueError(f"Git {args[0]} failed. Check the checkout, network or local SDK cache.")
    return result.stdout.decode("utf-8").strip() if result.stdout else ""


def checkout(stage, cache, pin):
    folder, url, revision = pin
    repo = stage/folder
    repo.mkdir(parents=True, exist_ok=True)
    source = "origin"
    if cache:
        local = cache/folder
        if not (local/".git").exists():
            raise ValueError("SDK cache needs the workspace and both initialized submodules.")
        source = str(local)
    git(repo, "init", "--quiet")
    git(repo, "remote", "add", "origin", url)
    git(repo, "fetch", "--depth=1", "--no-tags", "--no-recurse-submodules", source, revision)
    if git(repo, "rev-parse", "FETCH_HEAD") != revision:
        raise ValueError("Unexpected SDK revision.")
    git(repo, "checkout", "--detach", "--quiet", revision)


def safe_member(entry):
    name = PurePosixPath(entry.name)
    reserved = {".git", "build", "build-local", "managed_components", ".gateway",
                ".codex-runs", "dev.conf", "password.txt", "private", "sdkconfig"}
    if (not name.parts or name.is_absolute() or ".." in name.parts or "\\" in entry.name
            or ":" in entry.name or not (entry.isdir() or entry.isfile())
            or any(part.lower() in reserved for part in name.parts)
            or name.suffix.lower() in {".key", ".pem", ".crt"}
            or (name.name.startswith(".env") and name.name != ".env.example")):
        raise ValueError("Unexpected link, local configuration or unsafe file in the committed app.")
    return name


def export_app(target, tree):
    # Export a single tree. No working files, remotes, history or sibling projects.
    target.mkdir(parents=True)
    with TemporaryFile() as data:
        repo = Path(git(APP, "rev-parse", "--show-toplevel"))
        git(repo, "archive", "--format=tar", tree, output=data)
        data.seek(0)
        with tarfile.open(fileobj=data, mode="r:") as entries:
            for entry in entries:
                path = target/safe_member(entry)
                if entry.isdir():
                    path.mkdir(exist_ok=True)
                    continue
                with entries.extractfile(entry) as stream, path.open("xb") as output:
                    copyfileobj(stream, output)
                if entry.mode & 0o111:
                    path.chmod(0o755)


def verify(root, tree):
    if not (root/MARKER).is_file() or (root/MARKER).read_text().strip() != tree:
        raise ValueError("Destination already exists or the source changed. Choose a new directory.")
    for folder, _, revision in PINS:
        repo = root/folder
        if (repo.resolve() != repo or not (repo/".git").exists()
                or git(repo, "rev-parse", "HEAD") != revision):
            raise ValueError("Workspace SDK does not match the pinned revision.")
    target = root/PROJECT
    if target.resolve() != target or not all((target/x).is_file() for x in ("CMakeLists.txt", "main/main.c")):
        raise ValueError("BabyBox application is missing.")


def prepare(destination, cache):
    if destination.is_symlink():
        raise ValueError("Choose a new directory, not a symbolic link.")
    root = destination.expanduser().resolve()
    if root == APP or APP in root.parents or any(c.isspace() for c in str(root)):
        raise ValueError("Use a directory outside the application with no spaces in its path.")
    tree = git(APP, "rev-parse", "HEAD:./")
    if root.exists():
        verify(root, tree)
        print("Matching SDK already exists. Existing application files were left unchanged.")
        return
    root.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=root.parent, prefix=".babybox-") as temp:
        stage = Path(temp)/"sdk"
        stage.mkdir()
        for pin in PINS:
            print("Checking", pin[1].rsplit("/", 1)[1], pin[2][:12], flush=True)
            checkout(stage, cache, pin)
        git(stage, "submodule", "init")
        # Keep the generated copy and local pairing state out of the SDK index.
        with (stage/".git/info/exclude").open("a", encoding="utf-8") as exclude:
            exclude.write("\n/projects/babybox/\n")
        export_app(stage/PROJECT, tree)
        (stage/MARKER).write_text(tree+"\n")
        verify(stage, tree)
        if root.exists() or root.is_symlink():
            raise ValueError("Another process created the requested directory.")
        stage.rename(root)
    print("Prepared projects/babybox from committed source", tree[:12])


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path, help="new SDK folder outside the application")
    parser.add_argument("--from-sdk", type=Path, help="reuse local Git objects from an existing SDK")
    args = parser.parse_args(argv)
    try:
        prepare(args.destination, args.from_sdk.expanduser().resolve() if args.from_sdk else None)
    except (OSError, ValueError, subprocess.SubprocessError, tarfile.TarError) as error:
        reason = str(error) if isinstance(error, ValueError) and not isinstance(error, UnicodeError) else type(error).__name__
        print("BabyBox workspace:", reason, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
