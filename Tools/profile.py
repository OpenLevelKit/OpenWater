"""Summarize GPU timestamps from a WaterLab development capture, with no raw host metadata."""
import csv
from itertools import islice
import json
import math
import re
from pathlib import Path
import statistics
import sys

from unreal_log import read_log

def profile(path, width):
    csv.field_size_limit(64 * 1024 * 1024)
    with path.open(encoding="utf-8-sig", newline="") as stream:
        rows = list(islice(csv.DictReader(stream), 100, 340))
    if len(rows) != 240:
        raise RuntimeError(f"Short capture in {path.name}")
    results = {}
    for name in ("GPU/OpenWaterSolver", "GPU/OpenWaterSurface",
                 "GPU/SingleLayerWaterDepthPrepass", "GPU/SingleLayerWater",
                 "GPU/LumenReflections", "GPU/NaniteVisBuffer", "GPUTime", "FrameTime"):
        values = sorted(float(row[name]) for row in rows)
        if any(not math.isfinite(v) or v < 0 for v in values) or statistics.median(values) == 0:
            raise RuntimeError(f"Missing timestamps for {name}")
        results[name] = dict(median=round(statistics.median(values), 5),
                             p95=values[math.ceil(.95 * len(values)) - 1])
    return dict(width=width, height=width*3//4, cell_metres=24/width,
                substep_slots=min(16, math.ceil((5.5 / 30) / (.42 * (24/width))) + 1),
                first_frame=100, sample_frames=len(rows), milliseconds=results)

def metadata(path):
    text = read_log(path)
    def match(pattern):
        found = re.search(pattern,text)
        if not found:
            raise ValueError(f"Missing {pattern} in {path.name}")
        return found.groups()
    scene,x,y,camera,optics = match(r"WaterLab: View (\w+) (\d+) x (\d+), camera=(\d), optics=(\d)")
    scheduled,completed = map(float,match(r"WaterLab: Profile scheduled=([\d.]+) seconds=([\d.]+)"))
    scale = float(match(r"WaterLab: r.ScreenPercentage=([\d.]+)")[0])
    dynamic = int(match(r"WaterLab: r.DynamicRes.OperationMode=(\d+)")[0])
    if scale!=100 or dynamic!=0 or abs(scheduled-completed)>.001:
        raise ValueError("Profile requires native resolution and completed solver work")
    if re.search(r"Failed to compile Material|Ensure condition failed|LogTemp: Error:",text):
        raise ValueError("Check render errors in "+path.name)
    if not all("WaterLab: "+setting+"=1" in text for setting in (
        "r.Lumen.Reflections.Allow","r.Lumen.DiffuseIndirect.Allow","r.DynamicGlobalIlluminationMethod",
        "r.Water.SingleLayer.Reflection","r.ReflectionMethod","r.Nanite")):
        raise ValueError("Expected the default Lumen and Nanite settings")
    settings = dict(scene=scene,camera=int(camera),optics=int(optics),output=[int(x),int(y)],
                    screen_percent=scale,dynamic_resolution=False,
                    engine=match(r"LogInit: Engine Version: (\S+)")[0],
                    gpu=match(r"LogRHI:\s+Name: ([^\r\n]+)")[0].strip(),
                    driver=match(r"LogRHI:\s+Driver Version: ([^\r\n]+)")[0].strip(),
                    rhi=match(r"LogRHI: RHI (\w+) with Feature Level (\w+) is supported and will be used"),
                    scheduled_seconds=scheduled,completed_seconds=completed)
    if scene=="Shore":
        waves,sunset=match(r"WaterLab: Waves (\w+), sunset=(\d)")
        settings.update(waves=waves,sunset=bool(int(sunset)))
    return settings

def combine(captures):
    """Median of run medians and p95s. Never pool frames with different settings."""
    if len(captures) < 2:
        raise ValueError("Supply at least two captures")
    metadata = [{k: v for k,v in capture.items() if k != "milliseconds"} for capture in captures]
    template = metadata[0]
    if "settings" not in template or any(record != template for record in metadata[1:]):
        raise ValueError("Mixed settings or missing metadata in profile series")
    passes = [capture["milliseconds"] for capture in captures]
    if any(record.keys() != passes[0].keys() for record in passes[1:]):
        raise ValueError("GPU passes differ between captures")
    result = {}
    for name in passes[0]:
        stats = {}
        for key in ("median", "p95"):
            values = [record[name][key] for record in passes]
            if not all(math.isfinite(v) and v > 0 for v in values):
                raise ValueError(f"Invalid {name} {key} in profile series")
            stats[key] = round(statistics.median(values), 5)
        result[name] = stats
    return dict(**template, runs=len(passes), aggregation="median of runs",
                milliseconds=result, per_run_milliseconds=passes)


if __name__ == "__main__":
    if sys.argv[1] == "--combine":
        output, *inputs = sys.argv[2:]
        captures = [json.loads(Path(path).read_text(encoding="utf-8")) for path in inputs]
        summary = combine(captures)
    else:
        capture, width, output, *log = sys.argv[1:]
        summary = profile(Path(capture), int(width))
        if log:
            summary["settings"] = metadata(Path(log[0]))
    Path(output).write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
    print(summary["width"], "x", summary["height"], "solver median / p95 ms",
          summary["milliseconds"]["GPU/OpenWaterSolver"])
