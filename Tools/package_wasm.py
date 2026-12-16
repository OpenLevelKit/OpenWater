"""Build a reviewed browser ZIP from one WaterLab Wasm Shipping stage. Never upload."""
import argparse
import csv
from hashlib import sha1
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

from check_build_paths import embedded_paths
from check_cooked import ContainerError, run
from openwater_version import WASM_ARCHIVES, WASM_RECEIPT, WASM_VERSION, checksum_record
from package import OUT, ROOT, checked_zip, file_hash, manifest, match_inputs
from release_check import Policy, Rejected, check_archive, check_path, files

ARCHIVE = WASM_ARCHIVES["wasm"]
WEB = "Content/WaterLab/Web/"
BIN = "WaterLab/Binaries/Wasm/WaterLab-Wasm-Shipping."
CONTENT = "WaterLab/Content/"
EXTRAS = {"OpenWater-LICENSE.txt", "ThirdParty.txt", "WaterLab-Terms.txt"}
SHELL = {
    "index.html", "sw.js", "_headers", "UECommandLine.txt", "NOTICES.txt",
    "wasm-tiers.json", "wasm-manifest.json", "wasm-cache.json",
    *("wasm-" + name + ".js" for name in
      ("compat", "debug", "gate", "harness", "loader", "memory", "play", "prewarm", "profile", "strings")),
}
DATA = {
    "Engine/Config/StagedBuild_WaterLab.ini", "Engine/Content/Renderer/TessellationTable.bin",
    "Engine/GlobalShaderCache-SP_WEBGPU_ES3_1_DEFERRED.bin", BIN + "js", BIN + "wasm",
    *("WaterLab/" + WEB + "waterlab." + ext for ext in ("css", "js")),
    *(CONTENT + "Paks/" + name for name in ("global.ucas", "global.utoc", "WaterLab-Wasm.pak",
                                            "WaterLab-Wasm.ucas", "WaterLab-Wasm.utoc")),
    *(f"{CONTENT}{kind}-{owner}-SF_WEBGPU_ES3_1_DEFERRED-SP_WEBGPU_ES3_1_DEFERRED.{ext}"
      for kind, ext in (("ShaderArchive", "ushaderbytecode"), ("ShaderTypeInfo", "stinfo"))
      for owner in ("Global", "WaterLab")),
}
RAW = SHELL | DATA | {CONTENT + "Paks/WasmPakLayout.json"}


def require(ok, reason):
    if not ok:
        raise Rejected(reason)


def copy_project(project):
    """Build from the same tracked project inputs as the portable source release."""
    project.mkdir()
    for relative in manifest():
        if relative.parts[0] in {"Source", "WaterLab.uproject", "Content", "Platforms", "Config", "Plugins", "LICENSE"}:
            target = project / relative
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(ROOT / relative, target)


def cooked_chunks(stage, tool):
    toc = stage / "WaterLab/Content/Paks/WaterLab-Wasm.utoc"
    with tempfile.TemporaryDirectory() as temp:
        folder = Path(temp)
        listing = folder / "chunks.csv"
        run(tool, folder, "IoStore", "-List=" + str(toc.resolve()), "-csv=" + str(listing))
        with listing.open(encoding="utf-8-sig", newline="") as stream:
            rows = list(csv.DictReader(stream, skipinitialspace=True, strict=True))
        result = {row["ChunkId"]: row for row in rows}
        require(len(rows) == len(result) and rows, "missing or duplicate IoStore chunks")
        return result


def compare(reference, candidate):
    # The control is cooked without this platform's exclusion rules. Every
    # project asset, shader, bulk payload and remaining engine asset must match.
    rules = (ROOT / "Platforms/Wasm/Config/WasmPakFileRules.ini").read_text(encoding="utf-8")
    paths = re.findall(r'^\+Files="\.\.\./(Engine/[^\n"*]+)\.\*"$', rules, re.M)
    expected = {"../../../" + path + ".uasset" for path in paths}
    removed = reference.keys() - candidate.keys()
    require(expected and not candidate.keys() - reference.keys() and
            len(removed) == len(expected) and {reference[k]["Filename"] for k in removed} == expected,
            "unexpected change to cooked content")
    water = 0
    for key, row in candidate.items():
        other = reference[key]
        require(row["Filename"] == other["Filename"] and row["ChunkType"] == other["ChunkType"],
                "changed chunk identity")
        if row["ChunkType"] == "ContainerHeader":
            continue  # Its inventory necessarily differs.
        require(row["Hash"] and row["Hash"] == other["Hash"] and row["Size"] == other["Size"],
                "changed cooked asset or shader")
        if row["Filename"].startswith("../../../WaterLab/") and row["ChunkType"] != "ShaderCodeLibrary":
            water += 1
    require(water and any(r["ChunkType"] == "ShaderCode" for r in candidate.values()), "empty game or shader set")
    print(f"Full detail confirmed for {water} WaterLab entries and all shaders. Excluded {len(removed)} engine assets.")


def check_module(path):
    # Match the stripped Shipping module. Reject names, source maps, compiler
    # metadata, embedded DWARF and unrecognized trailing sections.
    size = path.stat().st_size
    with path.open("rb") as data:
        require(data.read(8) == b"\0asm\x01\0\0\0", "invalid Wasm header")
        seen = set()
        while data.tell() < size:
            section = data.read(1)[0]
            require(1 <= section <= 13 and section not in seen, "unexpected Wasm section")
            seen.add(section)
            count = 0
            for shift in range(0, 35, 7):
                value = data.read(1)
                require(value and (shift < 28 or value[0] < 16), "invalid Wasm section length")
                count |= (value[0] & 127) << shift
                if value[0] < 128:
                    break
            require(count and data.tell() + count <= size, "truncated Wasm section")
            data.seek(count, 1)
        require({1, 3, 7, 10} <= seen, "missing Wasm program")


def inventory(stage):
    entries = dict(files(stage))
    require({name for name in entries if not name.endswith(".br")} == RAW, "unexpected web inventory")
    sidecars = {name + ".br" for name in RAW if entries[name].stat().st_size >= 1024
                and not name.endswith((".pak", ".ucas")) and name != "wasm-cache.json"}
    require(entries.keys() == RAW | sidecars, "unexpected Brotli inventory")
    return entries


def check_manifests(entries):
    for name, expected in (("wasm-cache.json", DATA), ("wasm-manifest.json", DATA - {BIN + "js", BIN + "wasm"})):
        rows = json.loads(entries[name].read_bytes())
        require(len(rows) == len(expected) and {r["url"] for r in rows} == expected, "unexpected web manifest")
        for row in rows:
            url = row["url"]
            path = entries[url]
            with path.open("rb") as stream:
                digest = sha1(usedforsecurity=False)  # Match the engine cache format only.
                for chunk in iter(lambda: stream.read(1024**2), b""):
                    digest.update(chunk)
            require(row["size"] == path.stat().st_size and row["sha1"] == digest.hexdigest(), "stale web file")
            if name == "wasm-cache.json":
                compressed = entries.get(url + ".br")
                require(row["br"] == (compressed.stat().st_size if compressed else 0), "stale transfer size")
            else:
                require(row["path"] == "/" + url, "unexpected virtual mount")


def check_stage(stage, engine):
    import brotli

    entries = inventory(stage)
    require(entries["UECommandLine.txt"].read_bytes() == b'-project="../../../WaterLab/WaterLab.uproject"',
            "unexpected command line")
    page = entries["index.html"].read_text(encoding="utf-8")
    for name, value in (("query-args", "off"), ("shell", "WaterLab/" + WEB + "waterlab.js")):
        tag = f'<meta name="ue-{name}"'
        require(page.count(tag) == 1 and f'{tag} content="{value}">' in page, "unsafe page settings")
    tiers = json.loads(entries["wasm-tiers.json"].read_bytes())
    require(tiers["sm5"] is False and tiers["deferred"] is True and
            tiers["shaderPlatforms"] == ["ES3_1", "ES3_1_DEFERRED"], "unexpected renderer tiers")
    for ext in ("js", "css"):
        name = WEB + "waterlab." + ext
        require(file_hash(entries["WaterLab/" + name]) == file_hash(ROOT / name), "unreviewed web controls")
    binary = entries[BIN + "wasm"]
    check_module(binary)
    stock = engine / "Binaries/Wasm/UnrealGame-Wasm-Shipping.wasm"
    require(set(embedded_paths(binary)) <= set(embedded_paths(stock)), "unreviewed Wasm build path")
    check_manifests(entries)
    for name, path in entries.items():
        if name.endswith(".br"):
            original = entries[name[:-3]]
            require(brotli.decompress(path.read_bytes()) == original.read_bytes(), "Brotli response differs")
    return {name: file_hash(path) for name, path in entries.items()}


def third_party(engine, sdk):
    em = sdk / "upstream/emscripten"
    dawn = engine / "Platforms/Wasm/Build/ThirdParty/emdawnwebgpu"
    licenses = engine / "Source/ThirdParty/Licenses"
    notices = [
        ("Emscripten", em / "LICENSE"),
        ("musl", em / "system/lib/libc/musl/COPYRIGHT"),
        *((lib, em / "system/lib" / lib / "LICENSE.TXT")
          for lib in ("compiler-rt", "libcxx", "libcxxabi", "libunwind", "llvm-libc")),
        ("WebGPU", dawn / "webgpu/src/LICENSE"),
        ("WebGPU C++", dawn / "webgpu_cpp/LICENSE"),
        ("BLAKE3", licenses / "Blake3_License.txt"),
        ("libpng", licenses / "libPNG_v1.6.44_License.txt"),
        ("Opus", licenses / "Opus_License.txt"),
    ]
    sections = [
        "WaterLab browser runtime notices\n\nSee also Wasm/NOTICES.txt and OpenWater-LICENSE.txt.",
        "Environment scans from Poly Haven (CC0)\nhttps://github.com/OpenLevelKit/OpenWater/blob/"
        f"v{WASM_VERSION}/Docs/ThirdParty.md",
        "zlib by Jean-loup Gailly and Mark Adler\nhttps://zlib.net/zlib_license.html",
        "WasmFS fetch backend\nCopyright 2022 The Emscripten Authors. MIT license (below).",
    ]
    for title, path in notices:
        text = path.read_text(encoding="utf-8-sig").strip()
        if title == "musl":
            # Include the entire license and additional copyright notices.
            # Link to the optional contributor directory instead of republishing personal names.
            first, sep, rest = text.partition("Authors/contributors include:")
            _, tail, last = rest.partition("Portions of this software are derived")
            require(sep and tail and "Rich Felker" in first, "review musl notices")
            text = first + "Contributor list: https://musl.libc.org/\n\n" + tail + last
        sections.append(title + "\n\n" + text)
    return "\n\n".join(sections) + "\n"


def release_entries(stage, engine, sdk, work):
    terms = (ROOT / "Docs/WaterLab-Terms.txt").read_text(encoding="utf-8")
    terms = terms.replace("demo for Windows", "demo for WebAssembly").replace(
        "See NOTICES.txt", "See Wasm/NOTICES.txt and ThirdParty.txt")
    require("demo for WebAssembly" in terms and "ThirdParty.txt" in terms, "review browser terms")
    (work / "WaterLab-Terms.txt").write_text(terms, encoding="utf-8", newline="\n")
    (work / "ThirdParty.txt").write_text(third_party(engine, sdk), encoding="utf-8", newline="\n")
    return {**{"Wasm/" + k: v for k, v in inventory(stage).items()},
            "OpenWater-LICENSE.txt": ROOT / "LICENSE", "WaterLab-Terms.txt": work / "WaterLab-Terms.txt",
            "ThirdParty.txt": work / "ThirdParty.txt"}


def exercise(stage, root, work):
    """Run engine checks with the build identity. Scan in the caller's own context too."""
    deploy = root / "Engine/Platforms/Wasm/Build/Tools/deploy"
    child = dict(os.environ, USER="builder", USERNAME="builder")
    checks = [
        ("Unreal stage", [deploy / "check_stage.py", stage, "--json", work / "stage.json"]),
        ("Static hosting", [deploy / "deploy.py", "--stage", stage, "--host", "static",
                            "--prefix", "v" + WASM_VERSION, "--out", work / "plan"]),
        ("WebGPU", [ROOT / "Tools/check_wasm.py", "--stage", stage, "--engine", root]),
    ]
    for name, command in checks:
        print(f"Checking {name}", flush=True)
        browser = name == "WebGPU"
        result = subprocess.run([sys.executable, *command], env=None if browser else child,
                                stdout=None if browser else subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        require(result.returncode == 0, f"{name} check failed")


def record(stage, reference, folder, root, sdk):
    require(not folder.exists(), "use a new release directory")
    engine = root / "Engine"
    pak = engine / "Binaries/Win64/UnrealPak.exe"
    OUT.mkdir(exist_ok=True)
    require(not (OUT / WASM_RECEIPT).exists(), "review the existing browser release pin")
    original = check_stage(stage, engine)
    compare(cooked_chunks(reference, pak), cooked_chunks(stage, pak))
    check_path(stage, Policy(), pak)
    print("Browser shipping inventory, bytecode, cooked data and privacy passed", flush=True)
    folder.parent.mkdir(exist_ok=True, parents=True)
    with tempfile.TemporaryDirectory(dir=folder.parent) as scratch:
        work = Path(scratch)
        exercise(stage, root, work)
        entries = release_entries(stage, engine, sdk, work)
        require(original == {k: file_hash(p) for k, p in inventory(stage).items()}, "stage changed during tests")
        release = work / "release"
        archive = release / ARCHIVE
        checked_zip(archive, entries, pak)
        match_inputs(archive, entries)
        require(original == {k: file_hash(p) for k, p in inventory(stage).items()}, "stage changed during packaging")
        receipt = checksum_record({"wasm": file_hash(archive)}, WASM_ARCHIVES)
        (release / WASM_RECEIPT).write_bytes(receipt)
        # Keep an independent copy outside the two-file upload directory.
        with (OUT / WASM_RECEIPT).open("xb") as pin:
            pin.write(receipt)
        release.rename(folder)
    print("Recorded browser release. Run verify immediately before publication.")


def check_record(folder, trusted):
    members = dict(files(folder))
    require(members.keys() == {ARCHIVE, WASM_RECEIPT} and len(list(folder.iterdir())) == 2,
            "expected just the browser ZIP and SHA-256 file")
    digest = file_hash(members[ARCHIVE])
    receipt = checksum_record({"wasm": digest}, WASM_ARCHIVES)
    require(trusted.is_file() and not trusted.is_symlink() and trusted.parent.resolve() != folder.resolve()
            and members[WASM_RECEIPT].read_bytes() == trusted.read_bytes() == receipt,
            "browser release differs from independent local checksums")
    return digest


def verify(folder, root):
    trusted = OUT / WASM_RECEIPT
    digest = check_record(folder, trusted)
    count = check_archive(folder / ARCHIVE, Policy(), root / "Engine/Binaries/Win64/UnrealPak.exe")
    require(digest == check_record(folder, trusted), "browser release changed during verification")
    print(f"Verified {count} browser files, cooked containers and independent SHA-256 record")
    print(f"Checksums SHA-256: {file_hash(trusted)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("inputs").add_argument("project", type=Path)
    build = commands.add_parser("record")
    build.add_argument("--stage", type=Path, required=True)
    build.add_argument("--reference", type=Path, required=True)
    build.add_argument("--sdk", type=Path, required=True)
    for cmd in (build, commands.add_parser("verify")):
        cmd.add_argument("--engine", type=Path, required=True)
        cmd.add_argument("--folder", type=Path, required=True)
    args = parser.parse_args()
    if args.command == "inputs":
        copy_project(args.project)
    elif args.command == "record":
        record(args.stage, args.reference, args.folder, args.engine, args.sdk)
    else:
        verify(args.folder, args.engine)


if __name__ == "__main__":
    try:
        main()
    except (Rejected, ContainerError) as error:
        sys.exit(f"Browser release rejected. {error}")
    except Exception as error:
        sys.exit(f"Browser release incomplete. {type(error).__name__}")
