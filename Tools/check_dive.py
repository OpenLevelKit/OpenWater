"""Measure fixed views and a moving waterline crossing in Tidepool Cove."""
import argparse
import json
from pathlib import Path
import statistics

from check_render import ROOT, patch, read_frame


def difference(control, treated):
    if len(control) != 320*180*3 or len(treated) != len(control):
        raise ValueError("Expected matched RGB frames")
    return bytes(abs(a-b) for a,b in zip(control, treated))


def compare(control, treated):
    change = difference(control, treated)
    rows = [statistics.mean(patch(change,0,y,320,1)) for y in range(180)]
    return dict(frame=statistics.mean(rows), top=statistics.mean(rows[:85]),
                bottom=statistics.mean(rows[105:]), changed_rows=sum(d>5 for d in rows))


def waterline_row(control, treated):
    """First scanline reaching half the underwater contrast, in a 320 x 180 reduction."""
    change = difference(control, treated)
    rows = [statistics.mean(patch(change,0,y,320,1)) for y in range(180)]
    reference = statistics.mean(rows[125:170])
    if reference < 15 or statistics.mean(rows[:80]) > 1.5:
        raise ValueError("Expected a dry upper view and a visible submerged region")
    return next(i for i,level in enumerate(rows) if level >= reference*.5)


def check_precision(near, far):
    # A level plane with the eye 3.75 mm above it and a two-degree
    # upward pitch places the transition around row 101.
    if not 99 <= near <= 104 or abs(near-far) > 1:
        raise ValueError(f"Waterline at near row {near}, distant row {far}")
    return dict(near=near,far=far,shift_rows=far-near)


def precision(folder):
    def measure(name):
        return waterline_row(read_frame(folder/(name+"-Control.png")),read_frame(folder/(name+".png")))
    return check_precision(measure("Near"),measure("Far"))


def check(views):
    if views[54]["frame"] > 1.5:
        raise ValueError("Visible change above the water")
    line = views[0]
    if line["top"] > 1.5 or line["bottom"] < 12 or not 80 <= line["changed_rows"] <= 90:
        raise ValueError("Waterline moved away from the near-plane intersection")
    if views[-65]["frame"] < 12 or views[-65]["bottom"] < 12:
        raise ValueError("No visible underwater attenuation")


def check_entry(entering):
    # Camera 0, frame 82. The line crosses a dark rock. An abrupt offset
    # used to introduce a second sky strip through the middle of this rock.
    rock = patch(entering,101,73,9,7)
    sky = sum(g > 170 and b > 185 and b > r+21 for r,g,b in zip(rock[::3],rock[1::3],rock[2::3]))
    if sky > 6:
        raise ValueError(f"Sky strip through the waterline rock ({sky} of 63 samples)")
    return sky


def check_exit(frame):
    # In the sunset ascent the next wave is visible through a thin sheet
    # of air. Sampling it as an opaque bed used to leave a bright stripe.
    band = patch(frame,26,92,124,17)
    green = band[1::3]
    bright = sum(g>140 for g in green)
    if bright > 30:
        raise ValueError(f"Bright seam below the waterline ({bright} of {len(green)} samples)")
    if not (75 < statistics.mean(green) < 125 and statistics.stdev(green)>5 and
            statistics.mean(band[2::3])-statistics.mean(band[::3])>45):
        raise ValueError("Missing contrast or absorption at the rising waterline")
    return bright


def check_reflection(control, reflected):
    # Frame 82 looks up through the interface. Check the reflection under
    # the crest and the unobstructed sky, which should stay unchanged.
    delta = difference(control,reflected)
    wet = statistics.mean(patch(delta,176,90,88,30))
    sky = statistics.mean(patch(delta,4,3,69,35))
    if wet < 2:
        raise ValueError(f"Missing bed reflection ({wet:.2f})")
    if sky > 1.5:
        raise ValueError(f"Bed reflection changed the sky ({sky:.2f})")
    return dict(reflection=wet,sky=sky)


def reflection_page(folder):
    frame = "Samples/Frame0082"
    modes = {"NoBed/"+frame:"Ambient only"}
    for path,name in (("NoView/","Underwater optics off"),("../Projected/Dive/","Projected sunlight")):
        if (folder/(path+frame+".png")).is_file():
            modes[path+frame] = name
    config = dict(title="Under the surface",file=frame,label="Seabed reflection",modes=modes,
                  description="Look just below the crest on the right. An estimated sand reflection "
                              "fills the part of the bottom outside the camera view.")
    template = Path(__file__).with_name("compare.html").read_text(encoding="utf-8")
    (folder/"compare.html").write_text(template.replace("__CONFIG__",json.dumps(config)),encoding="utf-8")


def check_reel(bottom, surfacing, submerged):
    # The final sunset dive once let a bright cyan patch of distant sky
    # through at the grid boundary. Measure its extent in a downscaled frame.
    rgb = zip(submerged[::3],submerged[1::3],submerged[2::3])
    leaks = sum(g>215 and g>r+60 and b>110 and g>b for r,g,b in rgb)
    sand = patch(bottom,8,138,304,40)
    front = patch(surfacing,8,70,304,40)
    sand_contrast = statistics.stdev(sand[1::3])
    wave_contrast = statistics.stdev(front[1::3])
    if leaks > 25:
        raise ValueError(f"Excessive sky leakage at the sea boundary ({leaks} samples)")
    if sand_contrast < 9 or wave_contrast < 30:
        raise ValueError("Lost seabed detail or broken sunset crest")
    return dict(leak_samples=leaks, sand_contrast=sand_contrast, wave_contrast=wave_contrast)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--precision",action="store_true")
    mode.add_argument("--reel",action="store_true")
    mode.add_argument("--reflection",action="store_true")
    args = parser.parse_args()
    dive = ROOT / "Shore" / "Dive"
    if args.precision:
        folder = dive / "Off" / "Precision"
        result = precision(folder)
        (folder/"precision.json").write_text(json.dumps(result,indent=2)+"\n",encoding="utf-8")
        print("Waterline precision passed",result)
        return
    if args.reflection:
        frame = Path("Samples/Frame0082.png")
        result = check_reflection(read_frame(dive/"NoBed"/frame),read_frame(dive/frame))
        (dive/"bed.json").write_text(json.dumps(result,indent=2)+"\n",encoding="utf-8")
        reflection_page(dive)
        print("Bed reflection passed",result)
        return
    if args.reel:
        frames = ROOT.parent / "Saved" / "DiveFilm"
        result = check_reel(*(read_frame(frames/f"Frame{f:04d}.png") for f in (150,306,345)))
        result["sky_in_rock"] = check_entry(read_frame(frames/"Frame0082.png"))
        result["exit_seam"] = {f:check_exit(read_frame(frames/f"Frame{f:04d}.png")) for f in (419,420)}
        (dive/"motion.json").write_text(json.dumps(result,indent=2)+"\n",encoding="utf-8")
        print("Waterline film passed",result)
        return
    folder = dive / "Off"
    views = {z: compare(read_frame(folder/f"Eye{z}-Control.png"), read_frame(folder/f"Eye{z}.png"))
             for z in (54,0,-65)}
    views["caustics"] = compare(read_frame(folder/"Eye-65.png"), read_frame(folder/"Eye-65-Caustics.png"))
    (folder/"waterline.json").write_text(json.dumps(views,indent=2)+"\n",encoding="utf-8")
    check(views)
    light = views["caustics"]
    if light["bottom"] < max(.5, light["top"]*1.5):
        raise ValueError(f"Missing localized caustics response {light}")
    print("Underwater controls passed", views)


if __name__ == "__main__":
    main()
