"""Migration preparation does not switch or restart the live gateway."""
import hashlib
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
sys.path.insert(0, str(Path(__file__).parents[1]/'pi'))
import upgrade_access


class UpgradeTests(unittest.TestCase):
    def test_prepare_private_grant_and_backups_without_changing_unit(self):
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp)
            program = home/'.local/lib/termic-relay';program.mkdir(parents=True)
            state = home/'.local/state/termic-relay';state.mkdir(parents=True)
            staging = state/'staging/client';staging.mkdir(parents=True, mode=0o700)
            token = staging/'token.bin';token.touch(mode=0o600)
            unit = home/'.config/systemd/user/termic-amiga-relay.service';unit.parent.mkdir(parents=True)
            original = '[Service]\nExecStart="/python" "/program/relay_service.py" --state /state\n'
            unit.write_text(original)
            bundle = home/'bundle';bundle.mkdir()
            for name in upgrade_access.FILES:
                (bundle/name).write_bytes((Path(upgrade_access.__file__).parent/name).read_bytes())
            hashes = {name: hashlib.sha256((bundle/name).read_bytes()).hexdigest() for name in upgrade_access.FILES}
            (bundle/'access-manifest.json').write_text(json.dumps(hashes))
            # No service command is allowed during preparation.
            with patch.object(upgrade_access.subprocess, 'run', side_effect=AssertionError('Unexpected restart')):
                result = upgrade_access.prepare(bundle, token, 'Fixture computer', home=home)
            self.assertEqual(result['phase'], 'prepared')
            self.assertEqual(unit.read_text(), original)
            self.assertIn('--paired', (Path(result['backup'])/'paired.service').read_text())
            credentials = json.loads(token.read_text())
            self.assertEqual(token.stat().st_mode & 0o777, 0o600)
            self.assertNotIn(credentials['access_token'], Path(result['receipt']).read_text())
            with self.assertRaises(ValueError):
                upgrade_access.prepare(bundle, token, 'Duplicate', home=home)

    def test_activation_rolls_back_without_host_confirmation(self):
        with tempfile.TemporaryDirectory() as tmp:
            state=Path(tmp).resolve();backup=state/'backup';backup.mkdir()
            unit=state/'relay.service';original=b'ExecStart=relay_service.py\n';unit.write_bytes(original)
            (backup/'relay.service').write_bytes(original)
            (backup/'paired.service').write_bytes(b'ExecStart=relay_service.py --paired\n')
            staging=state/'staging/client';staging.mkdir(parents=True)
            confirmation=staging/'confirm.bin';confirmation.touch(mode=0o600)
            record=state/'access-upgrade.json'
            record.write_text(json.dumps({'phase':'prepared','backup':str(backup),'unit':str(unit)}))
            with patch.object(upgrade_access.time,'sleep'), patch.object(upgrade_access.subprocess,'run') as command:
                with self.assertRaises(TimeoutError):
                    upgrade_access.watch(record,confirmation,'a'*32,wait=0)
            self.assertEqual(unit.read_bytes(),original)
            self.assertEqual(json.loads(record.read_text())['phase'],'rolled-back')
            self.assertEqual(command.call_count,4)

    def test_unit_and_staging_validation(self):
        for text in ('ExecStart=/other\n', 'ExecStart=relay_service.py --paired\n', 'ExecStart=relay_service.py\nExecStart=another\n'):
            with self.assertRaises(ValueError):
                upgrade_access.paired_unit(text)
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)/'outside';path.touch(mode=0o600)
            with self.assertRaises(ValueError):
                upgrade_access.private_stage(path, Path(tmp)/'state')


if __name__ == '__main__':
    unittest.main()
