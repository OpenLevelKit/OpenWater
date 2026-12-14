"""Refresh the offline WaterLab gallery from complete, verified in-engine films."""
import argparse
import json
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory

from check_film import check, measure, LENGTH, SHOTS
from openwater_version import ROOT

DOCS = ROOT / "Docs"


def scenes():
    # The offline page works over file:// without a server or a second manifest.
    page = (DOCS/"gallery.html").read_text(encoding="utf-8")
    entries = json.loads(re.search(r"^const scenes = (\[.*?^\])$", page, re.M | re.S)[1])
    for key in ("key", "clip", "still", "movie"):
        if len(set(s[key] for s in entries)) != len(entries):
            raise ValueError(f"Duplicate gallery {key}")
    for s in entries:
        review = s.get("review",["NoReflections.png","compare.html"])
        if (len(review)!=2 or not re.fullmatch(r"(?:[A-Za-z]+/)*[A-Za-z0-9]+\.(png|mp4)",review[0]) or
                not re.fullmatch(r"(?:[A-Za-z]+/)*(?:compare|index)\.html",review[1])):
            raise ValueError(f"Invalid comparison target for {s['key']}")
        if (not all(re.fullmatch("[a-z-]+", s[k]) for k in ("key","clip","still")) or
                not re.fullmatch(r"[A-Za-z]+/(?:[A-Za-z]+/)?OpenWater[A-Za-z]*", s["movie"]) or
                s.get("option") not in (None, "Tank", "Underwater", "Outlet", "Buoy", "Breakers") or
                not 0 <= s["frame"] < LENGTH * SHOTS or not (DOCS/(s["guide"]+".md")).is_file()):
            raise ValueError(f"Invalid gallery entry {s['key']}")
    return {s["key"]:s for s in entries}


def previews(scene):
    return scene["still"]+".jpg", scene["clip"]+"-motion.webp"


def check_clip(path):
    """Check the animated WebP frame count and timing without a browser or decoder."""
    data = path.read_bytes()
    length = int.from_bytes(data[4:8], "little") + 8
    if data[:4] != b"RIFF" or data[8:12] != b"WEBP" or length != len(data):
        raise ValueError(f"Truncated WebP at {path}")
    durations = []
    pos = 12
    while pos + 8 <= length:
        size = int.from_bytes(data[pos+4:pos+8], "little")
        if data[pos:pos+4] == b"ANMF":
            durations.append(int.from_bytes(data[pos+20:pos+23], "little"))
        pos += 8 + size + size%2
    if pos != length or len(durations) != 96 or set(durations) != {83,84} or abs(sum(durations)-8000) > 1:
        raise ValueError(f"Expected eight seconds of motion at 12 fps in {path}")


def refresh(scene):
    movie = ROOT/"build"/(scene["movie"]+".mp4")
    report = measure(movie)
    if (report["video"]["width"],report["video"]["height"]) != (1920,1080):
        raise ValueError(f"Expected a 1080p film at {movie}")
    for stats in report["shots"]:
        check(stats)

    poster, preview = previews(scene)
    source = ["ffmpeg", "-v", "error", "-xerror", "-threads", "4", "-i", str(movie)]
    # Keep the middle two seconds of each camera at the original speed.
    cuts = f"select='between(mod(n,{LENGTH}),30,89)',setpts=N/(30*TB),fps=12"
    with TemporaryDirectory(dir=ROOT/"build") as temp:
        dest = Path(temp)
        subprocess.run(source+["-vf",f"select='eq(n,{scene['frame']})',scale=1600:900:flags=lanczos",
                        "-frames:v","1","-q:v","2",str(dest/poster)],check=True)
        subprocess.run(source+["-vf",cuts+",scale=640:360:flags=area", "-c:v","libwebp_anim",
                        "-quality","77","-loop","0",str(dest/preview)],check=True)
        check_clip(dest/preview)
        for name in (poster,preview):
            (dest/name).replace(DOCS/name)
    print("Refreshed",poster,preview,flush=True)


def main():
    catalog = scenes()
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("keys", nargs="*", help="Scene keys, default all. Choose from "+", ".join(catalog))
    parser.add_argument("--render",action="store_true",help="Render each 16 s film in WaterLab first")
    parser.add_argument("--skip-build",action="store_true",help="Reuse an existing WaterLab build with --render")
    args = parser.parse_args()
    if set(args.keys)-catalog.keys():
        parser.error("Unknown gallery scene")
    shell = shutil.which("pwsh.exe") or "powershell.exe"
    for index, key in enumerate(args.keys or catalog):
        scene = catalog[key]
        if args.render:
            command = [shell,"-NoProfile","-File","Tools/creek.ps1","Reel","-Scene",scene["movie"].split("/")[0]]
            if "option" in scene:
                command.append("-"+scene["option"])
            if index or args.skip_build:
                command.append("-SkipBuild")
            subprocess.run(command,cwd=ROOT,check=True)
        refresh(scene)


if __name__ == "__main__":
    main()
