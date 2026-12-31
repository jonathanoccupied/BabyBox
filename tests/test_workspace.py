"""Exercise both a standalone BabyBox checkout and an SDK-nested checkout offline."""
import io
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
from contextlib import redirect_stdout, redirect_stderr

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
import workspace as ws


def git(root, *args):
    return subprocess.check_output([
        'git', '-c', 'user.name=Fixture', '-c', 'user.email=test@example.invalid',
        '-c', 'commit.gpgsign=false', '-C', root, *args], stderr=subprocess.PIPE).decode().strip()


def commit(root, files):
    root.mkdir(parents=True, exist_ok=True)
    if not (root/'.git').exists():
        git(root, 'init', '-q')
    for name, text in files.items():
        dest = root/name
        dest.parent.mkdir(exist_ok=True, parents=True)
        dest.write_text(text)
    git(root, 'add', '.')
    git(root, 'commit', '-qm', 'test fixture')
    return git(root, 'rev-parse', 'HEAD')


class Workspace(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.dest = self.root/'workspace'
        self.sdk = self.root/'cache'
        self.app = self.root/'local repo'/'projects'/'app'
        self.files = {'CMakeLists.txt':'project(babybox)', 'main/main.c':'void app_main(void) {}',
                      'tools/workspace.py':'test fixture'}
        commit(self.app.parents[1], {'outside.txt':'outside',
               **{'projects/app/'+key:value for key,value in self.files.items()}})
        pins = []
        for folder, url, revision in ws.PINS:
            sha = commit(self.sdk/folder, {'source':'fixture'})
            pins.append((folder, url, sha))
        patcher = patch.object(ws, 'PINS', tuple(pins))
        patcher.start()
        self.addCleanup(patcher.stop)
        patcher = patch.object(ws, 'APP', self.app)
        patcher.start()
        self.addCleanup(patcher.stop)

    def run_cli(self, *args):
        out = io.StringIO()
        with redirect_stdout(out), redirect_stderr(out):
            status = ws.main([str(self.dest), '--from-sdk', str(self.sdk), *args])
        self.assertNotIn(str(self.root), out.getvalue())
        return status, out.getvalue()

    def test_pinned_sdk_nested_export_and_repeat(self):
        (self.app/'local.conf').write_text('local only')
        (self.app/'main/main.c').write_text('uncommitted edits')
        self.assertEqual(self.run_cli()[0], 0)
        target = self.dest/'projects/babybox'
        self.assertEqual((target/'main/main.c').read_text(), self.files['main/main.c'])
        self.assertFalse((target/'outside.txt').exists())
        self.assertFalse((target/'local.conf').exists())
        self.assertFalse((target/'.git').exists())
        self.assertIn('/projects/babybox/', (self.dest/'.git/info/exclude').read_text())
        for folder, url, revision in ws.PINS:
            self.assertEqual(git(self.dest/folder, 'rev-parse', 'HEAD'), revision)
            self.assertEqual(git(self.dest/folder, 'remote', 'get-url', 'origin'), url)
        (target/'main/main.c').write_text('work in progress')
        self.assertEqual(self.run_cli()[0], 0)
        self.assertEqual((target/'main/main.c').read_text(), 'work in progress')
        commit(self.app.parents[1], {'projects/app/main/main.c':'v2'})
        self.assertNotEqual(self.run_cli()[0], 0)
        self.assertEqual((target/'main/main.c').read_text(), 'work in progress')

    def test_standalone(self):
        app = self.root/'standalone'
        commit(app, self.files)
        with patch.object(ws, 'APP', app):
            self.assertEqual(self.run_cli()[0], 0)
        self.assertTrue((self.dest/'projects/babybox/main/main.c').is_file())

    def test_no_overwrite_or_symlink(self):
        self.dest.mkdir()
        (self.dest/'important').write_text('preserve')
        self.assertNotEqual(self.run_cli()[0], 0)
        self.assertEqual((self.dest/'important').read_text(), 'preserve')
        self.dest = self.root/'alias'
        self.dest.symlink_to(self.sdk, target_is_directory=True)
        self.assertNotEqual(self.run_cli()[0], 0)
        self.dest = self.app/'build'
        self.assertNotEqual(self.run_cli()[0], 0)

    def test_missing_or_wrong_cache_does_not_publish(self):
        with patch.object(ws, 'PINS', (('.', ws.PINS[0][1], 'f'*40),)):
            self.assertNotEqual(self.run_cli()[0], 0)
        self.assertFalse(self.dest.exists())
        self.sdk = self.root/'missing'
        self.assertNotEqual(self.run_cli()[0], 0)
        self.assertFalse(self.dest.exists())

    def test_refuses_committed_private_material_and_links(self):
        commit(self.app.parents[1], {'projects/app/build-local/studio.h':'do not copy'})
        self.assertNotEqual(self.run_cli()[0], 0)
        self.assertFalse(self.dest.exists())
        other = self.root/'unsafe'
        other.mkdir()
        (other/'link').symlink_to(self.app)
        commit(other, self.files)
        with patch.object(ws, 'APP', other):
            self.assertNotEqual(self.run_cli()[0], 0)
        self.assertFalse(self.dest.exists())


if __name__ == '__main__':
    unittest.main()
