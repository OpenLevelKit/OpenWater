"""Check a finite waterfall from the lip through delivery and disappearance."""
import json
import math
import re
import statistics
from pathlib import Path

from check_render import patch, read_frame
from unreal_log import read_log, telemetry

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "build" / "Falls"
FRAMES = [12, 45, 60, 90, 105, 150]
FIELDS = "frame seconds pool stored airborne landed added drained error".split()


def ledger(log):
    settings = re.search(r"WaterLab: Falls flow=([\d.]+) duration=([\d.]+) first=([\d.]+)", log)
    if not settings:
        raise ValueError("Missing waterfall settings")
    rate, duration, flight = map(float, settings.groups())
    if not (rate > 0 and duration == 2.5 and abs(flight-math.sqrt(2*3.42/9.81)) < 1.e-5):
        raise ValueError("Wrong discharge, duration or drop")
    rows = list(telemetry(log, "Delivery", FIELDS))
    if [row["frame"] for row in rows] != FRAMES:
        raise ValueError("Missing or duplicate delivery sample")
    total = rate*duration
    initial = rows[0]["pool"]+rows[0]["drained"]
    peak = 0
    for row in rows:
        t = row["seconds"]
        released = rate*min(t, duration)
        landed = rate*max(0, min(t-flight, duration))
        expected = dict(stored=total-released, airborne=released-landed, landed=landed, added=landed)
        if abs(t-row["frame"]/30) > .001 or row["pool"] <= 0 or row["drained"] < 0:
            raise ValueError(f"Invalid clock or pool {row}")
        for key, value in expected.items():
            if abs(row[key]-value) > total*2.e-5:
                raise ValueError(f"Expected {value} L for {key} at {t} s, found {row[key]} L")
        measured = row["pool"]+row["drained"]+row["stored"]+row["airborne"]
        peak = max(peak, abs(measured-initial-total)/(initial+total), abs(row["error"])/initial)
    if peak > 2.e-5 or rows[-1]["drained"] <= rows[0]["drained"]:
        raise ValueError(f"Pool balance or drainage failure, relative error {peak}")
    return dict(supply_litres=total, flight_seconds=flight, peak_relative_error=peak, samples=rows)


def shelf_occlusion(frame):
    # A dark isolated rock used to cover a quarter of this otherwise bright patch.
    curtain = patch(frame, 125, 105, 12, 15)
    return sum(value < 90 for value in curtain) / len(curtain)


def image_changes():
    images = {f: read_frame(ROOT/"Saved"/"FallsSeries"/f"Frame{f:04d}.png") for f in FRAMES}
    areas = {"upper": (148, 49, 23, 10), "lower": (145, 92, 30, 18), "rock": (43, 53, 34, 27)}
    def change(f, bounds):
        a = patch(images[f], *bounds)
        b = patch(images[150], *bounds)
        return round(statistics.mean(abs(x-y) for x,y in zip(a,b)), 2)
    return {f: {k: change(f, v) for k,v in areas.items()} for f in FRAMES[:-1]}


if __name__ == "__main__":
    report = ledger(read_log(OUT/"Delivery.log"))
    if "1920 x 1080, camera=2, optics=0" not in read_log(OUT/"Shelf.log"):
        raise SystemExit("Expected high waterfall camera")
    report["shelf_dark_fraction"] = shelf_occlusion(read_frame(OUT/"Shelf.png"))
    diff = report["image_difference"] = image_changes()
    (OUT/"delivery.json").write_text(json.dumps(report, indent=2)+"\n", encoding="utf-8")
    print(json.dumps(diff))
    if report["shelf_dark_fraction"] > .12:
        raise SystemExit("Check for an obstruction in front of the waterfall in build/Falls/Shelf.png")
    if not (diff[12]["upper"] > 20 and diff[12]["lower"] < 15 and
            all(diff[f][k] > 25 for f in [45,60] for k in ["upper","lower"]) and
            diff[90]["upper"] < 15 and diff[90]["lower"] > 20 and
            diff[105]["upper"] < 10 and diff[105]["lower"] < 10 and
            max(d["rock"] for d in diff.values()) < 5):
        raise SystemExit("Check the top and bottom of the waterfall in Saved/FallsSeries")
    print(f"Delivery passed for {report['supply_litres']:.2f} L, peak relative error {report['peak_relative_error']:.3g}")
