"""Make checked Win64 ZIPs from a local BuildPlugin output or Shipping game."""
import argparse
import json
from pathlib import Path
import sys

from check_cooked import ContainerError
from package import OUT, PLUGIN, ROOT, VERSION, checked_zip, manifest
from release_check import Rejected, files


def editor_entries(folder):
    # BuildPlugin leaves debugging symbols, libraries and intermediates beside
    # the plugin. Include the source plugin plus just its editor module pair.
    paths = {p.relative_to(PLUGIN) for p in manifest() if PLUGIN in p.parents}
    modules = Path("Binaries/Win64/UnrealEditor.modules")
    dll = "UnrealEditor-OpenWater.dll"
    meta = json.loads((folder / modules).read_bytes())
    descriptor = json.loads((folder / "OpenWater.uplugin").read_bytes())
    if (not meta.get("BuildId") or meta.get("Modules") != {"OpenWater": dll}
            or descriptor["VersionName"] != VERSION):
        raise Rejected("unexpected editor plugin descriptor or build receipt")
    for name in paths:
        if name != Path("OpenWater.uplugin") and (folder / name).read_bytes() != (ROOT / PLUGIN / name).read_bytes():
            raise Rejected("editor plugin inputs differ from source")
    paths.update((modules, modules.parent / dll))
    return {"OpenWater/" + p.as_posix(): folder / p for p in paths}


def shipping_entries(folder):
    # Use UAT's staged loose-file list. Do not distribute staging manifests,
    # local launch output, captures or configuration left by a previous run.
    loose = "Manifest_NonUFSFiles_Win64.txt"
    inventory = (folder / loose).read_text(encoding="utf-8-sig").splitlines()
    allowed = {row.partition("\t")[0].replace("\\", "/") for row in inventory}
    required = {"WaterLab.exe", "WaterLab/Binaries/Win64/WaterLab-Win64-Shipping.exe", "NOTICES.txt"}
    if not required <= allowed or len(allowed) != len(inventory):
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
    return {"WaterLab/" + name: selected[name] for name in allowed}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("kind", choices=["editor", "shipping"])
    parser.add_argument("folder", type=Path)
    parser.add_argument("--unreal-pak", type=Path)
    args = parser.parse_args()
    try:
        if args.kind == "editor":
            entries = editor_entries(args.folder)
            name = f"OpenWater-{VERSION}-Win64-Editor.zip"
        else:
            entries = shipping_entries(args.folder)
            name = f"WaterLab-{VERSION}-Win64-Shipping.zip"
        checked_zip(OUT / name, entries, args.unreal_pak)
    except (Rejected, ContainerError) as error:
        sys.exit(f"Win64 release rejected. {error}")
    except Exception as error:
        sys.exit(f"Win64 release verification incomplete. {type(error).__name__}")


if __name__ == "__main__":
    main()
