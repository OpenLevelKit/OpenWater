"""Offline checks for the WaterLab browser gate. No SDK or GPU required."""
import json
from pathlib import Path
import re
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Tools"))
import check_wasm as browser
import package_wasm as web
from package import match_inputs
from release_check import Rejected


class BrowserTests(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        self.stage = self.root / "Wasm"
        self.stage.mkdir()

    def test_release_command_checks_the_control_before_the_browser(self):
        args = ["package_wasm.py", "record", "--stage", "Shipping", "--reference", "Control",
                "--engine", "EngineRoot", "--folder", str(self.root / "new"), "--sdk", "SDK"]
        with patch.object(sys, "argv", args), patch.object(web, "OUT", self.root), \
                patch.object(web, "check_stage"), patch.object(web, "cooked_chunks", side_effect=[1, 2]) as chunks, \
                patch.object(web, "compare", side_effect=Rejected("changed asset")) as compare, \
                patch.object(web, "exercise") as browser_check:
            with self.assertRaisesRegex(Rejected, "changed asset"):
                web.main()
            self.assertEqual([args[0][0] for args in chunks.call_args_list], [Path("Control"), Path("Shipping")])
            compare.assert_called_once_with(1, 2)
            browser_check.assert_not_called()

    def test_host_verification_uses_identified_client_and_checks_all_hashes(self):
        script = self.root / "Engine/Platforms/Wasm/Build/Tools/deploy/webdoctor.py"
        script.parent.mkdir(parents=True)
        script.touch()
        opener, doctor = Mock(), Mock()
        url = "https://example.org/demo/"
        args = ["check_wasm.py", "--engine", str(self.root), "--host-only", "--url", url]
        with patch.object(browser.runpy, "run_path", return_value={"OPENER": opener, "doctor": doctor}) as load:
            doctor.return_value = {"pass": True, "checks": [{"check": "body", "pass": True}]}
            with patch.object(sys, "argv", args), patch("builtins.print"):
                self.assertEqual(browser.main(), 0)
            load.assert_called_once_with(str(script))
            doctor.assert_called_once_with(url, hash_containers=True)
            self.assertIn("OpenWater-WaterLab", dict(opener.addheaders)["User-Agent"])
            doctor.return_value = {"pass": False, "checks": [{"check": "body", "pass": False}]}
            with patch("builtins.print"), self.assertRaisesRegex(browser.Failed, "verification failed"):
                browser.check_host(self.root, url)

    def test_shell_matches_scene_matrix(self):
        source = (web.ROOT / web.WEB / "waterlab.js").read_text(encoding="utf-8")
        cases = re.findall(r"^    \['([a-z]+)', \['", source, re.M)
        self.assertCountEqual(cases, browser.SCENES)
        self.assertEqual(len(cases), 17)
        for i, scene in enumerate(browser.LAB):
            self.assertRegex(source, fr"'{scene}', \[.*'-WaterScene={i}'")
        self.assertIn("QueryArgs=Off", (web.ROOT / "Platforms/Wasm/Config/WasmEngine.ini").read_text())

    def test_nonfinite_wrong_preset_and_drift(self):
        with self.assertRaises(browser.Failed):
            browser.sample("WATERLAB scene=Lab time=NaN")
        state = browser.sample("WATERLAB scene=Lab litres=1000 removed=0 error=0.01 preset=1")
        browser.validate("drain", state)
        with self.assertRaises(browser.Failed):
            browser.validate("sink", state)
        with self.assertRaises(browser.Failed):
            browser.validate("drain", dict(state, error=1))

    def test_module_rejects_custom_sections_and_invalid_lengths(self):
        path = self.stage / "game.wasm"
        program = b"\0asm\x01\0\0\0" + b"".join(bytes([i, 1, 0]) for i in (1, 3, 7, 10))
        path.write_bytes(program)
        web.check_module(path)
        for bad in (b"", program[:-1], program + b"\0\x06\x04name!",
                    program + b"\x0b\x80", program + b"\x0b\x80\x80\x80\x80\x10", program + b"\x07\x01x"):
            path.write_bytes(bad)
            with self.assertRaises(Rejected):
                web.check_module(path)

    def test_no_symbols_extra_files_or_unexpected_compressed_sidecars(self):
        for name in web.RAW:
            p = self.stage / name
            p.parent.mkdir(exist_ok=True, parents=True)
            p.write_bytes(b"x")
        web.inventory(self.stage)
        for bad in ("game.symbols", "sw.js.br", "other.txt", "extra.js.map"):
            p = self.stage / bad
            p.write_bytes(b"x")
            with self.assertRaises(Rejected):
                web.inventory(self.stage)
            p.unlink()
        (self.stage / "sw.js").write_bytes(b"x" * 1024)
        with self.assertRaises(Rejected):
            web.inventory(self.stage)

    def test_stale_cache_and_unexpected_urls(self):
        for name in ("wasm-cache.json", "wasm-manifest.json"):
            (self.stage / name).write_text(json.dumps([{"url": "elsewhere"}]))
        with self.assertRaises(Rejected):
            web.check_manifests(dict(web.files(self.stage)))

    def test_untrimmed_control_guards_every_asset_and_shader(self):
        rules = (web.ROOT / "Platforms/Wasm/Config/WasmPakFileRules.ini").read_text()
        excluded = {line: {"Filename": line.split('"')[1].replace(".../", "../../../").replace(".*", ".uasset")}
                    for line in rules.splitlines() if line.startswith("+Files=")}
        self.assertEqual(len(excluded), 10)
        water = {"Filename": "../../../WaterLab/Content/water.uasset", "Hash": "a",
                 "Size": 1024, "ChunkType": "ExportBundleData"}
        shader = dict(water, Filename="<anonymous>", ChunkType="ShaderCode")
        full = dict(excluded, game=water, shader=shader)
        web.compare(full, {"game": water, "shader": shader})
        for bad in ({"game": water}, {"shader": shader}, {"game": dict(water, Hash="b"), "shader": shader},
                    {"game": water, "shader": dict(shader, Size=100)}, dict(full, unexpected=water)):
            with self.assertRaises(Rejected):
                web.compare(full, bad)

    def test_independent_checksum_and_two_files_only(self):
        candidate = self.stage / web.ARCHIVE
        pin = self.root / web.WASM_RECEIPT
        receipt = self.stage / web.WASM_RECEIPT
        candidate.write_bytes(b"reviewed")
        pin.write_bytes(web.checksum_record({"wasm": web.file_hash(candidate)}, web.WASM_ARCHIVES))
        receipt.write_bytes(pin.read_bytes())
        web.check_record(self.stage, pin)
        with self.assertRaises(Rejected):
            web.check_record(self.stage, receipt)
        candidate.write_bytes(b"replaced")
        receipt.write_bytes(web.checksum_record({"wasm": web.file_hash(candidate)}, web.WASM_ARCHIVES))
        with self.assertRaises(Rejected):
            web.check_record(self.stage, pin)
        candidate.write_bytes(b"reviewed")
        receipt.write_bytes(pin.read_bytes())
        (self.stage / "raw").mkdir()
        with self.assertRaises(Rejected):
            web.check_record(self.stage, pin)

    def test_archive_matches_tested_bytes(self):
        source = self.root / "asset"
        source.write_bytes(b"ok")
        path = self.root / "test.zip"
        with zipfile.ZipFile(path, "w") as bundle:
            bundle.write(source, "asset")
        match_inputs(path, {"asset": source})
        source.write_bytes(b"changed")
        with self.assertRaises(Rejected):
            match_inputs(path, {"asset": source})


if __name__ == "__main__":
    unittest.main()
