"""Create project and drop-in runtime source archives from an explicit allowlist.

Run from any checkout or extracted source folder with Python 3.10+. No engine,
raw asset downloads, saved state, machine profiles or compiled binaries ship.
"""
from hashlib import sha256
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
from urllib.parse import unquote
import zipfile

from gallery import comparison_files, comparisons, previews, scenes
from openwater_version import ARCHIVES, ROOT, RUNTIME, VERSION, descriptor
from release_check import Policy, Rejected, check_archive

OUT = ROOT / "build"
PLUGIN = Path("Plugins/OpenWater")
AGENTS = Path("Plugins/OpenWaterAgents")
ALLOWED = [
    "LICENSE", "README.md", "CONTRIBUTING.md", "AGENTS.md", "llms.txt",
    "Play Driftwood Inlet.cmd", "Play Fern Falls.cmd", "Play Forest Creek.cmd", "Play Survey Launch.cmd",
    "Play Tidepool Cove.cmd", "Play Sliding Basin.cmd", "Play Coupled Basins.cmd",
    "Play WaterLab.cmd", "WaterLab.uproject",
    ".gitignore", ".gitattributes", ".github/pull_request_template.md",
    ".github/workflows/solver.yml", ".github/workflows/windows-release.yml",
    ".github/workflows/wasm-release.yml", ".github/wasm-release.md",
    ".github/windows-release.md", ".agents/skills/openwater/SKILL.md",
    "Config/DefaultEngine.ini", "Config/DefaultGame.ini", "Config/DefaultInput.ini",
    "Platforms/Wasm/Config/WasmEngine.ini", "Platforms/Wasm/Config/WasmGame.ini",
    "Platforms/Wasm/Config/WasmPakFileRules.ini",
    "Content/WaterLab/Web/waterlab.js", "Content/WaterLab/Web/waterlab.css",
    "Content/WaterLab/Scans/*.uasset", "Content/WaterLab/Materials/*.uasset",
    "Docs/*.md", "Docs/WaterLab-Terms.txt", "Docs/gallery.html", "Docs/breach.png", "Docs/stereo.webp", "Docs/bed-reflection.png",
    "Docs/tidepool-sunset.jpg", "Docs/tidepool-breakers.jpg", "Docs/portable-creek.jpg",
    "Tests/*.cpp", "Tests/*.py", "Tests/*.ps1",
    "Source/**/*.h", "Source/**/*.cpp", "Source/**/*.cs",
    "Tools/*.py", "Tools/*.hlsl", "Tools/*.ps1", "Tools/compare.html", "Tools/buoyancy.html", "Tools/launch.cmd",
    "Plugins/OpenWater/Shaders/*.usf", "Plugins/OpenWater/Shaders/*.ush", "Plugins/OpenWater/Content/Materials/*.uasset"
]
for film in scenes().values():
    ALLOWED.extend("Docs/"+name for name in previews(film))
for view in comparisons():
    ALLOWED.extend("Docs/"+name for name in comparison_files(view))
for plugin in PLUGIN, AGENTS:
    ALLOWED.append(f"{plugin.as_posix()}/{plugin.name}.uplugin")
    ALLOWED.append(f"{plugin.as_posix()}/LICENSE")
    ALLOWED.extend(f"{plugin.as_posix()}/Source/**/*.{ext}" for ext in ("h", "cpp", "cs"))

def check_tracked(files):
    # A local scratch file can match a source glob. Extracted source archives
    # have no Git metadata and still support repackaging.
    if (ROOT / ".git").exists():
        tracked = subprocess.check_output(["git", "ls-files", "-z"], cwd=ROOT, stderr=subprocess.DEVNULL)
        names = set(tracked.decode("utf-8").split("\0"))
        if any(path.as_posix() not in names for path in files):
            raise Rejected("untracked file matched a source package pattern")


def markdown_links(body):
    """Find inline link targets in prose, excluding fenced source examples."""
    fence = None
    for line in body.splitlines():
        if fence:
            if fence.fullmatch(line):
                fence = None
            continue
        opening = re.match(r"^ {0,3}(`{3,}|~{3,})", line)
        if opening:
            marker = opening[1]
            fence = re.compile(r" {0,3}" + marker[0] + "{" + str(len(marker)) + r",}[ \t]*")
            continue
        yield from re.findall(r"\]\(([^)]+)\)", line)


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
    check_tracked(files)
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
            for link in markdown_links(body):
                if link.startswith(("https://", "http://", "#")):
                    continue
                target = (source.parent / unquote(link.split("#")[0])).resolve().relative_to(ROOT)
                if target not in files and not any(target in member.parents for member in files):
                    raise RuntimeError(f"{path} has a missing relative link {link}")
    return sorted(files)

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
        if set(bundle.namelist()) != entries.keys() or len(bundle.infolist()) != len(entries):
            raise Rejected("unexpected release inventory")
        for name, source in entries.items():
            with bundle.open(name) as member:
                if digest(member) != file_hash(source):
                    raise Rejected("archive content differs from build input")


def checked_zip(archive, entries, unreal_pak=None):
    """Publish only the exact file that passed. Keep filesystem dates out of ZIP metadata."""
    policy = Policy()
    policy.check(archive.name.encode("utf-8"), archive.name)
    archive.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=archive.parent) as folder:
        temp = Path(folder) / "candidate.zip"
        with zipfile.ZipFile(temp, "w") as bundle:
            for name, path in sorted(entries.items()):
                policy.filename(name)
                if path.is_symlink() or not path.is_file():
                    raise Rejected("invalid archive input")
                info = zipfile.ZipInfo(name)
                info.create_system = 0
                info.compress_type = zipfile.ZIP_DEFLATED
                with path.open("rb") as source, bundle.open(info, "w") as target:
                    shutil.copyfileobj(source, target, 1024 * 1024)
        count = check_archive(temp, policy, unreal_pak)
        if count != len(entries):
            raise Rejected("incomplete archive")
        temp.replace(archive)
    print(f"{archive.name}    {count} files    {archive.stat().st_size:,} bytes    privacy check passed")


def source_entries(files, runtime):
    entries = {}
    for path in files:
        if runtime and PLUGIN not in path.parents:
            continue
        local = path.relative_to(PLUGIN) if runtime else path
        entries["OpenWater/" + local.as_posix()] = ROOT / path
    return entries


def package(files, runtime):
    name = "plugin" if runtime else "source"
    entries = source_entries(files, runtime)
    prefix = "OpenWater/" if runtime else "OpenWater/Plugins/OpenWater/"
    required = ["LICENSE", "OpenWater.uplugin", "Content/Materials/M_OpenWater.uasset",
                    "Content/Materials/M_OpenWaterSheet.uasset", "Content/Materials/M_OpenWaterSpray.uasset",
                    "Content/Materials/M_OpenWaterPreview.uasset", "Content/Materials/RT_Field.uasset", "Shaders/OpenWater.usf",
                    "Content/Materials/M_OpenWaterSubmerged.uasset", "Shaders/OpenWaterDepth.usf",
                    "Content/Materials/M_OpenWaterSides.uasset", "Content/Materials/M_OpenWaterBreakers.uasset", "Shaders/OpenWaterBreakers.usf",
                    "Shaders/OpenWaterWind.ush", "Shaders/OpenWaterWindTest.usf", "Shaders/OpenWaterLight.usf",
                    "Shaders/OpenWaterCausticPattern.ush",
                    "Content/Materials/M_OpenWaterUnderwater.uasset", "Source/OpenWater/Private/OpenWaterWindTest.cpp",
                    "Source/OpenWater/Public/OpenWaterBreakers.h", "Source/OpenWater/Public/OpenWaterDomain.h"]
    if any(prefix + item not in entries for item in required):
        raise RuntimeError(f"Invalid {name} archive")
    if any(re.search(r"/(Saved|Binaries|Intermediate|build|DerivedDataCache)/", n) for n in entries):
        raise RuntimeError("Generated folder in archive")
    if runtime and any("WaterLab" in n or "OpenWaterAgents" in n for n in entries):
        raise RuntimeError("Host or editor asset in runtime plugin")
    checked_zip(OUT / ARCHIVES[name], entries)

if __name__ == "__main__":
    try:
        entries = manifest()
        package(entries, True)
        package(entries, False)
    except Rejected as error:
        sys.exit(f"Archive rejected. {error}")
    except Exception as error:
        sys.exit(f"Archive verification incomplete. {type(error).__name__}")
