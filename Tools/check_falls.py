"""Check a finite waterfall from the lip through delivery and disappearance."""
import argparse
import json
import math
import re
import statistics
from pathlib import Path

from check_render import luma, patch, read_frame, require_native_frame
from unreal_log import read_log, telemetry

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "build" / "Falls"
FRAMES = [12, 45, 60, 90, 105, 150]
FIELDS = "frame seconds pool stored airborne landed added drained error".split()
LANDING_FRAMES = (366,421,475)


FOAM_FRAMES = (366,400,421)
FOAM_SEQUENCE = range(360,480)
FOAM_BOX = (696,416,1208,643)


def foam_edges(pixels, width):
    """Find sharp, straight seams in a patch of moving foam at 1080p."""
    if width<64 or len(pixels)%width or len(pixels)<64*width:
        raise ValueError("Invalid foam crop")
    height = len(pixels)//width
    peaks = []
    near = bytearray(len(pixels))
    for y in range(1,height-1):
        for x in range(1,width-1):
            i = y*width+x
            residual = abs(4*pixels[i]-pixels[i+1]-pixels[i-1]-pixels[i+width]-pixels[i-width])
            if residual>4*9:
                # One pixel of tolerance on either side of the line.
                for j in (i-width,i,i+width):
                    near[j-1]=near[j]=near[j+1]=1
                if residual>4*16 and 29<=x<width-29 and 29<=y<height-29:
                    peaks.append(i)
    # Require a peak to line up with four other sharp points spanning at least 56 px.
    directions = [14+dy*width for dy in range(-14,15,2)]
    directions.extend(14*width+dx for dx in range(-12,13,2))
    aligned = sum(any(near[i-d] and near[i+d] and near[i-2*d] and near[i+2*d] for d in directions)
                  for i in peaks)
    return dict(aligned=aligned,peaks=len(peaks),contrast=round(statistics.pstdev(pixels),2))


def check_foam(samples):
    samples = list(samples)
    if not samples or not all(30<sample["contrast"]<64 for sample in samples):
        raise ValueError(f"Check foam visibility and contrast {samples}")
    if max(sample["aligned"] for sample in samples)>80 or statistics.mean(
            sample["aligned"] for sample in samples)>40:
        raise ValueError(f"Check for straight seams in the foam {samples}")


def check_foam_motion(samples):
    """Check the full moving shot, including times when the raft leaves the crop."""
    if set(samples) != set(FOAM_SEQUENCE):
        raise ValueError("Missing or unexpected foam frames")
    counts = sorted(s["aligned"] for s in samples.values())
    summary = dict(mean=round(statistics.mean(counts),2),
                   p95=counts[math.ceil(.95*len(counts))-1], maximum=counts[-1],
                   median_peaks=statistics.median(s["peaks"] for s in samples.values()),
                   contrast=round(statistics.mean(s["contrast"] for s in samples.values()),2),
                   min_change=min(samples[f]["change"] for f in FOAM_SEQUENCE[1:]))
    if not 26 < summary["contrast"] < 52:
        raise ValueError(f"Check moving foam contrast {summary}")
    # Blur can remove every sharp peak while preserving the patch contrast.
    if summary["median_peaks"] < 60:
        raise ValueError(f"Check moving foam for lost fine detail {summary}")
    if not summary["min_change"] > .25:
        raise ValueError(f"Check foam motion for a frozen frame {summary}")
    if summary["mean"]>20 or summary["p95"]>55 or summary["maximum"]>100:
        worst = max(samples,key=lambda f:samples[f]["aligned"])
        raise ValueError(f"Check for straight seams in moving foam, worst frame {worst} {summary}")
    check_foam(samples[f] for f in FOAM_FRAMES)
    return summary


def foam_reel(folder, motion=False):
    w,h,x,y = FOAM_BOX
    samples = {}
    previous = None
    for frame in FOAM_SEQUENCE if motion else FOAM_FRAMES:
        path = folder/f"Frame{frame:04d}.png"
        require_native_frame(path)
        pixels = luma(path,f"crop={w}:{h}:{x}:{y}",w*h)
        samples[frame] = foam_edges(pixels,w)
        if motion and previous is not None:
            change = sum(abs(a-b) for a,b in zip(previous,pixels))/len(pixels)
            samples[frame]["change"] = round(change,3)
        previous = pixels
    name = "foam-motion.json" if motion else "foam.json"
    (folder/name).write_text(json.dumps(samples,indent=2)+"\n",encoding="utf-8")
    if motion:
        print("Moving foam",check_foam_motion(samples))
    else:
        print("Close foam",samples)
        check_foam(samples.values())


def landing_sample(pixels, width=768):
    """Count sharp changes across submerged streaks without rewarding a blank pool."""
    if width<=4 or not pixels or len(pixels)%width:
        raise ValueError("Invalid waterfall contact crop")
    edges = 0
    for i in range(0,len(pixels),width):
        row = pixels[i:i+width]
        edges += sum(abs(a-b)>14 for a,b in zip(row,row[4:]))
    return dict(mean=round(statistics.mean(pixels),2),contrast=round(statistics.pstdev(pixels),2),
                sharp_fraction=round(edges/(len(pixels)//width*(width-4)),5))


def check_landing(samples):
    for sample in samples:
        if not (165<sample["mean"]<224 and 3<sample["contrast"]<24):
            raise ValueError(f"Waterfall contact lost its texture or brightness {sample}")
        if sample["sharp_fraction"]>.018:
            raise ValueError(f"Check for hard columns below the falling sheet {sample}")


def landing_reel(folder):
    samples = {}
    for frame in LANDING_FRAMES:
        file = folder/f"Frame{frame:04d}.png"
        require_native_frame(file)
        samples[frame] = landing_sample(luma(file,"crop=768:48:484:315",768*48))
    (folder/"landing.json").write_text(json.dumps(samples,indent=2)+"\n", encoding="utf-8")
    print("Waterfall contact",samples)
    check_landing(samples.values())


def ledger(log, expected_rate=None):
    settings = re.search(r"WaterLab: Falls flow=([\d.]+) duration=([\d.]+) first=([\d.]+)", log)
    if not settings:
        raise ValueError("Missing waterfall settings")
    rate, duration, flight = map(float, settings.groups())
    if not (rate > 0 and duration == 2.5 and abs(flight-math.sqrt(2*3.42/9.81)) < 1.e-5):
        raise ValueError("Wrong discharge, duration or drop")
    if expected_rate is not None and abs(rate-expected_rate)>.01:
        raise ValueError(f"Expected {expected_rate:.3f} L/s at every resolution, measured {rate:.3f} L/s")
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


def strands(pixels, width=188):
    """Measure how often the same streak survives 24 pixels of descent."""
    if width < 2 or len(pixels) % width or len(pixels) <= 24*width:
        raise ValueError("Invalid waterfall crop")
    # Subtract the mean of each row to exclude the change in light as
    # water falls from the lip into the shadow of the ferns.
    samples = []
    for start in range(0, len(pixels), width):
        row = pixels[start:start+width]
        mean = sum(row)/width
        samples.extend(x-mean for x in row)
    a, b = samples[:-24*width], samples[24*width:]
    energy = math.sqrt(sum(x*x for x in a)*sum(y*y for y in b))
    corr = sum(x*y for x, y in zip(a, b))/energy if energy else 0
    return dict(mean=round(statistics.mean(pixels), 2),
                contrast=round(math.sqrt(sum(x*x for x in samples)/len(samples)), 2),
                correlation=round(corr, 3))


def sheet_sample(path):
    require_native_frame(path)
    return strands(luma(path, "crop=188:373:862:305", 188*373))


def check_strands(samples):
    for sample in samples:
        if not (118 < sample["mean"] < 192 and 20 < sample["contrast"] < 60):
            raise ValueError(f"Missing waterfall texture or blown highlights {sample}")
        if not (.12 < sample["correlation"] < .68):
            raise ValueError(f"Check for rigid or noisy waterfall streaks {sample}")


def shelf_occlusion(frame):
    # A dark isolated rock used to cover a quarter of this otherwise bright patch.
    curtain = patch(frame, 125, 105, 12, 15)
    return sum(value < 90 for value in curtain) / len(curtain)


def image_changes(folder):
    images = {f: read_frame(folder/f"Frame{f:04d}.png") for f in FRAMES}
    areas = {"upper": (148, 49, 23, 10), "lower": (145, 92, 30, 18), "rock": (43, 53, 34, 27)}
    def change(f, bounds):
        a = patch(images[f], *bounds)
        b = patch(images[150], *bounds)
        return round(statistics.mean(abs(x-y) for x,y in zip(a,b)), 2)
    return {f: {k: change(f, v) for k,v in areas.items()} for f in FRAMES[:-1]}


if __name__ == "__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output",nargs="?",type=Path,default=OUT)
    views = parser.add_mutually_exclusive_group()
    views.add_argument("--reel",type=Path,help="Check three ES3.1 close views in the given Samples folder")
    views.add_argument("--foam",type=Path,help="Check three SM6 close views in the given Samples folder")
    views.add_argument("--foam-motion",type=Path,help="Check all 120 SM6 frames in the final waterfall shot")
    args=parser.parse_args()
    if args.foam or args.foam_motion:
        foam_reel(args.foam or args.foam_motion, motion=bool(args.foam_motion))
        raise SystemExit(0)
    if args.reel:
        landing_reel(args.reel)
        raise SystemExit(0)
    output=args.output
    folder=output/"Delivery"
    report = ledger(read_log(output/"Delivery.log"),expected_rate=1755.556)
    if "1920 x 1080, camera=2, optics=0" not in read_log(output/"Shelf.log"):
        raise SystemExit("Expected high waterfall camera")
    report["shelf_dark_fraction"] = shelf_occlusion(read_frame(output/"Shelf.png"))
    diff = report["image_difference"] = image_changes(folder)
    active = report["strands"] = {f: sheet_sample(folder/f"Frame{f:04d}.png")
                                  for f in (45, 60)}
    (output/"delivery.json").write_text(json.dumps(report, indent=2)+"\n", encoding="utf-8")
    print(json.dumps(diff))
    print("Waterfall texture", active)
    check_strands(active.values())
    if report["shelf_dark_fraction"] > .12:
        raise SystemExit(f"Check for an obstruction in front of the waterfall in {output}/Shelf.png")
    if not (diff[12]["upper"] > 20 and diff[12]["lower"] < 15 and
            all(diff[f][k] > 25 for f in [45,60] for k in ["upper","lower"]) and
            diff[90]["upper"] < 15 and diff[90]["lower"] > 20 and
            diff[105]["upper"] < 10 and diff[105]["lower"] < 10 and
            max(d["rock"] for d in diff.values()) < 5):
        raise SystemExit(f"Check the top and bottom of the waterfall in {folder}")
    print(f"Delivery passed for {report['supply_litres']:.2f} L, peak relative error {report['peak_relative_error']:.3g}")
