"""Summarize GPU timestamps from a WaterLab development capture, with no raw host metadata."""
import csv
from itertools import islice
import json
import math
from pathlib import Path
import statistics
import sys

def profile(path, width):
    csv.field_size_limit(64 * 1024 * 1024)
    with path.open(encoding="utf-8-sig", newline="") as stream:
        rows = list(islice(csv.DictReader(stream), 100, 340))
    if len(rows) != 240:
        raise RuntimeError(f"Short capture in {path.name}")
    results = {}
    for name in ("GPU/OpenWaterIntegrate", "GPU/OpenWaterSurface",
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

if __name__ == "__main__":
    capture, width, output = sys.argv[1:]
    summary = profile(Path(capture), int(width))
    Path(output).write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
    print(width, "x", summary["height"], "integration median / p95 ms",
          summary["milliseconds"]["GPU/OpenWaterIntegrate"])
