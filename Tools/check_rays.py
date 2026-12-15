"""Check wave geometry and aerated water in optional UE 5.9 D3D12 stills."""
import json
from pathlib import Path
import statistics
import struct
from typing import NamedTuple

from check_render import ROOT, check_stone, creek_sample, luma, metrics, patch, read_frame
from check_ripples import check_face, check_rim, face_bands, face_rows, rim_frame


# Explicit frame folders keep a lighting study away from default captures.
class Shot(NamedTuple):
    title: str
    scene: str
    frame: int
    option: str
    focus: str
    patch: tuple[int,int,int,int]
    notes: str
    film: bool = False

    def files(self):
        root = "../../"+self.scene+"/" if self.scene!="Shore" else "../"
        traced = root+"RayTracing/" if self.scene!="Shore" else ""
        sub = self.option+"/" if self.option else ""
        if self.option=="Underwater":
            sub = "Dive/" if self.film else "Dive/Eye0/"
        image = ("FilmFrame" if self.film else "Frame")+f"{self.frame}/"
        live = sub+image+"Lumen"
        offline = sub+("NoView/" if self.option=="Underwater" else "")+image+"Path96"
        return traced+offline,traced+live,root+live


CAMERAS = {
    "beach": Shot("Tidepool Cove","Shore",343,"","72% 57%",(235,54,80,25),
        "Follow the crest past the two right-hand rocks. The flat control disables displacement on both ray meshes. Frame 247 shows the earlier wave."),
    "opening": Shot("The near rock","Shore",0,"Underwater","18% 79%",(17,123,60,50),
        "Follow the shadow under the rock on the left. The path tracer sees a brighter sandy floor through the water.",film=True),
    "waterline": Shot("Waterline","Shore",343,"Underwater","26% 80%",(101,114,95,43),
        "Compare the submerged rock and the far-bank reflection. Lumen uses the real-time waterline pass. The path tracer follows refracted rays."),
    "sunset": Shot("Sunset","Shore",343,"Sunset","66% 57%",(178,56,106,40),
        "Check the crest against the reflected sun. Look at the shadow detail underneath the rocks."),
    "crest": Shot("Sunset breaker","Shore",248,"Breakers","66% 69%",(190,118,90,23),
        "Look along the steep face and the white water below it. The film changes the skylight at the preceding cut.",film=True),
    "inlet": Shot("Driftwood Inlet","Inlet",486,"","52% 70%",(146,57,114,32),
        "Look at the river entering the surf and the water through the gap in the rocks."),
    "creek": Shot("Forest Creek","Creek",135,"","50% 70%",(125,113,60,51),
        "Watch the top of the submerged stone just below center. Check the gravel behind it in each lighting mode."),
    "falls": Shot("Fern Falls","Falls",135,"","52% 72%",(132,131,56,23),
        "Compare the descending sheet, the splash and the reflection in the pool."),
    "buoy": Shot("Survey Launch","Survey",90,"Buoy","43% 67%",(152,63,134,58),
        "Look for the moving wake passing the floating buoy. Each capture runs the physics simulation again."),
}


# Measured on 320 x 180 area averages. Keep the fixed bank as a control
# for changes in the camera, light or exposure that could pass as motion.
def regions(frame):
    return dict(water=patch(frame,*CAMERAS["beach"].patch), offshore=patch(frame,232,26,69,17),
                bank=patch(frame,12,28,54,27), foam=patch(frame,187,95,62,25),
                sky=patch(frame,164,3,59,12))


def check_material(pixels,name,camera="beach"):
    # A first launch can finish every path sample using Unreal's gray
    # checkerboard. Check the clear cove even in the negative controls.
    r,g,b = [statistics.mean(pixels[i::3]) for i in range(3)]
    if camera in ("creek","falls","sunset","crest"):
        # The forest canopy and the low sun change the reflected color.
        if g <= r or statistics.mean(pixels) < 80 or statistics.pstdev(pixels[1::3]) < 10:
            raise ValueError(f"Missing water, texture or environment lighting in {name}")
    elif g-r < 18 or b-r < 15:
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


def compare_raw(current,unfiltered):
    # Average over small patches to separate a lighting or geometry change
    # from the high-frequency noise of a 96-sample unfiltered frame.
    error = metrics(current,unfiltered)["mean_abs_difference"]
    if max(error.values()) > 4:
        raise ValueError(f"Unstable denoised reference against raw samples ({error})")
    return error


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


def compare_film(shot, still, first, following):
    """The same eye and step must agree more closely than even the next frame."""
    def regions(image):
        return dict(water=patch(image,*shot.patch), frame=image)
    sample = regions(still)
    delta, adjacent = [metrics(sample,regions(image))["mean_abs_difference"] for image in (first,following)]
    for name,limit in (("frame",1),("water",2)):
        if delta[name]>limit or delta[name]>=adjacent[name]*.5:
            raise ValueError(f"Check {shot.title} camera and timing in {name} ({delta} vs {adjacent})")
    return dict(first=delta, following=adjacent)


def comparison_views():
    views = []
    for key,shot in CAMERAS.items():
        path,hardware,standard = shot.files()
        modes = {hardware:"Hardware Lumen",standard:"Standard Lumen"}
        if key=="beach":
            modes[path+"-Raw"] = "Path tracer · unfiltered"
            modes[path+"-Flat"] = "Path tracer · flat mesh"
            modes["Frame247/Path96"] = "Path tracer · earlier wave"
        kind = "Film frame" if shot.film else "Frame"
        views.append(dict(key=key,title=shot.title,focus=shot.focus,file=path,label="Path tracer",modes=modes,
                          description=f"{kind} {shot.frame}. {shot.notes}"))
    return dict(title="OpenWater",views=views)


def main():
    folder = ROOT / "Shore" / "RayTracing"
    config = comparison_views()
    beach = {}
    stones, opening, replay, foam = {}, {}, {}, {}
    for view in config["views"]:
        key = view["key"]
        shot = CAMERAS[key]
        for name in [view["file"],*view["modes"]]:
            image = folder / (name+".png")
            frame = read_frame(image)
            label = view["modes"].get(name,view["label"])
            if key=="crest":
                sample = face_bands(face_rows(image),shot.frame)
                foam[label] = check_face(sample,name,traced=name==view["file"])
            if key=="opening":
                opening[label] = check_rim(rim_frame(image),name,opening=True)
            if shot.film and name==shot.files()[1]:
                reel = image.parent.parent/"Samples"
                replay[key] = compare_film(shot,frame,read_frame(reel/f"Frame{shot.frame:04d}.png"),
                                           read_frame(reel/f"Frame{shot.frame+1:04d}.png"))
            if key=="creek" and name in view["modes"]:
                sample, _ = creek_sample(image)
                stones[view["modes"][name]] = check_stone(sample,name)
            if key=="beach":
                sample = beach[name] = regions(frame)
                check_material(sample["water"],name)
                check_material(sample["offshore"],name+" offshore")
            else:
                check_material(patch(frame,*shot.patch),name,key)
    report = compare(beach["Frame343/Path96"],beach["Frame343/Path96-Flat"],beach["Frame247/Path96"])
    report["opening"] = opening
    report["film_replay"] = replay
    report["breaker_foam"] = foam
    report["creek_stone"] = stones
    report["denoised_vs_raw"] = compare_raw(beach["Frame343/Path96"],beach["Frame343/Path96-Raw"])
    corner = luma(folder / "Frame343" / "Path96.png","crop=64:64:327:693",64*64)
    report["wet_sand_step"] = film_edge(corner)
    html = Path(__file__).with_name("compare.html").read_text(encoding="utf-8")
    (folder/"index.html").write_text(html.replace("__CONFIG__",json.dumps(config)),encoding="utf-8")
    (folder/"comparison.json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
    print("Path tracing checks passed",report)
    print(folder/"index.html")


if __name__ == "__main__":
    main()
