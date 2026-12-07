"""Release metadata must pin exact bytes and preserve existing installations."""
import hashlib
import tempfile
from pathlib import Path
import unittest
from package_amipkg import entry, recipe
from package_native import add_package_defaults


class PackageTests(unittest.TestCase):
    def test_hash_prerequisites_and_safe_install(self):
        with tempfile.TemporaryDirectory() as directory:
            archive = Path(directory) / 'fixture.lha'
            archive.write_bytes(b'\x20\x00-lh5-fixture')
            result = entry(archive, 'https://acme.com/fixture.lha', '0.1')
            self.assertEqual(result['archive']['sha256'], hashlib.sha256(archive.read_bytes()).hexdigest())
            self.assertEqual(result['archive']['sizeBytes'], archive.stat().st_size)
            self.assertEqual(result['requirements']['minCPU'], '68020')
            self.assertNotIn('mui38', [d['id'] for d in result['deps']])
            ops = result['recipe']['ops']
            pre = '\n'.join(ops[0]['lines'])
            self.assertIn('Version muimaster.library 21', pre)
            self.assertNotIn('If EXISTS SYS:Programs/Termic-Amiga', pre)
            self.assertIn('Quit 20', pre)
            self.assertEqual(ops[1]['dest'], 'SYS:Programs/Termic-Amiga')
            self.assertEqual(ops[1]['src'], 'Termic-Amiga/*')
            self.assertEqual(ops[2], {'op': 'copyGlob', 'src': 'Termic-Amiga/Program/*', 'dest': 'SYS:Programs/Termic-Amiga/Program'})
            self.assertIn('copy-glob-v1', result['requiredCapabilities'])
            self.assertIn('"SYS:Programs/Termic-Amiga/Termic Amiga" --make-icons', ops[-1]['lines'])
            self.assertIn('Execute Termic:InstallDefaults', ops[-1]['lines'])
            self.assertIn('Termic:TermicCheck', ops[-1]['lines'])
            self.assertLess(len(pre), 640)
            self.assertLess(len('\n'.join(ops[-1]['lines'])), 640)
            for url in ('file:///tmp/a.lha', 'https:///missing-host', 'ftp://acme.com/a.lha'):
                with self.assertRaises(ValueError): entry(archive, url, '0.1')
            archive.write_bytes(b'not-an-archive')
            with self.assertRaises(ValueError): entry(archive, 'https://acme.com/a.lha', '0.1')

    def test_custom_destination_is_used_in_all_copy_operations(self):
        target = 'Work:Applications/Termic-Amiga'
        operations = recipe(target)['ops']
        for operation in operations:
            if operation['op'].startswith('copy'):
                self.assertTrue(operation['dest'] == target or operation['dest'].startswith(target + '/'))
        self.assertIn('Assign Termic: "' + target + '/Program"', operations[-1]['lines'])
        self.assertLess(len(operations), 32)
        for operation in operations:
            if 'lines' in operation:
                self.assertLess(len('\n'.join(operation['lines'])) + 1, 640)

    def test_command_characters_and_parent_paths_are_rejected(self):
        for target in ('Work:', 'Termic-Amiga', 'Work:Apps//Termic',
                       'Work:Apps/../Termic', 'Work:Apps/"Termic',
                       'Work:Apps/$name', 'Work:Apps\nDelete SYS: ALL',
                       'Work:' + 'a' * 100):
            with self.subTest(target=target), self.assertRaises(ValueError):
                recipe(target)

    def test_user_data_is_not_a_managed_subtree(self):
        sources = {op['src'] for op in recipe()['ops'] if op['op'] == 'copyTree'}
        self.assertNotIn('Termic-Amiga', sources)
        for name in ('Projects', 'Program/Config', 'Program/Prompts', 'Program/Relay'):
            self.assertNotIn('Termic-Amiga/' + name, sources)
        self.assertIn('Termic-Amiga/Program/Defaults', sources)

    def test_seeds_are_packaged_separately_and_guarded_on_install(self):
        with tempfile.TemporaryDirectory() as directory:
            program = Path(directory)
            for name, content in [('Config/api-key', ''), ('Prompts/defaults.json', '[]'),
                                  ('Template/main.c', 'int main(void) { return 0; }')]:
                path = program/name; path.parent.mkdir(parents=True, exist_ok=True)
                path.write_text(content)
            add_package_defaults(program)
            self.assertEqual((program/'Defaults/Config/api-key').read_bytes(), b'')
            self.assertEqual((program/'Defaults/Starter/main.c').read_bytes(),
                             (program/'Template/main.c').read_bytes())
            script = (program/'InstallDefaults').read_text()
            self.assertIn('If NOT EXISTS "Termic:Config/api-key"\n Copy ', script)
            self.assertIn('If NOT EXISTS "Termic:Prompts/defaults.json"\n Copy ', script)
            self.assertIn('If NOT EXISTS Termic:/Projects/Starter\n Copy ', script)
            self.assertNotIn('Delete ', script)


if __name__ == '__main__':
    unittest.main()
