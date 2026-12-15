"""Camera 0 visual smoke tests. Requires FFmpeg, Compare and Effects at default settings."""
import argparse
import json
import math
from pathlib import Path
import statistics
import struct
import subprocess

ROOT = Path(__file__).resolve().parents[1] / "build"
NAMES = ["Lumen", "SSR", "NoReflections", "NoGI", "Fallback", "Clear", "Ripple", "Tannins", "Coffee"]
GLINT_WIDTH, GLINT_HEIGHT = 264,202
CREEK_STONE = 914, 573, 128, 64
# Two areas of visible sand on opposite sides of the launch, clear of
# the hull, sun reflection, rocks and wake. Coordinates at 320 x 180.
SURVEY_BEDS = {"left_bed":(55,131,35,35), "right_bed":(194,135,54,34)}


def png_size(path):
    with path.open("rb") as stream:
        header = stream.read(24)
    png = b"\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR"
    if len(header) != 24 or not header.startswith(png):
        raise ValueError(f"Expected a PNG at {path}")
    return struct.unpack_from(">II", header, 16)


def require_native_frame(path, *, height=1080):
    if png_size(path) != (height*16//9, height):
        raise ValueError(f"Expected a {height}p PNG at {path}")


def luma(path, graph, size):
    """Run a spatial filter on the native-resolution luminance plane."""
    result = subprocess.check_output(["ffmpeg", "-v", "error", "-i", str(path),
        "-vf", "format=gray," + graph, "-frames:v", "1", "-pix_fmt", "gray", "-f", "rawvideo", "pipe:1"])
    if len(result) != size:
        raise ValueError(f"Truncated luminance region in {path}")
    return result


def reflection_detail(pixels, width):
    """Compare each reflection pixel with its four direct neighbors."""
    if width < 3 or len(pixels) < 3*width or len(pixels) % width:
        raise ValueError("Invalid glint region")
    errors = [pixels[i] - .25*(pixels[i-1] + pixels[i+1] + pixels[i-width] + pixels[i+width])
              for i in range(width+1, len(pixels)-width-1) if 0 < i%width < width-1]
    peaks = sum(abs(e) > 20 for e in errors)/len(errors)
    return dict(peak_fraction=round(peaks,5), contrast=round(statistics.pstdev(pixels),3),
                residual=round(statistics.pstdev(errors),3))


def glints(pixels, width):
    """Measure isolated high-frequency peaks in a bright water reflection."""
    result = reflection_detail(pixels,width)
    if result["peak_fraction"] > .025 or result["contrast"] < 15:
        raise ValueError(f"Check reflection detail ({result})")
    return result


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


def highlight_sample(path):
    require_native_frame(path)
    w,h=GLINT_WIDTH,GLINT_HEIGHT
    # Give the filter 12 pixels on each side of the measurement.
    graph=f"crop={w+24}:{h+24}:578:558,gblur=sigma=1.7:steps=3,crop={w}:{h}:12:12"
    pixels=luma(path,graph,w*h)
    return glint_axes(pixels,w),pixels


def check_glints(sample,frame):
    if sample["axes"]>.24:
        raise ValueError(f"Crosshatched sun reflection at frame {frame} ({sample})")
    if not (6<sample["detail"]<18 and 24<sample["contrast"]<68):
        raise ValueError(f"Missing or noisy highlights at frame {frame} ({sample})")
    return sample


def check_highlights(path,case):
    """Survey Launch, camera 0 at frame 90 on both simulation paths."""
    sample,_=highlight_sample(path)
    return check_glints(sample,f"90 {case}")


def read_rgb(path, graph, count, *, height=1080):
    require_native_frame(path, height=height)
    pixels = subprocess.check_output(["ffmpeg", "-v", "error", "-i", str(path), "-vf",
        graph, "-frames:v", "1", "-pix_fmt", "rgb24", "-f", "rawvideo", "pipe:1"])
    if len(pixels) != count*3:
        raise ValueError(f"Invalid frame for {path.name}")
    return pixels


def read_frame(path):
    return read_rgb(path, "scale=320:180:flags=area", 320*180)


def edge_peak(pixels, width, span, minimum, *, vertical, falling=False):
    """Count transitions across a vertical or horizontal edge, scanning right or down."""
    if width <= 0 or not pixels or len(pixels) % width:
        raise ValueError("Invalid edge region")
    length = width if vertical else len(pixels)//width
    if not 0 < span < length:
        raise ValueError("Invalid edge span")

    def line(i):
        return pixels[i::width] if vertical else pixels[i*width:(i+1)*width]

    best, position = 0, 0
    for i in range(length-span):
        before, after = line(i), line(i+span)
        if falling:
            before, after = after, before
        count = sum(b-a >= minimum for a,b in zip(before, after))
        if count > best:
            best, position = count, i
    return best, position + span//2


def creek_stone(rgb):
    """Count aligned water-to-stone transitions in the middle of Forest Creek."""
    # Reflections change brightness. A blue-green tint vanishes at the top of
    # the submerged rock even when the rock has the same luminance as water.
    _, top, width, height = CREEK_STONE
    if len(rgb) != 3*width*height:
        raise ValueError("Expected the native creek stone patch")
    tint = [b-r for r,_,b in struct.iter_unpack("BBB", rgb)]
    peak, row = edge_peak(tint, width, 4, 14, vertical=False, falling=True)
    return dict(columns=peak, row=top+row,
                blue=round(statistics.fmean(tint),2), contrast=round(statistics.pstdev(tint),2))


def creek_sample(path):
    x, y, width, height = CREEK_STONE
    pixels = read_rgb(path, f"crop={width}:{height}:{x}:{y}", width*height)
    return creek_stone(pixels), pixels


def check_stone(sample, name):
    if sample["columns"] > 85:
        raise ValueError(f"Flat cut across the creek stone in {name} ({sample})")
    if not (4 < sample["contrast"] < 20 and 10 < sample["blue"] < 45):
        raise ValueError(f"Check creek stone visibility in {name} ({sample})")
    return sample


def motion_frames(folder,numbers,measure):
    """Keep adjacent pixel changes on the same crop as each spatial check."""
    frames = {}
    previous = None
    for n in numbers:
        sample, pixels = measure(folder/f"Frame{n:04d}.png")
        if previous is not None:
            sample["change"] = round(statistics.fmean(abs(a-b) for a,b in zip(previous,pixels,strict=True)),2)
        frames[n] = sample
        previous = pixels
    return frames


def patch(frame, x, y, width, height):
    return b"".join(frame[(i*320+x)*3:(i*320+x+width)*3] for i in range(y,y+height))


def check_deck(frame, case):
    """The white deck must be lit in the daylight camera 0 capture at frame 90."""
    pixels = patch(frame, 93, 71, 46, 19)
    bright = sum(min(rgb) > 166 for rgb in struct.iter_unpack("BBB", pixels))
    dark = sum(max(rgb) < 32 for rgb in struct.iter_unpack("BBB", pixels))
    if bright < 170 or dark >= 100:
        raise ValueError(f"Check deck lighting in {case} (bright={bright}, dark={dark})")
    return dict(bright=bright, dark=dark)


def check_water(pixels, case):
    """Check the daylight camera's clear water patch below the Survey hull."""
    coverage = sum(min(g, b) > r + 10 for r, g, b in struct.iter_unpack("BBB", pixels))
    fraction = 3 * coverage / len(pixels)
    if fraction < .35:
        raise ValueError(f"Check for missing water in {case} (cool fraction={fraction:.3f})")
    return round(fraction, 4)


def image(scene, name, folder=None):
    frame = read_frame((folder or ROOT / scene) / (name + ".png"))
    if scene == "Shore":
        water, land = (162, 60, 125, 55), (35, 14, 80, 18)
    elif scene == "Inlet":
        water, land = (141, 111, 46, 45), (6, 33, 64, 19)
    elif scene == "Survey":
        water, land = (104, 91, 63, 27), (6, 14, 31, 30)
    elif scene == "Falls":
        water, land = (132, 131, 56, 23), (43, 53, 34, 27)
    else:
        water, land = (125, 113, 60, 51), (99, 6, 118, 45)
    regions = {"frame": frame, "water": patch(frame, *water), "land": patch(frame, *land)}
    if scene == "Survey":
        # Bow droplets are a local effect. Keep the optical patch below the hull.
        regions["bow"] = patch(frame, 97, 81, 27, 10)
        for key,rect in SURVEY_BEDS.items():
            regions[key] = patch(frame,*rect)
    return regions

def metrics(reference, frame):
    differences = {k: round(statistics.mean(abs(a-b) for a,b in zip(reference[k],frame[k])), 3)
                   for k in reference}
    rgb = [round(statistics.mean(frame["water"][c::3]), 2) for c in range(3)]
    result = dict(mean_abs_difference=differences, mean_water_rgb=rgb)
    if "left_bed" in frame:
        result["bed_detail"] = {}
        for key,(_,_,width,_) in SURVEY_BEDS.items():
            # A uniform tint cannot stand in for the moving network of light.
            levels = [sum(rgb)/3 for rgb in struct.iter_unpack("BBB",frame[key])]
            gradient = statistics.fmean(abs(a-b) for a,b in zip(levels,levels[width:]))
            result["bed_detail"][key] = round(gradient,3)
    return result


def projected_response(scene, report):
    projected = report["Caustics"]["mean_abs_difference"]
    repeat = report["Clear"]["mean_abs_difference"]
    for region in SURVEY_BEDS if scene=="Survey" else ("water",):
        if projected[region] <= max(.45,2*repeat[region],2*projected["land"]):
            return False
        if scene=="Survey":
            baseline = max(report[k]["bed_detail"][region] for k in ("Lumen","Clear"))
            if report["Caustics"]["bed_detail"][region] <= 1.5*baseline:
                return False
    return True


def check_shallow_sand(frame):
    # An air specular lobe on the sand produced a bright grid beneath the crest.
    sand = patch(frame, 171, 101, 47, 22)
    bright = sum(min(sand[i:i+3]) > 185 for i in range(0,len(sand),3))
    fraction = round(3*bright/len(sand), 4)
    if fraction >= .09:
        raise ValueError(f"Check submerged sand glare ({fraction:.4f})")
    return fraction


def daylight(scene, path, frame, caustics=False):
    """Single-image checks shared by the editor and staged Windows game."""
    case = path.stem
    base = case in ("Lumen", "Packaged")
    result = {}
    if scene == "Creek" and (base or case == "NoReflections"):
        sample, _ = creek_sample(path)
        result["stone"] = check_stone(sample,case)
    if scene == "Creek" and base and not caustics:
        peaks = luma(path, "crop=390:218:770:652", 390*218)
        result["reflection_detail"] = glints(peaks, 390)
    if scene == "Survey":
        result["deck"] = check_deck(frame["frame"], case)
        if base or case in ("NoWind", "NoLoad", "NoSpray"):
            result["highlights"] = check_highlights(path, case)
        if case not in ("Coffee", "Tannins"):
            result["cool_fraction"] = check_water(frame["water"], case)
    if scene == "Shore" and base:
        result["bright_shallows_fraction"] = check_shallow_sand(frame["frame"])
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--scene", choices=["Creek", "Shore", "Falls", "Inlet", "Survey"])
    parser.add_argument("--packaged", action="store_true", help="Check daylight water in the staged game")
    parser.add_argument("--caustics", action="store_true", help="Check projected caustics renders")
    parser.add_argument("--vulkan", action="store_true", help="Check Windows Vulkan SM6 renders")
    options = parser.parse_args()
    if options.packaged:
        if options.scene or options.vulkan or options.caustics:
            parser.error("--packaged checks the staged D3D12 daylight scenes together")
        report = {s: daylight(s, ROOT / s / "Packaged.png", image(s, "Packaged"))
                  for s in ("Creek", "Shore", "Survey")}
        out = ROOT / "cooked-appearance.json"
        out.write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
        print(f"Staged daylight checks passed. Metrics saved in {out}")
        return
    scene = options.scene or "Creek"
    folder = ROOT / scene
    if options.vulkan:
        folder /= "Vulkan"
    if options.caustics:
        folder /= "Projected"
    cases = NAMES + (["NoWind"] if scene in ("Shore", "Inlet", "Survey") else [])
    if not options.caustics:
        cases += ["Caustics"]
    if scene == "Survey":
        cases.extend(["NoLoad","NoSpray"])
    frames = {key: image(scene, key, folder) for key in cases}
    report = {key: metrics(frames["Lumen"], value) for key,value in frames.items()}
    for key, frame in frames.items():
        report[key].update(daylight(scene, folder / (key + ".png"), frame, options.caustics))
    out = folder / "appearance.json"
    out.write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
    def change(case, region="water"):
        return report[case]["mean_abs_difference"][region]

    # Broad differences, allowing small frame-to-frame variation in Lumen.
    tests = {
        "normal repeat": change("Clear","frame") < 4 and change("Clear") < 4,
        "water reflection response": change("NoReflections") > max(5, 3*change("NoReflections","land")),
        "screen space response": change("SSR") > 1,
        "fallback retains scene": change("Fallback","frame") < 15,
        "indirect response": change("NoGI","frame") > 1,
        "impulse response": change("Ripple") > max(1.2, 2*change("Clear")),
        "tannin response": change("Tannins") > 8,
        "coffee response": change("Coffee") > 8,
        "clear hue": report["Clear"]["mean_water_rgb"][1] > report["Clear"]["mean_water_rgb"][0],
        "tannin hue": report["Tannins"]["mean_water_rgb"][0] > report["Tannins"]["mean_water_rgb"][2],
        "coffee attenuation": sum(report["Coffee"]["mean_water_rgb"]) < sum(report["Clear"]["mean_water_rgb"])
    }
    if not options.caustics:
        tests["projected light response"] = projected_response(scene,report)
    if scene in ("Shore", "Inlet", "Survey"):
        tests["wind response"] = change("NoWind") > max(3, 3*change("Clear"), 3*change("NoWind","land"))
    if scene == "Survey":
        tests["bow spray response"] = change("NoSpray","bow") > max(2, 3*change("Clear","bow"), 3*change("NoSpray","land"))
        tests["hull pressure response"] = change("NoLoad") > max(3, 3*change("Clear"), 3*change("NoLoad","land"))
    failed = [key for key,value in tests.items() if not value]
    if failed:
        raise SystemExit(f"{', '.join(failed)} failed. Review {out} and the corresponding images.")
    print(f"{len(tests)} image checks passed. Metrics saved in {out}")

if __name__ == "__main__":
    main()
