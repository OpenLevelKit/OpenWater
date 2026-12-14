"""Measure repeated ripple contrast in native 1080p waterline and sunset frames."""
import argparse
import json
import math
from pathlib import Path
import statistics
import struct

from check_render import ROOT, luma, patch, read_frame, reflection_detail, require_native_frame

# Three adjacent patches of the reflection in each native 1920 x 1080 frame.
WIDTH, HEIGHT = 256, 192
SUNSET_FRAMES = (459, 464, 469, 474, 479)


def band(image,x,y):
    """Remove broad lighting gradients and pixel shimmer before comparing shifts."""
    require_native_frame(image)
    # Allow the kernels to see the pixels outside the target crops.
    graph = (f"crop={WIDTH*3+32}:{HEIGHT+32}:{x-16}:{y-16},split[a][b];"
             "[a]gblur=sigma=1.35:steps=3[fine];[b]gblur=sigma=5.25:steps=3[coarse];"
             "[fine][coarse]blend=all_expr='128+A-B',crop=iw-32:ih-32")
    pixels = luma(image, graph, WIDTH*3*HEIGHT)
    return [pixels[i:i+WIDTH*3] for i in range(0, len(pixels), WIDTH*3)]


def measure(rows, x):
    """Peak normalized autocorrelation at offsets well beyond the filter width."""
    # Use the same interior for every displacement. Small offsets mostly
    # measure the width of a single ripple, not whether the pattern repeats.
    points = [(u,v) for v in range(36, HEIGHT-36, 3) for u in range(x+48, x+WIDTH-48, 3)]
    base = [rows[v][u]-128 for u,v in points]
    energy = sum(n*n for n in base)
    peak = 0
    if energy:
        for dy in range(0,37,4):
            for dx in range(-48,49,4):
                if dx*dx+dy*dy <= 16**2:
                    continue
                shifted = [rows[v+dy][u+dx]-128 for u,v in points]
                cross = sum(a*b for a,b in zip(base,shifted))
                power = sum(n*n for n in shifted)
                if power:
                    peak = max(peak, cross/math.sqrt(power*energy))
    return dict(rms=round(math.sqrt(energy/len(base)),3), peak=round(peak,3))


def check(patches, *, low=1.95, high=6, limit=.38):
    contrast = statistics.mean(p["rms"] for p in patches)
    peak = statistics.mean(p["peak"] for p in patches)
    if not low <= contrast <= high:
        raise ValueError(f"Unexpected ripple contrast ({contrast:.3f})")
    if peak > limit:
        raise ValueError(f"Repeated ripple pattern ({peak:.3f})")
    return dict(contrast=round(contrast,3), correlation=round(peak,3))


def sample(image, x, y):
    rows = band(image,x,y)
    return [measure(rows,u) for u in (0, WIDTH, WIDTH*2)]


def check_bank(pixels, width):
    """Reject both speckles and a missing reflection at the far bank."""
    stats = reflection_detail(pixels,width)
    if not 1.2 <= stats["residual"] <= 4.2 or stats["contrast"] < 8.5 or statistics.mean(pixels) < 55:
        raise ValueError(f"Missing or noisy far-bank reflection ({stats})")
    return stats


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


def check_sunset(frames):
    """Score five views of the approaching crest before the end of the glide."""
    if set(frames) != set(SUNSET_FRAMES):
        raise ValueError("Missing or unexpected sunset frames")
    result = {}
    for frame in SUNSET_FRAMES:
        # The sun moves through the patches on the final frames. Allow
        # higher contrast here, while still rejecting a smoothed reflection.
        patches = frames[frame]
        metrics = check(patches, low=3.5, high=32, limit=.44)
        result[frame] = dict(patches=patches, **metrics)
    peak = statistics.mean(s["correlation"] for s in result.values())
    if peak > .31:
        raise ValueError(f"Repeated pattern across sunset frames ({peak:.3f})")
    return dict(correlation=round(peak,3), frames=result)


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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, nargs="?", help="Waterline PNG or sunset sample directory")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--scale",action="store_true",help="Compare half and full resolution waterline inputs")
    mode.add_argument("--sunset", action="store_true", help="Check the moving cove camera with breakers")
    args = parser.parse_args()
    if args.scale:
        folder = args.source or ROOT / "Shore" / "Dive" / "Eye0" / "Frame343"
        out = check_scale(*(read_frame(folder / f"Input{p}" / "Lumen.png") for p in (50, 100)))
        path = folder / "scale.json"
        print("Submerged stone passed", out)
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
