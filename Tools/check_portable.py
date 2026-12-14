"""Verify CPU water in the creek and along the coast at the 1080p reference views."""
import argparse
import json
import statistics
import struct

from check_render import ROOT, check_deck, image, luma, metrics, patch, read_frame, require_native_frame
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


def wet_edge(pixels, width, runup=False):
    """Count sharp transitions along the grazing sunset shoreline."""
    if width < 4 or len(pixels)%width or len(pixels)//width < 4:
        raise ValueError("Invalid shoreline crop")
    sharp = sum(max(abs(value-pixels[i+3]), abs(value-pixels[i+3*width])) >= 22
                for i,value in enumerate(pixels[:-3*width]) if i%width < width-3)
    mean,contrast = statistics.mean(pixels),statistics.pstdev(pixels)
    low,high,limit = (25,42,.012) if runup else (10,30,.021)
    if sharp > limit*len(pixels) or not low <= contrast <= high or not 100 <= mean <= 170:
        raise ValueError(f"Missing wet sand or polygonal edge ({sharp} sharp samples, contrast {contrast:.2f})")
    return dict(sharp=sharp,mean=round(mean,2),contrast=round(contrast,2))


def wet_pair(first, limited, width):
    if len(first)!=len(limited):
        raise ValueError("Expected matched shoreline crops")
    report = dict(first_order=wet_edge(first,width),limited=wet_edge(limited,width,runup=True))
    # The advancing sheet reflects the sky across the upper right of this
    # patch. The sand closer to the camera must not brighten with it.
    half = len(first)//width//2
    def gain(ys,xs):
        return statistics.mean(limited[y*width+x]-first[y*width+x] for y in ys for x in xs)
    light = gain(range(half),range(width//2,width))
    sand = gain(range(half,2*half),range(width//2))
    if not 20<light<65 or not -30<sand<10:
        raise ValueError(f"Missing or misplaced sunset run-up ({light:.2f} reflection, {sand:.2f} sand)")
    return dict(**report,reflection_gain=round(light,2),sand_change=round(sand,2))


def check_wet_edge(shore):
    def crop(folder):
        path = folder/"Samples"/"Frame0340.png"
        require_native_frame(path)
        return luma(path,"crop=240:256:16:794,gblur=sigma=1.5:steps=3",240*256)
    return wet_pair(crop(shore/"FirstOrder"),crop(shore),240)


def white_fraction(frame,rect,threshold):
    region=patch(frame,*rect)
    return sum(min(rgb)>threshold for rgb in struct.iter_unpack("BBB",region))/(len(region)//3)


def check_launch(loaded,control):
    """Clear the same patch of foam by switching off hull pressure at frame 90."""
    for frame,case in ((loaded,"Survey"),(control,"Survey without pressure")):
        check_deck(frame,case)
    trail=(154,71,82,44)
    wake,still=(white_fraction(f,trail,170) for f in (loaded,control))
    if not .06 < wake < .42 or still > .035:
        raise ValueError(f"Unexpected white wake ({wake:.3f} loaded, {still:.3f} pressure off)")

    def change(rect):
        return statistics.mean(abs(a-b) for a,b in zip(patch(loaded,*rect),patch(control,*rect)))

    response,away=change(trail),change((182,25,40,26))
    if response < max(8,4*away):
        raise ValueError(f"Missing localized wake ({response:.2f} near stern, {away:.2f} offshore)")
    return dict(white_wake=round(wake,4),white_control=round(still,4),
                response=round(response,3),offshore=round(away,3))


def check_shallows(lit,control):
    """Catch a repeating, disabled or permanently enabled pattern on the sand."""
    return dict(sun=check_ripples(lit,low=1.7,high=6,limit=.26),
                control=check_ripples(control,low=.45,high=1.4,limit=.26))


def coast_metrics(shore,inlet):
    """Check the same locations on two 320 x 180 area-filtered daytime frames."""
    def green(frame, *rect):
        return statistics.mean(patch(frame,*rect)[1::3])

    dry=green(shore,22,117,36,25)
    damp=green(shore,104,121,40,24)
    sea=patch(inlet,165,35,69,17)
    blue=statistics.mean(sea[2::3])-statistics.mean(sea[0::3])
    current=white_fraction(inlet,(141,111,46,45),193)
    impact=white_fraction(inlet,(156,89,27,13),193)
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
    survey=ROOT/"Survey"/mode
    base=survey/"Base.png"
    report["launch"]=check_launch(read_frame(base),read_frame(survey/"NoLoad"/"Base.png"))
    if mode=="MobilePreview":
        report["shallows"]=check_shallows(sample(base,966,788),sample(survey/"NoShallows"/"Base.png",966,788))
        report["shoreline"]=check_wet_edge(shore)
    out=shore/"coast.json"
    out.write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
    print("Portable coasts verified",out)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mobile", action="store_true", help="Use the Windows ES3.1 preview captures")
    parser.add_argument("--coast", action="store_true", help="Check Shore, Inlet and Survey, including the wet edge and mobile shallows")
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
