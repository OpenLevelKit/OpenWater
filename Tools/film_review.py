"""Make a silent side-by-side film from WaterLab captures. Needs FFmpeg with drawtext."""
from pathlib import Path
import os
import subprocess
from tempfile import TemporaryDirectory

from check_film import check, measure, LENGTH, FPS
from check_render import png_size
from gallery import comparisons, comparison_files, verify_comparisons, DOCS, ROOT

# These are before/after pairs. The three simultaneous mobile render paths
# answer a different question and stay in the interactive viewer.
SHOTS = (
    ("ledge", "The submerged ledge", "Watch the shadow beneath the rock on the left."),
    ("waterline", "Ripples at eye level", "Follow the small reflections between the rocks."),
    ("crest", "The rising crest", "Look at the blue diamonds just behind the wave."),
    ("face", "Foam on the wave", "Follow the white streaks down the wave."),
    ("stone", "The stone in the creek", "Follow the top of the submerged stone just below center."),
    ("sun", "Sunlight on the wake", "Look for parallel streaks in the glints under the hull."),
    ("glare", "Sunlight on mobile", "Watch the bright lines break up beneath the hull."),
    ("foam", "The foam line", "Look for straight cuts through the floating foam."),
    ("spray", "Water in free fall", "Follow the strands as they separate into spray."),
    ("channel", "The distant island", "Watch the edge of the island through the swell."),
    ("dive", "Below the surface", "Follow the outline of the rock as the wave passes."),
    ("trough", "The underside of the wave", "Watch for a dark strip above the sand as the eye dips below the surface."),
    ("reflection", "Reflected sand", "Look up at the jagged bands of light reflected in the wave."),
)

PAPER, MINT, MUTED, INK = "0xF4F4EA", "0x9EEAD2", "0xB3C8C5", "0x081E20"


def label(text, x, y, size, font="segoeui", color=PAPER):
    path = Path(os.environ.get("WINDIR") or os.environ["SystemRoot"])/"Fonts"/(font+".ttf")
    if not path.is_file():
        raise FileNotFoundError(f"The film uses Windows fonts. Missing {path}")
    face = path.as_posix().replace(":", r"\:")
    return (f"drawtext=fontfile='{face}':text='{text}'"
            f":x={x}:y={y}:fontcolor={color}:fontsize={size}")


def render(view, title, note, index, output):
    movie = DOCS/comparison_files(view)[0]
    scene = view["title"].split(" · ")[0]
    renderer = "WINDOWS MOBILE PREVIEW" if view["key"] in ("glare", "channel") else "D3D12   /   LUMEN"
    # Read the original from the right panel and the revision from the left.
    # Use the same filter for both. Keep every frame and the original rate.
    graph = (
        "[0:v]split=2[old][new];"
        "[old]crop=iw/2:ih:iw/2:0,scale=896:504:flags=lanczos,pad=920:504:0:0:"+INK+"[l];"
        "[new]crop=iw/2:ih:0:0,scale=896:504:flags=lanczos[r];"
        "[l][r]hstack=inputs=2,"+",".join([
            "pad=1920:864:52:202:"+INK,
            label("OpenWater", 52, 28, 38, "seguisb", MINT),
            label("UNREAL ENGINE 5.9", 273, 42, 23, "consola", MUTED),
            label(renderer, "w-tw-52", 42, 23, "consola", MUTED),
            "drawbox=x=52:y=88:w=1816:h=1:color=0x395254:t=fill",
            label(title, 52, 108, 62, "georgia"),
            label(scene, "w-tw-52", 130, 31, color=MINT),
            label("ORIGINAL", 52, 737, 27, "consolab", MUTED),
            label("REVISED", 972, 737, 27, "consolab", MINT),
            label(note, 52, 789, 33),
            label(f"{index:02d}   /   {len(SHOTS):02d}", "w-tw-52", 791, 28, "consola", MINT),
            "format=yuv420p",
        ]))
    subprocess.run([
        "ffmpeg", "-v", "error", "-xerror", "-threads", "2", "-i", str(movie), "-an",
        "-filter_complex_threads", "3", "-filter_complex", graph, "-c:v", "libx264", "-crf", "14",
        "-preset", "medium", "-threads", "4", "-g", str(LENGTH), str(output),
    ], check=True)


def bed_sheet(view, output):
    """Show the wet and exposed silhouettes at the same scale, without a divider."""
    paths = [next(iter(view["modes"])), view["file"], view["bed"]["original"], view["bed"]["revised"]]
    sources = [DOCS/(Path(name).name+".png") for name in paths]
    width, height = png_size(sources[0])
    right = width+24
    bottom = height+84
    scene = view["title"].split(" · ")[0].upper()
    chart = (
        f"xstack=inputs=4:layout=0_0|{right}_0|0_{bottom}|{right}_{bottom}:fill={INK}," +
        ",".join([
            f"pad=iw+104:ih+224:52:172:{INK}",
            label("OpenWater", 52, 30, 38, "seguisb", MINT),
            label(f'{scene}   /   FRAME {view["clip"]["key"]}', 273, 43, 26, "consola", MUTED),
            label("UE 5.9   /   D3D12   /   LUMEN", "w-tw-52", 43, 26, "consola", MUTED),
            "drawbox=x=52:y=89:w=iw-104:h=1:color=0x395254:t=fill",
            label("Original", 52, 109, 46, "georgia"),
            label("Revised", 52+right, 109, 46, "georgia", MINT),
            label("SAME CAMERA WITH THE WATER HIDDEN", 52, 201+height, 30, "consolab", MUTED),
            "format=rgb24",
        ]))
    inputs = [arg for source in sources for arg in ("-i",str(source))]
    subprocess.run(["ffmpeg", "-v", "error", "-xerror", *inputs, "-filter_complex", chart,
                    "-frames:v", "1", str(output)], check=True)


def main():
    verify_comparisons()
    views = {v["key"]:v for v in comparisons()}
    destination = ROOT/"build"/"review"/"OpenWater-before-after.mp4"
    destination.parent.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=destination.parent) as folder:
        listing = Path(folder)/"films.txt"
        with listing.open("w", encoding="utf-8") as stream:
            for i, (key, title, note) in enumerate(SHOTS, 1):
                clip = Path(folder)/f"{i:02d}.mp4"
                render(views[key], title, note, i, clip)
                stream.write(f"file '{clip.name}'\n")
        movie = Path(folder)/destination.name
        subprocess.run([
            "ffmpeg", "-v", "error", "-xerror", "-f", "concat", "-safe", "1", "-i", str(listing),
            "-c", "copy", "-movflags", "+faststart", str(movie),
        ], check=True)
        for stats in measure(movie, len(SHOTS))["shots"]:
            check(stats)
        for key, view in views.items():
            if "bed" in view:
                sheet = Path(folder)/f"OpenWater-{key}.png"
                bed_sheet(view, sheet)
                sheet.replace(destination.parent/sheet.name)
        movie.replace(destination)
    print(f"Verified {len(SHOTS)*LENGTH//FPS} seconds in {destination}")


if __name__ == "__main__":
    main()
