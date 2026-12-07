"""Physical fixture names must remain distinct on classic Amiga filesystems."""
import unittest
from accept_profile_options import profile_stage
from accept_navigation import navigation_stage
from accept_visibility import visibility_stage

class AcceptancePaths(unittest.TestCase):
    def test_classic_name_limit_and_distinct_drawers(self):
        for stage in (profile_stage,navigation_stage,visibility_stage):
            first=stage('0123456789abcdef')
            second=stage('0123456789abcdee')
            for path in (first,second):
                self.assertTrue(all(len(p)<=30 for p in path.split(':',1)[1].split('/')))
            self.assertNotEqual(first.rsplit('/',1)[1][:30],second.rsplit('/',1)[1][:30])

    def test_refuse_invalid_nonce(self):
        for nonce in ('', '../escape', '0123456789abcdefX', 'A'*16, '0'*15):
            for stage in (profile_stage,navigation_stage,visibility_stage):
                with self.assertRaises(ValueError):stage(nonce)
