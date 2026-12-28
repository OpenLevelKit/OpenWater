"""Measure a submerged rock edge and island reflection at Shore camera 1."""
import argparse
import json
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
from statistics import mean, median, pstdev

from check_breakers import meter
from check_render import ROOT, luma, reflection_detail, require_native_frame
from unreal_log import read_log, telemetry


# One fixed camera sees both the exposed cliff and the incoming wave.
MOTION_START, MOTION_COUNT = 151, 120
EXPOSED = range(183,196)
COVERED = range(209,231)
ROCK = (350,96,850,452)
CROWN = (80,46,978,424)
CHANNEL = (150,42,1116,356)
FAR_WAVE = (45,50,1215,305)


def regions(path,rectangles):
    """Decode one bounding box for the native luminance measurements."""
    require_native_frame(path)
    rects=rectangles.values()
    left=min(x for w,h,x,y in rects)
    top=min(y for w,h,x,y in rects)
    width=max(x+w for w,h,x,y in rects)-left
    height=max(y+h for w,h,x,y in rects)-top
    crop=luma(path,f"crop={width}:{height}:{left}:{top}",width*height)
    def extract(w,h,x,y):
        i=(y-top)*width+x-left
        return b"".join(crop[j:j+w] for j in range(i,i+width*h,width))
    return {key:extract(*rect) for key,rect in rectangles.items()}


def shot_log(path,deferred,fallback,distortion,*,desktop=False):
    log = read_log(path)
    fields=["View Shore 1920 x 1080, camera=1, optics=0","Waves Rolling, sunset=0",
            "Grid 96 x 72,","Solver Limited","Portable active=1 gpu=0 resident=0"]
    if desktop:
        fields.append("Sky /Game/WaterLab/Scans/secluded_beach")
        if "RHI D3D12 with Feature Level SM6 is supported and will be used" not in log:
            raise ValueError(f"Missing D3D12 portable view at {path}")
    else:
        fields.extend(("Sky Captured coast",f"Mobile deferred={deferred} fetch=0 fallback={fallback} hdr=1",
                       f"Mobile distortion enabled={distortion} active={distortion}"))
    # Foam covers the submerged rock in this wave. These checks look through it.
    if 'OpenWater.PortableFoam = "0"' not in log:
        raise ValueError(f"Expected foam to be hidden at {path}")
    for field in fields:
        if "WaterLab: "+field not in log:
            raise ValueError(f"Expected {field} at {path}")
    return log


def check_motion(samples, refracted, *, desktop=False):
    if set(samples) != set(EXPOSED).union(COVERED):
        raise ValueError("Missing rock frames")
    face = median(samples[i]["edge"] for i in EXPOSED)
    submerged = [samples[i]["edge"] for i in COVERED]
    changes = [samples[i]["change"] for i in COVERED[1:]]
    # A dry edge must remain sharp. Suppress it only after immersion.
    if not 25 <= face <= 66 or min(s["contrast"] for s in samples.values()) < 12:
        raise ValueError("Expected a visible exposed rock")
    # An incoming wave can mask some of the edge. Check the dry face
    # above it independently, even when the silhouette is sharp.
    for i in EXPOSED:
        crown=samples[i]["crown"]
        if not 48<crown["contrast"]<78 or not 4<crown["residual"]<10:
            raise ValueError(f"Blurred or noisy dry rock at frame {i} ({crown})")
    if refracted and (mean(submerged) > 3.0 or max(submerged) > 8):
        raise ValueError("Straight submerged edge returned during the wave")
    # Desktop lighting makes the reflected rock brighter. Allow more
    # continuous motion but reject a spike relative to the rest of the wave.
    low,high = (3,13) if desktop else (1,10)
    if min(changes)<low or max(changes)>min(high,1.65*median(changes)):
        raise ValueError(f"Frozen water or abrupt jump at the rock ({min(changes):.2f}..{max(changes):.2f})")
    # The moving wave behind the rock reflects the island. Abrupt SSR
    # hits left a field of isolated dark points on the full water path.
    channel=[s["channel"] for s in samples.values()]
    peaks=[v["peak_fraction"] for v in channel]
    detail=mean(v["contrast"] for v in channel)
    residual=mean(v["residual"] for v in channel)
    if mean(peaks)>.025 or max(peaks)>.055:
        raise ValueError(f"Speckled reflection behind the rock ({mean(peaks):.2%} mean, {max(peaks):.2%} worst)")
    if not 17<detail<36 or not 3.8<residual<9 or min(v["contrast"] for v in channel)<10:
        raise ValueError(f"Lost ripple detail behind the rock ({detail:.2f} contrast, {residual:.2f} residual)")
    fragments=[samples[i]["fragments"] for i in COVERED]
    if max(fragments)>30 or mean(fragments)>10:
        raise ValueError(f"Rock fragments on the far wave ({mean(fragments):.2f} mean, {max(fragments)} worst)")
    return dict(exposed=face,covered=round(mean(submerged),2),peak=max(submerged),
                fragments=dict(mean=round(mean(fragments),2),peak=max(fragments)),
                min_change=round(min(changes),2),max_change=round(max(changes),2),
                channel=dict(mean_peak=round(mean(peaks),5),worst_peak=max(peaks),
                             contrast=round(detail,2),residual=round(residual,2)))


def clip_dir(folder):
    return folder/"Breakers"/"Hidden"/"NoFoam"/"Camera1"/f"Frame{MOTION_START}"/f"Clip{MOTION_COUNT}"


def motion(folder,fallback,distortion,*,desktop=False):
    path = clip_dir(folder)
    log = shot_log(path/"Base.log",1,fallback,distortion,desktop=desktop)
    ledger = list(telemetry(log,"Breakers",("draw","time","parcels","air","litres","error")))
    if len(ledger)!=1 or ledger[0]["draw"] or abs(ledger[0]["time"]-MOTION_START/30)>.001:
        raise ValueError(f"Wrong breaker control at {path}")
    samples = {}
    for period in (EXPOSED,COVERED):
        previous = None
        for i in period:
            file = path/f"Frame{i:04d}.png"
            rects=dict(rock=ROCK,channel=CHANNEL)
            if i in EXPOSED:
                rects["crown"]=CROWN
            else:
                rects["far"]=FAR_WAVE
            areas=regions(file,rects)
            pixels=areas["rock"]
            change = None if previous is None else mean(abs(a-b) for a,b in zip(previous,pixels,strict=True))
            samples[i] = dict(edge=straight_edge(pixels,ROCK[0]), contrast=round(pstdev(pixels),2),change=change,
                              channel=reflection_detail(areas["channel"],CHANNEL[0]))
            if i in EXPOSED:
                samples[i]["crown"]=reflection_detail(areas["crown"],CROWN[0])
            else:
                # The far rock should stay attached to its silhouette.
                # Track dark outliers in the water just beyond it.
                far=areas["far"]
                threshold=median(far)-40
                samples[i]["fragments"]=sum(p<threshold for p in far)
            previous = pixels
    stats = check_motion(samples, not fallback or distortion,desktop=desktop)
    return ledger[0],dict(**stats,frames=samples)


def moving_views(root,portable=False):
    report = {}
    views=[("simplified",root,1,0),("distortion",root/"Distortion",1,1),("full",root/"Deferred",0,0)]
    if portable:
        views.append(("portable",root.parent/"Portable",0,0))
    for name,folder,fallback,bend in views:
        ledger, report[name] = motion(folder,fallback,bend,desktop=name=="portable")
        if report.setdefault("ledger",ledger)!=ledger:
            raise ValueError("Water ledger changed during renderer comparison")
        print(name,{k:v for k,v in report[name].items() if k!="frames"})
    (root/"rock-motion.json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")


def export_comparison(root):
    """Use one video clock for the three paths in compare.html."""
    sources = {"fallback":root, "full":root/"Deferred", "bend":root/"Distortion"}
    crop = "crop=1088:612:604:110"
    ffmpeg = ["ffmpeg","-hide_banner","-v","error","-xerror"]
    with TemporaryDirectory(dir=ROOT) as tmp:
        inputs, filters = [], []
        for i,(name,folder) in enumerate(sources.items()):
            path = clip_dir(folder)
            for frame in range(MOTION_START,MOTION_START+MOTION_COUNT):
                require_native_frame(path/f"Frame{frame:04d}.png")
            file = Path(tmp)/f"mobile-{name}.png"
            subprocess.run(ffmpeg+["-i",path/"Frame0211.png","-vf",crop,"-frames:v","1",file],check=True)
            inputs += ["-threads","2","-framerate","30","-start_number",str(MOTION_START),
                       "-i",path/"Frame%04d.png"]
            filters.append(f"[{i}:v]{crop}[p{i}]")
        filters.append("[p0][p1][p2]hstack=inputs=3:shortest=1,format=yuv420p")
        movie = Path(tmp)/"mobile-pair.mp4"
        subprocess.run(ffmpeg+inputs+["-filter_complex",";".join(filters),"-frames:v",str(MOTION_COUNT),
            "-an","-c:v","libx264","-threads","6","-g","15","-crf","17","-preset","slow",
            "-movflags","+faststart",movie],check=True)
        probe = subprocess.check_output(["ffprobe","-v","error","-select_streams","v:0","-of","json",
            "-show_entries","stream=width,height,avg_frame_rate,nb_frames",movie])
        info = json.loads(probe)["streams"][0]
        if (info["width"],info["height"],info["avg_frame_rate"],int(info["nb_frames"])) != (3264,612,"30/1",MOTION_COUNT):
            raise ValueError("Unexpected mobile comparison dimensions or timing")
        for file in Path(tmp).iterdir():
            file.replace(ROOT.parent/"Docs"/file.name)


def straight_edge(pixels, width):
    """Largest signed two-pixel step sustained along 52 of 64 rows."""
    span = 64
    if width < 3 or len(pixels) % width or len(pixels) < span*width:
        raise ValueError("Invalid submerged edge crop")
    delta = [b-a for a,b in zip(pixels,pixels[2:])]
    peak = 0
    for y in range(0,len(pixels)//width-span+1,8):
        for tilt in range(-32,33,2):
            # Align whole rows once per slope. A narrow crop may have no
            # complete 64-row line at the steepest slopes.
            left, right = max(0,-tilt), width-2-max(0,tilt)
            if left>=right:
                continue
            offsets = [(y+i)*width+round(i*tilt/span) for i in range(span)]
            rows = [delta[j+left:j+right] for j in offsets]
            for column in zip(*rows,strict=True):
                values = sorted(column)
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
    # The fallback sees the captured sky here. The island should darken it
    # only where the full water pass can trace a screen-space reflection.
    sky = mean(control["mirror"])
    gain = mean(full["mirror"])-sky
    if not 150 < sky < 230 or not -65 < gain < -12 or not 14 < reflection["contrast"] < 44 or reflection["residual"] > 8:
        raise ValueError(f"Expected a visible island reflection (sky {sky:.2f}, change {gain:.2f}, {reflection})")
    return dict(**result,sky_luma=round(sky,2),reflection_gain=round(gain,2),reflection=reflection)


def sample(folder, deferred, fallback, distortion=0):
    path = folder/"Breakers"/"Hidden"/"NoFoam"/"Camera1"/"Frame211"/"Base.png"
    log = shot_log(path.with_suffix(".log"),deferred,fallback,distortion)
    ledger = meter(log,False,True,portable=True)
    rectangles = dict(rock=ROCK, mirror=(360,28,1284,220),
                      sand=(352,108,88,768), island=(270,40,1320,163))
    return ledger,regions(path,rectangles)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--motion",action="store_true",help="Compare the exposed and submerged rock over time")
    parser.add_argument("--portable",action="store_true",help="Also check the matching CPU clip on D3D12")
    parser.add_argument("--export",action="store_true",help="Check motion and refresh the mobile comparison under Docs")
    root = ROOT/"Shore"/"MobilePreview"
    args = parser.parse_args()
    if args.motion or args.export:
        moving_views(root,args.portable)
        if args.export:
            export_comparison(root)
        return
    if args.portable:
        parser.error("--portable requires --motion or --export")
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
