import unittest

from release.versions import check_new, version


class ReleaseTests(unittest.TestCase):
    def setUp(self):
        self.py = {"name": "fringebpe", "version": "0.2.0"}
        self.js = {**self.py, "repository": {"url": "git+https://github.com/reybahl/fringebpe.git"}}

    def test_tag_and_manual_rehearsal(self):
        for tag in ("v0.2.0", ""):
            self.assertEqual(version(self.py, self.js, tag), "0.2.0")

    def test_mismatch_and_unsafe_versions(self):
        with self.assertRaises(ValueError):
            version(self.py, {**self.js, "version": "0.1.0"}, "v0.2.0")
        with self.assertRaises(ValueError):
            version(self.py, self.js, "v0.3.0")
        with self.assertRaises(ValueError):
            version(self.py, {**self.js, "repository": {"url": "wrong"}}, "v0.2.0")
        for bad in ("0.2", "00.2.0", "0.2.0rc1", "0.2.0-beta", "0.2.0+build", "latest"):
            with self.assertRaises(ValueError):
                version({**self.py, "version": bad}, {**self.js, "version": bad}, "v" + bad)

    def test_duplicate_partial_and_downgrade(self):
        npm = {"dist-tags": {"latest": "0.9.0"}, "versions": {"0.9.0": []}}
        pypi = {"info": {"version": "0.9.0"}, "releases": {"0.9.0": []}}
        check_new("0.10.0", npm, pypi)
        for key in (npm["versions"], pypi["releases"]):
            key["0.10.0"] = []
            with self.assertRaises(ValueError):
                check_new("0.10.0", npm, pypi)
            del key["0.10.0"]
        for candidate in ("0.9.0", "0.8.9"):
            with self.assertRaises(ValueError):
                check_new(candidate, npm, pypi)
