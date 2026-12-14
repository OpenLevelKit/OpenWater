"""Three tides with a continuous upstream source. Volumes in m³, discharge in m³/s."""
import argparse
import json
import math
from pathlib import Path
import statistics

from check_render import ROOT, patch, read_frame
from unreal_log import read_log, telemetry


def analyse(log):
    [settings] = telemetry(log, "Inlet", "supply initial amplitude period".split())
    supply, initial = settings["supply"], settings["initial"]
    if not (abs(supply-2.882031) < 1.e-5 and 240 < initial < 255 and settings["amplitude"] == .16 and settings["period"] == 18):
        raise ValueError(f"Unexpected inlet configuration {settings}")
    rows = list(telemetry(log, "Exchange", "frame scheduled seconds level pool added removed error river sea".split()))
    if [r["frame"] for r in rows] != list(range(30,1621,30)):
        raise ValueError("Incomplete or unordered exchange series")
    previous_in = previous_out = peak = 0
    for r in rows:
        t = r["seconds"]
        if max(abs(t-r["scheduled"]), abs(t-r["frame"]/30)) > .001:
            raise ValueError(f"Clock mismatch at {t} s")
        if abs(r["level"]-.16*math.sin(math.tau*t/18)) > 1.e-5:
            raise ValueError(f"Ocean stage mismatch at {t} s")
        # The river is the only brush. Separate it from incoming tidal water.
        incoming = r["added"]-supply*t
        outgoing = r["removed"]
        if incoming < previous_in-.0001 or outgoing < previous_out or r["pool"] <= 0:
            raise ValueError(f"Invalid cumulative flux or pool at {t} s")
        residual = r["pool"]+outgoing-initial-r["added"]
        peak = max(peak, abs(residual)/initial, abs(r["error"])/initial)
        previous_in, previous_out = incoming, outgoing
    if peak > 2.e-5:
        raise ValueError(f"Unbalanced inlet {peak}")
    # Short waves and the tide have different periods. Compare two full
    # tidal cycles after the first cycle fills the initially dry channel.
    settled = rows[18:]
    for cycle in (settled[:18],settled[18:]):
        if min(r["sea"] for r in cycle) >= -1 or max(r["sea"] for r in cycle) <= 1:
            raise ValueError("Expected both flood and ebb at the seaward section")
    upstream = statistics.mean(r["river"] for r in settled)
    if min(r["river"] for r in settled) < .6*supply or abs(upstream-supply) > .2*supply:
        raise ValueError("Weak or reversed upstream delivery")
    start, end = rows[17], rows[-1]
    delivered = supply*(end["seconds"]-start["seconds"])
    net = delivered+(end["removed"]-start["removed"])-(end["added"]-start["added"])
    if not .7 < net/delivered < 1.3 or min(previous_in, previous_out) < delivered:
        raise ValueError("Insufficient tidal exchange or river export")
    return dict(**settings, peak_relative_error=peak, river_mean_m3_s=upstream,
                last_two_tides_supply_m3=delivered, last_two_tides_net_export_m3=net,
                ocean_in_m3=previous_in, ocean_out_m3=previous_out, samples=rows)


def visible_motion(folder):
    # A fixed crop spanning the outlet, submerged bar and sand. Each pair
    # samples opposite phases of the imposed stage, nine seconds apart.
    images = [patch(read_frame(folder/f"Frame{i:04d}.png"),46,25,230,94) for i in range(150,1620,270)]
    differences = [statistics.mean(abs(x-y) for x,y in zip(a,b)) for a,b in zip(images[::2],images[1::2])]
    if min(differences) < 4:
        raise ValueError(f"Static water in the inlet series {differences}")
    return differences


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output",nargs="?",type=Path,default=ROOT/"Inlet")
    folder = parser.parse_args().output
    report = analyse(read_log(folder/"Exchange.log"))
    report["opposite_stage_differences"] = visible_motion(folder/"Exchange")
    (folder/"exchange.json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
    print("Inlet exchange passed", {k:v for k,v in report.items() if k!="samples"})
