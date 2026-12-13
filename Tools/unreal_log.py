"""Read redirected Unreal logs from PowerShell 7 or Windows PowerShell 5.1."""
import math


def read_log(path):
    raw = path.read_bytes()
    encoding = "utf-16" if raw.startswith((b"\xff\xfe", b"\xfe\xff")) else "utf-8-sig"
    return raw.decode(encoding, errors="replace")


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
