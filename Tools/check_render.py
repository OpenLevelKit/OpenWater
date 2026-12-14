"""Camera 0 visual smoke tests. Requires FFmpeg, Compare and Effects at default settings."""
import argparse
import json
from pathlib import Path
import statistics
import struct
import subprocess

ROOT = Path(__file__).resolve().parents[1] / "build"
NAMES = ["Lumen", "SSR", "NoReflections", "NoGI", "Fallback", "Clear", "Ripple", "Tannins", "Coffee"]

def require_native_frame(path, *, height=1080):
    with path.open("rb") as stream:
        header = stream.read(24)
    png = b"\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR"
    if header != png + struct.pack(">II", height*16//9, height):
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


def read_frame(path):
    require_native_frame(path)
    frame = subprocess.check_output(["ffmpeg", "-v", "error", "-i", str(path), "-vf",
        "scale=320:180:flags=area", "-pix_fmt", "rgb24", "-f", "rawvideo", "pipe:1"])
    if len(frame) != 320*180*3:
        raise ValueError(f"Invalid frame for {path.name}")
    return frame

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
    return regions

def metrics(reference, frame):
    differences = {k: round(statistics.mean(abs(a-b) for a,b in zip(reference[k],frame[k])), 3)
                   for k in reference}
    rgb = [round(statistics.mean(frame["water"][c::3]), 2) for c in range(3)]
    return dict(mean_abs_difference=differences, mean_water_rgb=rgb)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--scene", choices=["Creek", "Shore", "Falls", "Inlet", "Survey"], default="Creek")
    parser.add_argument("--caustics", action="store_true", help="Check projected caustics renders")
    parser.add_argument("--vulkan", action="store_true", help="Check Windows Vulkan SM6 renders")
    options = parser.parse_args()
    scene = options.scene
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
    if scene == "Creek" and not options.caustics:
        peaks = luma(folder / "Lumen.png", "crop=390:218:770:652", 390*218)
        report["Lumen"]["reflection_detail"] = glints(peaks, 390)
    if scene == "Survey":
        for key in cases:
            report[key]["deck"] = check_deck(frames[key]["frame"], key)
            if key not in ("Coffee", "Tannins"):
                report[key]["cool_fraction"] = check_water(frames[key]["water"], key)
    if scene == "Shore":
        # Fixed shallow patch beneath the approaching crest. Sand with an air
        # specular lobe here used to produce a bright repeating grid.
        sand = patch(frames["Lumen"]["frame"], 171, 101, 47, 22)
        bright = sum(min(sand[i:i+3]) > 185 for i in range(0,len(sand),3))
        report["Lumen"]["bright_shallows_fraction"] = round(3*bright/len(sand), 4)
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
        tests["projected light response"] = change("Caustics") > max(.45, 2*change("Clear"), 2*change("Caustics","land"))
    if scene == "Shore":
        tests["submerged sand glare"] = report["Lumen"]["bright_shallows_fraction"] < .09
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
