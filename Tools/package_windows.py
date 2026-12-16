"""Make checked Win64 ZIPs from a local BuildPlugin output or Shipping game."""
import argparse
from hashlib import sha256
import json
import os
from pathlib import Path
import re
import shutil
import stat
import sys
import tempfile
import zipfile

from check_cooked import ContainerError
from package import ARCHIVES, OUT, PLUGIN, ROOT, VERSION, checked_zip, manifest, source_entries
from release_check import Policy, Rejected, check_archive, files

EDITOR_BINARY = "Binaries/Win64/UnrealEditor-OpenWater.dll"
EDITOR_MODULES = "Binaries/Win64/UnrealEditor.modules"
GAME = "WaterLab/Binaries/Win64/WaterLab-Win64-Shipping.exe"
# A newly enabled UE plugin can add files to the UAT manifest. Review changes
# to this UE 5.9 inventory before accepting them into a public download.
SHIPPING_LOOSE = {
    "WaterLab.exe", GAME, "NOTICES.txt",
    "WaterLab/Binaries/Win64/D3D12/x64/D3D12Core.dll",
    "WaterLab/Binaries/Win64/D3D12/x64/d3d12SDKLayers.dll",
    "WaterLab/Binaries/Win64/DML/x64/DirectML.dll",
    "WaterLab/Binaries/Win64/tbb12.dll",
    "WaterLab/Binaries/Win64/tbbmalloc.dll",
    "Engine/Binaries/ThirdParty/DbgHelp/dbghelp.dll",
    "Engine/Binaries/ThirdParty/MsQuic/v220/win64/msquic.dll",
    "Engine/Binaries/ThirdParty/NVIDIA/NVaftermath/Win64/GFSDK_Aftermath_Lib.x64.dll",
    "Engine/Binaries/ThirdParty/Ogg/Win64/VS2015/libogg_64.dll",
    "Engine/Binaries/ThirdParty/Vorbis/Win64/VS2015/libvorbis_64.dll",
    "Engine/Binaries/ThirdParty/Vorbis/Win64/VS2015/libvorbisfile_64.dll",
    "Engine/Binaries/ThirdParty/Windows/XAudio2_9/x64/xaudio2_9redist.dll",
    "Engine/Content/Renderer/TessellationTable.bin",
    "Engine/Content/Slate/Cursor/invisible.cur",
    "Engine/Plugins/NNE/NNERuntimeORT/Binaries/ThirdParty/Onnxruntime/Win64/onnxruntime.dll",
    "Engine/Config/StagedBuild_WaterLab.ini",
}
RECEIPT = f"OpenWater-{VERSION}-SHA256.txt"
RELEASE = f"release-{VERSION}"


def editor_entries(folder):
    # BuildPlugin leaves debugging symbols, libraries and intermediates beside
    # the plugin. Include the source plugin plus just its editor module pair.
    paths = {p.relative_to(PLUGIN) for p in manifest() if PLUGIN in p.parents}
    meta = json.loads((folder / EDITOR_MODULES).read_bytes())
    descriptor = json.loads((folder / "OpenWater.uplugin").read_bytes())
    if (not meta.get("BuildId") or meta.get("Modules") != {"OpenWater": Path(EDITOR_BINARY).name}
            or descriptor["VersionName"] != VERSION):
        raise Rejected("unexpected editor plugin descriptor or build receipt")
    for name in paths:
        if name != Path("OpenWater.uplugin") and (folder / name).read_bytes() != (ROOT / PLUGIN / name).read_bytes():
            raise Rejected("editor plugin inputs differ from source")
    paths.update((Path(EDITOR_MODULES), Path(EDITOR_BINARY)))
    return {"OpenWater/" + p.as_posix(): folder / p for p in paths}


def shipping_entries(folder):
    # Use UAT's staged loose-file list. Do not distribute staging manifests,
    # local launch output, captures or configuration left by a previous run.
    loose = "Manifest_NonUFSFiles_Win64.txt"
    inventory = (folder / loose).read_text(encoding="utf-8-sig").splitlines()
    allowed = {row.partition("\t")[0].replace("\\", "/") for row in inventory}
    if allowed != SHIPPING_LOOSE or len(allowed) != len(inventory):
        raise Rejected("inconsistent Win64 Shipping manifest")
    allowed.add("OpenWater-LICENSE.txt")
    for name in ("WaterLab-Windows.pak", "WaterLab-Windows.utoc", "WaterLab-Windows.ucas",
                 "global.utoc", "global.ucas"):
        allowed.add("WaterLab/Content/Paks/" + name)
    selected = dict(files(folder))
    manifests = {loose, "Manifest_UFSFiles_Win64.txt"}
    if set(selected) != allowed | manifests or allowed & manifests:
        raise Rejected("unexpected or missing files in Shipping stage")
    if selected["OpenWater-LICENSE.txt"].read_bytes() != (ROOT / "LICENSE").read_bytes():
        raise Rejected("license mismatch")
    entries = {"WaterLab/" + name: selected[name] for name in allowed}
    entries["WaterLab/WaterLab-Terms.txt"] = ROOT / "Docs/WaterLab-Terms.txt"
    return entries


def digest(stream):
    result = sha256()
    for chunk in iter(lambda: stream.read(1024 * 1024), b""):
        result.update(chunk)
    return result.hexdigest()


def file_hash(path):
    with path.open("rb") as stream:
        return digest(stream)


def match_inputs(archive, entries):
    """Bind recorded candidates to the current sources and the tested stage."""
    with zipfile.ZipFile(archive) as bundle:
        if set(bundle.namelist()) != entries.keys():
            raise Rejected("unexpected release inventory")
        for name, source in entries.items():
            with bundle.open(name) as member:
                if digest(member) != file_hash(source):
                    raise Rejected("archive content differs from build input")


def editor_receipt():
    """Each suite uses its own report directory. Standalone checks share one local receipt."""
    run = os.environ.get("OPENWATER_VALIDATION_RUN")
    parent = OUT
    if run is not None:
        if not re.fullmatch(r"[0-9]{8}T[0-9]{6}\.[0-9]{6}Z", run):
            raise Rejected("invalid validation run")
        parent = OUT / "validation" / run
        if not parent.is_dir() or parent.resolve() != OUT.resolve() / "validation" / run:
            raise Rejected("unavailable validation directory")
    return parent / (ARCHIVES["editor"] + ".verified")


def editor_hashes(hashes):
    return "".join(f"{hashes[k]}  {ARCHIVES[k]}\n" for k in ("plugin", "editor")).encode("ascii")


def confirm_editor(work):
    """Check the actual build and the copy loaded in the probe before they go away."""
    paths = {k: OUT / ARCHIVES[k] for k in ("plugin", "editor")}
    hashes = {k: file_hash(p) for k, p in paths.items()}
    match_inputs(paths["plugin"], source_entries(manifest(), True))
    entries = editor_entries(work / "Packaged")
    match_inputs(paths["editor"], entries)
    match_inputs(paths["editor"], {name: work / "Trial/Plugins" / name for name in entries})
    if any(file_hash(p) != hashes[k] for k, p in paths.items()):
        raise Rejected("plugin archives changed during verification")
    receipt = editor_receipt()
    with tempfile.TemporaryDirectory(dir=receipt.parent) as folder:
        temp = Path(folder) / receipt.name
        temp.write_bytes(editor_hashes(hashes))
        temp.replace(receipt)


def require_tested_editor(hashes):
    receipt = editor_receipt()
    if not receipt.is_file() or receipt.is_symlink() or receipt.read_bytes() != editor_hashes(hashes):
        raise Rejected("missing or mismatched editor verification")


def check_folder(folder):
    expected = {*ARCHIVES.values(), RECEIPT}
    for p in (folder, *folder.iterdir()):
        if (p.is_symlink() or getattr(p.lstat(), "st_file_attributes", 0) & stat.FILE_ATTRIBUTE_REPARSE_POINT
                or (p != folder and (p.name not in expected or not p.is_file()))):
            raise Rejected("unexpected or linked file in release folder")


def stage_release(folder, paths, hashes, result):
    """Keep an independent local receipt and expose only the five release files."""
    release = folder / RELEASE
    release.mkdir(exist_ok=True)
    check_folder(release)
    with tempfile.TemporaryDirectory(dir=folder) as work:
        temp = Path(work)
        for kind, path in paths.items():
            candidate = temp / path.name
            shutil.copyfile(path, candidate)
            if file_hash(candidate) != hashes[kind]:
                raise Rejected("release changed during staging")
        for path in paths.values():
            (temp / path.name).replace(release / path.name)
        for target in (release, folder):
            candidate = temp / RECEIPT
            candidate.write_bytes(result)
            candidate.replace(target / RECEIPT)
    check_folder(release)


def verify_release(folder, tool, record=False):
    policy = Policy()
    receipt = folder / RECEIPT
    if not record:
        check_folder(folder)
    paths = {kind: folder / name for kind, name in ARCHIVES.items()}
    if any(p.is_symlink() or not p.is_file() for p in paths.values()):
        raise Rejected("missing or linked release artifact")
    hashes = {key: file_hash(path) for key, path in paths.items()}
    result = "".join(f"{hashes[kind]}  {path.name}\n" for kind, path in paths.items()).encode("ascii")
    if record:
        require_tested_editor(hashes)
    else:
        if not receipt.is_file() or receipt.is_symlink() or receipt.read_bytes() != result:
            raise Rejected("missing or mismatched release checksums")
        # Do not pass a swapped, rehashed copy to the engine's extraction tools.
        trusted = OUT / RECEIPT
        if not trusted.is_file() or trusted.is_symlink() or trusted.read_bytes() != result:
            raise Rejected("checksums differ from the local validation run")
    for kind, path in paths.items():
        count = check_archive(path, policy, tool)
        print(f"Checked {kind} ({count} files)", flush=True)
    if record:
        tracked = manifest()
        match_inputs(paths["plugin"], source_entries(tracked, True))
        match_inputs(paths["source"], source_entries(tracked, False))
        match_inputs(paths["shipping"], shipping_entries(ROOT / "Saved/Shipping/Windows"))
    if any(file_hash(p) != hashes[k] for k, p in paths.items()):
        raise Rejected("release changed during inspection")
    if record:
        stage_release(folder, paths, hashes, result)
        print(f"Staged build/{RELEASE}")
    print("Verified release checksums for all four archives")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("kind", choices=["editor", "confirm-editor", "shipping", "record", "verify"])
    parser.add_argument("folder", type=Path, nargs="?")
    parser.add_argument("--unreal-pak", type=Path)
    args = parser.parse_args()
    try:
        if args.kind in ("verify", "record"):
            if args.kind == "record" and args.folder is not None:
                parser.error("record takes inputs from build only")
            folder = OUT if args.kind == "record" else args.folder or OUT / RELEASE
            verify_release(folder, args.unreal_pak, record=args.kind == "record")
            return
        if args.folder is None:
            parser.error("missing package input folder")
        if args.kind == "confirm-editor":
            confirm_editor(args.folder)
            return
        entries = editor_entries(args.folder) if args.kind == "editor" else shipping_entries(args.folder)
        checked_zip(OUT / ARCHIVES[args.kind], entries, args.unreal_pak)
    except (Rejected, ContainerError) as error:
        sys.exit(f"Win64 release rejected. {error}")
    except Exception as error:
        sys.exit(f"Win64 release verification incomplete. {type(error).__name__}")


if __name__ == "__main__":
    main()
