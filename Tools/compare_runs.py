"""Compare native WaterLab shots across builds or renderers offline."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
from urllib.parse import quote

from check_rays import CAMERAS as RAY_CAMERAS
from check_render import ROOT, require_native_frame
from unreal_log import read_log

# Frame names, zoom centers and features to inspect at the default cameras.
CAMERAS = {
    "Eye343": ("Tidepool Cove · waterline", "26% 83%",
               "Frame 343. Look for repeating ripples, the shape of the submerged rock and the reflected sky beside it."),
    "Creek": ("Forest Creek", "51% 75%",
              "Follow the top of the stone below center. Compare its outline, the sun glints and the shadows beside the bank."),
    "Shore": ("Tidepool Cove · beach", "56% 62%",
              "Follow the foam from the crest to the edge of the wet sand."),
    "Falls": ("Fern Falls", "53% 57%",
              "Compare falling water, the impact plume and the foam spreading into the pool."),
    "Inlet": ("Driftwood Inlet", "68% 32%",
              "Check the river mouth and the change from simulated water to distant swell."),
    "Survey": ("Survey Launch", "58% 50%",
               "Check reflections around the hull and the tracking of foam in the wake."),
}
TITLES = {"": "Water study", "Portable": "CPU water · Windows D3D12",
          "MobilePreview": "CPU water · Windows ES3.1 preview"}
OPENING = ("Tidepool Cove · near rock", "17% 79%",
           "Frame 0. Follow the shadow beneath the rock on the left. Select Detail for a closer look at the submerged ledge.")


def cameras(mode, opening=False):
    views = dict(CAMERAS)
    if mode:
        # The CPU suite captures the moving dive but skips the fixed waterline.
        del views["Eye343"]
    if mode=="MobilePreview":
        views["Sunset"] = ("Tidepool Cove · sunset", "18% 88%",
                           "Frame 340. Look for angular glints in the wet sand as the water retreats.")
    return {"Opening":OPENING,**views} if opening else views


def recording(source, root):
    """Keep only relative filenames and renderer facts from the launch log."""
    entry = {"source":source.relative_to(root).as_posix()}
    log = source.with_suffix(".log")
    if source.parent.name=="Samples":
        log = source.parent/"reel.log"
    elif source.parent.name=="Clip120":
        log = source.parent/"Lumen.log"
    elif source.parent.name=="Delivery":
        log = source.parent.with_suffix(".log")
    if log.is_file():
        text = read_log(log)
        for key,pattern in (
            ("view",r"WaterLab: View (\w+ \d+ x \d+, camera=\d+, optics=\d+)"),
            ("grid",r"WaterLab: Grid (\d+ x \d+, cell [\d.]+ m)"),
            ("rhi",r"LogRHI: RHI (\w+ with Feature Level \w+) is supported and will be used"),
        ):
            match = re.search(pattern,text)
            if match:
                entry[key] = match[1]
    return entry


def snapshot(destination, root=ROOT, mode=""):
    if mode:
        sources = {key:root/key/mode/"Base.png" for key in cameras(mode)}
        sources["Creek"] = root/"Creek"/mode/"Clear.png"
        sources["Falls"] = root/"Falls"/mode/"Delivery"/"Frame0060.png"
        if "Sunset" in sources:
            sources["Sunset"] = root/"Shore"/mode/"Samples"/"Frame0340.png"
    else:
        sources = {key:root/key/"Lumen.png" for key in CAMERAS}
        sources["Eye343"] = root/"Shore"/"Dive"/"Eye0"/"Frame343"/"Lumen.png"
    opening = root/"Shore"/mode/"Dive"/"Samples"/"Frame0000.png"
    if opening.is_file():
        sources["Opening"] = opening
    save_frames(destination,root,{mode+key:source for key,source in sources.items()})


def save_frames(destination, root, sources):
    for source in sources.values():
        require_native_frame(source)
    destination.mkdir(parents=True,exist_ok=False)
    inputs = {}
    for key,source in sources.items():
        file = destination/(key+".png")
        shutil.copyfile(source,file)
        inputs[file.name] = dict(recording(source,root),sha256=hashlib.sha256(file.read_bytes()).hexdigest())
    (destination/"inputs.json").write_text(json.dumps(inputs,indent=2)+"\n",encoding="utf-8")


def snapshot_paths(folder, mode=""):
    """Legacy snapshots have neither hashes nor an opening frame."""
    manifest = folder/"inputs.json"
    inputs = json.loads(manifest.read_text(encoding="utf-8")) if manifest.is_file() else None
    near = mode+"Opening.png"
    opening = near in inputs if inputs is not None else (folder/near).is_file()
    paths = {key:folder/(mode+key+".png") for key in cameras(mode,opening)}
    for file in paths.values():
        require_native_frame(file)
        if inputs is not None and inputs.get(file.name,{}).get("sha256")!=hashlib.sha256(file.read_bytes()).hexdigest():
            raise ValueError(f"Snapshot was changed or is incomplete at {file}")
    return paths


def page(output, before, after, mode=""):
    def url(file):
        require_native_frame(file)
        # Browsers resolve local URLs relative to the comparison page.
        relative = Path(os.path.relpath(file,output.parent)).as_posix()
        return quote(relative[:-4],safe="/")

    views = []
    for key,(title,focus,description) in cameras(mode,"Opening" in before and "Opening" in after).items():
        views.append(dict(key=key.lower(),title=title,focus=focus,description=description,label="Before",
                          split=25 if key=="Opening" else 50,
                          file=url(before[key]),modes={url(after[key]):"After"}))
    return write_page(output,TITLES[mode],views)


def write_page(output, title, views):
    config = json.dumps(dict(title=title,views=views),ensure_ascii=False)
    template = Path(__file__).with_name("compare.html").read_text(encoding="utf-8")
    output.write_text(template.replace("__CONFIG__",config),encoding="utf-8")
    return output


# The appearance, Vulkan, DXR and staged runs share the same film cameras.
# Every CPU renderer also captures these three views from the dive.
SHOTS = {
    "opening": ("Shore","Dive/Samples/Frame0000",*OPENING),
    "entry": ("Shore","Dive/Samples/Frame0082","Tidepool Cove · entering the water","47% 43%",
              "Frame 82. Look for a second outline as the surface passes the camera."),
    "reflection": ("Shore","Dive/Samples/Frame0150","Tidepool Cove · reflected sand","68% 22%",
                   "Frame 150. Look up at the bands of light reflected in the wave on the right."),
    "crest": ("Shore","Breakers/Samples/Frame0248","Tidepool Cove · breaking wave","76% 72%",
              "Frame 248. Follow the fine foam immediately below the crest."),
    "sunset": ("Shore","Breakers/Samples/Frame0469","Tidepool Cove · sunset","59% 70%",
               "Frame 469. Compare the shapes and brightness of the glints."),
    "creek": ("Creek","Samples/Frame0030",*CAMERAS["Creek"][:2],"Frame 30. "+CAMERAS["Creek"][2]),
    "wake": ("Survey","Frame90/Clip120/Frame0090","Survey Launch · wake","59% 69%",
             "Frame 90. Compare the bands of reflected sunlight beside the hull."),
}
RENDERERS = {
    "vulkan": {"Vulkan":"Vulkan · software Lumen"},
    "rays": {"RayTracing":"D3D12 · hardware Lumen"},
    "distribution": {"Packaged":"Staged Windows game"},
    "mobile": {"Portable":"CPU · D3D12", "MobilePreview":"ES3.1 · simplified",
               "MobilePreview/Distortion":"ES3.1 · simplified with distortion",
               "MobilePreview/Deferred":"ES3.1 · full deferred",
               "MobilePreview/Forward":"ES3.1 · forward",
               "MobilePreview/Forward/Distortion":"ES3.1 · forward with distortion"},
}


def compare_renderers(destination, suites, root=ROOT):
    """Archive native shots from the requested suites with D3D12 as the reference."""
    views, sources = [], {}
    for key,(scene,stem,title,focus,note) in SHOTS.items():
        modes = {}
        dive = stem.startswith("Dive/")
        for suite in dict.fromkeys(suites):
            if suite=="mobile" and not dive:
                continue
            for folder,label in RENDERERS[suite].items():
                name = key+"-"+folder.replace("/","-")
                sources[name] = root/scene/folder/(stem+".png")
                modes[name] = label
        if not modes:
            continue
        if key in ("opening","crest") and "rays" in suites:
            path = RAY_CAMERAS[key].files()[0]
            sources[key+"-path"] = root/"Shore"/"RayTracing"/(path+".png")
            modes[key+"-path"] = "Path tracer · 96 samples"
        if dive and "mobile" in suites:
            note += (" CPU and ES3.1 use a coarser 96 × 72 grid, so the surface can move differently."
                     " ES3.1 is a Windows preview.")
        sources[key] = root/scene/(stem+".png")
        views.append(dict(key=key,title=title,focus=focus,description=note,label="D3D12 · software Lumen",
                          split=25 if key=="opening" else 50,file=key,modes=modes))
    save_frames(destination,root,sources)
    return write_page(destination/"index.html","Water renderers",views)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination",type=Path,help="A new directory for the current frames")
    parser.add_argument("--before",type=Path,help="Snapshot saved by a previous run")
    renderer = parser.add_mutually_exclusive_group()
    renderer.add_argument("--mobile",dest="mode",action="store_const",const="MobilePreview",
                          help="Use the Windows ES3.1 preview from the mobile suite")
    renderer.add_argument("--portable",dest="mode",action="store_const",const="Portable",
                          help="Use the D3D12 CPU views from the mobile suite")
    renderer.add_argument("--renderers",nargs="+",choices=tuple(RENDERERS),
                          help="Compare the appearance suite with these completed suites")
    args = parser.parse_args()
    if args.renderers:
        if args.before:
            parser.error("--before compares builds and cannot be used with --renderers")
        print(compare_renderers(args.destination,args.renderers))
        return
    mode = args.mode or ""
    if args.before:
        before = snapshot_paths(args.before,mode)
    snapshot(args.destination,mode=mode)
    if args.before:
        output = args.destination/"index.html"
        page(output,before,snapshot_paths(args.destination,mode),mode)
        print(output)
    else:
        print(args.destination)


if __name__=="__main__":
    main()
