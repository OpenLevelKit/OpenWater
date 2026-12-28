"""Measure repeated ripple contrast in waterline, creek and sunset frames."""
import argparse
import json
import math
from operator import mul
from pathlib import Path
import statistics
import struct
import subprocess

from check_render import (ROOT, check_glints, check_stone, creek_sample, edge_peak, glint_axes, highlight_sample,
                          luma, motion_frames, patch, png_size, read_frame, read_rgb, reflection_detail, require_native_frame)

# Three adjacent patches of the reflection in each native 1920 x 1080 frame.
WIDTH, HEIGHT = 256, 192
OPENING_FRAMES = range(30)
DESCENT_FRAMES = range(OPENING_FRAMES.stop,86)
CROSSING_FRAMES = range(334,403)
CREEK_FRAMES = range(120)
INLET_FRAMES = range(120)
GLARE_FRAMES = range(166,196)
LAUNCH_FRAMES = range(90,210)
CREST_FRAMES = range(248,277)
FACE_FRAMES = range(248,270)
SUNSET_FRAMES = (459, 464, 469, 474, 479)
EDGE_SPAN, EDGE_MINIMUM = 14, 13
RIM_REGION = (92, 743, 368, 300)
RIM_LIMIT = 115


def filtered_rows(image, x, y, width, height, fine, coarse, border=0, *, native_height=1080):
    """Remove broad lighting gradients and pixel shimmer before comparing shifts."""
    require_native_frame(image,height=native_height)
    graph = (f"crop={width+2*border}:{height+2*border}:{x-border}:{y-border},split[a][b];"
             f"[a]gblur=sigma={fine}:steps=3[fine];[b]gblur=sigma={coarse}:steps=3[coarse];"
             "[fine][coarse]blend=all_expr='128+A-B'")
    if border:
        graph += f",crop={width}:{height}:{border}:{border}"
    pixels = luma(image, graph, width*height)
    return [pixels[i:i+width] for i in range(0,len(pixels),width)]


def repetition(rows, points, offsets, reference=None):
    """Compare a patch with neighboring samples in the same frame or an adjacent one."""
    if reference is None:
        reference = rows
    base = [rows[y][x]-128 for x,y in points]
    energy = sum(map(mul,base,base))
    peaks = [0.,0.]
    if energy:
        for dx,dy in offsets:
            other = [reference[y+dy][x+dx]-128 for x,y in points]
            power = sum(map(mul,other,other))
            if power:
                correlation = sum(map(mul,base,other))/math.sqrt(power*energy)
                side = int(dx>0)
                peaks[side] = max(peaks[side],correlation)
    return round(math.sqrt(energy/len(base)),3), peaks


def measure(rows, x):
    # Small offsets measure the width of a single ripple.
    points = [(u,v) for v in range(36, HEIGHT-36, 3) for u in range(x+48, x+WIDTH-48, 3)]
    offsets = ((dx,dy) for dy in range(0,37,4) for dx in range(-48,49,4) if dx*dx+dy*dy>16**2)
    rms,peaks = repetition(rows,points,offsets)
    return dict(rms=rms, peak=round(max(peaks),3))


def crest_stats(rows):
    # Follow both diagonals of the diamonds behind the rising breaker.
    # At this angle the pattern is compressed vertically by roughly half.
    points = [(x,y) for y in range(62,116,3) for x in range(125,395,4)]
    offsets = ((dx,dy) for dy in range(6,35,2) for dx in range(-84,85,4)
               if abs(dx)>=28 and dx*dx+4*dy*dy>33**2)
    rms,peaks = repetition(rows,points,offsets)
    return dict(contrast=rms, peak=round(max(peaks),4), crossed=round(min(peaks),4))


def measure_crest(image, *, inlet=False):
    x,y = (994,157) if inlet else (1240,378)
    return crest_stats(filtered_rows(image,x,y,562,186,2.55,12.5))


def check_reflected_crest(frames, *, inlet=False):
    expected = INLET_FRAMES if inlet else CREST_FRAMES
    region = "inlet" if inlet else "breaker"
    # Offshore daylight is less contrasty than the low sun reflected on
    # the breaker. Keep the same limits for repeated shapes in both views.
    low, mean, motion = (4,5,.02) if inlet else (5,8,.04)
    if set(frames)!=set(expected):
        raise ValueError(f"Expected consecutive {region} frames")
    for n,s in frames.items():
        if not low<=s["contrast"]<=18:
            raise ValueError(f"Check wind detail on the {region} in frame {n} ({s})")
        if s["peak"]>.64 or s["crossed"]>.53:
            raise ValueError(f"Repeated highlights on the {region} in frame {n} ({s})")
    means = {k:round(statistics.fmean(s[k] for s in frames.values()),4) for k in ("peak","crossed","contrast")}
    if means["peak"]>.5 or means["crossed"]>.38:
        raise ValueError(f"Repeated highlights across the {region} ({means})")
    contrast = [frames[n]["contrast"] for n in expected]
    change = statistics.median(abs(a-b) for a,b in zip(contrast,contrast[1:]))
    if means["contrast"]<mean or change<motion:
        raise ValueError(f"Missing or static wind waves on the {region}")
    return dict(**means,median_contrast_change=round(change,3),frames=frames)


def face_bands(rows, frame, previous=None):
    if frame not in FACE_FRAMES:
        raise ValueError(f"Wave face is outside the measured strip at frame {frame}")
    # Follow the wave continuously, including the change of foam phase
    # between steep fronts. The lip drops about 19 px every 100 columns.
    points = []
    for x in range(20,640,3):
        y = round(104 + .192*(x-216) + 6.42*(frame-FACE_FRAMES.start))
        points.extend((x,y+t) for t in range(-33,13,3))
    offsets = range(-8,9,2)
    contrast, down = repetition(rows,points,((dx,8) for dx in offsets))
    _, across = repetition(rows,points,((8,dy) for dy in offsets))
    sample = dict(contrast=contrast, down=round(max(down),4), across=round(max(across),4))
    if previous is not None:
        # A patch of foam can travel several pixels between exposures.
        shifts = ((x,y) for x in range(-18,19,3) for y in range(-18,19,3))
        _, motion = repetition(rows,points[::5],shifts,previous)
        sample["tracking"] = round(max(motion),4)
    return sample


def face_rows(image, *, cropped=False):
    # The gallery preserves native pixels starting at (896,504).
    x,y = (1180-896,690-504) if cropped else (1180,690)
    return filtered_rows(image,x,y,660,354,1.35,7.,border=12,native_height=576 if cropped else 1080)


def check_face(sample, name, *, traced=False):
    low, high = (7,24) if traced else (3.5,14)
    if not low < sample["contrast"] < high:
        raise ValueError(f"Check foam detail on the wave face in {name} ({sample})")
    if max(sample["down"],sample["across"]) > .25:
        raise ValueError(f"Stretched foam on the wave face in {name} ({sample})")
    return sample


def check_faces(frames):
    if set(frames)!=set(FACE_FRAMES):
        raise ValueError("Expected an unbroken sequence across the wave face")
    tracked = []
    for n,sample in frames.items():
        check_face(sample,n)
        if n-1 in frames:
            if not 0 <= sample.get("tracking",-1) < .98:
                raise ValueError(f"Check missing or frozen foam in frame {n}")
            tracked.append(sample["tracking"])
    alignment = statistics.fmean(max(s["down"],s["across"]) for s in frames.values())
    contrast = statistics.fmean(s["contrast"] for s in frames.values())
    tracking = statistics.fmean(tracked)
    if alignment > .16 or contrast < 5.5 or not .27 < tracking < .9:
        raise ValueError(f"Check moving foam bands ({alignment=:.3f}, {contrast=:.3f}, {tracking=:.3f})")
    return dict(alignment=round(alignment,4),contrast=round(contrast,3),tracking=round(tracking,4),frames=frames)


def measure_faces(folder):
    samples, previous = {}, None
    for n in FACE_FRAMES:
        rows = face_rows(folder/f"Frame{n:04d}.png")
        samples[n] = face_bands(rows,n,previous)
        previous = rows
    return check_faces(samples)


def check(patches, *, low=1.95, high=6, limit=.38):
    contrast = statistics.mean(p["rms"] for p in patches)
    peak = statistics.mean(p["peak"] for p in patches)
    if not low <= contrast <= high:
        raise ValueError(f"Unexpected ripple contrast ({contrast:.3f})")
    if peak > limit:
        raise ValueError(f"Repeated ripple pattern ({peak:.3f})")
    return dict(contrast=round(contrast,3), correlation=round(peak,3))


def sample(image, x, y):
    rows = filtered_rows(image,x,y,WIDTH*3,HEIGHT,1.35,5.25,border=16)
    return [measure(rows,u) for u in (0, WIDTH, WIDTH*2)]


def check_bank(pixels, width):
    """Reject both speckles and a missing reflection at the far bank."""
    stats = reflection_detail(pixels,width)
    if not 1.2 <= stats["residual"] <= 4.2 or stats["contrast"] < 8.5 or statistics.mean(pixels) < 55:
        raise ValueError(f"Missing or noisy far-bank reflection ({stats})")
    return stats


def rim_sample(pixels):
    """At each column count rows with the same abrupt step into brighter water."""
    x, _, w, h = RIM_REGION
    if len(pixels)!=w*h:
        raise ValueError("Expected the native submerged rock patch")
    peak, column = edge_peak(pixels, w, EDGE_SPAN, EDGE_MINIMUM, vertical=True)
    return dict(rows=peak, column=x+column, contrast=round(statistics.pstdev(pixels),2))


SHELF_SIZE = 201, 128
SHELF_LIMIT = 100


def shelf_sample(pixels):
    """Follow the line where a steep sand bank hid the far bed at the north point."""
    width,height = SHELF_SIZE
    if len(pixels)!=width*height*3:
        raise ValueError("Expected the RGB normal patch at the north point")
    green = pixels[1::3]
    # WorldNormal encodes +Y in green. A distant slope can disappear into a
    # nearer one over just a few pixels. Search above and below the old line.
    centres = [round(29+.33*x)*width+x for x in range(width)]

    def columns(dy):
        return sum(green[i+(dy+4)*width]-green[i+(dy-4)*width]>24 for i in centres)

    return dict(columns=max(map(columns,range(-25,26))),
                blue=round(statistics.fmean(pixels[2::3]),1),
                contrast=round(statistics.pstdev(green),1))


def check_shelf(sample, frame):
    if sample["blue"]<215 or sample["contrast"]<4:
        raise ValueError(f"Expected upward-facing sand in WorldNormal at frame {frame} ({sample})")
    if sample["columns"]>SHELF_LIMIT:
        raise ValueError(f"Steep sand ridge at frame {frame} ({sample})")
    return sample


def shelf_frame(image, *, cropped=False):
    w,h = SHELF_SIZE
    # The north point stills preserve the native pixels starting at (896,492).
    x,y = (1630-896,936-492) if cropped else (1630,936)
    return shelf_sample(read_rgb(image,f"crop={w}:{h}:{x}:{y}",w*h,height=576 if cropped else 1080))


def inspect_region(image, region):
    """Localize edges in an arbitrary PNG. Only calibrated WaterLab cameras have pass/fail limits."""
    width, height = png_size(image)
    x, y, w, h = region
    if min(w,h) <= EDGE_SPAN or min(x,y) < 0 or x+w > width or y+h > height:
        raise ValueError(f"Region must fit the {width} x {height} PNG and exceed {EDGE_SPAN} pixels on each axis")
    # Decode once. Count edges at native contrast and smooth pixel noise for the highlight measurement.
    graph = (f"crop={w}:{h}:{x}:{y},split[raw][fine];"
             "[fine]gblur=sigma=1.7:steps=3[soft];[raw][soft]vstack")
    planes = luma(image.resolve(), graph, 2*w*h)
    raw, soft = planes[:w*h], planes[w*h:]

    def edge(vertical, falling):
        count, at = edge_peak(raw, w, EDGE_SPAN, EDGE_MINIMUM, vertical=vertical, falling=falling)
        if vertical:
            return dict(rows=count, column=x+at if count else None)
        return dict(columns=count, row=y+at if count else None)

    return dict(size=[width,height], region=region, span=EDGE_SPAN, minimum=EDGE_MINIMUM,
                brighter_right=edge(True,False), darker_right=edge(True,True),
                brighter_down=edge(False,False), darker_down=edge(False,True),
                highlights=glint_axes(soft,w))


def rim_frame(path, height=1080):
    require_native_frame(path,height=height)
    # Measure the same angles and contrast at each output size. Validate
    # the native frame before mapping it to the reference pixel grid.
    scale = "" if height==1080 else "scale=1920:1080:flags=area,"
    w,h = 860,552
    area = luma(path,scale+f"crop={w}:{h}:0:504",w*h)
    def rect(x,y,width,height):
        return b"".join(area[j*w+x:j*w+x+width] for j in range(y-504,y-504+height))
    result = rim_sample(rect(*RIM_REGION))
    rock = rect(36,534,127,42)
    sky = rect(384,574,232,110)
    sand = rect(492,761,348,245)
    result.update(face=round(statistics.pstdev(rock),2),
                  reflection=round(statistics.fmean(sky)-statistics.fmean(rock),2),
                  sand=round(statistics.pstdev(sand),2))
    return result


def check_rim(sample, name, *, mobile=False, opening=False, covered=False):
    # A mobile sky capture fills in the shadow and reflects the front of the island.
    rows,contrast,light = (90,5.5,3) if mobile else (RIM_LIMIT,10,18)
    # At frame 82 the next wave fills the crop and hides the lit rock.
    if covered:
        contrast = 6
    if sample["rows"]>rows:
        raise ValueError(f"Straight submerged ledge in frame {name} ({sample})")
    if not contrast<sample["contrast"]<32:
        raise ValueError(f"Unexpected ledge contrast in frame {name} ({sample})")
    if opening and not (sample["face"]>10 and sample["reflection"]>light and 3<sample["sand"]<18):
        raise ValueError(f"Check exposed rock, shadow and sand in frame {name} ({sample})")
    return sample


def check_vertical_edge(frames, *, mobile=False, opening=False):
    average = 60 if mobile else 82
    for n,sample in frames.items():
        check_rim(sample,n,mobile=mobile,opening=opening,covered=n==82 and "trough" in sample)
    mean = statistics.fmean(sample["rows"] for sample in frames.values())
    if mean>average:
        raise ValueError(f"Persistent vertical edge under the rock ({mean:.1f} rows)")
    return dict(mean_rows=round(mean,2),worst_rows=max(s["rows"] for s in frames.values()),frames=frames)


def check_opening(frames, *, mobile=False):
    if set(frames)!=set(OPENING_FRAMES):
        raise ValueError("Expected the first second of the dive")
    out = check_vertical_edge(frames,mobile=mobile,opening=True)
    reflection = statistics.fmean(s["reflection"] for s in frames.values())
    if mobile and reflection<12:
        raise ValueError(f"Check the reflected sky across the opening ({reflection:.1f} levels)")
    if max(s["sand"] for s in frames.values())-min(s["sand"] for s in frames.values())<1:
        raise ValueError("Check for a frozen wave over the sand")
    return dict(**out,mean_reflection=round(reflection,2))


# At first contact, scan down from the moving crest toward the bed.
# A missed intersection left a sharp drop above a flat, dark stripe.
def trough_sample(green, width):
    if width < 1 or len(green)%width or len(green)<23*width:
        raise ValueError("Expected a rectangular view of the underside of the wave")
    # Haze and exposure scale the whole patch. Compare at a mean level of 108.
    level = statistics.fmean(green)
    scale = 108/max(level,1)
    green = [v*scale for v in green]
    columns = run = 0
    last = (-99,0)
    for x in range(width):
        samples = green[x::width]
        for y in range(6,len(samples)-16):
            v = samples[y]
            if v>90:
                continue
            above = sum(samples[y-6:y-3])
            if above<=3*(v+16):
                continue
            band = samples[y:y+17]
            high = max(band)
            if high<=90 and high-min(band)<=5 and above>3*(high+16):
                # Bridge glints and short breaks in the strip. The dark lobes of
                # separate ripples are narrow and sit at different heights.
                gap = x-last[0]
                run = run+1 if gap<=10 and abs(y-last[1])<=8+gap//4 else 1
                last = x,y
                columns += run if run==32 else run>32
                break
    return dict(columns=columns, level=round(level,2),
                contrast=round(statistics.pstdev(green),2))


def check_trough(sample, frame):
    if not 85<sample["level"]<126 or not 12<sample["contrast"]<36:
        raise ValueError(f"Missing detail under the crest at frame {frame} ({sample})")
    if sample["columns"]>64:
        raise ValueError(f"Dark strip under the wave at frame {frame} ({sample})")
    return sample


def trough_frame(path, *, cropped=False):
    # The close-up in the source archive starts at (410,504).
    x, y = (0,168) if cropped else (410,672)
    green = read_rgb(path,f"crop=1024:396:{x}:{y}",1024*396,height=576 if cropped else 1080)[1::3]
    return trough_sample(green,1024)


def check_skyline(pixels):
    """Catch a narrow second horizon across the sand at frame 84."""
    w, h = 394, 60
    if len(pixels)!=w*h:
        raise ValueError("Expected the skyline above the crest")
    step = 6*w
    def spike(i):
        a,b = pixels[i-step],pixels[i+step]
        return pixels[i]>max(a,b)+22 or pixels[i]<min(a,b)-22
    columns = sum(any(spike(y*w+x) for y in range(6,h-6)) for x in range(w))
    if columns>40:
        raise ValueError(f"Second horizon above the wave ({columns}/{w} columns)")
    return columns


def descent(folder):
    # The camera leaves the exposed face of the rock but the shadow
    # crosses the same region as the eye drops into the next wave.
    frames = {}
    x, y, w, h = RIM_REGION
    for n in DESCENT_FRAMES:
        path = folder/f"Frame{n:04d}.png"
        require_native_frame(path)
        frames[n] = rim_sample(luma(path,f"crop={w}:{h}:{x}:{y}",w*h))
        if 82<=n<=85:
            frames[n]["trough"] = check_trough(trough_frame(path),n)
        if n==84:
            frames[n]["skyline"] = check_skyline(luma(path,"crop=394:60:40:505",394*60))
    return check_vertical_edge(frames)


def check_ledge(sand, shelf, face):
    """Keep lit channels, a visible shadow and the stone casting it."""
    base = statistics.median(sand)
    # Estimate coverage smoothly across four luma levels to reduce
    # sensitivity to 8-bit rounding and view history near the cutoff.
    # Light scales the sand and its shadow together, so the cutoff does too.
    dark = statistics.fmean(min(1, max(0, (base*(1-17/105)-v)*.25)) for v in shelf)
    drop = base-statistics.fmean(face)
    contrast = statistics.pstdev(shelf)
    if not 82 < base < 128 or not .18 < dark < .49 or contrast < 7 or drop < 24:
        raise ValueError(f"Expected a broken ledge shadow and visible rock ({dark:.3f}, {drop:.1f}, {contrast:.1f})")
    return dict(dark_fraction=round(dark,3), face_drop=round(drop,1), shelf_contrast=round(contrast,2))


def ledge(image):
    require_native_frame(image)
    return check_ledge(luma(image,"crop=452:226:342:840",452*226),
                       luma(image,"crop=920:226:850:840",920*226),
                       luma(image,"crop=80:40:1270:534",80*40))


def check_seabed(pixels, width):
    """Compare vertical and horizontal texture changes next to the lower edge."""
    step = 5
    if width <= step or len(pixels) < (step+1)*width or len(pixels)%width:
        raise ValueError("Invalid seabed region")
    points = [i for i in range(len(pixels)-step*width) if i%width < width-step]
    dx,dy = (statistics.pstdev(pixels[i+d]-pixels[i] for i in points) for d in (step,step*width))
    ratio = dy/max(.001,dx)
    contrast = statistics.pstdev(pixels)
    if not .80 <= ratio <= 1.65 or not 2.4 <= contrast <= 5.5:
        raise ValueError(f"Stretched or missing seabed (gradient ratio {ratio:.3f}, contrast {contrast:.2f})")
    return dict(gradient_ratio=round(ratio,3), contrast=round(contrast,3))


def series(frames, indices, title, *, mean_limit, **thresholds):
    if set(frames) != set(indices):
        raise ValueError(f"Missing or unexpected {title} frames")
    result = {}
    for frame in indices:
        patches = frames[frame]
        try:
            result[frame] = dict(patches=patches, **check(patches, **thresholds))
        except ValueError as error:
            raise ValueError(f"Frame {frame}: {error}") from error
    peak = statistics.mean(s["correlation"] for s in result.values())
    if peak > mean_limit:
        raise ValueError(f"Repeated pattern across {title} frames ({peak:.3f})")
    return dict(correlation=round(peak,3), frames=result)


def check_sunset(frames):
    # Sunlight passes through the patches on the final frames.
    return series(frames, SUNSET_FRAMES, "sunset", low=3.5, high=32, limit=.44, mean_limit=.31)


def check_crossing(frames):
    # The wave briefly submerges the lower part of the frame. Low contrast
    # is normal for a few samples, but the whole sequence must retain detail.
    out = series(frames, CROSSING_FRAMES, "waterline", low=1.2, high=7, mean_limit=.23)
    contrast = [f["contrast"] for f in out["frames"].values()]
    if statistics.mean(contrast)<2.3:
        raise ValueError("Missing ripple contrast across the waterline")
    delta = statistics.median(abs(a-b) for a,b in zip(contrast,contrast[1:]))
    if delta<.025:
        raise ValueError("Check for frozen waterline frames")
    out.update(contrast=round(statistics.mean(contrast),3), median_contrast_change=round(delta,3))
    return out


def reef_edge(frame):
    """Locate the blue lower edge of the small stone against the greener sand."""
    # The test image has been area filtered from 1920 x 1080 to 320 x 180.
    values = []
    for y in range(108, 146):
        row = patch(frame, 109, y, 12, 1)
        values.append(statistics.mean(b-g for _,g,b in struct.iter_unpack("BBB",row)))
    edges = [i for i in range(3,len(values)-2)
             if min(values[i-3:i]) >= 8 and max(values[i:i+3]) < 8]
    if not edges:
        raise ValueError("Cannot find the submerged stone")
    return 108+edges[-1]


def check_scale(half, full):
    a, b = reef_edge(half), reef_edge(full)
    if abs(a-b) > 1 or not all(127 <= row <= 133 for row in (a,b)):
        raise ValueError(f"Refraction moved the submerged stone to rows {a} and {b}")
    return dict(half=a, full=b, row_pixels=6)


def check_glare(frames, *, resident=False):
    """Include the hull crossing the reflection in the longer resident shot."""
    expected=LAUNCH_FRAMES if resident else GLARE_FRAMES
    if set(frames)!=set(expected):
        raise ValueError(f"Expected Survey highlights for frames {expected.start} through {expected[-1]}")
    for n,sample in frames.items():
        check_glints(sample,n)
    def check_window(window, max_change):
        axes=statistics.fmean(frames[n]["axes"] for n in window)
        changes=[frames[n]["change"] for n in window[1:]]
        if axes>.17 or min(changes)<2 or max(changes)>max_change:
            raise ValueError(f"Repeated, frozen or flickering glints ({axes:.3f}, {min(changes)}..{max(changes)})")
        return axes

    # The wake crosses the patch earlier in the shot. Once it clears,
    # both paths use the same one-second motion and contrast checks.
    axes=check_window(expected,36 if resident else 20)
    if resident:
        check_window(GLARE_FRAMES,20)
    return dict(axes=round(axes,4),frames=frames)


def check_creek(frames):
    if set(frames) != set(CREEK_FRAMES):
        raise ValueError("Expected the entire first shot of Forest Creek")
    for n, sample in frames.items():
        check_stone(sample,n)
    widths = [s["columns"] for s in frames.values()]
    changes = [s["change"] for n,s in frames.items() if n != CREEK_FRAMES.start]
    mean = statistics.fmean(widths)
    if mean > 72:
        raise ValueError(f"Persistent flat cut in the creek ({mean:.2f} columns)")
    if min(changes) < .35 or max(changes) > 16:
        raise ValueError(f"Frozen or flickering creek ({min(changes)}..{max(changes)})")
    return dict(mean_columns=round(mean,2), worst_columns=max(widths), frames=frames)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, nargs="?", help="PNG screenshot or directory of sample frames")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--region", type=int, nargs=4, metavar=("X","Y","W","H"),
                      help="Report edge positions and highlight directions in a PNG crop as JSON")
    mode.add_argument("--opening",action="store_true",help="Check the submerged rock in the first second of the dive")
    mode.add_argument("--shelf", action="store_true", help="Check the submerged sand ridge with BedNormals")
    mode.add_argument("--descent", action="store_true", help="Follow the ledge through frame 85 after --opening")
    mode.add_argument("--ledge", action="store_true", help="Check rock shadow coverage in Shore camera 3")
    mode.add_argument("--creek", action="store_true", help="Follow the submerged stone in Forest Creek")
    mode.add_argument("--glare", action="store_true", help="Follow the highlights beneath Survey Launch")
    mode.add_argument("--scale",action="store_true",help="Compare half and full resolution waterline inputs")
    mode.add_argument("--crossing", action="store_true", help="Check 69 consecutive waterline frames")
    mode.add_argument("--inlet", action="store_true", help="Check offshore reflections through the first inlet shot")
    mode.add_argument("--crest", action="store_true", help="Check the reflection on a rising breaker")
    mode.add_argument("--sunset", action="store_true", help="Check the moving cove camera with breakers")
    parser.add_argument("--mobile",action="store_true",help="Use ES3.1 lighting bounds with --opening")
    parser.add_argument("--height",type=int,choices=(720,1080,1440,2160),default=1080,
                        help="Expected native output height for --opening")
    args = parser.parse_args()
    if args.mobile and not args.opening:
        parser.error("--mobile requires --opening")
    if args.height!=1080 and not args.opening:
        parser.error("--height requires --opening")
    if args.region:
        if not args.source:
            parser.error("--region needs a PNG")
        try:
            print(json.dumps(inspect_region(args.source, args.region), indent=2))
        except (OSError, ValueError, subprocess.CalledProcessError) as error:
            parser.error(str(error))
        return
    if args.glare:
        folder = args.source or ROOT / "Survey" / f"Frame{LAUNCH_FRAMES.start}" / f"Clip{len(LAUNCH_FRAMES)}"
        out = check_glare(motion_frames(folder,LAUNCH_FRAMES,highlight_sample),resident=True)
        path = folder / "glare.json"
        print("Launch highlights verified",out["axes"])
    elif args.shelf:
        folder = args.source or ROOT / "Shore" / "Dive" / "NoView" / "NoSurface" / "WorldNormal" / "Samples"
        out = {n:check_shelf(shelf_frame(folder/f"Frame{n:04d}.png"),n) for n in (0,24)}
        path = folder / "shelf.json"
        print("North point bed normals passed", out)
    elif args.creek:
        folder = args.source or ROOT / "Creek" / "Samples"
        out = check_creek(motion_frames(folder,CREEK_FRAMES,creek_sample))
        path = folder / "stone.json"
        print("Creek stone verified",out["mean_columns"],out["worst_columns"])
    elif args.scale:
        folder = args.source or ROOT / "Shore" / "Dive" / "Eye0" / "Frame343"
        out = check_scale(*(read_frame(folder / f"Input{p}" / "Lumen.png") for p in (50, 100)))
        path = folder / "scale.json"
        print("Submerged stone passed", out)
    elif args.opening:
        base = ROOT/"Shore"
        if args.mobile:
            base = base/"MobilePreview"
        size = f"{args.height}p" if args.height!=1080 else ""
        folder = args.source or base/"Dive"/size/"Samples"
        frames = {n:rim_frame(folder/f"Frame{n:04d}.png",args.height) for n in OPENING_FRAMES}
        out = dict(height=args.height,**check_opening(frames,mobile=args.mobile))
        path = folder/"opening.json"
        print("Opening ledge passed", {k:v for k,v in out.items() if k!="frames"})
    elif args.descent:
        folder = args.source or ROOT/"Shore"/"Dive"/"Samples"
        out = descent(folder)
        path = folder/"descent.json"
        print("Descending past ledge passed", {k:v for k,v in out.items() if k!="frames"})
    elif args.ledge:
        image = args.source or ROOT/"Shore"/"Breakers"/"Hidden"/"Camera3"/"Frame343"/"Lumen.png"
        out = ledge(image)
        path = image.with_suffix(".ledge.json")
        print("Cove ledge passed",out)
    elif args.crossing:
        folder = args.source or ROOT/"Shore"/"Dive"/"Eye0"/f"Frame{CROSSING_FRAMES[0]}"/f"Clip{len(CROSSING_FRAMES)}"
        frames = {i:sample(folder/f"Frame{i:04d}.png",616,808) for i in CROSSING_FRAMES}
        out = check_crossing(frames)
        path = folder / "crossing.ripples.json"
        print("Waterline motion passed", {k:v for k,v in out.items() if k!="frames"})
    elif args.inlet:
        folder = args.source or ROOT / "Inlet" / "Samples"
        frames = {n:measure_crest(folder/f"Frame{n:04d}.png",inlet=True) for n in INLET_FRAMES}
        out = check_reflected_crest(frames,inlet=True)
        path = folder / "inlet.ripples.json"
        print("Offshore reflections passed", {k:v for k,v in out.items() if k!="frames"})
    elif args.crest:
        folder = args.source or ROOT / "Shore" / "Breakers" / "Samples"
        frames = {n:measure_crest(folder/f"Frame{n:04d}.png") for n in CREST_FRAMES}
        out = check_reflected_crest(frames)
        print("Breaker reflection passed", {k:v for k,v in out.items() if k!="frames"})
        out["foam"] = measure_faces(folder)
        print("Breaker foam passed", {k:v for k,v in out["foam"].items() if k!="frames"})
        path = folder / "crest.ripples.json"
    elif args.sunset:
        folder = args.source or ROOT / "Shore" / "Breakers" / "Samples"
        frames = {i:sample(folder / f"Frame{i:04d}.png",552,872) for i in SUNSET_FRAMES}
        print("Sunset patches", frames)
        out = check_sunset(frames)
        path = folder / "sunset.ripples.json"
        print("Sunset ripples passed", out["correlation"])
    else:
        image = args.source or ROOT / "Shore" / "Dive" / "Eye0" / "Frame343" / "Lumen.png"
        patches = sample(image,616,808)
        print("Waterline patches", patches)
        metrics = check(patches)
        out = dict(patches=patches, **metrics)
        out["bank"] = check_bank(luma(image,"crop=336:76:1496:526",336*76),336)
        bed = luma(image,"crop=544:92:835:982,gblur=sigma=1.65:steps=3",544*92)
        out["seabed"] = check_seabed(bed,544)
        path = image.with_suffix(".ripples.json")
        print("Waterline checks passed", metrics, out["bank"], out["seabed"])
    path.write_text(json.dumps(out,indent=2)+"\n", encoding="utf-8")


if __name__ == "__main__":
    main()
