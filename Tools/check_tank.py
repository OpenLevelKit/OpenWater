"""Compare visible tank heights to the resident solver, and check the volume ledger."""
import argparse
import json
import math
from pathlib import Path
import re
import statistics
import struct

from check_render import ROOT, luma, patch, read_frame
from unreal_log import read_log


# All observations are on the second stroke of the same drive.
CASES = dict(Push=204, Brake=222, Rebound=249, Level=222, Coffee=222, Oblique=222, Still=222)
STATIC = {"Level", "Still"}
CALIBRATED = {"Push", "Brake", "Rebound", "Level"}
# 36-degree horizontal lens, 143 cm from the centre of the outer row.
PIXELS_PER_CM = 160/(143*math.tan(math.radians(18)))
# The wave can rise almost one pixel per pixel along the glass. Resolve
# its slope before taking the median across nine adjacent strips.
STRIP = 4
RADIUS = 4
WINDOW = STRIP*(2*RADIUS+1)
MIN_CONTRAST = 19


def meter(log, case):
    drive = int(case not in STATIC)
    shot = 1 if case in CALIBRATED or case=="Coffee" else 3
    if (f"WaterLab: Tank 100 x 75 drive={drive} sides=1" not in log or
            f"View Creek 1920 x 1080, camera={shot}, optics={2 if case=='Coffee' else 0}" not in log):
        raise ValueError(f"Wrong tank, drive or camera for {case}")
    rows = re.findall(r"WaterLab: Stroke (.*)", log)
    if len(rows)!=1:
        raise ValueError(f"Expected one tank snapshot for {case}")
    data = {key:float(value) for key,value in re.findall(r"(\w+)=(\S+)",rows[0])}
    if not all(math.isfinite(v) for v in data.values()):
        raise ValueError(f"Nonfinite tank report for {case}")
    seconds = CASES[case]/30
    t = min(1, (seconds-6)/1.8)
    x = 68*(.5-t**3*(10+t*(6*t-15)))
    if abs(data["seconds"]-seconds)>.0001 or abs(data["x"]-x)>.001 or data["stale"]:
        raise ValueError(f"Wrong time, position or stale snapshot for {case}")
    if abs(data["litres"]-126.6608)>.001 or abs(data["error"])>.001:
        raise ValueError(f"Water gained or lost during {case}")
    if not (.05 < data["min"] <= min(data["edge22"],data["edge77"]) <=
            max(data["edge22"],data["edge77"]) <= data["max"] < .362):
        raise ValueError(f"Check depth range or overtopping in {case}")
    tilt = data["edge22"] - data["edge77"]
    if case in STATIC:
        if max(abs(data[k]-.172) for k in ("min","max"))>.00001:
            raise ValueError(f"Still water moved in {case}")
    elif case in {"Push","Rebound"}:
        if tilt>-.07:
            raise ValueError(f"Missing left crest in {case}")
    elif tilt<.07 or data["max"]<.29:
        raise ValueError(f"Missing right crest in {case}")
    return data


def contact_height(pixels):
    """Find a continuous wet line without using the simulated height."""
    if len(pixels)!=WINDOW*486:
        raise ValueError("Expected 486 rows")
    scores = []
    for x in range(0,WINDOW,STRIP):
        rows = [sum(pixels[i:i+STRIP])/STRIP for i in range(x,len(pixels),WINDOW)]
        scores.append(contact_scores(rows))
    middle = scores[RADIUS]
    # A reflection can be darker than the contact line in the central
    # strip. Require support from a majority along the same slope.
    def support(y):
        return max(statistics.median(band[y+slope*(i-RADIUS)] for i,band in enumerate(scores))
                   for slope in range(-STRIP,STRIP+1))
    margin = 10+STRIP*RADIUS
    candidates = (y for y in range(margin,len(middle)-margin) if middle[y]>=MIN_CONTRAST)
    centre = max(candidates,key=support,default=None)
    if centre is None or support(centre)<MIN_CONTRAST:
        raise ValueError("Could not resolve a continuous waterline at the glass")
    return (540-(295+centre))/(6*PIXELS_PER_CM)


def contact_scores(rows):
    # Compare luma with five rows above and below a 2 mm wet edge.
    scores = [0.]*len(rows)
    for j in range(10,len(rows)-10):
        scores[j]=(sum(rows[j-10:j-5])+sum(rows[j+6:j+11]))/5-2*rows[j]
    return scores


def contact_row(pixels, width):
    if width<1 or len(pixels)%width or len(pixels)<21*width:
        raise ValueError("Invalid waterline strip")
    scores = contact_scores([statistics.mean(pixels[i:i+width]) for i in range(0,len(pixels),width)])
    centre = max(range(len(scores)),key=scores.__getitem__)
    if scores[centre]<MIN_CONTRAST:
        raise ValueError("Could not resolve the waterline at the glass")
    return centre


def height_check(path, report):
    values = []
    for x,key in ((-27.5,"edge22"), (27.5,"edge77")):
        col = round(960-6*PIXELS_PER_CM*x)
        strip = luma(path,f"crop={WINDOW}:486:{col-WINDOW//2}:295",WINDOW*486)
        measured = contact_height(strip)
        expected = 100*report[key]-17.2
        delta = abs(measured-expected)*6*PIXELS_PER_CM
        if delta>4:
            raise ValueError(f"{path.name} at {x} cm measured {measured:.2f} cm, expected {expected:.2f} cm ({delta:.1f} pixels)")
        values.append(dict(x=x, image_cm=round(measured,3), solver_cm=round(expected,3), error_px=round(delta,2)))
    return values


def gauge(pixels):
    # The camera follows the carriage. The printed '10' should be steady
    # even while the trees move. Teleport updates leave a horizontal blur.
    contrast = statistics.pstdev(pixels)
    if contrast<27 or sum(p<90 for p in pixels)<100:
        raise ValueError(f"Blurred scale on moving tank ({contrast:.2f})")
    return round(contrast,2)


def check_corner(frame):
    # The unbounded projection pulled a triangle of dark foreground into
    # the top surface beside the window. Keep this patch off the frame.
    dark = sum(max(rgb)<110 for rgb in struct.iter_unpack("BBB",patch(frame,228,85,12,14)))
    if dark>8:
        raise ValueError(f"Exterior visible through the tank ({dark} dark samples)")
    return dark


def compare(folder, frames, logs):
    reports = {name:meter(logs[name],name) for name in CASES}
    levels = {name:height_check(folder/f"{name}.png", reports[name]) for name in sorted(CALIBRATED)}
    for name in ("Coffee", "Oblique"):
        for key in ("edge22","edge77","min","max"):
            if abs(reports[name][key]-reports["Brake"][key])>1.e-5:
                raise ValueError(f"Camera or liquid tint changed the simulation in {name}")
    def hue(name):
        sample = patch(frames[name],142,108,36,8)
        return statistics.mean(sample[2::3])-statistics.mean(sample[::3])
    if hue("Brake")<50 or hue("Coffee")>-18:
        raise ValueError("Expected blue-green water and a brown coffee control")
    return dict(levels=levels, exterior_samples=check_corner(frames["Oblique"]), reports=reports)


def page():
    front = dict(title="At the scale",file="Brake",label="Braking",focus="75% 50%",
                 description="Each tick is 1 cm. Red marks the original water level. The camera tracks the basin. The free surface swings through level and rebounds after the stop.",
                 modes={"Level":"Same travel without acceleration forces","Push":"Starting the stroke","Rebound":"Stopped, 0.5 s later","Coffee":"Coffee at the same instant"})
    angle = dict(title="Looking down the bench",file="Oblique",label="Braking",focus="73% 53%",
                 description="The carriage is in the same position. Watch the reflection and the metal plug through the water.",
                 modes={"Still":"Same pose without slosh"})
    return dict(title="The sliding basin",views=[front,angle])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--packaged", action="store_true", help="Measure the cooked game's side view")
    if parser.parse_args().packaged:
        report = meter(read_log(ROOT/"cooked-Tank.log"), "Brake")
        window = ROOT/"Creek"/"PackagedTank.png"
        print("Cooked tank", height_check(window, report),
              "gauge contrast", gauge(luma(window, "crop=38:32:303:317", 38*32)))
        return

    folder = ROOT/"Creek"/"Tank"/"Check"
    frames = {name:read_frame(folder/f"{name}.png") for name in CASES}
    logs = {name:read_log(folder/f"{name}.log") for name in CASES}
    results = compare(folder, frames, logs)
    results["gauge_contrast"] = {name:gauge(luma(folder/f"{name}.png","crop=38:32:303:317",38*32))
                                 for name in ("Push","Brake")}
    (folder/"tank.json").write_text(json.dumps(results, indent=2)+"\n", encoding="utf-8")
    template = Path(__file__).with_name("compare.html").read_text(encoding="utf-8")
    (folder/"index.html").write_text(template.replace("__CONFIG__",json.dumps(page())),encoding="utf-8")
    print("Sliding basin passed",results["levels"])


if __name__=="__main__":
    main()
