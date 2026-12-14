"""Create project and drop-in runtime source archives from an explicit allowlist.

Run from any checkout or extracted source folder with Python 3.10+. No engine,
raw asset downloads, saved state, machine profiles or compiled binaries ship.
"""
import json
from pathlib import Path
import re
from urllib.parse import unquote
import zipfile

from gallery import previews, scenes
from openwater_version import ROOT, RUNTIME, VERSION, descriptor

OUT = ROOT / "build"
PLUGIN = Path("Plugins/OpenWater")
AGENTS = Path("Plugins/OpenWaterAgents")
ALLOWED = [
    "LICENSE", "README.md", "CONTRIBUTING.md", "AGENTS.md", "llms.txt",
    "Play Driftwood Inlet.cmd", "Play Fern Falls.cmd", "Play Forest Creek.cmd", "Play Survey Launch.cmd",
    "Play Tidepool Cove.cmd", "Play Sliding Basin.cmd", "Play Coupled Basins.cmd",
    "Play WaterLab.cmd", "WaterLab.uproject",
    ".gitignore", ".gitattributes", ".github/pull_request_template.md",
    ".github/workflows/solver.yml", ".agents/skills/openwater/SKILL.md",
    "Config/DefaultEngine.ini", "Config/DefaultGame.ini", "Config/DefaultInput.ini",
    "Content/WaterLab/Scans/*.uasset", "Content/WaterLab/Materials/*.uasset",
    "Docs/*.md", "Docs/gallery.html", "Docs/breach.png",
    "Docs/crest-original.png", "Docs/crest-revised.png", "Docs/crest-pair.mp4",
    "Docs/channel-original.png", "Docs/channel-revised.png", "Docs/channel-pair.mp4",
    "Docs/dive-original.png", "Docs/dive-revised.png", "Docs/dive-pair.mp4",
    "Docs/glare-original.png", "Docs/glare-revised.png", "Docs/glare-pair.mp4",
    "Docs/spray-original.png", "Docs/spray-revised.png", "Docs/spray-pair.mp4",
    "Docs/ledge-original.png", "Docs/ledge-revised.png", "Docs/ledge-pair.mp4",
    "Docs/waterline-original.png", "Docs/waterline-early.png", "Docs/waterline-revised.png",
    "Docs/waterline-pair.mp4", "Docs/foam-pair.mp4",
    "Docs/mobile-fallback.png", "Docs/mobile-full.png", "Docs/mobile-bend.png", "Docs/mobile-pair.mp4",
    "Docs/foam-original.png", "Docs/foam-early.png", "Docs/foam-revised.png",
    "Docs/tidepool-sunset.jpg", "Docs/tidepool-breakers.jpg", "Docs/portable-creek.jpg",
    "Tests/*.cpp", "Tests/*.py", "Tests/*.ps1",
    "Source/**/*.h", "Source/**/*.cpp", "Source/**/*.cs",
    "Tools/*.py", "Tools/*.hlsl", "Tools/*.ps1", "Tools/compare.html", "Tools/buoyancy.html", "Tools/launch.cmd",
    "Plugins/OpenWater/Shaders/*.usf", "Plugins/OpenWater/Shaders/*.ush", "Plugins/OpenWater/Content/Materials/*.uasset"
]
for film in scenes().values():
    ALLOWED.extend("Docs/"+name for name in previews(film))
for plugin in PLUGIN, AGENTS:
    ALLOWED.append(f"{plugin.as_posix()}/{plugin.name}.uplugin")
    ALLOWED.append(f"{plugin.as_posix()}/LICENSE")
    ALLOWED.extend(f"{plugin.as_posix()}/Source/**/*.{ext}" for ext in ("h", "cpp", "cs"))

def manifest():
    editor = descriptor("OpenWaterAgents")
    if any(editor[key] != RUNTIME[key] for key in ("Version", "VersionName")):
        raise RuntimeError("OpenWater and OpenWaterAgents must have matching versions")
    if not re.fullmatch(r"\d+\.\d+\.\d+(?:-[\w.-]+)?", VERSION):
        raise RuntimeError("Invalid project version")
    files = set()
    for pattern in ALLOWED:
        found = list(ROOT.glob(pattern))
        if not found:
            raise RuntimeError(f"Missing input {pattern}")
        for path in found:
            if not path.is_file() or not path.resolve().is_relative_to(ROOT) or path.is_symlink():
                raise RuntimeError(f"Unexpected input {path}")
            files.add(path.relative_to(ROOT))
    for path in files:
        source = ROOT / path
        if path.suffix == ".mp4":
            with source.open("rb") as clip:
                if clip.read(8)[4:] != b"ftyp" or source.stat().st_size < 1024:
                    raise RuntimeError(f"Missing comparison video in {path}")
            continue
        if path.suffix in (".jpg", ".png", ".webp", ".uasset"):
            if source.stat().st_size < 100:
                raise RuntimeError(f"Empty asset {path}")
            continue
        body = source.read_text(encoding="utf-8-sig")
        if path.suffix in (".uplugin", ".uproject"):
            json.loads(body)
        if path.name == "LICENSE" and body != (ROOT/"LICENSE").read_text(encoding="utf-8-sig"):
            raise RuntimeError(f"License mismatch in {path}")
        if path.suffix == ".md" or path.name == "llms.txt":
            for link in re.findall(r"\]\(([^)]+)\)", body):
                if link.startswith(("https://", "http://", "#")):
                    continue
                target = (source.parent / unquote(link.split("#")[0])).resolve().relative_to(ROOT)
                if target not in files and not any(target in member.parents for member in files):
                    raise RuntimeError(f"{path} has a missing relative link {link}")
    return sorted(files)

def package(files, runtime):
    name = "plugin" if runtime else "source"
    archive = OUT / f"OpenWater-{VERSION}-{name}.zip"
    temp = archive.with_suffix(".tmp")
    with zipfile.ZipFile(temp, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as bundle:
        for path in files:
            local = path
            if runtime:
                if PLUGIN not in path.parents:
                    continue
                local = path.relative_to(PLUGIN)
            bundle.write(ROOT / path, "OpenWater/" + local.as_posix())
    with zipfile.ZipFile(temp) as bundle:
        names = bundle.namelist()
        prefix = "OpenWater/" if runtime else "OpenWater/Plugins/OpenWater/"
        required = ["LICENSE", "OpenWater.uplugin", "Content/Materials/M_OpenWater.uasset",
                    "Content/Materials/M_OpenWaterSheet.uasset", "Content/Materials/M_OpenWaterSpray.uasset",
                    "Content/Materials/M_OpenWaterPreview.uasset", "Content/Materials/RT_Field.uasset", "Shaders/OpenWater.usf",
                    "Content/Materials/M_OpenWaterSubmerged.uasset", "Shaders/OpenWaterDepth.usf",
                    "Content/Materials/M_OpenWaterSides.uasset", "Content/Materials/M_OpenWaterBreakers.uasset", "Shaders/OpenWaterBreakers.usf",
                    "Shaders/OpenWaterWind.ush", "Shaders/OpenWaterWindTest.usf", "Shaders/OpenWaterLight.usf",
                    "Content/Materials/M_OpenWaterUnderwater.uasset", "Source/OpenWater/Private/OpenWaterWindTest.cpp",
                    "Source/OpenWater/Public/OpenWaterBreakers.h", "Source/OpenWater/Public/OpenWaterDomain.h"]
        if bundle.testzip() or any(prefix + item not in names for item in required):
            raise RuntimeError(f"Invalid {name} archive")
        if any(re.search(r"/(Saved|Binaries|Intermediate|build|DerivedDataCache)/", n) for n in names):
            raise RuntimeError("Generated folder in archive")
        if runtime and any("WaterLab" in n or "OpenWaterAgents" in n for n in names):
            raise RuntimeError("Host or editor asset in runtime plugin")
    temp.replace(archive)
    print(f"{archive.name}    {len(names)} files    {archive.stat().st_size:,} bytes")

if __name__ == "__main__":
    OUT.mkdir(exist_ok=True)
    entries = manifest()
    package(entries, True)
    package(entries, False)
