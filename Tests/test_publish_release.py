"""Offline tests for GitHub draft verification. No network or GitHub token required."""
from copy import deepcopy
from hashlib import sha256
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Tools"))
import publish_release as publish


class PublicationTests(unittest.TestCase):
    build = publish.WINDOWS

    def setUp(self):
        self.files = {name: name.encode() for name in self.build.archives.values()}
        self.record = "".join(f"{sha256(data).hexdigest()}  {name}\n" for name, data in self.files.items())
        self.files[self.build.receipt] = self.record.encode()
        self.assets = [{"name": name, "state": "uploaded", "id": index, "size": len(data),
                        "digest": "sha256:" + sha256(data).hexdigest()}
                       for index, (name, data) in enumerate(self.files.items(), 1)]
        self.draft = {"tag_name": self.build.tag, "draft": True, "prerelease": True,
                      "name": self.build.title, "body": self.build.notes, "assets": self.assets}
        self.env = {"GITHUB_REPOSITORY": publish.REPO, "GITHUB_SHA": "a" * 64, "GITHUB_REF": "refs/heads/main",
                    "GITHUB_EVENT_NAME": "workflow_dispatch", "RELEASE_ID": "42", "PUBLISH": "true",
                    "CHECKSUMS_SHA256": sha256(self.files[self.build.receipt]).hexdigest()}

    def exercise(self, expected_writes=0, change=None):
        commit = {"object": {"sha": self.env["GITHUB_SHA"], "type": "commit"}}
        tag = {"object": {"sha": "b" * 64, "type": "tag"}}
        results = [commit, tag, commit, self.draft, commit, tag, commit, deepcopy(self.draft),
                   dict(self.draft, draft=False)]
        if change:
            change(results)

        def download(args, stdout, **kwargs):
            index = int(args[2].split("/")[-1]) - 1
            stdout.write(self.files[self.assets[index]["name"]])

        with patch("builtins.print"), patch.object(publish, "api", side_effect=results) as api, \
                patch.object(publish.subprocess, "run", side_effect=download):
            try:
                publish.run(self.env, self.build)
            finally:
                writes = [call.args for call in api.call_args_list if "PATCH" in call.args]
                self.assertEqual(len(writes), expected_writes)
                if writes:
                    self.assertEqual(writes[0][0], "releases/42")
                    self.assertIn("draft=false", writes[0])
                    self.assertIn("prerelease=true", writes[0])
                    self.assertIn("make_latest=false", writes[0])

    def test_only_explicit_publication_writes(self):
        self.env["PUBLISH"] = "false"
        self.exercise()
        self.env["PUBLISH"] = "true"
        self.exercise(expected_writes=1)

    def test_reject_untrusted_dispatch_before_api(self):
        for field, value in (("GITHUB_REPOSITORY", "other/repo"), ("GITHUB_REF", "refs/heads/test"),
                             ("GITHUB_EVENT_NAME", "pull_request"), ("RELEASE_ID", "42/other"),
                             ("CHECKSUMS_SHA256", "abc"), ("PUBLISH", "yes")):
            with self.subTest(field=field), patch.object(publish, "api") as api:
                with self.assertRaises(publish.Refused):
                    publish.run(dict(self.env, **{field: value}), self.build)
                api.assert_not_called()

    def test_require_exact_draft_and_notes(self):
        for field, value in (("draft", False), ("prerelease", False), ("tag_name", "v1.2.3"),
                             ("body", "changed"), ("name", "changed")):
            with self.subTest(field=field), self.assertRaises(publish.Refused):
                publish.inventory(dict(self.draft, **{field: value}), self.build)

    def test_reject_extra_duplicate_missing_renamed_and_incomplete_assets(self):
        first, *rest = self.assets
        for assets in (rest, self.assets + [first], self.assets + [dict(first, name="extra.txt")],
                       [dict(first, name="../other.zip"), *rest], [dict(first, state="new"), *rest],
                       [dict(first, label="other"), *rest]):
            with self.assertRaises(publish.Refused):
                publish.inventory(dict(self.draft, assets=assets), self.build)

    def test_reject_truncated_download_and_wrong_digest(self):
        self.assets[0]["size"] += 1
        with self.assertRaisesRegex(publish.Refused, "Incomplete"):
            self.exercise()
        self.assets[0]["size"] -= 1
        self.assets[0]["digest"] = "sha256:" + "f" * 64
        with self.assertRaisesRegex(publish.Refused, "digest"):
            self.exercise()

    def test_reject_replaced_archive_even_with_updated_remote_hashes(self):
        first = self.assets[0]
        data = b"x" * first["size"]
        self.files[first["name"]] = data
        previous = first["digest"]
        first["digest"] = "sha256:" + sha256(data).hexdigest()
        with self.assertRaisesRegex(publish.Refused, "archives differ"):
            self.exercise()
        forged = self.record.replace(previous[7:], first["digest"][7:]).encode()
        self.files[self.build.receipt] = forged
        self.assets[-1]["digest"] = "sha256:" + sha256(forged).hexdigest()
        with self.assertRaisesRegex(publish.Refused, "checksum file differs"):
            self.exercise()

    def test_recheck_tag_and_draft_after_downloads(self):
        def move_tag(results):
            results[6] = {"object": {"sha": "c" * 64, "type": "commit"}}

        def replace_asset(results):
            results[7]["assets"][0]["id"] += 10

        for change in (move_tag, replace_asset):
            with self.assertRaises(publish.Refused):
                self.exercise(change=change)


class BrowserPublicationTests(PublicationTests):
    build = publish.WASM

    def test_never_publish_web_draft_as_windows(self):
        with self.assertRaises(publish.Refused):
            publish.inventory(self.draft, publish.WINDOWS)


if __name__ == "__main__":
    unittest.main()
