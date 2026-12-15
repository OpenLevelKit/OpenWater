"""Refresh the offline WaterLab gallery from complete, verified in-engine films."""
import argparse
import json
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory

from check_dive import check_reflected_detail, detail_region, entry_edge
from check_film import check, distance, luma_frames, measure, metadata, shot, FPS, LENGTH, SHOTS
from check_render import read_rgb, require_native_frame
from check_ripples import check_face, face_bands, face_rows, inspect_region, RIM_LIMIT, RIM_REGION
from check_ripples import check_shelf, shelf_frame, SHELF_LIMIT, check_trough, trough_frame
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


def comparison_files(view):
    """Only include the named local stills and film used by this player entry."""
    key, clip = view["key"], view["clip"]
    panels = clip.get("panels", 2)
    images = [view["file"], *view["modes"]]
    available = len(images)
    for kind in ("bed","shelf","normals","traced","mobile"):
        if kind not in view:
            continue
        pair = view[kind]
        if not isinstance(pair, dict) or set(pair) != {"revised", "original"}:
            raise ValueError(f"Expected a pair of {kind} stills for {key}")
        images.extend([pair["revised"], pair["original"]])
    if (not re.fullmatch("[a-z-]+", key) or clip["file"] != f"../Docs/{key}-pair.mp4" or
            not all(type(n) is int for n in (panels, clip["first"], clip["key"])) or
            not 2 <= panels <= available or len(set(images)) != len(images) or
            not all(re.fullmatch(rf"\.\./Docs/{key}-[a-z-]+", path) for path in images) or
            clip["count"] != LENGTH or not 0 <= clip["first"] <= clip["key"] < clip["first"] + LENGTH):
        raise ValueError(f"Invalid comparison {key}")
    return [f"{key}-pair.mp4", *(Path(path).name+".png" for path in images)]


def comparisons():
    page = Path(__file__).with_name("compare.html").read_text(encoding="utf-8")
    block = re.search(r'<script id="examples" type="application/json">(.*?)</script>', page, re.S)
    if not block:
        raise ValueError("Missing comparison catalog")
    entries = json.loads(block[1])["views"]
    if not entries or len({v["key"] for v in entries}) != len(entries):
        raise ValueError("Missing or duplicate comparison")
    return entries


def check_panel(frames, still, key):
    """The opening still should match its own frame most closely, within encoding error."""
    check(shot(frames))
    errors = [distance(still, frame) for frame in frames]
    if errors[key] > 1 or errors[key] != min(errors):
        raise ValueError(f"Expected still at offset {key}, closest {errors.index(min(errors))}, "
                         f"mean luma error {errors[key]:.3f}")


def check_keyframes(indices):
    """Keep a backward step within half a second of a decodable frame."""
    if not indices or indices[0]!=0 or any(not 0<b-a<=FPS//2 for a,b in zip(indices,indices[1:]+[LENGTH])):
        raise ValueError("Expected a keyframe at the start and at least every half second")


def verify_seeking(path):
    data = json.loads(subprocess.check_output([
        "ffprobe", "-v", "error", "-select_streams", "v:0", "-skip_frame", "nokey",
        "-of", "json", "-show_entries", "frame=pts_time", str(path)]))
    try:
        check_keyframes([round(float(frame["pts_time"])*FPS) for frame in data.get("frames",[])])
    except (ValueError, KeyError) as exc:
        raise ValueError(f"Check seek points in {path.name}. {exc}") from exc


def check_overlap(first, second, offset, name, *, start=0):
    """One revised WaterLab recording should agree wherever the two crops overlap."""
    if not 0 <= offset < len(first) or len(first) != len(second):
        raise ValueError(f"Missing shared frames for {name}")
    for i, (a, b) in enumerate(zip(first[offset:], second[:len(first)-offset], strict=True), offset):
        error = distance(a, b)
        if error > 1:
            raise ValueError(f"Different revised dive in {name} at frame {start+i} (mean luma error {error:.3f})")


def verify_dive_clips(views):
    # Each revised panel is on the left. Match common rectangles across
    # the first two shots, even when the clips begin at different times.
    for source, key, shared, local in (
            ("ledge", "trough", (410,12,614,564), (0,0,614,564)),
            ("ledge", "dive", (202,0,822,160), (0,361,822,160)),
            ("dive", "reflection", (598,0,330,445), (0,131,330,445))):
        first, other = views[source], views[key]
        start = first["clip"]["first"]
        a = luma_frames(DOCS/comparison_files(first)[0], LENGTH, region=shared)
        b = luma_frames(DOCS/comparison_files(other)[0], LENGTH, region=local)
        check_overlap(a, b, other["clip"]["first"]-start, key, start=start)


def verify_comparisons():
    views = {view["key"]:view for view in comparisons()}
    for view in views.values():
        movie, *images = comparison_files(view)
        clip = view["clip"]
        panels = clip.get("panels", 2)
        key = clip["key"] - clip["first"]
        path = DOCS/movie
        meta = metadata(path, LENGTH)
        verify_seeking(path)
        if meta["width"]*9 != meta["height"]*16*panels:
            raise ValueError(f"Expected {panels} widescreen panels in {movie}")
        for image in images:
            require_native_frame(DOCS/image, height=meta["height"])
        if view["key"] == "ledge":
            # Both stills are native crops starting at (0,492). Check the order as well as the encoding.
            x, y, w, h = RIM_REGION
            after, before = [inspect_region(DOCS/name,(x,y-492,w,h))["brighter_right"]["rows"]
                             for name in images[:2]]
            if not after <= RIM_LIMIT < before:
                raise ValueError(f"Expected the wall only on the original ledge. Got {before} -> {after} rows")
            revised, original = (shelf_frame(DOCS/(Path(view["normals"][k]).name+".png"),cropped=True)
                                 for k in ("revised","original"))
            check_shelf(revised,0)
            if original["columns"]<=SHELF_LIMIT:
                raise ValueError(f"Expected a sharp sand ridge in the earlier WorldNormal view ({original})")
        if view["key"] == "trough":
            after, before = [trough_frame(DOCS/name,cropped=True) for name in images[:2]]
            check_trough(after,clip["key"])
            if before["columns"] < 800:
                raise ValueError(f"Expected the dark strip under the earlier crest ({before})")
            for side in ("revised","original"):
                entry_edge(DOCS/(Path(view["mobile"][side]).name+".png"),87,cropped=True,earlier=side=="original")
        if view["key"] == "reflection":
            # Native 1024 x 576 crops from (800,0) in the 1080p dive.
            x,y,w,h = detail_region(1080)
            for i,name in enumerate(images[:2]):
                rgb = read_rgb(DOCS/name, f"crop={w}:{h}:{x-800}:{y}", w*h, height=576)
                check_reflected_detail(rgb[1::3], False, earlier=i==1)
        if view["key"] == "face":
            for traced, pair in ((False, images[:2]), (True, images[-2:])):
                after, before = [face_bands(face_rows(DOCS/name,cropped=True),clip["key"]) for name in pair]
                check_face(after,pair[0],traced=traced)
                if before["down"] < .6:
                    raise ValueError(f"Expected stretched foam on the original wave in {pair[1]}")
        for i, image in enumerate(images[:panels]):
            frames = luma_frames(path, LENGTH, i, panels)
            still, = luma_frames(DOCS/image, 1)
            try:
                check_panel(frames, still, key)
            except ValueError as exc:
                raise ValueError(f"{image} in {movie} panel {i+1} failed. {exc}") from exc
        print(f"Verified {movie} with {panels} panels and stills at frame {clip['key']}", flush=True)
    verify_dive_clips(views)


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
    parser.add_argument("--check-pairs",action="store_true",help="Verify the bundled comparison videos and their stills")
    args = parser.parse_args()
    if args.check_pairs:
        if args.keys or args.render or args.skip_build:
            parser.error("--check-pairs runs on the existing comparisons")
        return verify_comparisons()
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
