# Check a Windows release

For the separate two-file WebAssembly release, use the [browser build and verification steps](Web.md#build-and-verify).

Run this on the Windows build machine from the project root. Close WaterLab first. Install UE 5.9 with the Python editor plugin, MSVC, Python 3.10+, PowerShell and FFmpeg. The scene checks need a D3D12 SM6 GPU. Set `UE_59_ROOT` to the directory containing `Engine` if `Tools/engine.ps1` cannot find the installation.

```powershell
python Tools/validate.py --suite portable engine distribution
if ($LASTEXITCODE) { throw 'Fix the failed check and rebuild.' }
./Tools/verify_release.ps1
```

The [suite runner](Automation.md) stops on failure. The last distribution step records SHA-256 checksums only after all selected steps pass. Run `./Tools/verify_release.ps1` again immediately before publishing. These commands keep everything local. They create no tag or release and upload nothing.

## Files to review

Use **only** the five files in `build/release-<version>/`. The runtime descriptor supplies the version. Review [licensing](Licensing.md) and [asset credits](ThirdParty.md) before choosing which downloads to offer.

| File | Contents |
| --- | --- |
| `OpenWater-<version>-plugin.zip` | Drop-in runtime plugin source, materials, shaders and MIT license |
| `OpenWater-<version>-source.zip` | Project source, both plugins, WaterLab, tests and documentation |
| `OpenWater-<version>-Win64-Editor.zip` | Runtime plugin with a prebuilt editor DLL and module receipt for the tested UE installation |
| `WaterLab-<version>-Win64-Shipping.zip` | Standalone Shipping demo, cooked data, runtime dependencies and notices |
| `OpenWater-<version>-SHA256.txt` | Hash of each complete ZIP |

Keep the separate checksum file in `build/` for comparison. To check a copy, run `./Tools/verify_release.ps1 -Folder <copied-folder>` on the original machine. The checker requires an exact file set, compares both checksum files against the ZIPs and scans the archives again. Changes to both a copied ZIP and its checksum still fail against the local record. Checksums detect changes while that record is trusted. They do not authenticate a publisher.

If a check fails, keep the files local. Inspect the reason, correct the input or build configuration and repeat validation. An old folder can survive a failed run. Never regenerate a checksum to clear a mismatch. The runner uses `-Record` internally after the builds and tests. Avoid `--skip-build` for a release.

## Publish a Windows prerelease

The [downloads](https://github.com/OpenLevelKit/OpenWater/releases) include the runtime plugin for the matching UE 5.9.0 editor and the standalone WaterLab demo. The demo ZIP keeps the engine notices and includes `WaterLab-Terms.txt` beside the launcher. The full source ZIP also includes OpenWater Agents.

1. Review the tracked release notes, licensing, source revision and captures. Finish the local checks above. With approval to publish, push the tested commit to `main` and its matching `v<version>` tag. Wait for both solver runs to pass.
2. Run `./Tools/verify_release.ps1` immediately before uploading. Create a **draft prerelease** for the existing tag with the title `OpenWater <version> for Unreal Engine 5.9`. Use `.github/windows-release.md` verbatim for the notes. Attach only the five reviewed files, with their original names and no labels. Keep the draft unpublished.
3. Compute the SHA-256 of the **independent** record on the build machine with `Get-FileHash -Algorithm SHA256 build/OpenWater-<version>-SHA256.txt`. Get the numeric draft ID with `gh api repos/OpenLevelKit/OpenWater/releases --jq '.[] | select(.draft) | [.id,.tag_name]'`. Match the ID to the tag.
4. Run [Publish Windows prerelease](https://github.com/OpenLevelKit/OpenWater/actions/workflows/windows-release.yml) on `main` with that ID and hash. Leave **Publish** off for a dry run. Review the results, then repeat with **Publish** enabled. If the draft, tag or revision changed, stop and review it again.
5. Download all five assets without signing in. Compare the hashes to the local record and verify the website links. GitHub's two automatically generated source links are separate from the four checked ZIPs.

The workflow repeats the solver and portable packaging checks with read-only access. Only the final job can publish. It checks the tag, main revision, draft notes and exact file list, downloads all five assets without executing them and reconstructs the checksum file from the downloaded bytes. Both that result and the uploaded checksum file must match the independently supplied hash. GitHub Actions never needs the private exclusion list or an Unreal installation. The local Windows suite remains essential.

## What runs automatically

- `./Tools/lab.ps1 Build` and `./Tools/lab.ps1 Build -Shipping` compile through temporary drive paths for the engine and project. Windows needs local directories that support junctions and a free drive letter from P through Y. A cleanup block removes the temporary mapping and links. The game linker uses the symbol file name alone. The checker reads the compiled executables and editor modules, including project version resources, signing status and debug paths.
- `python Tools/package.py` builds both source ZIPs from selected inputs, checks Git tracking in a checkout and sets fixed ZIP timestamps. Each archive is read back before it replaces a prior candidate. The checker inspects local headers, the ZIP index, filenames and decompressed data. It rejects unexpected metadata, ambiguous paths, nested archives, debug symbols, dumps, logs and local state.
- `./Tools/verify_plugin.ps1` builds the extracted runtime ZIP with strict includes. It packages the editor DLL and module receipt with the plugin and loads the ZIP's domain class and water material in a fresh content-only project.
- `./Tools/standalone.ps1` scans the clean Development stage before running ten scene checks. The distribution suite also checks motion. `./Tools/standalone.ps1 -Shipping` uses a separate stage, checks the loose files against the reviewed UE 5.9 inventory, assembles the game ZIP and launches a Forest Creek capture with settings kept outside the stage.
- The [cooked data checker](../Tools/check_cooked.py) scans raw pak and IoStore files and uses the matching UnrealPak to inspect extracted files against their inventories. It requires paired tables and payloads. It rejects unreadable or incomplete extraction and compressed anonymous chunks. Only known uncompressed anonymous chunk types can pass on the raw scan alone.
- The [last step](../Tools/package_windows.py) compares the source ZIPs and Shipping ZIP with their inputs. It requires the same plugin and editor ZIP hashes that passed the isolated check in this run. It rechecks all four hashes during staging. A new dependency, version resource or signing identity requires review. Keep original vendor attributions intact.

[GitHub Actions](../.github/workflows/solver.yml) runs on main pushes, pull requests, version tags starting with `v` and manual dispatch. It tests the checker and temporary path cleanup on Windows, inspects the MSVC solver executable and builds and scans the source ZIPs. Run the Windows release suite locally for actual Unreal binaries and cooked content. Hosted runners have no project engine installation or private machine-specific list.

## Temporary verification builds

The isolated plugin check and Shipping launch each create a fresh `build/verify-<id>/work` directory. Both remove their own temporary files on success or ordinary failure. A failed engine check can leave a private log beside the workspace. If a launch times out, the player may still be running, so the helper reports the folder and leaves it intact. The Shipping screenshot goes to `build/Creek/Shipping.png`. Cleanup leaves the staged game, validation reports, candidate ZIPs, verified release and separate checksum record alone. It never searches for old folders.

Before removing the isolated build, the checker compares every editor ZIP entry with the packaged plugin and the copy loaded by Unreal. It saves the plugin and editor ZIP hashes in a small `.verified` file beside the suite report, or in `build/` for a standalone check. That file stays local. Rechecking an existing release with `./Tools/verify_release.ps1` needs only the five release files and the independent checksum record.

For a one-off build, extraction or test launch, put only disposable outputs inside the directory supplied by the [verification helper](../Tools/verification.ps1). Keep the original archives outside it. For example, to check an extracted plugin from the project root, run

```powershell
. ./Tools/verification.ps1
Invoke-WaterLabVerification {
    param($Work)
    $Version=(Get-Content -Raw Plugins/OpenWater/OpenWater.uplugin | ConvertFrom-Json).VersionName
    Expand-Archive -LiteralPath "build/OpenWater-$Version-plugin.zip" -DestinationPath "$Work/plugin"
    python Tools/release_check.py "$Work/plugin"
    if ($LASTEXITCODE) { throw 'Extracted plugin check failed.' }
}
```

Wait for child processes to exit before returning. The helper checks ownership and inspects the tree before cleanup. A link, release folder, ZIP, checksum file or unexpected top-level engine output stops cleanup for review. A locked file or a forcibly terminated process can leave temporary files behind. Inspect that specific run locally. Never clear a shared directory to recover space. Run `python Tests/test_verification.py` on Windows to exercise these protections with disposable fixtures.

## Private checks and limits

Build through the project scripts. A direct IDE build can use real engine and checkout paths. The checker looks for absolute drive paths in project binaries. It recognizes the temporary mount points and standard MSVC and Windows SDK roots. For other game paths, it requires a match in the corresponding stock UnrealGame executable from the installed engine. A custom toolchain or an engine without those reference files can require review.

The scanner looks for profile and network paths, local machine and account fields, email addresses, Windows account identifiers, selected credential formats and common creator or location tags in media. It handles narrow and wide strings. Known public engine credits and example addresses have narrow exceptions. Stock Slate PNG metadata is accepted only for byte-identical copies from the matching engine. Those files still undergo the private string checks.

Put any additional sensitive names, domains, hardware labels or other literal strings in `%LOCALAPPDATA%\OpenWater\ReleaseChecks.txt` on the build machine. Use UTF-8 with one entry per line. An extra file can be selected with `OPENWATER_PRIVATE_TERMS_FILE`. Keep both outside the checkout. An explicitly selected missing file or an empty list fails the check. Private terms take precedence over bundled examples.

To scan one trusted local input, use `python Tools/release_check.py <path>`. For game executables or cooked data add `--unreal-pak <path-to-UnrealPak.exe>`. A finding reports a reason and, when available, the first 12 hex digits of SHA-256 of the UTF-8 entry name or executable basename with forward slashes. Inspect the input privately. Keep raw build logs and extracted data off public issue trackers.

Automated matching cannot recognize every name, encoding, compressed format or visual disclosure. Review screenshots, videos, credits and release notes by hand. Keep the rest of `build/`, `Saved/`, `Intermediate/`, raw binaries, local symbols and generated settings private. The game and editor can create new logs and saves when launched.
