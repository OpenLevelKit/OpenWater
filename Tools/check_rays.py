"""Check wave geometry and aerated water in optional UE 5.9 D3D12 stills."""
import json
from pathlib import Path
import statistics
import struct

from check_render import ROOT, luma, metrics, patch, read_frame

# Measured on 320 x 180 area averages. Keep the fixed bank as a control
# for changes in the camera, light or exposure that could pass as motion.
def regions(frame):
    return dict(water=patch(frame,235,54,80,25), offshore=patch(frame,232,26,69,17),
                bank=patch(frame,12,28,54,27), foam=patch(frame,187,95,62,25),
                sky=patch(frame,164,3,59,12))


def check_material(pixels,name):
    # A first launch can finish every path sample using Unreal's gray
    # checkerboard. Check the clear cove even in the negative controls.
    r,g,b = [statistics.mean(pixels[i::3]) for i in range(3)]
    if g-r < 18 or b-r < 15:
        raise ValueError(f"Missing water material or unexpected lighting in {name}")


def compare(current,flat,earlier):
    result = {}
    for key,other in (("flat",flat),("earlier",earlier)):
        difference = metrics(current,other)["mean_abs_difference"]
        if difference["water"] < 10 or difference["offshore"] < 6:
            raise ValueError(f"Missing wave displacement or motion against {key}")
        if difference["bank"] > 3 or difference["sky"] > 2:
            raise ValueError(f"Unstable bank or sky against {key}")
        result[key] = difference
    if statistics.mean(current["sky"]) < 125:
        raise ValueError("Check the path-traced water and atmosphere")
    foam = current["foam"]
    bright = sum(min(rgb)>192 for rgb in struct.iter_unpack("BBB",foam))/(len(foam)//3)
    if not .02 < bright < .22:
        raise ValueError(f"Missing or blown out foam on the approaching crest ({bright:.2%})")
    return dict(mean_absolute_change=result,bright_foam_fraction=round(bright,4))


def film_edge(pixels):
    """Track the bright step along the wetted sand left of the swash."""
    # Average eight rows at a time and look across a 4 px boundary in
    # each band. Follow the curving wet front within a 27 px corridor.
    scores = []
    for y in range(0,57,4):
        row = [statistics.mean(pixels[r*64+x] for r in range(y,y+8)) for x in range(64)]
        scores.append(max((sum(row[x:x+4])-sum(row[x-4:x]))/4 for x in range(17,44)))
    jump = round(statistics.mean(scores),2)
    if jump > 12:
        raise ValueError(f"Hard transition at the wet sand ({jump}/255)")
    return jump


def comparison_views():
    beach = "Frame343/"
    eye = "Dive/Eye0/Frame343/"
    path_eye = "Dive/Eye0/NoView/Frame343/Path96"
    return dict(title="Tidepool Cove",views=[
        dict(title="Beach",focus="72% 57%",file=beach+"Path96",label="Path tracer",
             modes={beach+"Lumen":"Hardware Lumen","../"+beach+"Lumen":"Standard Lumen",
                    beach+"Path96-Flat":"Path tracer · flat mesh","Frame247/Path96":"Path tracer · earlier wave"},
             description="Frame 343. Watch the crest beside the two right-hand rocks and the swell beyond. The flat control disables ray displacement on both meshes. The earlier view is frame 247."),
        dict(title="Waterline",focus="26% 80%",file=path_eye,label="Path tracer",
             modes={eye+"Lumen":"Hardware Lumen","../"+eye+"Lumen":"Standard Lumen"},
             description="Frame 343 at mean water level. Compare the submerged rock and the far-bank reflection. Lumen uses the real-time waterline pass. The path tracer follows refracted rays instead.")
    ])


def main():
    folder = ROOT / "Shore" / "RayTracing"
    config = comparison_views()
    beach = {}
    for view in config["views"]:
        for name in [view["file"],*view["modes"]]:
            frame = read_frame(folder / (name+".png"))
            if view["title"] == "Beach":
                sample = beach[name] = regions(frame)
                check_material(sample["water"],name)
                check_material(sample["offshore"],name+" offshore")
            else:
                check_material(patch(frame,101,114,95,43),name)
    report = compare(beach["Frame343/Path96"],beach["Frame343/Path96-Flat"],beach["Frame247/Path96"])
    corner = luma(folder / "Frame343" / "Path96.png","crop=64:64:327:693",64*64)
    report["wet_sand_step"] = film_edge(corner)
    html = Path(__file__).with_name("compare.html").read_text(encoding="utf-8")
    (folder/"index.html").write_text(html.replace("__CONFIG__",json.dumps(config)),encoding="utf-8")
    (folder/"comparison.json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
    print("Path tracing checks passed",report)
    print(folder/"index.html")


if __name__ == "__main__":
    main()
