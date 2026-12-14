"""Verify the rendered cove, native probe telemetry and completed wave cycles."""
import argparse
import json
from pathlib import Path
import re
import statistics

from check_render import patch, read_frame
from unreal_log import read_log, telemetry

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "build" / "Shore"


def samples(log):
    fields = ("scheduled", "seconds", "front", "relativeError")
    return list(telemetry(log, "Swash", fields))


def analyse(rows):
    if len(rows) < 80 or rows[0]["seconds"] > .5 or rows[-1]["seconds"] < 21.5:
        raise ValueError("Incomplete 22-second probe series")
    if any(not 0 < b["seconds"] - a["seconds"] < .65 for a,b in zip(rows,rows[1:])):
        raise ValueError("Missing or unordered samples")
    # The rising and falling thresholds are 96 cm apart, six probe spacings.
    # This prevents one-cell jitter from being counted as a complete cycle.
    advancing = False
    cycles = 0
    for row in rows:
        if row["front"] >= 17.76:
            advancing = True
        if advancing and row["front"] <= 16.8:
            cycles += 1
            advancing = False
    return dict(samples=len(rows), cycles=cycles,
                min_metres=min(r["front"] for r in rows),
                max_metres=max(r["front"] for r in rows),
                max_clock_error=max(abs(r["scheduled"]-r["seconds"]) for r in rows),
                max_relative_volume_error=max(abs(r["relativeError"]) for r in rows))


def appearance(folder):
    # One fixed camera, ten samples 1.5 seconds apart. Compare the beach
    # with a region of the headland that should barely change in this shot.
    series = []
    for index in range(180,586,45):
        pixels = read_frame(folder / f"Frame{index:04d}.png")
        swash, rocks = patch(pixels,55,90,156,77), patch(pixels,35,14,80,18)
        white = sum(min(swash[i:i+3])>190 for i in range(0,len(swash),3))
        series.append((swash,rocks,white/(156*77)))
    def motion(k):
        return statistics.median(statistics.mean(abs(x-y) for x,y in zip(a[k],b[k]))
                                 for a,b in zip(series,series[1:]))
    white = [entry[2] for entry in series]
    return dict(swash_motion=motion(0),rock_motion=motion(1),
                min_bright_area=min(white), max_bright_area=max(white))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output",nargs="?",type=Path,default=OUT)
    folder = parser.parse_args().output
    log = read_log(folder / "Swash.log")
    cpu = "WaterLab: Portable active=1 gpu=0 resident=0 " in log
    [solver] = re.findall(r"WaterLab: Solver (FirstOrder|Limited)\b", log)
    props, pines, grid = (0,0,"96 x 72") if cpu else (390,30,"384 x 288")
    if (f"WaterLab: Nanite wet instances {props}/390, resident={int(not cpu)}" not in log or
        f"WaterLab: Nanite pines {pines}/30" not in log or f"WaterLab: Grid {grid}" not in log or
        re.search(r"LogTemp: Error:|Failed to compile Material|Assertion failed|Ensure condition failed",log)):
        raise RuntimeError("Check the shore render log and backend configuration")
    rows = samples(log)
    result = analyse(rows)
    result.update(solver=solver, portable=cpu, **appearance(folder/"Swash"))
    (folder / "swash.json").write_text(json.dumps(dict(summary=result,probes=rows),indent=2)+"\n",encoding="utf-8")
    print(json.dumps(result,indent=2))
    checks = {
        "Run-up and retreat": result["cycles"]>=3 and 14<result["min_metres"]<16.8 and 18<result["max_metres"]<21,
        "Completed clock": result["max_clock_error"]<.001,
        "Volume ledger": result["max_relative_volume_error"]<2.e-5,
        "Beach motion": result["swash_motion"]>max(8,3*result["rock_motion"]),
        "Changing bright patches": result["max_bright_area"]-result["min_bright_area"]>.02,
    }
    failed = [name for name,ok in checks.items() if not ok]
    if failed:
        raise SystemExit(f"Failed {failed}. Inspect {folder}/swash.json and {folder}/Swash.")
    print("Shore checks passed")


if __name__=="__main__":
    main()
