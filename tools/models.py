"""Install optional offline BabyBox models into a private, host-owned directory."""
import argparse
from dataclasses import dataclass
from hashlib import sha256
from http.client import HTTPException
import os
from pathlib import Path
import stat
import tempfile
from urllib.parse import urlsplit
from urllib.request import HTTPRedirectHandler, build_opener
from zipfile import ZipFile, BadZipFile


@dataclass(frozen=True)
class Source:
    url: str
    digest: str
    limit: int
    aliases: tuple[str, ...] = ()

    @property
    def filename(self):
        return self.url.rsplit('/', 1)[-1]


VOSK_FOLDER = 'vosk-model-small-cn-0.22'
VOSK = Source('https://alphacephei.com/vosk/models/' + VOSK_FOLDER + '.zip',
              '3af8b0e7e0f835ae9d414ce5df580237a3cfb08d586c9fbbb0f7ff29ad5b14ba', 64000000)
VOSK_TREE = 'a313b87cc3c904138a1830886dcc6b6cdcbbd21c7f95edb72b8d6b751fad03cc'
HF = 'https://huggingface.co/rhasspy/piper-voices/resolve/main/zh/zh_CN/chaowen/medium/'
PIPER = Source(HF + 'zh_CN-chaowen-medium.onnx',
               '83a5268616ad0aa2d3e2b67158824b5e23b24e0973473ce28859c059457b824e', 70000000,
               ('chaowen.onnx', 'voice.onnx'))
CONFIG = Source(PIPER.url + '.json',
                '48477042ba5f07dc1f10ac535a25f21bb6a0f9c40581d2f6d0ce5f51a1d347a6', 65536,
                ('model.json', 'voice.onnx.json'))


class HTTPSOnly(HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        if urlsplit(newurl).scheme != 'https':
            raise ValueError('Refusing non-HTTPS model redirect')
        return super().redirect_request(req, fp, code, msg, headers, newurl)


def copy_limited(stream, output, limit):
    remaining = limit
    while block := stream.read(min(1024*1024, remaining+1)):
        remaining -= len(block)
        if remaining < 0:
            raise ValueError('Model exceeds size limit')
        output.write(block)


def download(spec, dest):
    try:
        with build_opener(HTTPSOnly()).open(spec.url, timeout=60) as remote, dest.open('xb') as out:
            copy_limited(remote, out, spec.limit)
    except (OSError, HTTPException):
        raise ValueError(f'Could not download {spec.filename}. Provide --cache and --offline.') from None


def fingerprint(path, limit):
    if path.is_symlink() or not path.is_file() or path.stat().st_size > limit:
        raise ValueError(f'Invalid model file: {path.name}')
    digest = sha256()
    with path.open('rb') as handle:
        while data := handle.read(1024*1024):
            digest.update(data)
    return digest.digest()


def verify_file(spec, path):
    if fingerprint(path, spec.limit).hex() != spec.digest:
        raise ValueError(f'Hash mismatch for {path.name}. Existing files were not replaced.')


def tree_digest(root):
    if root.is_symlink() or not root.is_dir():
        raise ValueError('Expected an existing Vosk directory without symlinks')
    digest = sha256()
    for entry in sorted(root.rglob('*'), key=lambda p: p.as_posix()):
        if entry.is_symlink():
            raise ValueError('Unexpected symlink in Vosk directory')
        if entry.is_file():
            digest.update((entry.relative_to(root).as_posix()+'\0').encode('utf-8'))
            digest.update(fingerprint(entry, 64000000))
    return digest.hexdigest()


def unpack(path, output):
    """Allow only the pinned model root and normal files with unambiguous names."""
    total = 0
    with ZipFile(path) as z:
        if len(z.infolist()) > 128:
            raise ValueError('Too many entries in Vosk archive')
        for entry in z.infolist():
            parts = entry.filename.removesuffix('/').split('/')
            mode = stat.S_IFMT(entry.external_attr >> 16)
            if (parts[0] != VOSK_FOLDER or any(p in ('', '.', '..') for p in parts)
                    or ':' in entry.filename or '\\' in entry.filename or mode not in
                    (0, stat.S_IFDIR if entry.is_dir() else stat.S_IFREG)):
                raise ValueError('Invalid path or type in Vosk archive')
            if entry.is_dir():
                continue
            total += entry.file_size
            if total > 96000000 or len(parts) < 2:
                raise ValueError('Invalid Vosk archive size or root')
            dest = output.joinpath(*parts[1:])
            dest.parent.mkdir(exist_ok=True, parents=True)
            with z.open(entry) as stream, dest.open('xb') as out:
                copy_limited(stream, out, entry.file_size)
    if tree_digest(output) != VOSK_TREE:
        raise ValueError('Extracted Vosk files do not match the pinned model')


def acquire(spec, dest, cache, offline):
    for filename in (spec.filename, *spec.aliases):
        if cache is None:
            break
        source = cache/filename
        if source.is_symlink() or source.exists():
            verify_file(spec, source)
            with source.open('rb') as stream, dest.open('xb') as out:
                copy_limited(stream, out, spec.limit)
            verify_file(spec, dest)
            return
    if offline:
        raise ValueError(f'Missing {spec.filename} in offline cache')
    download(spec, dest)
    verify_file(spec, dest)


def stage_all(root, stage, asr, piper, cache, offline):
    if asr:
        folder = root/'vosk-model'
        if folder.exists() or folder.is_symlink():
            if tree_digest(folder) != VOSK_TREE:
                raise ValueError('Existing vosk-model differs. Use another directory.')
        else:
            archive = stage/VOSK.filename
            acquire(VOSK, archive, cache, offline)
            unpack(archive, stage/folder.name)
            archive.unlink()
    if piper:
        for spec, name in ((PIPER, 'voice.onnx'), (CONFIG, 'voice.onnx.json')):
            dest = root/name
            if dest.exists() or dest.is_symlink():
                verify_file(spec, dest)
            else:
                acquire(spec, stage/name, cache, offline)


def _publish_file(source, dest):
    try:
        os.link(source, dest)
    except FileExistsError:
        raise
    except OSError:
        # Some NAS shares do not implement hard links. Exclusive create still
        # prevents replacing existing files, including dangling symlinks.
        with dest.open('xb') as out:
            try:
                with source.open('rb') as stream:
                    copy_limited(stream, out, source.stat().st_size)
                out.flush()
            except OSError:
                dest.unlink(missing_ok=True)
                raise


def prepare(root, *, asr=False, piper=False, cache=None, offline=False):
    if not asr and not piper:
        print('No optional voice models selected.')
        return
    if root.is_symlink() or (cache and cache.is_symlink()):
        raise ValueError('Choose a regular private directory and cache')
    root.mkdir(mode=0o700, exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=root, prefix='.model-stage-') as folder:
        stage = Path(folder)
        stage_all(root, stage, asr, piper, cache, offline)
        # Nothing touches an existing model. Both engines are verified before install.
        for part in stage.iterdir():
            dest = root/part.name
            if dest.exists() or dest.is_symlink():
                raise ValueError('Another installer modified the destination. Retry.')
            if part.is_dir():
                part.rename(dest)
            else:
                _publish_file(part, dest)
    print('Verified BabyBox offline models:', ' '.join(
        name for name, selected in [('Vosk', asr), ('Piper', piper)] if selected))


def main(args=None):
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument('--dir', type=Path, required=True, help='Private host directory mounted by Studio')
    parser.add_argument('--cache', type=Path, help='Read-only directory of downloaded model files')
    parser.add_argument('--offline', action='store_true', help='Never attempt downloads')
    parser.add_argument('--asr', action='store_true', help='Set up Mandarin Vosk')
    parser.add_argument('--piper', action='store_true', help='Set up Mandarin Piper')
    opts = parser.parse_args(args)
    try:
        prepare(opts.dir, asr=opts.asr, piper=opts.piper, cache=opts.cache, offline=opts.offline)
    except (OSError, ValueError, BadZipFile) as exc:
        parser.error(str(exc))


if __name__ == '__main__':
    main()
