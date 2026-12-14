"""Save matched desktop or CPU renders and compare two snapshots offline."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
from urllib.parse import quote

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
    if not mode:
        return {"Opening":OPENING,**CAMERAS} if opening else CAMERAS
    # The CPU suite captures the finite fall at full flow and omits the dive.
    views = {key:view for key,view in CAMERAS.items() if key!="Eye343"}
    if mode=="MobilePreview":
        views["Sunset"] = ("Tidepool Cove · sunset", "18% 88%",
                           "Frame 340. Look for angular glints in the wet sand as the water retreats.")
    return views


def recording(source, root):
    """Keep only relative filenames and renderer facts from the launch log."""
    entry = {"source":source.relative_to(root).as_posix()}
    log = source.with_suffix(".log")
    if source.parent.name=="Samples":
        log = source.parent/"reel.log"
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
        opening = root/"Shore"/"Dive"/"Samples"/"Frame0000.png"
        if opening.is_file():
            sources["Opening"] = opening
    for source in sources.values():
        require_native_frame(source)
    destination.mkdir(parents=True,exist_ok=False)
    inputs = {}
    for key,source in sources.items():
        file = destination/(mode+key+".png")
        shutil.copyfile(source,file)
        inputs[file.name] = dict(recording(source,root),sha256=hashlib.sha256(file.read_bytes()).hexdigest())
    (destination/"inputs.json").write_text(json.dumps(inputs,indent=2)+"\n",encoding="utf-8")


def snapshot_paths(folder, mode=""):
    """Legacy snapshots have neither hashes nor an opening frame."""
    manifest = folder/"inputs.json"
    inputs = json.loads(manifest.read_text(encoding="utf-8")) if manifest.is_file() else None
    opening = "Opening.png" in inputs if inputs is not None else (folder/"Opening.png").is_file()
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
    config = json.dumps(dict(title=TITLES[mode],views=views),ensure_ascii=False)
    template = Path(__file__).with_name("compare.html").read_text(encoding="utf-8")
    output.write_text(template.replace("__CONFIG__",config),encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination",type=Path,help="A new directory for the current frames")
    parser.add_argument("--before",type=Path,help="Snapshot saved by a previous run")
    renderer = parser.add_mutually_exclusive_group()
    renderer.add_argument("--mobile",dest="mode",action="store_const",const="MobilePreview",
                          help="Use the Windows ES3.1 preview from the mobile suite")
    renderer.add_argument("--portable",dest="mode",action="store_const",const="Portable",
                          help="Use the D3D12 CPU views from the mobile suite")
    args = parser.parse_args()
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
