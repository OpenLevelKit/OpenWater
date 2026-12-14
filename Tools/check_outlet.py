"""Check a pair of GPU basins using the volume ledgers, sight glasses and handwheel."""
import argparse
import json
import math
from pathlib import Path
import re
import statistics

from check_render import ROOT, luma, require_native_frame
from check_tank import contact_row
from unreal_log import read_log


FRONT = dict(Before=90, Opening=162, Crossing=258, Late=480, Closed=480)
ANGLES = dict(Stand=(0,212), Overhead=(2,212), Handle=(3,328))
# Pixel scale at the first sample row. A 48 degree lens is 267 cm away,
# halfway between the zero marks. Both calibrated windows face the lens.
SCALE = 960/(267*math.tan(math.radians(24)))
INITIAL = (126.6608,58.912)


def snapshot(log, frame, closed):
    """Validate a fixed step still or the last frame of a timed run."""
    rows = re.findall(r"WaterLab: Outlet (.*)",log)
    if len(rows)!=1:
        raise ValueError("Expected one synchronized outlet reading")
    values = dict(re.findall(r"(\w+)=(\S+)",rows[0]))
    keys = "seconds travel upper lower out in upperCm lowerCm balance stale".split()
    if not all(k in values for k in keys):
        raise ValueError("Incomplete outlet reading")
    data = {k:float(values[k]) for k in keys}
    if not all(math.isfinite(v) for v in data.values()):
        raise ValueError("Nonfinite water reading")
    if abs(data["seconds"]-frame/30)>.0001 or data["stale"]:
        raise ValueError("Wrong capture time or stale readings")
    open_valve = not closed and frame>90
    if data["travel"]!=int(open_valve):
        raise ValueError("Valve in wrong position")
    left, right = data["out"], data["in"]
    if max(abs(data["upper"]+left-INITIAL[0]),abs(data["lower"]-right-INITIAL[1]),
           abs(data["balance"]),abs(left-right))>.0005:
        raise ValueError("Water lost or gained between tanks")
    if open_valve:
        if not (0<left<86 and -11.6<data["upperCm"]<0 and -9.2<data["lowerCm"]<2.5):
            raise ValueError("Check limits on both columns")
    elif max(abs(left),abs(right),abs(data["upperCm"]),abs(data["lowerCm"]+9.2))>.00001:
        raise ValueError("Flow with valve shut")
    return data


def meter(log, name, shot, frame):
    closed = name.endswith("Closed")
    if (log.count(f"WaterLab: View Creek 1920 x 1080, camera={shot}, optics=0")!=1 or
            log.count(f"WaterLab: Paired basins 100 x 75 closed={int(closed)} sides=1 ray=0")!=1):
        raise ValueError(f"Wrong setup for {name}")
    return snapshot(log,frame,closed)


def levels(path, data):
    require_native_frame(path)
    # Search fixed bands independently of the reported heights.
    result = {}
    for key, zero, start in (("upper",38,198),("lower",-38,806)):
        strip = luma(path,f"crop=12:132:952:{start}",12*132)
        row = start+contact_row(strip,12)
        target = 540-SCALE*(zero+data[key+"Cm"])
        if abs(row-target)>4:
            raise ValueError(f"{path.name} {key} edge at {row}, expected {target:.1f} px")
        result[key] = dict(image_px=row, solver_px=round(target,2), error_px=round(abs(row-target),2))
    # The white witness mark moves 225 degrees on a red painted rim.
    top = statistics.mean(luma(path,"crop=4:6:1184:450",24))
    right = statistics.mean(luma(path,"crop=4:6:1246:602",24))
    if (right-top)*(1 if data["travel"] else -1)<40:
        raise ValueError(f"Handwheel disagrees with the valve for {path.name}")
    result["marker_contrast"] = round(right-top,1)
    return result


def drain_edge(strip):
    """Look for a single outer rim, with metal between the rim and inlet."""
    if len(strip)!=16*106:
        raise ValueError("Invalid grate sample")
    rows = [statistics.mean(strip[i:i+16]) for i in range(0,len(strip),16)]
    floor = statistics.mean(rows[:24])
    edge = next((i for i,v in enumerate(rows) if v<floor-18),None)
    if edge is None or not 62<=edge<=86 or max(rows[edge+5:92])>floor-12:
        raise ValueError(f"Check for a doubled or missing drain rim at row {edge}")
    return 390+edge


def check_reel(path):
    require_native_frame(path)
    row = drain_edge(luma(path,"crop=16:106:1148:390",16*106))
    print("Refracted grate at row",row)


def check_times(reports):
    path = [reports[name] for name in ("Before","Opening","Crossing","Late")]
    for a,b in zip(path,path[1:]):
        if not (a["upperCm"]>b["upperCm"] and a["lowerCm"]<b["lowerCm"] and a["out"]<b["out"]):
            raise ValueError("Inconsistent flow direction")
    if not (10<path[1]["out"]<14 and 28<path[2]["out"]<34 and 60<path[3]["out"]<68):
        raise ValueError("Unexpected discharge on the way down")
    if max(abs(reports["Stand"][k]-reports["Overhead"][k]) for k in reports["Stand"])>.0001:
        raise ValueError("Camera changed the flow")


def page(volume):
    front = dict(title="Sight glasses",file="Late",label="Open at 16 s",focus="59% 50%",
                 description=f"The zero marks are 76 cm apart. Use the two front scales to follow {volume:.2f} litres from the top tank to the bottom one. Each tick is 1 cm.",
                 modes=dict(Closed="Closed at 16 s",Before="Starting levels at 3 s",
                            Opening="Flow at 5.4 s",Crossing="Flow at 8.6 s"))
    details = [
        ("Full bench","50% 52%","The two basins have independent water levels. The pipe connects them at one point."),
        ("Above the drain","55% 45%","The brass lip stands 5.7 cm above the floor. Watch the distorted rim and the scales behind it."),
        ("Inside the receiver","57% 67%","Follow the white mark on the red wheel. The water rises around the end of the copper pipe.")]
    views = [front]
    for name,(title,focus,description) in zip(ANGLES,details):
        views.append(dict(title=title,file=name,label="Valve open",focus=focus,
                          description=description,modes={name+"Closed":"Valve shut"}))
    return dict(title="Two basins, one valve",views=views)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--packaged",action="store_true",help="Read the cooked game's sight glasses")
    parser.add_argument("--reel",type=Path,help="Inspect the grate in frame 232")
    args = parser.parse_args()
    if args.reel:
        check_reel(args.reel)
        return
    if args.packaged:
        report = meter(read_log(ROOT/"cooked-Outlet.log"),"Late",1,480)
        print("Cooked outlet", levels(ROOT/"Creek"/"PackagedOutlet.png",report))
        return

    folder = ROOT/"Creek"/"Outlet"/"Check"
    shots = {name:(1,frame) for name,frame in FRONT.items()}
    for name,info in ANGLES.items():
        shots[name] = shots[name+"Closed"] = info
    reports,readings = {},{}
    for name,(shot,frame) in shots.items():
        png = folder/f"{name}.png"
        require_native_frame(png)
        data = reports[name] = meter(read_log(png.with_suffix(".log")),name,shot,frame)
        if name in FRONT:
            readings[name] = levels(png,data)
    check_times(reports)
    results = dict(reports=reports,readings=readings)
    (folder/"outlet.json").write_text(json.dumps(results,indent=2)+"\n",encoding="utf-8")
    template = Path(__file__).with_name("compare.html").read_text(encoding="utf-8")
    html = template.replace("__CONFIG__",json.dumps(page(reports["Late"]["out"])))
    (folder/"index.html").write_text(html,encoding="utf-8")
    print("Basin transfer passed",reports["Late"],readings)


if __name__=="__main__":
    main()
