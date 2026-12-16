"""Use the runtime descriptor as the version source for agents and packages."""
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def descriptor(name):
    path = ROOT / "Plugins" / name / f"{name}.uplugin"
    return json.loads(path.read_text(encoding="utf-8-sig"))


RUNTIME = descriptor("OpenWater")
VERSION = RUNTIME["VersionName"]
ARCHIVES = {
    "plugin": f"OpenWater-{VERSION}-plugin.zip",
    "source": f"OpenWater-{VERSION}-source.zip",
    "editor": f"OpenWater-{VERSION}-Win64-Editor.zip",
    "shipping": f"WaterLab-{VERSION}-Win64-Shipping.zip",
}
RECEIPT = f"OpenWater-{VERSION}-SHA256.txt"
WASM_VERSION = VERSION.split("-")[0] + "-wasm.1"
WASM_ARCHIVES = {"wasm": f"WaterLab-{WASM_VERSION}-Shipping.zip"}
WASM_RECEIPT = f"WaterLab-{WASM_VERSION}-SHA256.txt"


def checksum_record(hashes, archives=ARCHIVES):
    return "".join(f"{hashes[kind]}  {name}\n" for kind, name in archives.items()).encode("ascii")
