# Purpose: check that the workflow "New Release" stops if a setting for the signature is missing or the branch is not master.
# Use: python scripts/test_release_settings.py
#   The test needs bash. On Windows, it uses the bash of Git. It makes no release and uses no network.
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
GIT_BASH = Path(os.environ.get('ProgramFiles', '')) / 'Git/bin/bash.exe'
BASH = str(GIT_BASH) if GIT_BASH.is_file() else shutil.which('bash')
COMPLETE = {
    'MODE': 'release', 'GITHUB_REPOSITORY': 'jrywu/DIME', 'GITHUB_REF': 'refs/heads/master',
    'ORGANIZATION': 'organization', 'PROJECT': 'DIME', 'POLICY': 'release-signing', 'HAS_TOKEN': 'true',
}


class ReleaseSettingsTest(unittest.TestCase):
    def run_script(self, text='The installer has a signature.', **changes):
        with tempfile.TemporaryDirectory() as folder:
            (Path(folder) / 'docs').mkdir()
            (Path(folder) / 'docs/DRAFT_RELEASE.md').write_text(text, encoding='utf-8')
            environment = {key: value for key, value in os.environ.items() if key not in COMPLETE} | COMPLETE | changes
            return subprocess.run([BASH, (ROOT / 'scripts/check_release_settings.sh').as_posix()], cwd=folder, env=environment,
                                  capture_output=True, encoding='utf-8').returncode

    def test_complete_settings(self):
        self.assertEqual(0, self.run_script())
        self.assertEqual(0, self.run_script(MODE='test-signing', GITHUB_REF='refs/heads/other'))
        self.assertEqual(0, self.run_script(MODE='release-signing-test', GITHUB_REF='refs/heads/jrywu/dime-2.0'))

    def test_a_missing_setting_stops_each_mode(self):
        for mode in ('release', 'test-signing', 'release-signing-test'):
            for name, value in (('ORGANIZATION', ''), ('PROJECT', ''), ('POLICY', ''), ('HAS_TOKEN', 'false')):
                self.assertEqual(1, self.run_script(MODE=mode, **{name: value}), (mode, name))

    def test_the_branch_and_the_text(self):
        for branch in ('refs/heads/jrywu/dime-2.0', 'refs/tags/master', 'refs/heads/master2', ''):
            self.assertEqual(1, self.run_script(GITHUB_REF=branch), branch)
        self.assertEqual(1, self.run_script(MODE='release-signing-test', GITHUB_REF='refs/heads/other'))
        self.assertEqual(1, self.run_script(GITHUB_REPOSITORY='another/DIME'))
        self.assertEqual(1, self.run_script(MODE='other'))
        self.assertEqual(1, self.run_script(text='安裝程式沒有數位簽章。'))

    def test_the_workflow_uses_the_script(self):
        text = (ROOT / '.github/workflows/new_release.yml').read_text(encoding='utf-8')
        self.assertIn('run: bash scripts/check_release_settings.sh', text)
        # The release has the files of the job "sign" and no other files.
        self.assertIn("if: inputs.mode == 'release'\n", text)
        self.assertIn('needs: [plan, sign]\n', text)
        for word in ('signing=false', 'env.SIGNING ', "'installer' }}"):
            self.assertNotIn(word, text)


if __name__ == '__main__':
    unittest.main()
