"""Measure fixed views and a moving waterline crossing in Tidepool Cove."""
import argparse
import json
from pathlib import Path
import statistics

from check_render import ROOT, luma, patch, read_frame, read_rgb, require_native_frame


def difference(control, treated):
    if len(control) != 320*180*3 or len(treated) != len(control):
        raise ValueError("Expected matched RGB frames")
    return bytes(abs(a-b) for a,b in zip(control, treated))


def compare(control, treated):
    change = difference(control, treated)
    rows = [statistics.mean(patch(change,0,y,320,1)) for y in range(180)]
    return dict(frame=statistics.mean(rows), top=statistics.mean(rows[:85]),
                bottom=statistics.mean(rows[105:]), changed_rows=sum(d>5 for d in rows))


def waterline_row(control, treated):
    """First scanline reaching half the underwater contrast, in a 320 x 180 reduction."""
    change = difference(control, treated)
    rows = [statistics.mean(patch(change,0,y,320,1)) for y in range(180)]
    reference = statistics.mean(rows[125:170])
    if reference < 15 or statistics.mean(rows[:80]) > 1.5:
        raise ValueError("Expected a dry upper view and a visible submerged region")
    return next(i for i,level in enumerate(rows) if level >= reference*.5)


def check_precision(near, far):
    # A level plane with the eye 3.75 mm above it and a two-degree
    # upward pitch places the transition around row 101.
    if not 99 <= near <= 104 or abs(near-far) > 1:
        raise ValueError(f"Waterline at near row {near}, distant row {far}")
    return dict(near=near,far=far,shift_rows=far-near)


def precision(folder):
    def measure(name):
        return waterline_row(read_frame(folder/(name+"-Control.png")),read_frame(folder/(name+".png")))
    return check_precision(measure("Near"),measure("Far"))


def check(views):
    if views[54]["frame"] > 1.5:
        raise ValueError("Visible change above the water")
    line = views[0]
    if line["top"] > 1.5 or line["bottom"] < 12 or not 80 <= line["changed_rows"] <= 90:
        raise ValueError("Waterline moved away from the near-plane intersection")
    if views[-65]["frame"] < 12 or views[-65]["bottom"] < 12:
        raise ValueError("No visible underwater attenuation")


def check_entry(entering):
    # Camera 0, frame 82. The line crosses a dark rock. An abrupt offset
    # used to introduce a second sky strip through the middle of this rock.
    rock = patch(entering,101,73,9,7)
    sky = sum(g > 170 and b > 185 and b > r+21 for r,g,b in zip(rock[::3],rock[1::3],rock[2::3]))
    if sky > 6:
        raise ValueError(f"Sky strip through the waterline rock ({sky} of 63 samples)")
    return sky


def check_window(control,frame,portable=False):
    """Detect a copy of the unrefracted skyline on the underside of the crest."""
    w,h=268,142
    if len(control)!=w*h or len(frame)!=w*h:
        raise ValueError("Expected two matching native rock crops")
    aligned=columns=0
    for x in range(w):
        ref=control[x::w]
        sky=statistics.fmean(ref[:3])
        y=next((j for j,p in enumerate(ref) if sky-p>21),0)
        if not 11<y<h-11:
            continue
        columns+=1
        # Compare the two-pixel step at the dry silhouette with nearby
        # steps above and below it. A reflected sun pattern can have high
        # contrast too, but rarely follows this contour for long.
        pixels=frame[x::w]
        def edge(j):
            return abs(pixels[j+1]-pixels[j-1])
        center=max(edge(j) for j in range(y-2,y+3))
        outside=max(max(edge(y-k),edge(y+k)) for k in range(4,9))
        aligned+=center>outside+12
    if columns<200:
        raise ValueError(f"Missing dry rock control ({columns} columns)")
    if aligned>22:
        raise ValueError(f"Second rock outline under the crest ({aligned}/{columns} columns)")
    # The lower-resolution CPU wave reflects more of the bed here.
    # An opaque crest measures 65 to 96. Clear water over the lens lowers the sky.
    low,high=(74,145) if portable else (120,179)
    level=statistics.fmean(frame)
    contrast=statistics.pstdev(frame)
    if not low<level<high or not 6<contrast<40:
        raise ValueError(f"Missing rock or sky under the crest (level {level:.2f}, contrast {contrast:.2f})")
    return dict(second_edge=aligned,columns=columns,level=round(level,2),contrast=round(contrast,2))


def window_samples(folder,portable):
    def rock(path):
        require_native_frame(path)
        return luma(path,"crop=268:142:484:378",268*142)
    samples={}
    for n in WINDOW_FRAMES:
        file=Path("Samples")/f"Frame{n:04d}.png"
        samples[n]=check_window(rock(folder/"NoView"/file),rock(folder/file),portable)
    return samples


def check_exit(frame):
    # In the sunset ascent the next wave is visible through a thin sheet
    # of air. Sampling it as an opaque bed used to leave a bright stripe.
    band = patch(frame,26,92,124,17)
    green = band[1::3]
    bright = sum(g>140 for g in green)
    if bright > 30:
        raise ValueError(f"Bright seam below the waterline ({bright} of {len(green)} samples)")
    if not (75 < statistics.mean(green) < 125 and statistics.stdev(green)>5 and
            statistics.mean(band[2::3])-statistics.mean(band[::3])>45):
        raise ValueError("Missing contrast or absorption at the rising waterline")
    return bright


def check_ascent(frames):
    """Check the same underwater strip until the moving surface covers it."""
    if set(frames)!=set(ASCENT_FRAMES):
        raise ValueError("Missing waterline ascent frames")

    def exposed(frame):
        # Sunlit sky and its reflection lack the blue cast of this water.
        # Follow a continuous region from above. A bright streak lower in
        # the water must not count as a transition to air.
        for y in range(72,93):
            row = patch(frame,26,y,124,1)
            if sum(b-r<45 for r,b in zip(row[::3],row[2::3]))<100:
                return False
        return True

    above = [n for n in ASCENT_FRAMES if exposed(frames[n])]
    if not above or len(above)>len(ASCENT_FRAMES)-2 or above!=list(range(above[0],ASCENT_FRAMES.stop)):
        raise ValueError(f"Expected one sunset waterline crossing ({above})")
    return {n:check_exit(frames[n]) for n in range(above[0]-2,above[0])}


def check_reflection(control, reflected):
    # Frame 82 looks up through the interface. Check the reflection under
    # the crest and the unobstructed sky, which should stay unchanged.
    delta = difference(control,reflected)
    wet = statistics.mean(patch(delta,176,90,88,30))
    sky = statistics.mean(patch(delta,4,3,69,35))
    if wet < 2:
        raise ValueError(f"Missing bed reflection ({wet:.2f})")
    if sky > 1.5:
        raise ValueError(f"Bed reflection changed the sky ({sky:.2f})")
    return dict(reflection=wet,sky=sky)


def detail_region(height):
    # Match the angles of the reference crop without resampling the pixels.
    x,y = 1054,42
    w,h = DETAIL_SIZE
    def pixel(i):
        return round(i*height/1080)
    return pixel(x),pixel(y),pixel(x+w)-pixel(x),pixel(y+h)-pixel(y)


def check_reflected_detail(green,portable,height=1080,*,earlier=False):
    """Daylight dive, looking up at a reflection of the bottom on the right."""
    _,_,width,rows = detail_region(height)
    if len(green)!=width*rows:
        raise ValueError("Expected a native crop of the reflected bottom")
    # A sharp jump between neighboring rows covered long stretches of this
    # wave. Normalize by contrast since mobile HDR gives a brighter image.
    level = statistics.fmean(green)
    contrast = statistics.pstdev(green)
    if not 72<level<128 or not 7<contrast<32:
        raise ValueError(f"Missing reflected detail (level {level:.2f}, contrast {contrast:.2f})")
    energy = hard = 0
    for a,b in zip(green,green[width:]):
        step = a-b
        energy += step*step
        hard += abs(step)>=14
    # Average the total step energy per column. Use the same angular
    # interval at every resolution (360 row pairs at 1080p) so extra
    # samples of a smooth region cannot dilute a sharp edge.
    ratio = (energy/(width*(DETAIL_SIZE[1]-1)))**.5/contrast
    limit = .32 if portable else .46
    if earlier:
        if ratio<limit:
            raise ValueError(f"Expected sharp steps in the original reflection (step ratio {ratio:.3f})")
    elif not .10<ratio<limit:
        raise ValueError(f"Reflected bottom looks flat or jagged (step ratio {ratio:.3f})")
    return dict(level=round(level,2),contrast=round(contrast,2),step_ratio=round(ratio,3),hard_steps=hard)


def check_reflected_motion(frames,portable,height=1080):
    if set(frames)!=set(DETAIL_FRAMES):
        raise ValueError("Missing underwater reflection frames")
    samples = {}
    previous = None
    for n in DETAIL_FRAMES:
        frame = frames[n]
        try:
            samples[n] = check_reflected_detail(frame,portable,height)
        except ValueError as error:
            raise ValueError(f"Frame {n} failed ({error})") from error
        if previous is not None:
            change = statistics.fmean(abs(a-b) for a,b in zip(previous,frame))
            if not 2<change<36:
                raise ValueError(f"Frozen reflection or sudden change at frame {n} ({change:.2f})")
            samples[n]["change"] = round(change,2)
        previous = frame
    return samples


def reflected_motion(folder,portable,height=1080):
    x,y,w,h = detail_region(height)
    crop = f"crop={w}:{h}:{x}:{y}"
    frames = {n:read_rgb(folder/f"Frame{n:04d}.png",crop,w*h,height=height)[1::3] for n in DETAIL_FRAMES}
    return check_reflected_motion(frames,portable,height)


def reflection_page(folder):
    frame = "Samples/Frame0082"
    modes = {"NoBed/"+frame:"Ambient only"}
    for path,name in (("NoView/","Underwater optics off"),("../Projected/Dive/","Projected sunlight")):
        if (folder/(path+frame+".png")).is_file():
            modes[path+frame] = name
    config = dict(title="Under the surface",file=frame,label="Seabed reflection",modes=modes,
                  description="Look just below the crest on the right. An estimated sand reflection "
                              "fills the part of the bottom outside the camera view.")
    template = Path(__file__).with_name("compare.html").read_text(encoding="utf-8")
    (folder/"compare.html").write_text(template.replace("__CONFIG__",json.dumps(config)),encoding="utf-8")


def check_reel(bottom, surfacing, submerged):
    # The final sunset dive once let a bright cyan patch of distant sky
    # through at the grid boundary. Measure its extent in a downscaled frame.
    rgb = zip(submerged[::3],submerged[1::3],submerged[2::3])
    leaks = sum(g>215 and g>r+60 and b>110 and g>b for r,g,b in rgb)
    sand = patch(bottom,8,138,304,40)
    front = patch(surfacing,8,70,304,40)
    sand_contrast = statistics.stdev(sand[1::3])
    wave_contrast = statistics.stdev(front[1::3])
    if leaks > 25:
        raise ValueError(f"Excessive sky leakage at the sea boundary ({leaks} samples)")
    if sand_contrast < 9 or wave_contrast < 30:
        raise ValueError("Lost seabed detail or broken sunset crest")
    return dict(leak_samples=leaks, sand_contrast=sand_contrast, wave_contrast=wave_contrast)


# The simplified mobile pass can blend a second, distant crest over the
# foreground. A thin bright line survives along the distant silhouette.
# Inspect the native image, since the 320 px film checks lose that line.
CREST_ROWS = {298:577, 306:603}
PORTABLE_EXIT = {418:(73,85),419:(108,121),420:(141,158)}
WINDOW_FRAMES = (95,97,99,100,103,105)
ASCENT_FRAMES = range(417,423)
# On the portable grid the eye starts to surface at frame 153.
DETAIL_SIZE = (516,361)
DETAIL_FRAMES = range(147,153)
COMMON_FRAMES = (82,*WINDOW_FRAMES,*DETAIL_FRAMES,306,345)
DIVE_FRAMES = (*COMMON_FRAMES,*ASCENT_FRAMES)

# In these four crops, the red channel distinguishes reflected sand above
# the wet edge from the blue-green view of the deeper water below. The
# center follows the edge from a dense triangle walk on the same CPU grid.
ENTRY_EDGE = {85:(1308,684), 86:(1176,673), 87:(948,659), 88:(978,645)}
EDGE_WIDTH, EDGE_HEIGHT = 120, 48
PORTABLE_FRAMES = tuple(sorted(set(COMMON_FRAMES).union(CREST_ROWS,PORTABLE_EXIT,ENTRY_EDGE)))


def check_entry_edge(red, frame, *, earlier=False):
    if len(red)!=EDGE_WIDTH*EDGE_HEIGHT or frame not in ENTRY_EDGE:
        raise ValueError("Expected a native view of the moving reflection")
    top = statistics.fmean(red[:10*EDGE_WIDTH])
    bottom = statistics.fmean(red[-10*EDGE_WIDTH:])
    if not 17<top<95 or bottom>6:
        raise ValueError(f"Missing sand reflection or deep water at frame {frame} ({top:.1f}, {bottom:.1f})")

    def last_warm(column):
        return next((y for y in reversed(range(EDGE_HEIGHT)) if red[column+EDGE_WIDTH*y]>14), -1)

    shift = statistics.median(last_warm(x) for x in range(EDGE_WIDTH))-EDGE_HEIGHT//2
    if earlier:
        if shift>=-6:
            raise ValueError(f"Missing early cutoff in the original at frame {frame} ({shift} rows)")
    elif abs(shift)>6:
        raise ValueError(f"Broken reflection under the crest at frame {frame} (edge shifted {shift} rows)")
    return shift


def entry_edge(path, frame, *, cropped=False, earlier=False):
    x,y = ENTRY_EDGE[frame]
    if cropped:
        # The preview pair preserves the 1024 x 576 area at (436,372).
        x,y = x-436,y-372
    crop = f"crop={EDGE_WIDTH}:{EDGE_HEIGHT}:{x-EDGE_WIDTH//2}:{y-EDGE_HEIGHT//2}"
    red = read_rgb(path,crop,EDGE_WIDTH*EDGE_HEIGHT,height=576 if cropped else 1080)[::3]
    return check_entry_edge(red,frame,earlier=earlier)


def check_grazing(pixels):
    """Count thin reflected bands at the lower edge of the wave on entry."""
    w,h = 930,96
    if len(pixels)!=w*h:
        raise ValueError("Expected a native underside crop")
    step = 5*w
    # The boundary between water and bed can have high contrast. A
    # single step is fine. A bright line falls away on both sides.
    def spike(i):
        return pixels[i] > max(pixels[i-step],pixels[i+step])+24
    spikes = sum(any(spike(x+y*w) for y in range(5,h-5)) for x in range(w))
    if spikes > 200:
        raise ValueError(f"Bright band in grazing reflection ({spikes}/{w} columns)")
    return spikes


def check_crest(pixels):
    w,h = 770,84
    if len(pixels)!=w*h:
        raise ValueError("Expected a native crest crop")
    spikes = 0
    for x in range(w):
        y = 11+round(.078*x)
        # A narrow peak must be brighter than both sides. Count a
        # column only once, including the temporal filter's fringe.
        offsets = (x+(y+d)*w for d in range(-4,5))
        spikes += any(pixels[i]>max(pixels[i-4*w],pixels[i+4*w])+25 for i in offsets)
    if spikes > 100:
        raise ValueError(f"Distant wave over near crest ({spikes}/{w} columns)")
    return spikes


def crest_frame(file,row):
    require_native_frame(file)
    return check_crest(luma(file,f"crop=770:84:1140:{row-11}",770*84))


def check_portable_exit(frame, number):
    # The CPU crest passes the eye earlier than on the resident grid.
    # Follow the top of the connected blue region from the bottom up.
    first = 180
    for y in reversed(range(70,180)):
        band = patch(frame,12,y,138,1)
        if sum(b>r+50 for r,b in zip(band[::3],band[2::3])) < 118:
            break
        first = y
    lo,hi = PORTABLE_EXIT[number]
    if not lo<=first<=hi:
        raise ValueError(f"Waterline at row {first} on portable frame {number}")
    green = patch(frame,12,162,138,16)[1::3]
    if not 55<statistics.mean(green)<125 or statistics.stdev(green)<3 or max(green)>152:
        raise ValueError("Missing absorption or bright seam under the portable wave")
    return first


def film_checks(frames,portable):
    def file(n):
        return frames/f"Frame{n:04d}.png"
    result = check_reel(*(read_frame(file(f)) for f in (150,306,345)))
    result["sky_in_rock"] = check_entry(read_frame(file(82)))
    result["reflected_detail"] = reflected_motion(frames,portable)
    if portable:
        require_native_frame(file(82))
        result["grazing_spikes"] = check_grazing(luma(file(82),"crop=930:96:945:718",930*96))
        result["entry_edge_shift"] = {f:entry_edge(file(f),f) for f in ENTRY_EDGE}
        result["crest_spikes"] = {f:crest_frame(file(f),row) for f,row in CREST_ROWS.items()}
        result["exit_rows"] = {f:check_portable_exit(read_frame(file(f)),f) for f in PORTABLE_EXIT}
    else:
        result["exit_seam"] = check_ascent({f:read_frame(file(f)) for f in ASCENT_FRAMES})
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--precision",action="store_true")
    mode.add_argument("--reel",action="store_true")
    mode.add_argument("--samples",action="store_true",help="Check selected gallery frames under Samples/")
    mode.add_argument("--reflection",action="store_true")
    mode.add_argument("--detail",action="store_true",help="Check the reflected bottom in Samples/ frames 147 through 152")
    parser.add_argument("--portable",action="store_true")
    parser.add_argument("--height",type=int,choices=(720,1080,1440,2160),default=1080,help="Output height for --detail")
    parser.add_argument("--folder",type=Path,help="Directory with the selected waterline controls")
    args = parser.parse_args()
    dive = ROOT / "Shore" / "Dive"
    if args.portable and not args.folder:
        parser.error("--portable requires a --folder for the selected renderer")
    if args.height!=1080 and not args.detail:
        parser.error("--height requires --detail")
    if args.precision:
        folder = args.folder or dive / "Off" / "Precision"
        result = precision(folder)
        (folder/"precision.json").write_text(json.dumps(result,indent=2)+"\n",encoding="utf-8")
        print("Waterline precision passed",result)
        return
    if args.detail:
        size = f"{args.height}p" if args.height!=1080 else ""
        folder = (args.folder or dive)/size/"Samples"
        result = reflected_motion(folder,args.portable,args.height)
        (folder/"detail.json").write_text(json.dumps(result,indent=2)+"\n",encoding="utf-8")
        print("Reflected bottom passed", {n:s["step_ratio"] for n,s in result.items()})
        return
    if args.reflection:
        dive = args.folder or dive
        frame = Path("Samples/Frame0082.png")
        result = check_reflection(read_frame(dive/"NoBed"/frame),read_frame(dive/frame))
        (dive/"bed.json").write_text(json.dumps(result,indent=2)+"\n",encoding="utf-8")
        reflection_page(dive)
        print("Bed reflection passed",result)
        return
    if args.reel or args.samples:
        dive = args.folder or dive
        frames = dive/"Samples" if args.samples else ROOT.parent/"Saved"/"DiveFilm"
        result = film_checks(frames,args.portable)
        if args.samples:
            result["window"]=window_samples(dive,args.portable)
        (dive/"motion.json").write_text(json.dumps(result,indent=2)+"\n",encoding="utf-8")
        print("Waterline film passed",result)
        return
    folder = args.folder or dive / "Off"
    views = {z: compare(read_frame(folder/f"Eye{z}-Control.png"), read_frame(folder/f"Eye{z}.png"))
             for z in (54,0,-65)}
    if args.portable:
        check(views)
        bed = compare(read_frame(folder/"Eye-65-NoBed.png"),read_frame(folder/"Eye-65.png"))
        if bed["top"] < .05 or bed["bottom"] > 1:
            raise ValueError(f"Expected a reflection on the underside only {bed}")
        views["bed"] = bed
        (folder/"waterline.json").write_text(json.dumps(views,indent=2)+"\n",encoding="utf-8")
        print("Portable underwater controls passed", views)
        return
    views["caustics"] = compare(read_frame(folder/"Eye-65.png"), read_frame(folder/"Eye-65-Caustics.png"))
    (folder/"waterline.json").write_text(json.dumps(views,indent=2)+"\n",encoding="utf-8")
    check(views)
    light = views["caustics"]
    if light["bottom"] < max(.5, light["top"]*1.5):
        raise ValueError(f"Missing localized caustics response {light}")
    print("Underwater controls passed", views)


if __name__ == "__main__":
    main()
