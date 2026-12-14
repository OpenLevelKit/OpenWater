"""Test a physical breaker against hidden spray and a still cove."""
import argparse
import json
from pathlib import Path
import statistics

from check_dive import difference
from check_render import ROOT, patch, read_frame
from unreal_log import read_log, telemetry


def meter(log, draw, rolling, portable=False):
    samples = list(telemetry(log, "Breakers", ("draw","time","parcels","air","litres","error")))
    if len(samples)!=1:
        raise ValueError(f"Expected one breaker report, got {len(samples)}")
    m = samples[0]
    count = int(m["parcels"])
    if (m["draw"]!=draw or abs(m["time"]-211/30)>.001 or count!=m["parcels"] or
        not 290000<m["litres"]<300000 or abs(m["error"])>.1):
        raise ValueError(f"Unexpected breaker report {m}")
    # At 25 cm spacing each parcel reaches the cap of 768 increments.
    pitch,units,low,high = (.25,768,8,60) if portable else (.0625,655,100,2000)
    litres = count * (units/131072) * pitch**2 * 1000
    if abs(litres-m["air"])>1.e-5 or not (low<=count<=high if rolling else count==0):
        raise ValueError(f"Wrong airborne volume for {count} parcels {m['air']}")
    return m


def compare(visible, hidden, change):
    for key in ("time","parcels","air","litres","error"):
        if abs(visible[key]-hidden[key])>1.e-5:
            raise ValueError(f"Drawing spray changed {key}")
    # Pixel coordinates in the 320 x 180 area average of the original.
    regions = {"near":(125,65,80,33), "far":(70,55,29,15), "sky":(208,2,90,20), "sand":(38,125,107,39)}
    contrast = {key:round(statistics.mean(patch(change,*rect)),3) for key,rect in regions.items()}
    if not 2<contrast["near"]<50 or not 1<contrast["far"]<50:
        raise ValueError(f"Expected visible spray on both crests {contrast}")
    if max(contrast["sky"],contrast["sand"])>1:
        raise ValueError(f"Changes outside the breaking water {contrast}")
    return contrast


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder",type=Path,nargs="?",default=ROOT/"Shore"/"Breakers"/"Check")
    parser.add_argument("--portable",action="store_true",help="Check the 96 × 72 CPU grid")
    args = parser.parse_args()
    folder = args.folder
    base = "Base" if args.portable else "Lumen"
    stats = {name:meter(read_log(folder/f"{name}.log"), name!="Hidden", name!="Quiet",args.portable)
             for name in (base,"Hidden","Quiet")}
    images = {name:read_frame(folder/f"{name}.png") for name in stats}
    delta = difference(images[base],images["Hidden"])
    live = stats[base]
    stats["contrast"] = compare(live,stats["Hidden"],delta)
    if statistics.mean(difference(images["Quiet"],images["Hidden"]))<3:
        raise ValueError("The calm cove looks the same as the breaking wave")
    (folder/"breakers.json").write_text(json.dumps(stats,indent=2)+"\n",encoding="utf-8")
    template = Path(__file__).with_name("compare.html").read_text(encoding="utf-8")
    config = dict(title="Tidepool Cove",label="Breaking waves",file=base,focus="51% 46%",
                  modes={"Hidden":"Spray hidden","Quiet":"Wave maker off"},
                  description=f"{int(live['parcels'])} parcels carry {live['air']:.2f} litres above the surface. "
                  "Hiding the spray leaves the same water in flight.")
    (folder/"index.html").write_text(template.replace("__CONFIG__",json.dumps(config)),encoding="utf-8")
    print("Breaking crests passed",stats)


if __name__ == "__main__":
    main()
