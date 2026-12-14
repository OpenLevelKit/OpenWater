"""Save matched desktop or CPU renders and compare two snapshots offline."""
import argparse
import json
import os
from pathlib import Path
import shutil
from urllib.parse import quote

from check_render import ROOT, require_native_frame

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


def cameras(mode):
    if not mode:
        return CAMERAS
    # The CPU suite captures the finite fall at full flow and omits the dive.
    views = {key:view for key,view in CAMERAS.items() if key!="Eye343"}
    if mode=="MobilePreview":
        views["Sunset"] = ("Tidepool Cove · sunset", "18% 88%",
                           "Frame 340. Look for angular glints in the wet sand as the water retreats.")
    return views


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
    for source in sources.values():
        require_native_frame(source)
    destination.mkdir(parents=True,exist_ok=False)
    for key,source in sources.items():
        shutil.copyfile(source,destination/(mode+key+".png"))


def page(output, before, after, mode=""):
    def url(file):
        require_native_frame(file)
        # Browsers resolve local URLs relative to the comparison page.
        relative = Path(os.path.relpath(file,output.parent)).as_posix()
        return quote(relative[:-4],safe="/")

    views = []
    for key,(title,focus,description) in cameras(mode).items():
        views.append(dict(title=title,focus=focus,description=description,label="Before",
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
    def paths(folder):
        return {key:folder/(mode+key+".png") for key in cameras(mode)}
    if args.before:
        for source in paths(args.before).values():
            require_native_frame(source)
    snapshot(args.destination,mode=mode)
    if args.before:
        output = args.destination/"index.html"
        page(output,paths(args.before),paths(args.destination),mode)
        print(output)
    else:
        print(args.destination)


if __name__=="__main__":
    main()
