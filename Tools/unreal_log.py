"""Read redirected Unreal logs from PowerShell 7 or Windows PowerShell 5.1."""
import math
import re


def read_log(path):
    raw = path.read_bytes()
    encoding = "utf-16" if raw.startswith((b"\xff\xfe", b"\xfe\xff")) else "utf-8-sig"
    return raw.decode(encoding, errors="replace")


def stereo_mode(log):
    """Recognize a two-eye launch independently of the compiled XR setting."""
    if not re.search(r"LogInit: Command Line:.*\s-emulatestereo(?:\s|$)",log,re.IGNORECASE):
        return None
    status = re.search(r"XR: Instanced Stereo Rendering is (Enabled|Disabled)",log)
    if not status:
        raise ValueError("Missing stereo rendering status")
    instanced = status[1]=="Enabled"
    if re.search(r"WaterLab: Transmission \w+ active=1",log):
        depth = re.search(r"OpenWater: stereo depth \d+ x \d+ instanced=([01])",log)
        if not depth or int(depth[1])!=instanced:
            raise ValueError("Stereo depth pass does not match the requested views")
    return "Instanced" if instanced else "Separate"


def telemetry(log, event, fields):
    """Extract finite numbers from WaterLab event records, preserving order."""
    prefix = f"WaterLab: {event} "
    for line in log.splitlines():
        if prefix not in line:
            continue
        pairs = dict(part.split("=", 1) for part in line.split(prefix, 1)[1].split())
        row = {name: float(pairs[name]) for name in fields}
        if not all(math.isfinite(value) for value in row.values()):
            raise ValueError(f"Invalid probe sample for {event} {row}")
        yield row
