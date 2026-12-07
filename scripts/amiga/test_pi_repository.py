import importlib.util
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

spec=importlib.util.spec_from_file_location('pi_repository',Path(__file__).resolve().parents[1]/'pi/setup_repository.py')
repo=importlib.util.module_from_spec(spec);spec.loader.exec_module(repo)

class RepositorySetup(unittest.TestCase):
    def test_existing_checkout_is_inspected_without_writes(self):
        with tempfile.TemporaryDirectory() as directory:
            calls=[]
            def command(args):
                calls.append(args)
                if args[-3:]==['remote','get-url','origin']:return repo.URL
                if args[-2:]==['rev-parse','HEAD']:return 'a'*40
                if args[-2:]==['branch','--show-current']:return 'work-in-progress'
                if args[-2:]==['status','--porcelain']:return ' M source.c'
                return 'git version fixture'
            with patch.object(repo,'command',command),patch.object(repo.shutil,'which',return_value='/usr/bin/git'):
                result=repo.setup(directory)
            self.assertFalse(result['created']);self.assertEqual(result['changes'],' M source.c')
            self.assertEqual(result['branch'],'work-in-progress')
            self.assertFalse(any(any(v in a for v in ('clone','reset','checkout','push','commit')) for a in calls))
    def test_foreign_remote_and_interrupted_clone_preserved(self):
        with tempfile.TemporaryDirectory() as directory:
            root=Path(directory)
            with patch.object(repo,'command',return_value='https://github.com/example/other.git'),patch.object(repo.shutil,'which',return_value='git'):
                with self.assertRaisesRegex(ValueError,'another remote'):repo.setup(root)
                pending=root/'new.clone-pending';pending.mkdir();(pending/'keep').write_text('existing')
                with self.assertRaisesRegex(ValueError,'interrupted clone'):repo.setup(root/'new')
                self.assertEqual((pending/'keep').read_text(),'existing')
