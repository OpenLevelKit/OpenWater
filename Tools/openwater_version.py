"""Use the runtime descriptor as the version source for agents and packages."""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def descriptor(name):
    path = ROOT / "Plugins" / name / f"{name}.uplugin"
    return json.loads(path.read_text(encoding="utf-8-sig"))


RUNTIME = descriptor("OpenWater")
VERSION = RUNTIME["VersionName"]
