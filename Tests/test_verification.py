"""Exercise verification cleanup with disposable workspaces and synthetic releases."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest


@unittest.skipUnless(sys.platform == "win32", "Windows build helper")
class VerificationTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory(prefix="verification test ")
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        tools = self.root / "Tools"
        tools.mkdir()
        shutil.copyfile(Path(__file__).resolve().parents[1] / "Tools/verification.ps1", tools / "verification.ps1")
        self.build = self.root / "build"
        self.release = self.build / "release-example"
        self.release.mkdir(parents=True)
        self.keep = {}
        for relative in ("release-example/OpenWater-plugin.zip", "release-example/OpenWater-source.zip",
                         "release-example/OpenWater-Win64-Editor.zip", "release-example/WaterLab-Shipping.zip",
                         "release-example/OpenWater-SHA256.txt", "OpenWater-SHA256.txt",
                         "plugin-check-123/old.dll", "shipping-check-123/Saved/test.png",
                         "verify-0123456789abcdef0123456789abcdef/work/other.pdb", "other.txt"):
            path = self.build / relative
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(relative.encode())
            self.keep[path] = (path.read_bytes(), path.stat().st_mtime_ns)
        self.before = set(self.build.iterdir())

    def powershell(self, body, *, rejected=False, shell=None):
        script = "$ErrorActionPreference='Stop'\n. ./Tools/verification.ps1\n" + body
        result = subprocess.run([shell or shutil.which("pwsh.exe") or "powershell.exe",
                                 "-NoProfile", "-NonInteractive", "-Command", script],
                                cwd=self.root, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=60)
        self.assertEqual(result.returncode != 0, rejected, result.stdout[-700:])
        for path, expected in self.keep.items():
            self.assertEqual((path.read_bytes(), path.stat().st_mtime_ns), expected)
        return result.stdout

    def test_success_failure_and_overlapping_runs(self):
        for shell in dict.fromkeys(("powershell.exe", shutil.which("pwsh.exe") or "powershell.exe")):
            result = self.powershell(r"""
Invoke-WaterLabVerification -Purpose Plugin -Command {
    param($Outer)
    New-Item -ItemType Directory -Path "$Outer/Packaged/Binaries" | Out-Null
    [IO.File]::WriteAllText("$Outer/Packaged/Binaries/check.pdb","build")
    Invoke-WaterLabVerification -Purpose Shipping -Command {
        param($Inner)
        if ($Inner -eq $Outer) { throw 'Shared workspace' }
        New-Item -ItemType Directory -Path "$Inner/Saved" | Out-Null
        [IO.File]::WriteAllText("$Inner/Saved/Creek.png","capture")
    }
    if (![IO.File]::Exists("$Outer/Packaged/Binaries/check.pdb")) { throw 'Lost active build' }
}
try {
    Invoke-WaterLabVerification {
        param($Work)
        New-Item -ItemType Directory -Path "$Work/neutral/WaterLab/Intermediate" | Out-Null
        [IO.File]::WriteAllText("$Work/neutral/WaterLab/Intermediate/test.obj","partial")
        throw 'Simulated build failure'
    }
    throw 'Lost failure'
} catch {
    if ($_.Exception.Message -ne 'Simulated build failure') { throw }
}
Write-Output 'Both paths passed'
""", shell=shell)
            self.assertIn(b"Both paths passed", result)
            self.assertEqual(set(self.build.iterdir()), self.before)

    def test_browser_work_separate_from_release_and_build(self):
        self.powershell(r"""
$env:TMP=$PWD.Path
$env:TEMP=$PWD.Path
Invoke-WaterLabVerification -Purpose Wasm -Command {
    param($Work)
    New-Item -ItemType Directory -Path "$Work/Shipping/Wasm" | Out-Null
    [IO.File]::WriteAllText("$Work/Shipping/Wasm/game.wasm","test")
    New-Item -ItemType Directory -Path "$Work/Control/Wasm" | Out-Null
    [IO.File]::WriteAllText("$Work/Control/Wasm/chunks","original")
}
""")
        self.assertEqual(list((self.root / "OpenWaterWasmBuilds").iterdir()), [])
        self.assertEqual(set(self.build.iterdir()), self.before)

    def test_preserve_release_artifacts_and_unexpected_entries_before_removing_anything(self):
        for relative in ("release-canary/keep.txt", "backup/OpenWater-Win64-Editor.zip",
                         "backup/OpenWater-SHA256.txt", "../unexpected.txt"):
            with self.subTest(relative=relative):
                before = set(self.build.iterdir())
                self.powershell(r"""
Invoke-WaterLabVerification {
    param($Work)
    [IO.File]::WriteAllText("$Work/first.obj","first")
    $Keep=Join-Path $Work 'PLACEHOLDER'
    [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($Keep)) | Out-Null
    [IO.File]::WriteAllText($Keep,"protected")
}
""".replace("PLACEHOLDER", relative), rejected=True)
                run, = set(self.build.iterdir()) - before
                self.assertEqual((run / "work" / relative).read_bytes(), b"protected")
                self.assertEqual((run / "work/first.obj").read_bytes(), b"first")

    def test_unrecognized_plugin_output_is_never_swept(self):
        self.powershell(r"""
Invoke-WaterLabVerification -Purpose Plugin -Command {
    param($Work)
    [IO.File]::WriteAllText("$Work/personal.txt","unrelated")
}
""", rejected=True)
        run, = set(self.build.iterdir()) - self.before
        self.assertEqual((run / "work/personal.txt").read_bytes(), b"unrelated")

    def test_replaced_workspace_is_not_owned(self):
        # Windows may prevent the rename while the marker is locked. Otherwise
        # the directory now occupying the old path must survive cleanup.
        result = self.powershell(r"""
try {
    Invoke-WaterLabVerification {
        param($Work)
        $Root=(Get-Item -LiteralPath .).FullName
        if (![IO.Path]::GetFullPath($Work).StartsWith("$Root\build\verify-")) { throw 'Unexpected test path' }
        try { [IO.Directory]::Move($Work,"$Root\original") }
        catch [IO.IOException] { Write-Output 'Rename blocked'; return }
        New-Item -ItemType Directory -Path $Work | Out-Null
        [IO.File]::WriteAllText("$Work/other.obj","unrelated")
    }
} catch {
    if (!(Test-Path -LiteralPath './original/.owner')) { throw }
}
""")
        if b"Rename blocked" in result:
            self.assertEqual(set(self.build.iterdir()), self.before)
        else:
            run, = set(self.build.iterdir()) - self.before
            self.assertEqual((run / "work/other.obj").read_bytes(), b"unrelated")

    def test_failed_build_keeps_only_the_diagnostic(self):
        output = self.powershell(r"""
Invoke-WaterLabVerification -Purpose Plugin -Command {
    param($Work)
    New-Item -ItemType Directory -Path "$Work/Packaged" | Out-Null
    [IO.File]::WriteAllText("$Work/Packaged/module.dll","partial")
    [IO.File]::WriteAllText("$Work/build.log","synthetic diagnostic")
    throw 'Simulated UAT failure'
}
""", rejected=True)
        self.assertNotIn(b"synthetic diagnostic", output)
        log, = set(self.build.iterdir()) - self.before
        self.assertTrue(log.name.endswith("-build.log"))
        self.assertEqual(log.read_bytes(), b"synthetic diagnostic")

    def test_timed_out_launch_may_still_be_writing(self):
        output = self.powershell(r"""
Invoke-WaterLabVerification -Purpose Shipping -Command {
    param($Work)
    [IO.Directory]::CreateDirectory("$Work/Saved") | Out-Null
    [IO.File]::WriteAllText("$Work/Saved/active.tmp","busy")
    throw [TimeoutException]::new('Capture timeout')
}
""", rejected=True)
        run, = set(self.build.iterdir()) - self.before
        self.assertIn(run.name.encode(), output)
        self.assertIn(b"Capture timeout", output)
        self.assertEqual((run / "work/Saved/active.tmp").read_bytes(), b"busy")

    def test_redirected_build_root_never_runs_the_command(self):
        checkout = self.root / "other"
        (checkout / "Tools").mkdir(parents=True)
        shutil.copyfile(self.root / "Tools/verification.ps1", checkout / "Tools/verification.ps1")
        before = set(self.release.iterdir())
        self.powershell(r"""
New-Item -ItemType Junction -Path 'other/build' -Target (Get-Item -LiteralPath 'build/release-example').FullName | Out-Null
. ./other/Tools/verification.ps1
Invoke-WaterLabVerification { [IO.File]::WriteAllText("$PWD/ran.txt","unexpected") }
""", rejected=True)
        self.assertFalse((self.root / "ran.txt").exists())
        self.assertEqual(set(self.release.iterdir()), before)
        (checkout / "build").rmdir()

    def test_stops_before_following_a_junction_or_deleting_a_hard_link(self):
        for link, destination in (("Junction", "build/release-example"), ("HardLink", "build/other.txt")):
            with self.subTest(link=link):
                before = set(self.build.iterdir())
                self.powershell(r"""
Invoke-WaterLabVerification {
    param($Work)
    [IO.File]::WriteAllText("$Work/first.obj","first")
    New-Item -ItemType LINK_TYPE -Path "$Work/linked" -Target (Get-Item -LiteralPath 'DEST').FullName | Out-Null
}
""".replace("LINK_TYPE", link).replace("DEST", destination), rejected=True)
                run, = set(self.build.iterdir()) - before
                self.assertEqual((run / "work/first.obj").read_bytes(), b"first")
                self.assertTrue(os.path.samefile(run / "work/linked", self.root / destination))
                if link == "Junction":
                    (run / "work/linked").rmdir()


if __name__ == "__main__":
    unittest.main()
