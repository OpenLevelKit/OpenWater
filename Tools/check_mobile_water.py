"""Measure a submerged rock edge and island reflection at Shore camera 1."""
import json
from statistics import mean, pstdev

from check_breakers import meter
from check_render import ROOT, luma, reflection_detail, require_native_frame
from unreal_log import read_log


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
    log = read_log(path.with_suffix(".log"))
    for field in ("View Shore 1920 x 1080, camera=1, optics=0","Waves Rolling, sunset=0",
                  f"Mobile deferred={deferred} fetch=0 fallback={fallback} hdr=1",
                  f"Mobile distortion enabled={distortion} active={distortion}"):
        if "WaterLab: "+field not in log:
            raise ValueError(f"Expected {field} at {path}")
    ledger = meter(log,False,True,portable=True)
    rectangles = dict(rock=(350,96,850,452), mirror=(360,28,1284,220),
                      sand=(352,108,88,768), island=(270,40,1320,163))
    return ledger, {name:luma(path,f"crop={w}:{h}:{x}:{y}",w*h)
                    for name,(w,h,x,y) in rectangles.items()}


def main():
    root = ROOT/"Shore"/"MobilePreview"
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
