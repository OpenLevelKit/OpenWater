"""Verify CPU water in the creek and along the coast at the 1080p reference views."""
import argparse
import json
import math
import statistics
import struct

from check_render import ROOT, check_deck, image, luma, metrics, patch, read_frame, require_native_frame
from check_ripples import check as check_ripples, sample

GLARE_FRAMES = range(166,196)
IMPACT_FRAMES = range(469,505)
IMPACT_PATCH = (156,89,27,13)
GLINT_WIDTH, GLINT_HEIGHT = 264,202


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


def glint_axes(pixels,width):
    """Measure the concentration of sun glints along perpendicular axes."""
    if width<3 or len(pixels)<3*width or len(pixels)%width:
        raise ValueError("Invalid sun patch")
    # Taper the patch to exclude the boat and the edge of the wake.
    height=len(pixels)//width
    col=[math.sin(math.pi*x/(width-1))**4 for x in range(width)]
    aa=bb=ab=weight=0.
    for y in range(width,len(pixels)-width,width):
        row=math.sin(math.pi*(y//width)/(height-1))**4
        for i in range(y+1,y+width-1):
            # Twice (Ixx-Iyy, 2 Ixy). This vector flips sign when the
            # ridge turns 90 degrees. Squaring it as a complex number
            # makes both directions count toward the same grid.
            a=2*(pixels[i+1]+pixels[i-1]-pixels[i-width]-pixels[i+width])
            b=pixels[i-width-1]+pixels[i+width+1]-pixels[i-width+1]-pixels[i+width-1]
            k=row*col[i-y]
            weight+=k
            aa+=k*a*a
            bb+=k*b*b
            ab+=k*a*b
    return dict(axes=round(math.hypot(aa-bb,2*ab)/max(aa+bb,1.e-8),4),
                detail=round(math.sqrt((aa+bb)/weight),3),
                contrast=round(statistics.pstdev(pixels),2))


def glint_patch(path):
    require_native_frame(path)
    w,h=GLINT_WIDTH,GLINT_HEIGHT
    # Give the filter 12 pixels on each side of the measurement.
    graph=f"crop={w+24}:{h+24}:578:558,gblur=sigma=1.7:steps=3,crop={w}:{h}:12:12"
    return luma(path,graph,w*h)


def check_glints(sample,frame):
    if sample["axes"]>.24:
        raise ValueError(f"Crosshatched sun reflection at frame {frame} ({sample})")
    if not (6<sample["detail"]<18 and 24<sample["contrast"]<68):
        raise ValueError(f"Missing or noisy highlights at frame {frame} ({sample})")
    return sample


def check_glare(frames):
    if set(frames)!=set(GLARE_FRAMES):
        raise ValueError("Expected the full second of Survey highlights")
    for n,sample in frames.items():
        check_glints(sample,n)
    axes=statistics.mean(v["axes"] for v in frames.values())
    changes=[v["change"] for n,v in frames.items() if n!=GLARE_FRAMES.start]
    if axes>.17 or min(changes)<2 or max(changes)>20:
        raise ValueError(f"Repeated, frozen or flickering glints ({axes:.3f}, {min(changes)}..{max(changes)})")
    return dict(axes=round(axes,4),frames=frames)


def highlight_sample(path):
    pixels=glint_patch(path)
    return glint_axes(pixels,GLINT_WIDTH),pixels


def motion_frames(folder,numbers,measure):
    frames={}
    previous=None
    for n in numbers:
        sample,pixels=measure(folder/f"Frame{n:04d}.png")
        if previous is not None:
            sample["change"]=round(statistics.fmean(abs(a-b) for a,b in zip(previous,pixels,strict=True)),2)
        frames[n]=sample
        previous=pixels
    return frames


def check_shallows(lit,control):
    """Catch a repeating, disabled or permanently enabled pattern on the sand."""
    return dict(sun=check_ripples(lit,low=1.7,high=6,limit=.26),
                control=check_ripples(control,low=.45,high=1.4,limit=.26))


def whitewater(frame):
    current=white_fraction(frame,(141,111,46,45),193)
    impact=white_fraction(frame,IMPACT_PATCH,193)
    return current,impact


def check_impact(frames):
    """Follow the advancing patch of foam at the mouth of the inlet."""
    if set(frames)!=set(IMPACT_FRAMES):
        raise ValueError("Missing inlet frames")
    beginning,ending=IMPACT_FRAMES[:9],IMPACT_FRAMES[-9:]
    current=statistics.fmean(v["current"] for v in frames.values())
    impact=statistics.fmean(v["impact"] for v in frames.values())
    early=statistics.fmean(frames[n]["impact"] for n in beginning)
    late=statistics.fmean(frames[n]["impact"] for n in ending)
    changes=[frames[n]["change"] for n in IMPACT_FRAMES[1:]]
    if not .006<current<.04 or not current+.035<impact<.18:
        raise ValueError(f"Whitewater lost in the current ({current:.3f} upstream, {impact:.3f} impact)")
    if early>.045 or not early+.085<late<.32 or min(changes)<.6 or max(changes)>12:
        raise ValueError(f"Missing or flickering inlet surge ({early:.3f} to {late:.3f}, change {min(changes)}..{max(changes)})")
    return dict(current=round(current,4),impact=round(impact,4),
                early=round(early,4),late=round(late,4),frames=frames)


def impact_sample(path):
    frame=read_frame(path)
    current,impact=whitewater(frame)
    return dict(current=round(current,5),impact=round(impact,5)),patch(frame,*IMPACT_PATCH)


def coast_metrics(shore,inlet):
    """Check the same locations on two 320 x 180 area-filtered daytime frames."""
    def green(frame, *rect):
        return statistics.mean(patch(frame,*rect)[1::3])

    dry=green(shore,22,117,36,25)
    damp=green(shore,104,121,40,24)
    sea=patch(inlet,165,35,69,17)
    blue=statistics.mean(sea[2::3])-statistics.mean(sea[0::3])
    current,impact=whitewater(inlet)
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
    unloaded=survey/"NoLoad"/"Base.png"
    report["launch"]=check_launch(read_frame(base),read_frame(unloaded))
    report["highlights"]={name:check_glints(glint_axes(glint_patch(path),GLINT_WIDTH),f"90 {name}")
                          for name,path in (("loaded",base),("unloaded",unloaded))}
    if mode=="MobilePreview":
        report["shallows"]=check_shallows(sample(base,966,788),sample(survey/"NoShallows"/"Base.png",966,788))
        report["shoreline"]=check_wet_edge(shore)
    out=shore/"coast.json"
    out.write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
    print("Portable coasts verified",out)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mobile", action="store_true", help="Use the Windows ES3.1 preview captures")
    checks = parser.add_mutually_exclusive_group()
    checks.add_argument("--glare", action="store_true", help="Check the moving sun reflection as the launch turns")
    checks.add_argument("--impact", action="store_true", help="Check moving inlet foam in the mobile preview")
    checks.add_argument("--coast", action="store_true", help="Check Shore, Inlet and Survey, including the wet edge and mobile shallows")
    args = parser.parse_args()
    mode = "MobilePreview" if args.mobile else "Portable"
    if args.impact or args.glare:
        if args.impact:
            if not args.mobile:
                parser.error("--impact requires --mobile")
            scene,name,numbers,measure,verify="Inlet","impact",IMPACT_FRAMES,impact_sample,check_impact
        else:
            scene,name,numbers,measure,verify="Survey","glare",GLARE_FRAMES,highlight_sample,check_glare
        folder=ROOT/scene/mode/f"Frame{numbers.start}"/f"Clip{len(numbers)}"
        report=verify(motion_frames(folder,numbers,measure))
        (folder/f"{name}.json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
        print(scene,name,"verified",folder)
        return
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
