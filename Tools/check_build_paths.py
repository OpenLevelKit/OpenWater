"""Compare embedded Win64 build paths with the matching stock UE binaries."""
from pathlib import Path
import re

GAME_BASELINES = {"waterlab.exe": "UnrealGame.exe", "waterlab-win64-shipping.exe": "UnrealGame-Win64-Shipping.exe"}
NEUTRAL = re.compile(rb"[p-y]:/(?:ue|waterlab)(?:/|$)")
TOOLCHAIN = re.compile(rb"[a-z]:/program files(?: \(x86\))?/(?:windows kits/[\d.]+|"
                       rb"microsoft visual studio/[\d.]+/(?:buildtools|community|professional|enterprise)"
                       rb"/vc/tools/msvc/[\d.]+)")
DRIVE = re.compile(rb":[\\/]|:\0[\\/]\0")
PATH = re.compile(rb"[a-z]:/[a-z0-9_ +#$@.()~-][a-z0-9_ +#$@.,:%\[\]()/~-]{2,1020}")


def embedded_paths(binary):
    # Defer the tail until the next block so a string split at a read boundary
    # compares as a whole, regardless of its offset in either executable.
    tail = b""
    with binary.open("rb") as stream:
        while True:
            chunk = stream.read(2 * 1024 * 1024)
            data = tail + chunk.lower()
            end = max(0, len(data) - 2048) if chunk else len(data)
            for marker in DRIVE.finditer(data):
                width = len(marker[0]) // 2
                start = marker.start() - width
                if start < 0 or start >= end or not ord("a") <= data[start] <= ord("z"):
                    continue
                if width == 2 and data[start+1] != 0:
                    continue
                text = data[start:start+1024*width:width].replace(b"\\\\", b"\\").replace(b"\\", b"/")
                if match := PATH.match(text):
                    yield match[0]
            if not chunk:
                break
            tail = data[end:]


def reviewed_paths(binary, unreal_pak=None):
    unexpected = {path for path in embedded_paths(binary)
                  if not NEUTRAL.match(path) and not TOOLCHAIN.fullmatch(path)}
    if not unexpected:
        return True
    baseline = GAME_BASELINES.get(binary.name.casefold())
    if not baseline or not unreal_pak:
        return False
    stock = Path(unreal_pak).with_name(baseline)
    if not stock.is_file():
        return False
    unexpected.difference_update(embedded_paths(stock))
    return not unexpected
