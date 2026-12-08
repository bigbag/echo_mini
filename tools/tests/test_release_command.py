import os
import subprocess
import tempfile
import unittest
from pathlib import Path


MAKEFILE = Path(__file__).resolve().parents[2] / "Makefile"


class ReleaseCommandTest(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        self.remote = self.root / "remote.git"
        self.repo = self.root / "repo"
        self.repo.mkdir()
        self.environment = {key: value for key, value in os.environ.items()
                            if not key.startswith("GIT_")}
        self.environment.pop("VERSION", None)
        self.environment.update(GIT_AUTHOR_NAME="Test", GIT_AUTHOR_EMAIL="test@example.invalid",
                                GIT_COMMITTER_NAME="Test", GIT_COMMITTER_EMAIL="test@example.invalid",
                                GIT_CONFIG_NOSYSTEM="1", GIT_CONFIG_GLOBAL=os.devnull)
        self.git("init", "--bare", str(self.remote))
        self.git("init", "-b", "main")
        self.git("commit", "--allow-empty", "-m", "Fixture")
        self.git("remote", "add", "origin", str(self.remote))

    def git(self, *arguments):
        return subprocess.run(["git", *arguments], cwd=self.repo, env=self.environment,
                              capture_output=True, text=True, check=True).stdout.strip()

    def release(self, version=None, target="gh-release"):
        arguments = ["make", "-f", str(MAKEFILE), target]
        if version is not None:
            arguments.append("VERSION=" + version)
        return subprocess.run(arguments, cwd=self.repo, env=self.environment,
                              capture_output=True, text=True)

    def test_release_pushes_an_annotated_tag_for_the_current_commit(self):
        result = self.release("1.2.3")
        self.assertEqual(0, result.returncode, result.stderr)
        self.assertEqual("tag", self.git("cat-file", "-t", "v1.2.3"))
        head = self.git("rev-parse", "HEAD")
        self.assertEqual(head, self.git("rev-parse", "v1.2.3^{}"))
        remote = self.git("ls-remote", "--tags", "origin", "refs/tags/v1.2.3^{}")
        self.assertEqual(head + "\trefs/tags/v1.2.3^{}", remote)

    def test_follow_tags_does_not_publish_another_release(self):
        self.git("config", "push.followTags", "true")
        self.git("tag", "-a", "v0.9.0", "-m", "Earlier")
        result = self.release("1.2.3")
        self.assertEqual(0, result.returncode, result.stderr)
        published = self.git("ls-remote", "--tags", "origin")
        self.assertIn("refs/tags/v1.2.3", published)
        self.assertNotIn("refs/tags/v0.9.0", published)

    def test_ci_version_validation_rejects_cmake_argument_injection(self):
        result = self.release("1.2.3", target="check-release-version")
        self.assertEqual(0, result.returncode, result.stderr)
        for version in ("1.2.3;--version;4.5.6", "1.2.3 --version 4.5.6", "256.0.0"):
            with self.subTest(version=version):
                self.assertNotEqual(0, self.release(version, target="check-release-version").returncode)
        self.assertEqual("", self.git("tag", "--list"))

    def test_make_does_not_expand_version_expressions_before_validation(self):
        self.environment["PATCH"] = "3"
        for version in ("1.2.$(PATCH)", "1.2.$(shell touch unexpected)"):
            with self.subTest(version=version):
                self.assertNotEqual(0, self.release(version).returncode)
                self.assertEqual("", self.git("tag", "--list"))
                self.assertEqual("", self.git("ls-remote", "--tags", "origin"))
        self.assertFalse((self.repo / "unexpected").exists())

    def test_invalid_versions_create_no_tags(self):
        for version in (None, "", "v1.2.3", "1.2", "1..3", "1.2.3.4", "-1.2.3",
                        "256.0.0", "0.256.0", "0.0.65536", "1.2.3\n4.5.6",
                        "$(touch unexpected)"):
            with self.subTest(version=version):
                self.assertNotEqual(0, self.release(version).returncode)
                self.assertEqual("", self.git("tag", "--list"))
                self.assertEqual("", self.git("ls-remote", "--tags", "origin"))
        self.assertFalse((self.repo / "unexpected").exists())

    def test_header_version_limits_are_accepted(self):
        result = self.release("255.255.65535")
        self.assertEqual(0, result.returncode, result.stderr)
        self.assertIn("refs/tags/v255.255.65535", self.git("ls-remote", "--tags", "origin"))

    def test_pending_changes_do_not_create_a_tag(self):
        self.git("config", "status.showUntrackedFiles", "no")
        (self.repo / "pending.txt").write_text("pending\n", encoding="utf-8")
        result = self.release("1.2.3")
        self.assertNotEqual(0, result.returncode)
        self.assertEqual("", self.git("tag", "--list"))
        self.assertEqual("", self.git("ls-remote", "--tags", "origin"))

    def test_an_existing_tag_is_not_moved(self):
        self.git("tag", "v1.2.3")
        previous = self.git("rev-parse", "v1.2.3")
        self.git("commit", "--allow-empty", "-m", "Next")
        self.assertNotEqual(0, self.release("1.2.3").returncode)
        self.assertEqual(previous, self.git("rev-parse", "v1.2.3"))
        self.assertEqual("", self.git("ls-remote", "--tags", "origin"))

    def test_push_failure_leaves_the_local_tag_for_retry(self):
        self.git("remote", "set-url", "origin", str(self.root / "missing.git"))
        result = self.release("1.2.3")
        self.assertNotEqual(0, result.returncode)
        self.assertEqual(self.git("rev-parse", "HEAD"), self.git("rev-parse", "v1.2.3^{}"))
        self.assertEqual("", self.git("--git-dir=" + str(self.remote), "tag", "--list"))


if __name__ == "__main__":
    unittest.main()
