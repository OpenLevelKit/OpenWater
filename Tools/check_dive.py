"""Measure three matched views above, across and below a quiescent free surface."""
import argparse
import json
import statistics

from check_render import ROOT, patch, read_frame


def compare(control, treated):
    if len(control) != 320*180*3 or len(treated) != len(control):
        raise ValueError("Expected matched RGB frames")
    change = bytes(abs(a-b) for a,b in zip(control, treated))
    rows = [statistics.mean(patch(change,0,y,320,1)) for y in range(180)]
    return dict(frame=statistics.mean(rows), top=statistics.mean(rows[:85]),
                bottom=statistics.mean(rows[105:]), changed_rows=sum(d>5 for d in rows))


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
    parser.add_argument("--reel",action="store_true")
    if parser.parse_args().reel:
        frames = ROOT.parent / "Saved" / "DiveFilm"
        result = check_reel(*(read_frame(frames/f"Frame{f:04d}.png") for f in (150,306,345)))
        result["sky_in_rock"] = check_entry(read_frame(frames/"Frame0082.png"))
        (ROOT/"Shore"/"Dive"/"motion.json").write_text(json.dumps(result,indent=2)+"\n",encoding="utf-8")
        print("Waterline film passed",result)
        return
    folder = ROOT / "Shore" / "Dive" / "Off"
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
