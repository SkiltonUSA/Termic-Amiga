import importlib.util
import json
from pathlib import Path
import unittest
from unittest.mock import patch

spec=importlib.util.spec_from_file_location('a314_guard',Path(__file__).resolve().parents[1]/'pi/a314_guard.py')
guard=importlib.util.module_from_spec(spec);spec.loader.exec_module(guard)


class GuardTests(unittest.TestCase):
    def test_rule_is_limited_to_remote_control_port(self):
        for exists in (False,True):
            source=guard.rules(exists)
            self.assertIn('iifname != "lo" tcp dport 7110',source)
            self.assertIn('policy accept',source)
            self.assertNotIn('flush ruleset',source)
            self.assertNotIn('55010',source)
            self.assertEqual('delete table' in source,exists)
        self.assertIn('Before=a314d.service',guard.unit_text())
        self.assertNotIn('ExecStop',guard.unit_text())
        self.assertNotIn('restart',guard.unit_text())

    def test_unrelated_existing_table_is_not_changed(self):
        replies=[json.dumps({'nftables':[{'table':{'family':'inet','name':guard.TABLE}}]}),
                 json.dumps({'nftables':[{'table':{'family':'inet','name':guard.TABLE,'comment':'someone else'}}]})]
        with patch.object(guard,'require_root'),patch.object(guard,'run',side_effect=replies) as run:
            with self.assertRaisesRegex(RuntimeError,'unrelated'):guard.apply()
        self.assertTrue(all('list' in call.args[0] for call in run.call_args_list))

    def test_validation_failure_does_not_apply(self):
        with patch.object(guard,'require_root'),patch.object(guard,'owned_table',return_value=False), \
             patch.object(guard,'run',side_effect=RuntimeError('nft validation failed')) as run:
            with self.assertRaises(RuntimeError):guard.apply()
        self.assertEqual(run.call_count,1)
        self.assertIn('--check',run.call_args.args[0])

    def test_owned_table_is_replaced_in_one_checked_batch(self):
        with patch.object(guard,'require_root'),patch.object(guard,'owned_table',return_value=True), \
             patch.object(guard,'run',return_value='') as run:
            self.assertTrue(guard.apply()['applied'])
        self.assertEqual(run.call_count,2)
        self.assertEqual(run.call_args_list[0].kwargs,run.call_args_list[1].kwargs)
        self.assertTrue(run.call_args.kwargs['source'].startswith('delete table inet '+guard.TABLE+'\n'))

    def test_install_preserves_existing_files_before_running_commands(self):
        with patch.object(guard,'require_root'),patch.object(guard,'PROGRAM',Path(__file__)), \
             patch.object(guard,'run') as run:
            with self.assertRaisesRegex(RuntimeError,'preserved'):guard.install()
        run.assert_not_called()


if __name__=='__main__':unittest.main()
