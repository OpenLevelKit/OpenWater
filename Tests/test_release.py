"""Regression cases for the release gate. Fixtures contain synthetic data only."""
import io
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

TOOLS = Path(__file__).resolve().parents[1] / "Tools"
sys.path.insert(0, str(TOOLS))
import check_build_paths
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
    def test_source_links_skip_fenced_lambdas(self):
        page = """[Rain](Rain.md)
```cpp
    auto deposit = [&Water](float DepthMm){ return Water.AddRainfall(DepthMm); };
```
![Shot](cloud.webp)
  ~~~~cpp
[&](int A)
~~~
[&](int B)
  ~~~~~
[Another](../README.md#rain) and [Missing](missing.md)
"""
        self.assertEqual(list(package.markdown_links(page)),
                         ["Rain.md", "cloud.webp", "../README.md#rain", "missing.md"])

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.policy = checks.Policy(["fictional-studio"])

    def test_wasm_runtime_literals_only(self):
        script = "WaterLab/Binaries/Wasm/WaterLab-Wasm-Shipping.js"
        home = (b'USER:"web_user",LOGNAME:"web_user",PATH:"/",PWD:"/",HOME:"/home'
                b'/web_user",LANG:lang,_:getExecutableName()')
        self.policy.check(home, script)
        for data, name in ((home, "app.js"), (home.replace(b'web_user",LANG', b'web_user/x",LANG'), script),
                           (home + profile().encode(), script)):
            with self.assertRaisesRegex(checks.Rejected, "profile path"):
                self.policy.check(data, name)

        package = "WaterLab/Content/Paks/WaterLab-Wasm.pak"
        prefix = b"ConfigPathPrefix=" + b"\\\\" + b"epicgames.net\\root\\Home" b"\r\n"
        self.policy.check(prefix, package)
        contact = b"support" + b"@" + b"quixel.com"
        self.policy.check(contact, package)
        with self.assertRaisesRegex(checks.Rejected, "email address"):
            self.policy.check(contact.replace(b"support", b"someone"), package)
        for data, name in ((prefix, "unrelated.pak"), (prefix.replace(b"Home", b"private"), package),
                           (prefix.replace(b"ConfigPathPrefix", b"OtherKey"), package),
                           (prefix.replace(b"epicgames.net", b"test.example"), package)):
            with self.assertRaisesRegex(checks.Rejected, "network share"):
                self.policy.check(data, name)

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

    def test_network_share_at_end_of_string(self):
        for host in ("private-host", "server"):
            path = "\\" * 2 + host + "\\share"
            for encoding in ("utf-8", "utf-16le", "utf-16be"):
                for end in ("", "\0", '"'):
                    with self.assertRaisesRegex(checks.Rejected, "network"):
                        self.policy.check((path + end).encode(encoding), "setup.ini")
        self.policy.check(("\\" * 2 + "server" + "\\share").encode(), "WaterLab.exe")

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

    def test_windows_resources_required_even_in_a_zip(self):
        archive = self.root / "sample.zip"
        archive.write_bytes(zip_bytes("WaterLab/WaterLab.exe", b"MZ" + bytes(512)))
        with self.assertRaisesRegex(checks.Rejected, "Windows"):
            checks.check_path(archive, self.policy)
        with patch.object(checks, "check_windows") as verify:
            verify.side_effect = lambda paths, tool: self.assertEqual([p.name for p in paths], ["WaterLab.exe"])
            self.assertEqual(checks.check_path(archive, self.policy), 1)
            verify.assert_called_once()

    def test_project_binary_drive_paths(self):
        binary = self.root / "UnrealEditor-OpenWater.dll"
        for encoding in ("utf-8", "utf-16le", "utf-16be"):
            for folder in ("P:/UE/Engine", "Y:/WaterLab/Source", "Q:/Program Files (x86)/Windows Kits/10"):
                binary.write_bytes(b"\x02" + folder.replace("/", "\\").encode(encoding) + bytes(2))
                self.assertTrue(check_build_paths.reviewed_paths(binary))
            for path in ("Z:/PrivateTeam/Build/Water.cpp", "Q:/Program Files (x86)/Windows Kits/10/Personal"):
                binary.write_bytes(b"\x02" + path.encode(encoding) + bytes(2))
                with self.assertRaisesRegex(checks.Rejected, "absolute build path"):
                    checks.check_path(binary, self.policy)

    def test_stock_paths_must_match_the_entire_string(self):
        tool = self.root / "UnrealPak.exe"
        reference = self.root / "UnrealGame-Win64-Shipping.exe"
        binary = self.root / "WaterLab-Win64-Shipping.exe"
        base = b"Z:/EngineBuild/Source/Frame.cpp"
        reference.write_bytes(base)
        binary.write_bytes(b"\0" * (checks.BLOCK - 12) + base)
        self.assertTrue(check_build_paths.reviewed_paths(binary, tool))
        self.assertFalse(check_build_paths.reviewed_paths(binary))
        binary.write_bytes(base + b"\0Z:/EngineBuild/Private/Frame.cpp")
        self.assertFalse(check_build_paths.reviewed_paths(binary, tool))
        reference.unlink()
        self.assertFalse(check_build_paths.reviewed_paths(binary, tool))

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

    def test_labeled_account_and_non_ascii_terms(self):
        with patch.dict(os.environ, USERNAME="River"):
            policy = checks.Policy()
            policy.check(b"River and ocean water", "sample.txt")
            for value in ('"UserName": "River"', "Owner=river", "Author = RIVER"):
                with self.assertRaisesRegex(checks.Rejected, "account"):
                    policy.check(value.encode("utf-16le"), "asset.bin")
        policy = checks.Policy(["Fictif-\u00c9tude"])
        for encoding in ("utf-8", "utf-16le", "utf-16be"):
            with self.assertRaisesRegex(checks.Rejected, "local identifier"):
                policy.check("FICTIF-\u00c9TUDE".encode(encoding), "asset.bin")

    def test_media_creator_and_location_metadata(self):
        for ext, tag in (("png", b"zTXt"), ("png", b"eXIf"), ("jpg", b"\xff\xe1Exif"),
                         ("jpg", b"\xff\xfe\x00\x0acaption!"), ("webp", b"XMP "), ("mp4", b"\xa9xyz")):
            with self.assertRaises(checks.Rejected):
                self.policy.check(tag, "preview." + ext)
        self.policy.check(b"\xff\xfe\x00\x0bLavc60.0\0", "preview.jpg")

    def test_stock_ui_images_must_match_the_engine_and_still_obey_local_terms(self):
        tool = self.root / "Engine/Binaries/Win64/UnrealPak.exe"
        name = "Engine/Content/Slate/Button.png"
        stock = self.root / name
        stock.parent.mkdir(parents=True)
        image = self.root / "button.png"
        stock.write_bytes(b"tEXt-engine")
        image.write_bytes(stock.read_bytes())
        self.assertTrue(check_cooked.matches_slate_image(tool, name, image))
        self.policy.stream(io.BytesIO(image.read_bytes()), name, stock_image=True)
        image.write_bytes(b"tEXt-altered")
        self.assertFalse(check_cooked.matches_slate_image(tool, name, image))
        with self.assertRaisesRegex(checks.Rejected, "local identifier"):
            self.policy.stream(io.BytesIO(b"tEXt-fictional-studio"), name, stock_image=True)

    def test_scratch_source_files_stay_local(self):
        with patch.object(package, "ROOT", self.root):
            package.check_tracked([Path("public.py")])
            (self.root / ".git").mkdir()
            with patch.object(subprocess, "check_output", return_value=b"public.py\0"):
                package.check_tracked([Path("public.py")])
                with self.assertRaisesRegex(checks.Rejected, "untracked"):
                    package.check_tracked([Path("public.py"), Path("scratch.py")])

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

    def test_local_zip_metadata_cannot_hide_behind_clean_index(self):
        archive = self.root / "sample.zip"
        data = bytearray(zip_bytes("sample", b"visible"))
        hidden = profile().encode()
        extra = struct.pack("<HH", 0xCAFE, len(hidden)) + hidden
        index = data.index(b"PK\x01\x02")
        struct.pack_into("<H", data, 28, len(extra))
        struct.pack_into("<I", data, len(data)-6, index + len(extra))
        offset = 30 + len("sample")
        data[offset:offset] = extra
        archive.write_bytes(data)
        with zipfile.ZipFile(archive) as bundle:
            self.assertEqual(bundle.getinfo("sample").extra, b"")
            self.assertEqual(bundle.read("sample"), b"visible")
        with self.assertRaisesRegex(checks.Rejected, "local ZIP header"):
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
        extra = {*package_windows.SHIPPING_LOOSE, "studio-notes.txt"}
        manifest.write_text("\n".join(extra), encoding="utf-8")
        with self.assertRaisesRegex(checks.Rejected, "manifest"):
            package_windows.shipping_entries(self.root)

    def test_shipping_keeps_vendor_notices_and_adds_reviewed_runtime_terms(self):
        manifest = self.root / "Manifest_NonUFSFiles_Win64.txt"
        manifest.write_text("\n".join(package_windows.SHIPPING_LOOSE), encoding="utf-8")
        (self.root / "Manifest_UFSFiles_Win64.txt").touch()
        for name in package_windows.SHIPPING_LOOSE:
            path = self.root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.touch()
        paks = self.root / "WaterLab/Content/Paks"
        paks.mkdir(parents=True)
        for name in ("WaterLab-Windows.pak", "WaterLab-Windows.utoc", "WaterLab-Windows.ucas",
                     "global.utoc", "global.ucas"):
            (paks / name).touch()
        (self.root / "OpenWater-LICENSE.txt").write_bytes((package.ROOT / "LICENSE").read_bytes())
        entries = package_windows.shipping_entries(self.root)
        self.assertEqual(entries["WaterLab/NOTICES.txt"], self.root / "NOTICES.txt")
        self.assertEqual(entries["WaterLab/WaterLab-Terms.txt"], package.ROOT / "Docs/WaterLab-Terms.txt")
        (self.root / "WaterLab-Terms.txt").touch()
        with self.assertRaisesRegex(checks.Rejected, "Shipping stage"):
            package_windows.shipping_entries(self.root)

    def test_missing_changed_and_rehashed_candidates(self):
        paths = [self.root / name for name in package.ARCHIVES.values()]
        receipt = self.root / f"OpenWater-{package.VERSION}-SHA256.txt"

        def record_hashes():
            receipt.write_bytes("".join(f"{package_windows.file_hash(p)}  {p.name}\n" for p in paths).encode())

        with self.assertRaisesRegex(checks.Rejected, "missing"):
            package_windows.verify_release(self.root, None)
        for p in paths:
            p.write_bytes(zip_bytes("sample", b"clean"))
        record_hashes()
        paths[0].write_bytes(zip_bytes("changed", b"different bytes"))
        before = receipt.read_bytes()
        with self.assertRaisesRegex(checks.Rejected, "mismatched"):
            package_windows.verify_release(self.root, None)
        self.assertEqual(receipt.read_bytes(), before)
        paths[0].write_bytes(zip_bytes("sample", profile().encode()))
        record_hashes()
        # Even matching local and copied hashes cannot override the privacy scan.
        with patch.object(package_windows, "OUT", self.root):
            with self.assertRaisesRegex(checks.Rejected, "profile"):
                package_windows.verify_release(self.root, None)

    def test_reject_stale_source_even_if_privacy_check_passes(self):
        source = self.root / "readme"
        source.write_bytes(b"current")
        archive = self.root / "file.zip"
        archive.write_bytes(zip_bytes("readme", b"old clean bytes"))
        self.assertEqual(checks.check_path(archive, self.policy), 1)
        with self.assertRaisesRegex(checks.Rejected, "differs"):
            package_windows.match_inputs(archive, {"readme": source})

    def test_only_the_checked_release_set_can_be_published(self):
        paths = {k: self.root / name for k, name in package.ARCHIVES.items()}
        for kind, p in paths.items():
            p.write_bytes(zip_bytes("sample", kind.encode()))
        hashes = {k: package_windows.file_hash(p) for k, p in paths.items()}
        receipt = "".join(f"{hashes[k]}  {p.name}\n" for k, p in paths.items()).encode()
        (self.root / "private.log").write_bytes(b"local")
        folder = self.root / package_windows.RELEASE
        with patch.object(package_windows, "OUT", self.root):
            package_windows.stage_release(self.root, paths, hashes, receipt)
            self.assertEqual(len(list(folder.iterdir())), 5)
            package_windows.verify_release(folder, None)
            extra = folder / "private.pdb"
            extra.write_bytes(b"local")
            with self.assertRaisesRegex(checks.Rejected, "unexpected"):
                package_windows.verify_release(folder, None)
            with self.assertRaisesRegex(checks.Rejected, "unexpected"):
                package_windows.stage_release(self.root, paths, hashes, receipt)
            extra.unlink()
            target = folder / paths["editor"].name
            target.write_bytes(zip_bytes("sample", b"different clean DLL"))
            (folder / package_windows.RECEIPT).write_bytes(receipt.replace(
                hashes["editor"].encode(), package_windows.file_hash(target).encode()))
            with patch.object(package_windows, "check_archive") as scan:
                with self.assertRaisesRegex(checks.Rejected, "local validation"):
                    package_windows.verify_release(folder, None)
                scan.assert_not_called()

    def test_editor_check_survives_cleanup_and_is_bound_to_this_run(self):
        run = "20260101T000000.000001Z"
        report = self.root / "validation" / run
        report.mkdir(parents=True)
        plugin = self.root / package.ARCHIVES["plugin"]
        editor = self.root / package.ARCHIVES["editor"]
        plugin.write_bytes(zip_bytes("source", b"public"))
        editor.write_bytes(zip_bytes("OpenWater/module.dll", b"tested"))
        hashes = {"plugin": package_windows.file_hash(plugin), "editor": package_windows.file_hash(editor)}
        (self.root / "plugin-check-999999").mkdir()
        with patch.dict(os.environ, OPENWATER_VALIDATION_RUN=run), patch.object(package_windows, "OUT", self.root):
            with self.assertRaisesRegex(checks.Rejected, "missing"):
                package_windows.require_tested_editor(hashes)
            with tempfile.TemporaryDirectory(dir=self.root) as tmp:
                work = Path(tmp)
                source = work / "source"
                source.write_bytes(b"public")
                compiled = work / "module.dll"
                compiled.write_bytes(b"tested")
                loaded = work / "Trial/Plugins/OpenWater/module.dll"
                loaded.parent.mkdir(parents=True)
                with patch.object(package_windows, "manifest", return_value=[]), \
                        patch.object(package_windows, "source_entries", return_value={"source": source}), \
                        patch.object(package_windows, "editor_entries", return_value={"OpenWater/module.dll": compiled}):
                    loaded.write_bytes(b"wrong file")
                    with self.assertRaisesRegex(checks.Rejected, "differs"):
                        package_windows.confirm_editor(work)
                    self.assertFalse(package_windows.editor_receipt().exists())
                    loaded.write_bytes(b"tested")
                    package_windows.confirm_editor(work)
            self.assertFalse(work.exists())
            self.assertEqual(package_windows.editor_receipt().parent, report)
            package_windows.require_tested_editor(hashes)
            for kind in ("plugin", "editor"):
                with self.assertRaisesRegex(checks.Rejected, "mismatched"):
                    package_windows.require_tested_editor({**hashes, kind: "0" * 64})
            other = "20260101T000000.000002Z"
            (report.parent / other).mkdir()
            with patch.dict(os.environ, OPENWATER_VALIDATION_RUN=other):
                with self.assertRaisesRegex(checks.Rejected, "missing"):
                    package_windows.require_tested_editor(hashes)
            with patch.dict(os.environ, OPENWATER_VALIDATION_RUN="../release-example"):
                with self.assertRaisesRegex(checks.Rejected, "invalid"):
                    package_windows.editor_receipt()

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
