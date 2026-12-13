"""Verify shading of the 64 x 48 CPU creek at the 1080p reference view."""
import argparse
import json
import statistics

from check_render import ROOT, image, metrics


def check(report):
    def delta(mode):
        return report[mode]["mean_abs_difference"]

    clear = report["Clear"]["mean_water_rgb"]
    tea = report["Tannins"]["mean_water_rgb"]
    coffee = report["Coffee"]["mean_water_rgb"]
    if report["Clear"]["contrast"] < 10:
        raise ValueError("Blank or unfinished creek")
    if delta("Ripple")["water"] < max(.55, 2*delta("Ripple")["land"]):
        raise ValueError("No localized response to the pulse")
    for mode in ("Coffee", "Tannins"):
        if delta(mode)["water"] < max(4, 2*delta(mode)["land"]):
            raise ValueError(f"Missing localized change of optical coefficients for {mode}")
    if sum(coffee) >= sum(clear) or tea[0] <= tea[2] or clear[1] <= clear[0]:
        raise ValueError("Unexpected water colors")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mobile", action="store_true", help="Use the Windows ES3.1 preview captures")
    args = parser.parse_args()
    folder = ROOT / "Creek" / ("MobilePreview" if args.mobile else "Portable")
    clear = image("Creek", "Clear", folder)
    report = {key: metrics(clear, image("Creek", key, folder)) for key in ("Ripple", "Tannins", "Coffee")}
    report["Clear"] = metrics(clear, clear)
    report["Clear"]["contrast"] = round(statistics.stdev(clear["frame"][1::3]), 3)
    out = folder / "appearance.json"
    out.write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
    check(report)
    print("Portable creek verified", out)


if __name__ == "__main__":
    main()
