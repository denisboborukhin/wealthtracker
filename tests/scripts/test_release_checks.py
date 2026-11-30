import importlib.util
from pathlib import Path
import subprocess
import tempfile
import unittest


scripts = Path(__file__).resolve().parents[2] / "scripts"
spec = importlib.util.spec_from_file_location("check_release_version", scripts / "check_release_version.py")
versions = importlib.util.module_from_spec(spec)
spec.loader.exec_module(versions)


class ReleaseChecksTests(unittest.TestCase):
    def test_android_release_requires_higher_code(self):
        previous = {"product": "0.1.3", "androidName": "0.1.17", "androidCode": 18}
        self.assertFalse(versions.validate_version(previous, previous))
        self.assertTrue(versions.validate_version(dict(previous, product="0.1.4"), previous))
        self.assertFalse(versions.validate_version(dict(previous, androidName="0.1.18", androidCode=19), previous))
        for code in (18, 17):
            with self.subTest(code=code), self.assertRaisesRegex(ValueError, "must increase"):
                versions.validate_version(dict(previous, androidName="0.1.18", androidCode=code), previous)
        with self.assertRaisesRegex(ValueError, "never decrease"):
            versions.validate_version(dict(previous, androidCode=17), previous)
        with self.assertRaisesRegex(ValueError, "positive integer"):
            versions.validate_version(dict(previous, androidCode=True))

    def test_every_protected_path_must_be_ignored(self):
        with tempfile.TemporaryDirectory() as directory:
            subprocess.run(["git", "init", "--quiet", directory], check=True)
            ignore = Path(directory) / ".gitignore"
            ignore.write_text("/tasks/\n/android/.local/\n/android/output/\n")
            command = ["sh", str(scripts / "check_ignored_paths.sh")]
            subprocess.run(command, cwd=directory, check=True)
            ignore.write_text("/tasks/\n/android/.local/\n")
            result = subprocess.run(command, cwd=directory, capture_output=True, text=True)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("android/output/test.apk", result.stderr)


if __name__ == "__main__":
    unittest.main()
