"""Check a free drop in a tank and a drifting buoy beside the Survey Launch."""
import argparse
import json
import math
import statistics
from pathlib import Path

import check_film

from check_render import ROOT
from unreal_log import read_log, telemetry

FIELDS = "frame x y z tilt seconds age sampled wet litres fz".split()


def sample(log, count, points, gpu):
    [setup] = telemetry(log,"Flotation","mass litres points gravity resident".split())
    radius = .12 if points==4 else .2
    litres = points*1000*4*math.pi*radius**3/3
    if not (setup["points"]==points and setup["resident"]==gpu and abs(setup["litres"]-litres)<.001
            and abs(setup["mass"]-litres/2)<.01 and abs(setup["gravity"]-9.8)<.05):
        raise ValueError(f"Unexpected floats or body mass {setup}")
    rows = list(telemetry(log,"Float",FIELDS))
    if [r["frame"] for r in rows] != list(range(1,count+1)):
        raise ValueError("Missing or unordered physics frames")
    for row in rows:
        if not (0 <= row["wet"] <= row["sampled"] <= points and 0 <= row["litres"] <= litres+.001
                and 0 <= row["age"] <= (8 if gpu else 0)):
            raise ValueError(f"Invalid or stale physics sample {row}")
    return setup,rows


def age(rows, points):
    measured = [r["age"] for r in rows if r["sampled"]==points]
    if len(measured)<.95*len(rows):
        raise ValueError("Missing too many support samples")
    return dict(samples=len(measured),median=statistics.median(measured),
                p95=sorted(measured)[math.ceil(.95*len(measured))-1],maximum=max(measured))


def drop(log,gpu):
    setup,rows = sample(log,270,1,gpu)
    if gpu and "WaterLab: Concurrent probe depth=1.000000" not in log:
        raise ValueError("Public probe did not complete during buoyancy sampling")
    low = min(r["z"] for r in rows[:120])
    if not (.39<rows[0]["z"]<.52 and -.35<low<-.05):
        raise ValueError(f"Drop did not penetrate and rebound ({low} m)")
    rest = rows[210:240]
    # This tank is paused. A cached resident sample of the same cell and
    # water revision remains exact even across a long readback stall.
    if any(r["age"] or r["sampled"]!=1 for r in rows[30:240]):
        raise ValueError("Lost an unchanged tank sample")
    draft = max(abs(r["z"]) for r in rest)
    imbalance = abs(statistics.mean(r["fz"] for r in rest)/(setup["gravity"]*setup["mass"])-1)
    if draft>.005 or imbalance>.03 or any(r["wet"]!=1 for r in rest):
        raise ValueError(f"Did not float at half depth ({draft} m, {imbalance:.1%} force error)")
    if any(r["litres"] or r["fz"] for r in rows[240:]) or not any(r["sampled"] for r in rows[245:255]):
        raise ValueError("Stale lift or missing dry sample after teleport")
    for i,x in [(254,2),(269,4)]:
        if abs(rows[i]["x"]-x)>.005 or rows[i]["z"]>-.1:
            raise ValueError("Body did not fall on the dry or outside leg")
    return dict(minimum_z_m=low,draft_error_m=draft,relative_force_error=imbalance,
                age_frames=age(rows[30:240],1))


def response(log,loaded):
    setup,rows = sample(log,180,4,True)
    [launch] = telemetry(log,"Launch",["load","speed"])
    if launch["load"]!=loaded or launch["speed"]!=4:
        raise ValueError("Wrong launch control")
    for r in rows:
        if r["sampled"] and not -.001 <= r["frame"]/30-r["seconds"] <= .3:
            raise ValueError("Sample clock outside allowed lag")
    if any(r["sampled"]!=4 for r in rows[:8]):
        raise ValueError("Lost support when the still tank started moving")
    initial = statistics.mean(r["z"] for r in rows[:30])
    heave = max(abs(r["z"]-initial) for r in rows)
    tilt = max(r["tilt"] for r in rows)
    if abs(initial)>.02 or heave>.4 or tilt>60:
        raise ValueError("Buoy missing or unstable")
    if loaded:
        if heave<.005 or tilt<.5:
            raise ValueError("Wake failed to move the buoy")
    elif heave>.005 or tilt>.5:
        raise ValueError("Motion without hull pressure")
    return dict(mass_kg=setup["mass"],peak_heave_m=heave,peak_tilt_deg=tilt,age_frames=age(rows,4))


def write_page(root):
    series = {}
    for name in ("Wake","Control"):
        video = check_film.measure(root/(name+".mp4"),shots=1,length=180)
        check_film.check(video["shots"][0])
        rows = list(telemetry(read_log(root/(name+".log")),"Float",FIELDS))
        rest = statistics.mean(r["z"] for r in rows[:30])
        series[name] = [[round(100*(r["z"]-rest),3),round(r["tilt"],2),
                         round(r["litres"],3),int(r["age"])] for r in rows]
    template = Path(__file__).with_name("buoyancy.html").read_text(encoding="utf-8")
    page = root/"index.html"
    page.write_text(template.replace("__SERIES__",json.dumps(series)),encoding="utf-8")
    print(page)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--film",action="store_true")
    film = parser.parse_args().film
    root = ROOT/"Survey"/"Buoy"
    if film:
        root /= "Film"
    report = {}
    for name,fn,flag in [("CPU",drop,False),("GPU",drop,True),
                         ("Control",response,False),("Wake",response,True)]:
        report[name] = fn(read_log(root/(name+".log")),flag)
        print(name,report[name])
    (root/"buoyancy.json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
    if film:
        write_page(root)


if __name__=="__main__":
    main()
