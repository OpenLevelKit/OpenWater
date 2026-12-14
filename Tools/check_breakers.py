"""Test a physical breaker against hidden spray and a still cove."""
import json
from pathlib import Path
import statistics

from check_dive import difference
from check_render import ROOT, patch, read_frame
from unreal_log import read_log, telemetry


def meter(log, draw, rolling):
    samples = list(telemetry(log, "Breakers", ("draw","time","parcels","air","litres","error")))
    if len(samples)!=1:
        raise ValueError(f"Expected one breaker report, got {len(samples)}")
    m = samples[0]
    count = int(m["parcels"])
    if (m["draw"]!=draw or abs(m["time"]-211/30)>.001 or count!=m["parcels"] or
        not 290000<m["litres"]<300000 or abs(m["error"])>.1):
        raise ValueError(f"Unexpected breaker report {m}")
    # At 0.0625 m spacing, a parcel removes 655 increments of 1/131072 m.
    litres = count * (655/131072) * (.0625**2) * 1000
    if abs(litres-m["air"])>1.e-5 or not (100<=count<=2000 if rolling else count==0):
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
    folder = ROOT / "Shore" / "Breakers" / "Check"
    stats = {name:meter(read_log(folder/f"{name}.log"), name!="Hidden", name!="Quiet")
             for name in ("Lumen","Hidden","Quiet")}
    images = {name:read_frame(folder/f"{name}.png") for name in stats}
    delta = difference(images["Lumen"],images["Hidden"])
    live = stats["Lumen"]
    stats["contrast"] = compare(live,stats["Hidden"],delta)
    if statistics.mean(difference(images["Quiet"],images["Hidden"]))<3:
        raise ValueError("The calm cove looks the same as the breaking wave")
    (folder/"breakers.json").write_text(json.dumps(stats,indent=2)+"\n",encoding="utf-8")
    template = Path(__file__).with_name("compare.html").read_text(encoding="utf-8")
    config = dict(title="Tidepool Cove",label="Breaking waves",file="Lumen",focus="51% 46%",
                  modes={"Hidden":"Spray hidden","Quiet":"Wave maker off"},
                  description=f"{int(live['parcels'])} parcels carry {live['air']:.2f} litres above the surface. "
                  "Hiding the spray leaves the same water in flight.")
    (folder/"index.html").write_text(template.replace("__CONFIG__",json.dumps(config)),encoding="utf-8")
    print("Breaking crests passed",stats)


if __name__ == "__main__":
    main()
