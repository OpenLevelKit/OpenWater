"""Measure a submerged rock edge and island reflection at Shore camera 1."""
import argparse
import json
from statistics import mean, median, pstdev

from check_breakers import meter
from check_render import ROOT, luma, reflection_detail, require_native_frame
from unreal_log import read_log, telemetry


# One fixed camera sees both the exposed cliff and the incoming wave.
MOTION_START, MOTION_COUNT = 151, 120
EXPOSED = range(183,196)
COVERED = range(209,231)
ROCK = (350,96,850,452)


def shot_log(path,deferred,fallback,distortion):
    log = read_log(path)
    for field in ("View Shore 1920 x 1080, camera=1, optics=0","Waves Rolling, sunset=0",
                  f"Mobile deferred={deferred} fetch=0 fallback={fallback} hdr=1",
                  f"Mobile distortion enabled={distortion} active={distortion}"):
        if "WaterLab: "+field not in log:
            raise ValueError(f"Expected {field} at {path}")
    return log


def check_motion(samples, refracted):
    if set(samples) != set(EXPOSED).union(COVERED):
        raise ValueError("Missing mobile rock frames")
    face = median(samples[i]["edge"] for i in EXPOSED)
    submerged = [samples[i]["edge"] for i in COVERED]
    changes = [samples[i]["change"] for i in COVERED[1:]]
    # A dry edge must remain sharp. Suppress it only after immersion.
    if not 25 <= face <= 66 or min(s["contrast"] for s in samples.values()) < 12:
        raise ValueError("Expected a visible exposed rock")
    if refracted and (mean(submerged) > 3.0 or max(submerged) > 8):
        raise ValueError("Straight submerged edge returned during the wave")
    if min(changes) < 1 or max(changes) > 10:
        raise ValueError("Frozen water or abrupt jump at the rock")
    return dict(exposed=face,covered=round(mean(submerged),2),peak=max(submerged),
                min_change=round(min(changes),2),max_change=round(max(changes),2))


def motion(folder,fallback,distortion):
    path = folder/"Breakers"/"Hidden"/"Camera1"/f"Frame{MOTION_START}"/f"Clip{MOTION_COUNT}"
    log = shot_log(path/"Base.log",1,fallback,distortion)
    ledger = list(telemetry(log,"Breakers",("draw","time","parcels","air","litres","error")))
    if len(ledger)!=1 or ledger[0]["draw"] or abs(ledger[0]["time"]-MOTION_START/30)>.001:
        raise ValueError(f"Wrong breaker control at {path}")
    samples = {}
    w,h,x,y = ROCK
    for period in (EXPOSED,COVERED):
        previous = None
        for i in period:
            file = path/f"Frame{i:04d}.png"
            require_native_frame(file)
            pixels = luma(file,f"crop={w}:{h}:{x}:{y}",w*h)
            change = None if previous is None else mean(abs(a-b) for a,b in zip(previous,pixels,strict=True))
            samples[i] = dict(edge=straight_edge(pixels,w), contrast=round(pstdev(pixels),2),change=change)
            previous = pixels
    stats = check_motion(samples, not fallback or distortion)
    return ledger[0],dict(**stats,frames=samples)


def moving_views(root):
    report = {}
    for name,folder,fallback,bend in (("simplified",root,1,0),("distortion",root/"Distortion",1,1),
                                     ("full",root/"Deferred",0,0)):
        ledger, report[name] = motion(folder,fallback,bend)
        if report.setdefault("ledger",ledger)!=ledger:
            raise ValueError("Water ledger changed during mobile comparison")
        print(name,{k:v for k,v in report[name].items() if k!="frames"})
    (root/"rock-motion.json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")


def straight_edge(pixels, width):
    """Largest signed two-pixel step sustained along 52 of 64 rows."""
    span = 64
    if width < 3 or len(pixels) % width or len(pixels) < span*width:
        raise ValueError("Invalid submerged edge crop")
    delta = [b-a for a,b in zip(pixels,pixels[2:])]
    peak = 0
    for y in range(0,len(pixels)//width-span+1,8):
        for tilt in range(-32,33,2):
            offsets = [(y+i)*width+round(i*tilt/span) for i in range(span)]
            for x in range(max(0,-tilt),width-2-max(0,tilt)):
                values = sorted(delta[x+step] for step in offsets)
                peak = max(peak,values[12],-values[-13])
    return peak


def inspect_water(control, full, *, distortion=False):
    def difference(key):
        return round(mean(abs(a-b) for a,b in zip(control[key],full[key],strict=True)),3)

    edge = full["rock"]
    contrast = pstdev(edge)
    strength = straight_edge(edge,350)
    if strength > 5 or not 88 < mean(edge) < 136 or not 15 < contrast < 34:
        raise ValueError(f"Blank water or a straight submerged edge ({strength}, contrast {contrast:.2f})")
    water = difference("rock")
    land = max(difference("sand"),difference("island"))
    if land > 1 or not max(1.8,3*land) < water < 16:
        raise ValueError(f"Expected a localized change under water ({water}, land {land})")
    result = dict(control_edge=straight_edge(control["rock"],350), full_edge=strength,
                  rock_contrast=round(contrast,2), rock_change=water, dry_change=land)
    if distortion:
        # The optional layer only spans the simulation grid. A change at
        # the horizon would indicate a different lighting or camera setup.
        if difference("mirror") > 1:
            raise ValueError("Mobile distortion affected the distant sea")
        return result
    reflection = reflection_detail(full["mirror"],360)
    gain = mean(full["mirror"])-mean(control["mirror"])
    if not 12 < gain < 65 or not 14 < reflection["contrast"] < 44 or reflection["residual"] > 8:
        raise ValueError(f"Expected a visible island reflection ({gain:.2f}, {reflection})")
    return dict(**result,reflection_gain=round(gain,2),reflection=reflection)


def sample(folder, deferred, fallback, distortion=0):
    path = folder/"Breakers"/"Hidden"/"Camera1"/"Frame211"/"Base.png"
    require_native_frame(path)
    log = shot_log(path.with_suffix(".log"),deferred,fallback,distortion)
    ledger = meter(log,False,True,portable=True)
    rectangles = dict(rock=ROCK, mirror=(360,28,1284,220),
                      sand=(352,108,88,768), island=(270,40,1320,163))
    return ledger, {name:luma(path,f"crop={w}:{h}:{x}:{y}",w*h)
                    for name,(w,h,x,y) in rectangles.items()}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--motion",action="store_true",help="Compare the exposed and submerged rock over time")
    root = ROOT/"Shore"/"MobilePreview"
    if parser.parse_args().motion:
        return moving_views(root)
    ledger, control = sample(root,1,1)
    forward, simple = sample(root/"Forward",0,1)
    deferred, full = sample(root/"Deferred",1,0)
    if ledger != forward or ledger != deferred:
        raise ValueError("Switching mobile renderer changed the water ledger")
    if not 14 < pstdev(simple["rock"]) < 38:
        raise ValueError("Missing mobile forward water detail")
    report = dict(ledger=ledger,forward_edge=straight_edge(simple["rock"],350),
                  **inspect_water(control,full))
    for folder,path,plain in ((root/"Forward",0,simple),(root,1,control)):
        stats, bent = sample(folder/"Distortion",path,1,1)
        if stats != ledger:
            raise ValueError("Distortion changed the water ledger")
        report["deferred_distortion" if path else "forward_distortion"] = inspect_water(plain,bent,distortion=True)
    (root/"water.json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
    print("ES3.1 water paths verified",report)


if __name__ == "__main__":
    main()
