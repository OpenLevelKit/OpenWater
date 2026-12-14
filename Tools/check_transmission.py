"""Compare submerged RGBA with an opaque silhouette and ordinary translucency."""
import json
from pathlib import Path
import statistics
import struct

from check_dive import difference
from check_render import ROOT, patch, read_frame
from unreal_log import read_log

CASES = ("Layer", "Solid", "Empty", "Standard", "Restored", "Replaced", "PosedLayer", "PosedSolid", "Faint")


def red(frame, rect):
    return statistics.mean(r - .5*(g+b) for r,g,b in struct.iter_unpack("BBB",patch(frame,*rect)))


def silhouette(frame):
    # Exclude the small disc in air and the warm fringe at the far bank.
    return {i for i,(r,g,b) in enumerate(struct.iter_unpack("BBB",patch(frame,95,33,165,106)))
            if r - .5*(g+b) > 40}


def overlap(layer, solid):
    a, b = silhouette(layer), silhouette(solid)
    if not 5600 < len(b) < 9600:
        raise ValueError(f"Missing opaque reference, got {len(b)} pixels")
    return round(len(a & b)/len(a | b),5)


def assess(frames):
    disc = (105,83,25,18)
    bar = (156,84,7,24)
    air = (50,73,20,10)
    # Average open water over strips around the fixture. Tiny reflection
    # patches can vary with stochastic Lumen history, even on an opaque control.
    surround = ((10,8,300,20), (10,32,82,25), (260,30,50,103), (14,94,49,33), (14,148,290,24))
    strength = {name:round(red(frame,disc),3) for name,frame in frames.items()}
    layer = frames["Layer"]
    empty = frames["Empty"]
    solid = frames["Solid"]
    for name in ("Empty","Standard","Restored"):
        if strength[name]>-30 or abs(strength[name]-strength["Empty"])>3:
            raise ValueError(f"Unexpected red in {name} after occlusion {strength}")
    if min(strength[name] for name in ("Layer","Solid","Replaced","PosedLayer","PosedSolid"))<60:
        raise ValueError(f"Submerged marker is missing {strength}")
    if not strength["Empty"]+20 < strength["Faint"] < strength["Layer"]-20:
        raise ValueError(f"Tint opacity ignored {strength}")
    for name,frame in frames.items():
        if red(frame,air)<120 or abs(red(frame,air)-red(empty,air))>12:
            raise ValueError(f"Incorrect marker above the water for {name}")
        if red(frame,bar)>32:
            raise ValueError(f"Marker leaks through the bar for {name}")
        if not name.startswith("Posed"):
            change = difference(frame,empty)
            if statistics.mean(patch(change,*bar))>1:
                raise ValueError(f"Occluder changed in {name}")
            if statistics.mean(b"".join(patch(change,*rect) for rect in surround))>1.5:
                raise ValueError(f"Open water changed outside the marker in {name}")
    scores = dict(layer=overlap(layer,solid),
                  posed=overlap(frames["PosedLayer"],frames["PosedSolid"]),
                  replaced=overlap(frames["Replaced"],solid))
    if min(scores.values())<.965 or scores["replaced"]<.99:
        raise ValueError(f"Submerged outline does not follow the refracted shape {scores}")
    return dict(overlap=scores,red_contrast=strength)


def main():
    folder = ROOT/"Shore"/"Off"/"Transmission"
    for name in CASES:
        active = int(name.endswith("Layer") or name=="Faint")
        if f"WaterLab: Transmission {name} active={active}" not in read_log(folder/f"{name}.log"):
            raise ValueError(f"Missing transmission marker for {name}")
    results = assess({name:read_frame(folder/f"{name}.png") for name in CASES})
    (folder/"transmission.json").write_text(json.dumps(results,indent=2)+"\n",encoding="utf-8")
    controls = {"Standard":"Ordinary translucency", "Solid":"Opaque reference", "Faint":"Lower opacity",
                "Empty":"Marker removed", "Restored":"Original restored", "Replaced":"Game replacement"}
    near = dict(title="At the origin", label="Submerged layer", file="Layer", modes=controls,focus="50% 46%",
                description="The larger disc is below water. The bar blocks it. The smaller disc is in air.")
    far = dict(title="125 km up, rotated 71°",label="Submerged layer",file="PosedLayer",
               modes={"PosedSolid":"Opaque reference"},focus="50% 46%",
               description="Only the simulation, camera, bar and markers moved. Compare the silhouette across the water.")
    template = Path(__file__).with_name("compare.html").read_text(encoding="utf-8")
    config = dict(title="Through the water",views=[near,far])
    (folder/"index.html").write_text(template.replace("__CONFIG__",json.dumps(config)),encoding="utf-8")
    print("Translucent layers passed",results)


if __name__=="__main__":
    main()
