"""Save matched appearance-suite PNGs and compare two snapshots offline."""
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
              "Inspect the sun glints, the bed through moving water and the shadows beside the bank."),
    "Shore": ("Tidepool Cove · beach", "56% 62%",
              "Follow the foam from the crest to the edge of the wet sand."),
    "Falls": ("Fern Falls", "53% 57%",
              "Compare falling water, the impact plume and the foam spreading into the pool."),
    "Inlet": ("Driftwood Inlet", "68% 32%",
              "Check the river mouth and the change from simulated water to distant swell."),
    "Survey": ("Survey Launch", "58% 50%",
               "Check reflections around the hull and the tracking of foam in the wake."),
}


def snapshot(destination, root=ROOT):
    sources = {key: root/key/"Lumen.png" for key in CAMERAS}
    sources["Eye343"] = root/"Shore"/"Dive"/"Eye0"/"Frame343"/"Lumen.png"
    for source in sources.values():
        require_native_frame(source)
    destination.mkdir(parents=True,exist_ok=False)
    for key,source in sources.items():
        shutil.copyfile(source,destination/(key+".png"))


def page(output, before, after):
    def url(file):
        require_native_frame(file)
        # Browsers resolve local URLs relative to the comparison page.
        relative = Path(os.path.relpath(file,output.parent)).as_posix()
        return quote(relative[:-4],safe="/")

    views = []
    for key,(title,focus,description) in CAMERAS.items():
        views.append(dict(title=title,focus=focus,description=description,label="Before",
                          file=url(before[key]),modes={url(after[key]):"After"}))
    config = json.dumps(dict(title="Water study",views=views),ensure_ascii=False)
    template = Path(__file__).with_name("compare.html").read_text(encoding="utf-8")
    output.write_text(template.replace("__CONFIG__",config),encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination",type=Path,help="A new directory for the six current frames")
    parser.add_argument("--before",type=Path,help="Snapshot saved by a previous run")
    args = parser.parse_args()
    def paths(folder):
        return {key:folder/(key+".png") for key in CAMERAS}
    if args.before:
        for source in paths(args.before).values():
            require_native_frame(source)
    snapshot(args.destination)
    if args.before:
        output = args.destination/"index.html"
        page(output,paths(args.before),paths(args.destination))
        print(output)
    else:
        print(args.destination)


if __name__=="__main__":
    main()
