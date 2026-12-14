"""Measure repeated ripple contrast at the waterline in a native 1080p frame."""
import argparse
import json
import math
from pathlib import Path
import statistics
import struct
import subprocess

from check_render import ROOT

# Three adjacent patches of the reflection to the right of the near rock.
# Coordinates are in the original 1920 x 1080 image.
X, Y, WIDTH, HEIGHT = 616, 808, 256, 192


def band(image):
    """Remove broad lighting gradients and pixel shimmer before comparing shifts."""
    with image.open("rb") as stream:
        header = stream.read(24)
    if header[:8] != b"\x89PNG\r\n\x1a\n" or struct.unpack(">II", header[16:24]) != (1920, 1080):
        raise ValueError(f"Expected a 1080p PNG at {image}")
    # Allow the kernels to see the pixels outside the target crops.
    graph = (f"format=gray,crop={WIDTH*3+32}:{HEIGHT+32}:{X-16}:{Y-16},split[a][b];"
             "[a]gblur=sigma=1.35:steps=3[fine];[b]gblur=sigma=5.25:steps=3[coarse];"
             "[fine][coarse]blend=all_expr='128+A-B',crop=iw-32:ih-32")
    pixels = subprocess.check_output(["ffmpeg", "-v", "error", "-i", str(image), "-vf", graph,
                                      "-frames:v", "1", "-pix_fmt", "gray", "-f", "rawvideo", "pipe:1"])
    if len(pixels) != WIDTH*3*HEIGHT:
        raise ValueError("Truncated ripple test frame")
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


def check(patches):
    contrast = statistics.mean(p["rms"] for p in patches)
    peak = statistics.mean(p["peak"] for p in patches)
    if contrast < 1.95 or contrast > 6:
        raise ValueError(f"Unexpected ripple contrast ({contrast:.3f})")
    if peak > .38:
        raise ValueError(f"Repeated ripple pattern ({peak:.3f})")
    return dict(contrast=round(contrast,3), correlation=round(peak,3))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path, nargs="?",
                        default=ROOT / "Shore" / "Dive" / "Eye0" / "Frame343" / "Lumen.png")
    args = parser.parse_args()
    rows = band(args.image)
    patches = [measure(rows, x) for x in (0, WIDTH, WIDTH*2)]
    print("Waterline patches", patches)
    metrics = check(patches)
    out = dict(patches=patches, **metrics)
    args.image.with_suffix(".ripples.json").write_text(json.dumps(out,indent=2)+"\n", encoding="utf-8")
    print("Waterline ripples passed", metrics)


if __name__ == "__main__":
    main()
