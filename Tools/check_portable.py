"""Verify CPU water in the creek and along the coast at the 1080p reference views."""
import argparse
import json
import statistics
import struct

from check_render import ROOT, image, luma, metrics, patch, read_frame, require_native_frame
from check_ripples import check as check_ripples, sample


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


def wet_edge(pixels, width):
    """Count sharp transitions along the grazing sunset shoreline."""
    if width < 4 or len(pixels)%width or len(pixels)//width < 4:
        raise ValueError("Invalid shoreline crop")
    sharp = sum(max(abs(value-pixels[i+3]), abs(value-pixels[i+3*width])) >= 22
                for i,value in enumerate(pixels[:-3*width]) if i%width < width-3)
    mean,contrast = statistics.mean(pixels),statistics.pstdev(pixels)
    if sharp > .021*len(pixels) or not 10 <= contrast <= 30 or not 100 <= mean <= 170:
        raise ValueError(f"Missing wet sand or polygonal edge ({sharp} sharp samples, contrast {contrast:.2f})")
    return dict(sharp=sharp,mean=round(mean,2),contrast=round(contrast,2))


def check_wet_edge(path):
    require_native_frame(path)
    pixels = luma(path,"crop=240:256:16:794,gblur=sigma=1.5:steps=3",240*256)
    return wet_edge(pixels,240)


def coast_metrics(shore,inlet):
    """Check the same locations on two 320 x 180 area-filtered daytime frames."""
    def green(frame, *rect):
        return statistics.mean(patch(frame,*rect)[1::3])

    def white(*rect):
        region=patch(inlet,*rect)
        return sum(min(rgb)>193 for rgb in struct.iter_unpack("BBB",region))/(len(region)//3)

    dry=green(shore,22,117,36,25)
    damp=green(shore,104,121,40,24)
    sea=patch(inlet,165,35,69,17)
    blue=statistics.mean(sea[2::3])-statistics.mean(sea[0::3])
    current,impact=white(141,111,46,45),white(156,89,27,13)
    if not 140 <= dry <= 230 or not 26 <= dry-damp <= 96:
        raise ValueError(f"No wet sand band ({dry:.1f} dry, {damp:.1f} damp)")
    if blue < 32 or statistics.pstdev(sea[1::3]) < 2:
        raise ValueError("Flat or missing offshore water")
    if not .006 < current < .115 or not current+.03 < impact < .35:
        raise ValueError(f"Missing or excessive whitewater ({current:.3f} current, {impact:.3f} impact)")
    return dict(sand_drop=round(dry-damp,2),blue_excess=round(blue,2),
                white_current=round(current,4),white_impact=round(impact,4))


def check_coast(mode):
    shore=ROOT/"Shore"/mode
    inlet=ROOT/"Inlet"/mode/"Base.png"
    report=coast_metrics(read_frame(shore/"Base.png"),read_frame(inlet))
    patches=sample(inlet,770,154)
    report["ripples"]=check_ripples(patches,low=1.8,high=6,limit=.395 if mode=="MobilePreview" else .45)
    if mode=="MobilePreview":
        report["shoreline"]=check_wet_edge(shore/"Samples"/"Frame0340.png")
    out=shore/"coast.json"
    out.write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
    print("Portable coasts verified",out)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mobile", action="store_true", help="Use the Windows ES3.1 preview captures")
    parser.add_argument("--coast", action="store_true", help="Check Shore and Inlet captures and the mobile film edge")
    args = parser.parse_args()
    mode = "MobilePreview" if args.mobile else "Portable"
    if args.coast:
        check_coast(mode)
        return
    folder = ROOT / "Creek" / mode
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
