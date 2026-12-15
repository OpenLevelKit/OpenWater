"""Check rendered WaterLab films for incomplete encodes, freezes, flashes and blank shots."""
import argparse
from fractions import Fraction
import json
from pathlib import Path
from statistics import median
import subprocess

FPS, SHOTS, LENGTH = 30, 4, 120
WIDTH, HEIGHT = 96, 54


def distance(a, b):
    return sum(abs(x-y) for x,y in zip(a,b,strict=True))/len(a)


def shot(frames,length=LENGTH):
    """Return adjacent-frame luma differences. Camera cuts are excluded by the caller."""
    if len(frames) != length:
        raise ValueError(f"Expected {length} frames per shot")
    changes = [distance(a, b) for a, b in zip(frames, frames[1:])]
    # An eye crossing a waterline can change most pixels in one frame.
    # A flash changes them back. Count only the part of a jump that reverses.
    reversal = max((a+b-distance(frames[i], frames[i+2]))*.5
                   for i, (a,b) in enumerate(zip(changes, changes[1:])))
    light = [sum(frame)/len(frame) for frame in frames]
    hold = longest = 0
    for change in changes:
        hold = hold+1 if change < .04 else 0
        longest = max(longest, hold)
    return dict(darkest=round(min(light), 2), brightest=round(max(light), 2),
                motion=round(median(changes), 3), peak=round(max(changes), 3),
                peak_frame=changes.index(max(changes))+1, reversal=round(reversal,3), hold=longest)


def check(stats):
    if stats["darkest"] < 4 or stats["brightest"] > 249:
        raise ValueError("Black or white frame")
    if stats["motion"] < .1 or stats["hold"] >= 5:
        raise ValueError("Frozen shot")
    if stats["reversal"] > max(8, 2*stats["motion"]):
        raise ValueError("Single-frame flash within a shot")


def metadata(path, count):
    meta = json.loads(subprocess.check_output([
        "ffprobe", "-v", "error", "-select_streams", "v:0", "-of", "json", "-show_entries",
        "stream=width,height,duration,avg_frame_rate", str(path)]))["streams"][0]
    if Fraction(meta["avg_frame_rate"]) != FPS or abs(float(meta["duration"])-count/FPS) > .001:
        raise ValueError(f"Expected a {count/FPS:g} s film at {FPS} fps")
    return meta


def luma_frames(path, count, panel=0, panels=1, *, region=None):
    crop = f"crop=iw/{panels}:ih:ow*{panel}:0," if panels > 1 else ""
    if region is not None:
        x, y, w, h = region
        crop += f"crop={w}:{h}:{x}:{y}:exact=1,"
    data = subprocess.check_output([
        "ffmpeg", "-v", "error", "-xerror", "-threads", "2", "-i", str(path), "-map", "0:v:0",
        "-vf", crop+f"scale={WIDTH}:{HEIGHT}:flags=area", "-pix_fmt", "gray", "-fps_mode", "passthrough",
        "-f", "rawvideo", "pipe:1"])
    stride = WIDTH*HEIGHT
    if len(data) != count*stride:
        raise ValueError(f"Expected {count} decoded frames from {path}")
    return [data[i:i+stride] for i in range(0, len(data), stride)]


def measure(path,shots=SHOTS,length=LENGTH):
    meta = metadata(path, shots*length)
    frames = luma_frames(path, shots*length)
    stats = [shot(frames[i:i+length],length) for i in range(0, len(frames), length)]
    return dict(video=meta, frames=len(frames), shots=stats)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("movies", type=Path, nargs="+")
    for movie in parser.parse_args().movies:
        report = measure(movie)
        output = movie.with_suffix(".motion.json")
        output.write_text(json.dumps(report, indent=2)+"\n", encoding="utf-8")
        for i, stats in enumerate(report["shots"]):
            try:
                check(stats)
            except ValueError as error:
                raise SystemExit(f"{movie}, shot {i+1}: {error}. Check {output}") from error
        print("Verified", movie, output)


if __name__ == "__main__":
    main()
