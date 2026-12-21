"""Compare matched dry and rainy Forest Creek captures. See Docs/Rain.md."""
import re
from pathlib import Path
from PIL import Image, ImageChops, ImageStat

ROOT = Path(__file__).resolve().parents[1]/"build/Creek"


def read(folder, name, rain):
    text = (folder/(name+".log")).read_text(encoding="utf-8-sig", errors="replace")
    grid = re.search(r"WaterLab: Grid (\d+ x \d+, cell [0-9.]+ m)", text)
    if (not grid or "WaterLab: View Creek 1920 x 1080, camera=0, optics=0" not in text
            or re.findall(r"WaterLab: optical rain ([0-9.]+) mm/h",text) != (["36.0"] if rain else [])
            or re.search(r"Error:|Fatal:|Failed to compile Material", text)):
        raise ValueError("Check the Creek camera, rain intensity and render log")
    with Image.open(folder/(name+".png")) as source:
        if source.size != (1920, 1080):
            raise ValueError("Expected 1080p")
        return source.convert("RGB"), grid[1]


def compare(path):
    name = "Base" if path else "Lumen"
    dry, grid = read(ROOT/path, name, False)
    wet, wet_grid = read(ROOT/path/"Rain36", name, True)
    delta = ImageChops.difference(dry, wet).convert("L")
    water = delta.crop((572,765,1079,1072))
    sky = delta.crop((0,0,1920,237))
    signal = ImageStat.Stat(water).mean[0]
    noise = ImageStat.Stat(sky).mean[0]
    changed = sum(water.histogram()[10:])
    print(f"{path or name} mean change on water {signal:.2f}, above water {noise:.2f}, changed pixels {changed}")
    # Temporal lighting can move even with a fixed view. Require a local
    # signal above the background and reject a handful of outlier pixels.
    if grid != wet_grid or signal < max(1.2,1.35*noise) or changed < 4000:
        raise ValueError("Missing local rain response or mismatched controls")


if __name__ == "__main__":
    for view in ("", "Portable", "MobilePreview", "MobilePreview/Distortion"):
        compare(view)
