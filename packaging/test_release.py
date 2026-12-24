import hashlib
import json
import os
from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from release import collect, packages, publish, select_tag


class ReleaseTests(unittest.TestCase):
    def test_main(self):
        main = "refs/heads/main"
        self.assertEqual(select_tag(main, "0.2.10", "0.2.9"), "mobile-v0.2.10")
        self.assertEqual(select_tag(main, "0.2.1", "0.2.1"), "")
        self.assertEqual(select_tag(main, "0.2.1", "0.2.2"), "")
        self.assertEqual(select_tag(main, "0.2.1"), "")
        self.assertEqual(select_tag("refs/pull/1/merge", "0.2.2", "0.2.1"), "")
        for invalid in ("0.2", "0.2.3-rc", "1.02.3", "1.2.3\ntag=test"):
            with self.assertRaises(ValueError):
                select_tag(main, invalid, "0.2.1")

    def test_explicit_tag(self):
        ref = "refs/tags/mobile-v0.2.2"
        self.assertEqual(select_tag(ref, "0.2.2"), "mobile-v0.2.2")
        with self.assertRaises(ValueError):
            select_tag(ref, "0.2.3")

    @patch.dict(os.environ, RELEASE_TAG="mobile-v0.2.2", GITHUB_SHA="a" * 40)
    @patch("release.subprocess.run")
    @patch("release.collect")
    @patch("release.output")
    def test_publish(self, output, collect_assets, run):
        item = {"tag_name": "v0.2.2", "draft": False, "prerelease": False, "html_url": "test"}
        args = ("owner/project", "refs/heads/main", "0.2.2")
        for prefix in ("v", "mobile-v"):
            item["tag_name"] = prefix + "0.2.2"
            output.return_value = json.dumps([[item]])
            publish(*args)
            run.assert_not_called()
            collect_assets.assert_not_called()

        with patch("release.Path.iterdir", return_value=[]):
            for other, latest in (("v0.2.1", "true"), ("mobile-v0.2.3", "false")):
                item["tag_name"] = other
                output.side_effect = [json.dumps([[item]]), ""]
                publish(*args)
                command = run.call_args.args[0]
                self.assertEqual(command[:4], ["gh", "release", "create", "mobile-v0.2.2"])
                self.assertEqual(command[command.index("--target") + 1], "a" * 40)
                self.assertIn("--latest=" + latest, command)

        output.side_effect = ["[]", "b" * 40 + "  refs/tags/mobile-v0.2.2"]
        with self.assertRaises(ValueError):
            publish(*args)

    def test_assets(self):
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            for folder, name, asset in packages("0.2.2"):
                path = root / folder / name
                path.parent.mkdir(exist_ok=True)
                path.write_text(asset)
            dest = root / "release"
            collect("0.2.2", root, dest)
            sums = (dest / "SHA256SUMS").read_text().splitlines()
            self.assertEqual(len(sums), 16)
            self.assertEqual(len(list(dest.glob("*.apk"))), 4)
            for line in sums:
                digest, name = line.split()
                self.assertEqual(hashlib.sha256((dest / name).read_bytes()).hexdigest(), digest)
            with self.assertRaises(ValueError):
                collect("0.2.3", root, root / "wrong-version")
            script = root / "rustdesk-mobile-debian-arm64" / "install.sh"
            script.write_text("different")
            with self.assertRaises(ValueError):
                collect("0.2.2", root, root / "mismatch")


if __name__ == "__main__":
    unittest.main()
