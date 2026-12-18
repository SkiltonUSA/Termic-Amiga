"""Local-only Pi worker exercises. No remote Git traffic or hardware required."""
import importlib.util
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location('mirror_worker',Path(__file__).resolve().parents[1]/'pi/worker.py')
pi = importlib.util.module_from_spec(spec)
spec.loader.exec_module(pi)

ROOT = 'Work:Fixture'
TASK = ROOT+'/Tasks/draft'


def git(repo, *args):
    return subprocess.check_output(['git','-c','user.name=Fixture','-c','user.email=test@example.invalid',
                                    '-c','commit.gpgsign=false','-c','core.hooksPath=/dev/null',*args],
                                   cwd=repo,text=True).strip()


class MirrorTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        root = Path(self.tmp.name)
        self.worker = pi.Worker(root/'shared',root/'state')
        self.task = self.worker.workspace(TASK)/'git'
        self.main = self.worker.workspace(ROOT)/'git'
        for repo in (self.task,self.main):
            repo.mkdir()
            git(repo,'init','-q')
            git(repo,'remote','add','origin','https://github.com/example/fixture.git')
            (repo/'main.c').write_text('original')
            (repo/'.gitignore').write_text('ignore.dat\n')
            git(repo,'add','.')
            git(repo,'commit','-qm','fixture')

    def call(self,op,task=TASK):
        job=dict(action='mirror',workspace=task,protocol=1,id='12345678-12345678-0001',
                 options={'operation':op}, files={})
        return self.worker.execute(pi.request(job))

    def test_live_snapshot_and_restore(self):
        original=self.main.stat().st_ino
        branch=git(self.main,'rev-parse','HEAD')
        (self.main/'main.c').write_text('staged root')
        git(self.main,'add','main.c')
        (self.main/'main.c').write_text('later root')
        (self.main/'mine.txt').write_text('private')
        (self.task/'main.c').write_text('committed')
        git(self.task,'commit','-qam','task')
        (self.task/'new.bin').write_bytes(b'\0\xff')
        (self.task/'ignore.dat').write_text('not exported')
        self.assertIn('Live',self.call('start'))
        self.assertEqual(git(self.main,'rev-parse','--abbrev-ref','HEAD'),'HEAD')
        self.assertEqual(git(self.main,'rev-parse','HEAD'),branch)
        self.assertIn('committed',git(self.main,'diff','HEAD'))
        self.assertEqual((self.main/'new.bin').read_bytes(),b'\0\xff')
        self.assertFalse((self.main/'ignore.dat').exists())
        self.assertFalse((self.main/'mine.txt').exists())
        (self.task/'new.bin').unlink()
        (self.task/'src').mkdir()
        (self.task/'src/new.c').write_text('new')
        (self.task/'main.c').write_text('unsaved to git')
        self.worker.mirror.next_scan=0
        self.worker.tick()
        self.assertFalse((self.main/'new.bin').exists())
        self.assertEqual((self.main/'src/new.c').read_text(),'new')
        self.assertEqual((self.main/'main.c').read_text(),'unsaved to git')
        self.assertIn('restored',self.call('stop',ROOT))
        self.assertEqual(self.main.stat().st_ino,original)
        self.assertEqual(git(self.main,'show',':main.c'),'staged root')
        self.assertEqual((self.main/'main.c').read_text(),'later root')
        self.assertEqual((self.main/'mine.txt').read_text(),'private')
        self.assertIn('off',self.call('stop'))

    def test_conflict_preserved(self):
        self.call('start')
        saved=self.worker.mirror.paths(self.worker.mirror.active)[2]
        (self.main/'main.c').write_text('local')
        (self.task/'main.c').write_text('upstream')
        self.assertIn('Paused',self.call('report'))
        self.assertEqual((self.main/'main.c').read_text(),'local')
        self.call('stop')
        self.assertEqual((saved/'main.c').read_text(),'local')
        self.assertEqual((self.main/'main.c').read_text(),'original')

    def test_preview_branch_change_pauses_and_archive_is_readable(self):
        self.call('start')
        saved=self.worker.mirror.paths(self.worker.mirror.active)[2]
        git(self.main,'checkout','-qb','other')
        self.assertIn('Paused',self.call('report'))
        self.call('stop')
        self.assertEqual(git(saved,'show','HEAD:main.c'),'original')

    def test_restart_and_interrupted_restore(self):
        inode=self.main.stat().st_ino
        for stop_interrupted in (False,True):
            self.call('start')
            if stop_interrupted:
                _,target,saved=self.worker.mirror.paths(self.worker.mirror.active)
                pi.exchange_drawers(target,saved)
            self.worker=pi.Worker(self.worker.shared,self.worker.state)
            self.worker.recover()
            self.assertIn('off',self.call('report'))
            self.assertEqual(self.main.stat().st_ino,inode)

    def test_source_and_owner_checks(self):
        for action,path in [('start',ROOT),('publish',TASK)]:
            with self.assertRaises(ValueError):
                self.call(action,path)
        self.call('start')
        with self.assertRaises(ValueError):
            self.call('start')
        with self.assertRaises(ValueError):
            self.call('stop',ROOT+'/Tasks/another')
        with self.assertRaisesRegex(ValueError,'Stop the live mirror'):
            self.worker.execute(dict(workspace=ROOT,action='git'))
        self.call('stop')
        git(self.task,'remote','set-url','origin','https://github.com/example/another.git')
        with self.assertRaisesRegex(ValueError,'same GitHub'):
            self.call('start')

    def test_symlinks_and_failed_exchange(self):
        inode=self.main.stat().st_ino
        (self.task/'linked').symlink_to(self.main/'main.c')
        with self.assertRaises(ValueError):
            self.call('start')
        (self.task/'linked').unlink()
        with patch.object(pi,'exchange_drawers',side_effect=OSError('unavailable')):
            with self.assertRaises(OSError):
                self.call('start')
        self.assertFalse(self.worker.mirror.journal.exists())
        self.assertEqual(self.main.stat().st_ino,inode)

    def test_unchanged_scan_does_not_copy_again_and_limits_pause(self):
        self.call('start')
        with patch.object(pi.shutil, 'copyfileobj', side_effect=AssertionError('repeated copy')):
            self.assertIn('Live', self.call('report'))
        with patch.object(self.worker.mirror, 'MAX_BYTES', 2):
            self.assertIn('Paused', self.call('report'))
        self.assertEqual((self.main/'main.c').read_text(), 'original')
        self.call('stop')

    def test_cancel_before_exchange_preserves_original(self):
        before = set(self.main.parent.iterdir())
        inode = self.main.stat().st_ino
        with patch.object(self.worker.mirror, 'update', side_effect=pi.Cancelled('cancelled')):
            with self.assertRaises(pi.Cancelled):
                self.call('start')
        self.assertEqual(before, set(self.main.parent.iterdir()))
        self.assertEqual(inode, self.main.stat().st_ino)
        self.assertFalse(self.worker.mirror.journal.exists())

    def test_restore_refuses_unrelated_directory(self):
        self.call('start')
        moved = self.main.with_name('manually-moved')
        self.main.rename(moved)
        self.main.mkdir()
        (self.main/'other').write_text('external')
        with self.assertRaisesRegex(ValueError, 'Checkout moved'):
            self.call('stop')
        self.assertTrue(self.worker.mirror.journal.exists())
        self.assertEqual((self.main/'other').read_text(), 'external')
        self.main.rename(self.main.with_name('other'))
        moved.rename(self.main)
        self.assertIn('restored', self.call('stop'))
