"""Check the game cursor's live-surface hit from both sides of a wave."""
import json
from pathlib import Path
import re
import statistics

from check_dive import difference
from check_render import ROOT, patch, read_frame

SHOTS = {"Above": .72, "Below": .25}


def picked(log, change, y):
    matches = re.findall(r"WaterLab pick age=(\d+) time=([\d.]+) z=(-?[\d.]+) depth=([\d.]+) "
                         r"uv=([\d.]+),([\d.]+) error=([\d.]+)", log)
    if len(matches)!=1:
        raise ValueError(f"Expected one water hit, found {len(matches)}")
    age, seconds, z, depth, u, v, error = map(float, matches[0])
    if not (age<16 and 0<seconds<=10.901 and depth>.00015 and 0<u<1 and 0<v<1 and error<.1):
        raise ValueError(f"Inconsistent water hit {matches[0]}")
    local = statistics.mean(patch(change,109,round(y*180)-30,102,60))
    if local < 1:
        raise ValueError(f"No visible response at the cursor ({local:.3f})")
    return dict(delay_frames=int(age), seconds=seconds, height_cm=z, depth_m=depth, u=u, v=v,
                pixel_error=error, response=round(local,3))


def main():
    folder = ROOT / "Shore" / "Dive" / "Pick"
    measurements, views = {}, []
    for name,y in SHOTS.items():
        log = (folder/f"{name}.log").read_text(encoding="utf-8",errors="replace")
        delta = difference(read_frame(folder/f"{name}-Control.png"),read_frame(folder/f"{name}.png"))
        result = measurements[name] = picked(log,delta,y)
        views.append(dict(title=f"{name} the wave",focus=f"50% {y*100:.0f}%",label="Control",
                          file=f"{name}-Control",modes={name:"Impulse"},
                          description=f"At the centre, {y*100:.0f}% down the frame. The surface here was "
                                      f"{result['height_cm']:+.1f} cm relative to the resting level."))
    if max(abs(m["height_cm"]) for m in measurements.values())<1:
        raise ValueError("The cursor test needs a wave at least 1 cm off the starting plane")
    (folder/"hits.json").write_text(json.dumps(measurements,indent=2)+"\n",encoding="utf-8")
    template = Path(__file__).with_name("compare.html").read_text(encoding="utf-8")
    config = json.dumps(dict(title="Touch the wave",views=views))
    (folder/"index.html").write_text(template.replace("__CONFIG__",config),encoding="utf-8")
    print("Surface picking passed",measurements)


if __name__ == "__main__":
    main()
