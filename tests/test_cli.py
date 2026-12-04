import subprocess
import sys
import unittest


class CliTests(unittest.TestCase):
    def run_cli(self, *args):
        return subprocess.run([sys.executable, '-m', 'jp_pwned', *args],
            text=True, capture_output=True, timeout=10)

    def test_help_and_version(self):
        self.assertIn('JamJum', self.run_cli('--help').stdout)
        self.assertEqual(self.run_cli('--version').stdout.strip(), '0.1.0a1')

    def test_dry_runs(self):
        for args in (('color', 'FF00FF'), ('rainbow', '--bank', '2')):
            result = self.run_cli(*args)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn('no ports opened', result.stdout)

    def test_invalid_arguments(self):
        for args in (('color', 'FFFFFFF'), ('rainbow', '--bank', '4'),
                     ('rainbow', '--seconds', 'nan')):
            self.assertEqual(self.run_cli(*args).returncode, 2)


if __name__ == '__main__': unittest.main()
