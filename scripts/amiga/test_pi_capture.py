import unittest
from pi_capture import copy_command


class CapturePathTests(unittest.TestCase):
    def test_observed_temporary_image(self):
        script = copy_command('/tmp/amiga_screenshot_demo-1.ppm',
                              '/home/test/.local/state/staging/123.bin')
        self.assertIn('Pi cp /tmp/amiga_screenshot_demo-1.ppm ', script)
        self.assertTrue(script.endswith('EndCLI\n'))

    def test_arbitrary_files_and_shell_input_are_rejected(self):
        for path in ('/etc/passwd', '/tmp/amiga_screenshot_../secret.png',
                     '/tmp/amiga_screenshot_x.png\nExecute Bad',
                     '/tmp/amiga_screenshot_x.png;reboot',
                     '/tmp/amiga_screenshot_*.png'):
            with self.subTest(path=path), self.assertRaises(ValueError):
                copy_command(path, '/home/test/staging/a.bin')
        for path in ('relative', '/tmp/a b', '/tmp/a;reboot', '/tmp/a\nreboot'):
            with self.subTest(path=path), self.assertRaises(ValueError):
                copy_command('/tmp/amiga_screenshot_ok.png', path)
