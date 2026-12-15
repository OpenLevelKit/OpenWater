"""Regression cases for the release gate. Fixtures contain synthetic data only."""
import io
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

TOOLS = Path(__file__).resolve().parents[1] / "Tools"
sys.path.insert(0, str(TOOLS))
import check_cooked
import package
import package_windows
import release_check as checks


def profile():
    return "\\".join(("Q:", "UsErs", "fictional-account", "SDK", "include"))


def zip_bytes(name, contents, comment=b""):
    stream = io.BytesIO()
    with zipfile.ZipFile(stream, "w", zipfile.ZIP_DEFLATED) as archive:
        archive.writestr(name, contents)
        archive.comment = comment
    return stream.getvalue()


class ReleaseTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.policy = checks.Policy(["fictional-studio"])

    def test_profile_encodings(self):
        for encoding in ("utf-8", "utf-16-le", "utf-16-be"):
            for path in (profile(), profile().replace("\\", "/"), profile().replace("\\", "\\\\")):
                with self.subTest(encoding=encoding, path_kind=path[2]):
                    with self.assertRaisesRegex(checks.Rejected, "profile path"):
                        self.policy.check(b"\x04" + path.encode(encoding), "asset.uasset")

    def test_encoded_and_relative(self):
        for path in (profile().replace("\\", "%255C"), "../" + profile()[3:],
                     "/".join(("", "home", "fictitious", "game"))):
            with self.assertRaises(checks.Rejected):
                self.policy.check(path.encode(), "report")
        with self.assertRaises(checks.Rejected):
            self.policy.check(b"person" + b"%2540" + b"private.invalid", "report")

    def test_unc_requires_real_string_boundaries(self):
        prefix = "\\" * 2
        share = prefix + "\\".join(("secret-team", "share", "file"))
        for encoding in ("ascii", "utf-16le", "utf-16be"):
            with self.assertRaisesRegex(checks.Rejected, "network"):
                self.policy.check(b"\x00" + share.encode(encoding), "report")
        split = prefix[0] + "\0" + share[1:]
        self.policy.check(split.encode(), "runtime.dll")
        self.policy.check(("\\" * 12 + "ssl" + "\\" + "record" + "\\").encode(), "runtime.dll")

    def test_stream_boundary(self):
        data = b"x" * (checks.BLOCK - 9) + profile().encode("utf-16-le")
        with self.assertRaises(checks.Rejected):
            self.policy.stream(io.BytesIO(data), "game.dll")

    def test_addresses_and_secrets(self):
        for term in ("contact" + "@" + "private.invalid", "gh" + "p_" + "x" * 36,
                     "AK" + "IA" + "A" * 16, "-".join(("S", "1", "5", "21", "123456", "222222", "123456", "1001")),
                     "DESKTOP" + "-Q12XY23"):
            for encoding in ("ascii", "utf-16le", "utf-16be"):
                with self.assertRaises(checks.Rejected):
                    self.policy.check(b"\0" + term.encode(encoding) + b"\0\0", "runtime.dll")

    def test_codeview(self):
        signature = b"MZ" + b"RSDS" + bytes(20)
        self.policy.check(signature + b"WaterLab.pdb\0", "WaterLab.exe")
        with self.assertRaisesRegex(checks.Rejected, "symbol"):
            self.policy.check(signature + b"drive" + b"/folder/WaterLab.pdb\0", "WaterLab.exe")

    def test_bundled_examples_are_narrow(self):
        contact = b"ftp" + b"@" + b"example.com"
        self.policy.check(contact, "WaterLab.exe")
        with self.assertRaises(checks.Rejected):
            self.policy.check(contact, "settings.ini")
        with self.assertRaises(checks.Rejected):
            self.policy.check(b"another-" + contact, "WaterLab.exe")
        with self.assertRaises(checks.Rejected):
            checks.Policy([contact.decode()]).check(contact, "WaterLab.exe")

    def test_public_paths_and_short_random_bytes(self):
        self.policy.check(b"../../../Engine/Content/Asset\0", "WaterLab.exe")
        self.policy.check(b"\xff" + b"k" + b"@m.xy" + b"\xa0\0", "image.png")

    def test_runtime_terms_and_host(self):
        terms = self.root / "terms"
        terms.write_text("Fictional-Studio\n", encoding="utf-8")
        with patch.dict(os.environ, OPENWATER_PRIVATE_TERMS_FILE=str(terms), COMPUTERNAME="Demo-Host-842"):
            policy = checks.Policy()
            for value in ("fictional-STUDIO", "DEMO-host-842"):
                with self.assertRaises(checks.Rejected):
                    policy.check(value.encode("utf-16be"), "WaterLab.exe")
            terms.unlink()
            with self.assertRaises(OSError):
                checks.Policy()

    def test_generated_material(self):
        for entry in ("symbols.pdb", "sub/crash.dmp", "Saved/Config.ini", "private.key",
                      "Intermediate/abc.h", ".git/config", "file.log"):
            with self.assertRaises(checks.Rejected):
                self.policy.filename(entry)

    def test_compressed_zip_members(self):
        archive = self.root / "file.zip"
        archive.write_bytes(zip_bytes("runtime.dll", b"\0" * 2048 + profile().encode()))
        with self.assertRaisesRegex(checks.Rejected, "profile"):
            checks.check_archive(archive, self.policy)
        archive.write_bytes(zip_bytes("runtime.dll", b"MZ" + bytes(2048)))
        self.assertEqual(checks.check_path(archive, self.policy), 1)

    def test_only_verified_candidates_replace_archives(self):
        source = self.root / "source"
        target = self.root / "release.zip"
        source.write_bytes(profile().encode())
        with self.assertRaises(checks.Rejected):
            package.checked_zip(target, {"sample": source})
        self.assertFalse(target.exists())
        source.write_bytes(b"public bytes")
        package.checked_zip(target, {"sample": source})
        previous = target.read_bytes()
        with zipfile.ZipFile(target) as bundle:
            self.assertEqual(bundle.read("sample"), b"public bytes")
            self.assertEqual(bundle.getinfo("sample").date_time, (1980, 1, 1, 0, 0, 0))
        source.write_bytes(profile().encode())
        with self.assertRaises(checks.Rejected):
            package.checked_zip(target, {"sample": source})
        self.assertEqual(target.read_bytes(), previous)

    def test_reject_hidden_data(self):
        archive = self.root / "file.zip"
        for bad in (zip_bytes("nested.data", zip_bytes("private", b"data")),
                    b"extra" + zip_bytes("sample", b"data"), zip_bytes("sample", b"data") + b"extra",
                    zip_bytes("../escape", b"sample"), zip_bytes("bad", b"sample", b"anything"),
                    zip_bytes("fictional-studio/report", b"hello")):
            archive.write_bytes(bad)
            with self.assertRaises(checks.Rejected):
                checks.check_archive(archive, self.policy)

    def test_duplicates(self):
        archive = self.root / "file.zip"
        with zipfile.ZipFile(archive, "w") as z:
            z.writestr("Plugin.DLL", b"first")
            z.writestr("plugin.dll", b"second")
        with self.assertRaisesRegex(checks.Rejected, "duplicate"):
            checks.check_archive(archive, self.policy)

    def test_requires_unrealpak_and_complete_pair(self):
        toc = self.root / "chunk.utoc"
        toc.write_bytes(b"container")
        with self.assertRaises(check_cooked.ContainerError):
            checks.check_path(self.root, self.policy)
        with self.assertRaisesRegex(check_cooked.ContainerError, "missing"):
            checks.check_path(self.root, self.policy, Path(sys.executable))

    def test_inventory(self):
        row = dict(Filename="../../../Demo/Asset.uasset", ChunkType="ExportBundleData")
        self.assertEqual(check_cooked.expected_files([row], self.policy, True),
                         {"demo/asset.uheader", "demo/asset.uexp"})
        chunk = dict(Filename="<ScriptObjects>", ChunkType="ScriptObjects", Size="128", CompressedSize="128")
        self.assertEqual(check_cooked.expected_files([chunk], self.policy, True), set())
        with self.assertRaises(check_cooked.ContainerError):
            check_cooked.expected_files([dict(chunk, CompressedSize="12")], self.policy, True)

    def test_must_read_each_cooked_file(self):
        pak = self.root / "sample.pak"
        pak.write_bytes(b"synthetic")
        def extract(tool, work, source, action, target):
            if action == "-List":
                (work / "listing.csv").write_text("Filename\none.bin\ntwo.bin\n", encoding="utf-8")
            else:
                target.mkdir()
                (target / "one.bin").write_bytes(payload)

        with patch.object(check_cooked, "run", extract):
            payload = profile().encode("utf-16le")
            with self.assertRaisesRegex(checks.Rejected, "profile"):
                checks.check_path(self.root, self.policy, Path(sys.executable))
            payload = b"safe"
            with self.assertRaisesRegex(check_cooked.ContainerError, "incomplete"):
                checks.check_path(self.root, self.policy, Path(sys.executable))

    def test_shipping_rejects_development_or_partial_stage(self):
        manifest = self.root / "Manifest_NonUFSFiles_Win64.txt"
        manifest.write_text("WaterLab.exe\nWaterLab/Binaries/Win64/WaterLab.exe\n", encoding="utf-8")
        with self.assertRaisesRegex(checks.Rejected, "Shipping"):
            package_windows.shipping_entries(self.root)

    def test_cli_fails_closed_without_echo(self):
        name = "do-not-print-this"
        target = self.root / (name + ".zip")
        for data in (zip_bytes(name, profile().encode()), b"broken bytes"):
            target.write_bytes(data)
            run = subprocess.run([sys.executable, TOOLS / "release_check.py", target],
                                 stdout=subprocess.PIPE, stderr=subprocess.STDOUT, check=False)
            self.assertNotEqual(run.returncode, 0)
            self.assertNotIn(name.encode(), run.stdout)
            self.assertNotIn(b"fictional-account", run.stdout)
            self.assertNotIn(str(self.root).encode(), run.stdout)


if __name__ == "__main__":
    unittest.main()
