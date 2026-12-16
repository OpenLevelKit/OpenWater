"""Exercise the public Shipping page, scene selector and simulation in a real WebGPU browser."""
import argparse
from collections import deque
from contextlib import contextmanager
import math
from pathlib import Path
import re
import runpy
import subprocess
import sys
from threading import Thread
import time
from urllib.parse import urlencode, urlsplit


LAB = ("sink", "drain", "breach", "beach", "river", "lake", "dam")
SCENES = {
    "cove": "Shore", "creek": "Creek", "inlet": "Inlet", "falls": "Falls",
    "launch": "Survey", "buoy": "Survey", "dive": "Shore", "breakers": "Shore",
    "tank": "Creek", "outlet": "Creek", **dict.fromkeys(LAB, "Lab"),
}


class Failed(Exception):
    pass


def require(ok, message):
    if not ok:
        raise Failed(message)


@contextmanager
def address(args):
    if args.url:
        url = urlsplit(args.url)
        require((url.scheme == "https" or (url.scheme == "http" and url.hostname == "127.0.0.1"))
                and url.hostname and not (url.username or url.password or url.query or url.fragment)
                and url.path.endswith("/"), "Expected an HTTPS or loopback folder URL")
        yield args.url
        return
    require(args.engine and (args.stage / "index.html").is_file(), "Supply --engine and a packaged --stage")
    server = args.engine / "Engine/Platforms/Wasm/Build/Tools/web/serve.py"
    # Keep the server alive only for the test and let the OS choose the port.
    command = [sys.executable, str(server), "--root", str(args.stage), "--immutable",
               "--bind", "127.0.0.1", "--port", "0"]
    with subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL) as child:
        drain = None
        try:
            match = re.match(rb"serve: (http://127\.0\.0\.1:\d+/) ", child.stdout.readline())
            require(match, "Engine loopback server did not start")
            # Discard request logs while the server runs so the pipe never fills.
            drain = Thread(target=deque, args=(child.stdout, 0))
            drain.start()
            yield match[1].decode("ascii")
        finally:
            if child.poll() is None:
                child.terminate()
            if drain:
                drain.join(timeout=5)


def check_host(engine, base):
    """Run Epic's checks with a descriptive HTTP user agent, including all container hashes."""
    from openwater_version import WASM_VERSION
    path = engine / "Engine/Platforms/Wasm/Build/Tools/deploy/webdoctor.py"
    require(path.is_file(), "UE 5.9 Wasm host checker not found")
    tool = runpy.run_path(str(path))
    # Cloudflare can return 1010 for the generic Python-urllib agent. This
    # opener belongs to webdoctor. Keep its address, TLS and redirect checks.
    agent = f"OpenWater-WaterLab/{WASM_VERSION} (+https://github.com/OpenLevelKit/OpenWater)"
    tool["OPENER"].addheaders = [("User-Agent", agent)]
    report = tool["doctor"](base, hash_containers=True)
    failed = [row["check"] for row in report["checks"] if not row["pass"]]
    for name in failed:
        print("Failed host check:", name)
    require(report["pass"] and report["checks"] and not failed, "WebAssembly host verification failed")
    print(f"Passed {len(report['checks'])} Unreal host checks")


def sample(text):
    fields = dict(item.split("=", 1) for item in text.split()[1:])
    row = {name: float(value) for name, value in fields.items() if name != "scene"}
    require(all(math.isfinite(value) for value in row.values()), "Nonfinite browser sample")
    row["scene"] = fields["scene"]
    return row


def validate(scene, state):
    require(state["scene"] == SCENES[scene], "Wrong Unreal scene")
    if scene in LAB:
        require(state["preset"] == LAB.index(scene), "Wrong lab preset")
    else:
        require(state["portable"] == 1, "Portable water material inactive")
        for key, active in (("tank", scene in ("tank", "outlet")), ("sides", scene in ("tank", "outlet")),
                            ("launch", scene in ("launch", "buoy")), ("buoy", scene == "buoy"),
                            ("outlet", scene == "outlet"), ("breakers", scene == "breakers"),
                            ("underwater", scene == "dive")):
            require(state[key] == active, f"Unexpected {key} state")
    require(state["litres"] > 0, "Empty domain")
    require(state["error"] <= max(.01, .0002 * (state["litres"] + state["removed"])),
            "Volume ledger out of tolerance")


def exercise(page, base, scene, tier, shots):
    rows, failures, tiers = [], [], set()

    def log(message):
        text = message.text
        if text.startswith("WATERLAB scene="):
            try:
                rows.append(sample(text))
            except (Failed, KeyError, ValueError):
                failures.append("Invalid WaterLab sample")
        if match := re.search(r"WebGPU tier: (\w+)", text):
            tiers.add(match[1])
        if message.type == "error" or re.search(r"(?:PAGE STOP|WebGPU (?:validation )?error|Fatal error:)", text, re.I):
            failures.append("Browser or WebGPU error")

    page.on("console", log)
    page.on("pageerror", lambda _: failures.append("Page error"))
    page.on("response", lambda r: failures.append(f"HTTP {r.status}") if r.status >= 400 else None)
    page.add_init_script("""
        window.waterFrames = {}
        for (const name of ['ue-ready', 'ue-first-canvas-frame']) {
          addEventListener(name, () => { window.waterFrames[name] = performance.now() })
        }
    """)
    query = {"scene": scene, "tier": tier, "check": 1, "tab": "browser"}
    if scene == "cove":
        # Even a link to a known demo cannot pass another scene's command line.
        query["args"] = "-WaterSurvey"
    page.goto(base + "?" + urlencode(query), wait_until="domcontentloaded", timeout=60000)
    require(page.evaluate("crossOriginIsolated && !!navigator.gpu"), "Missing isolation or WebGPU")

    def wait(predicate, reason, timeout=12):
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            if failures:
                raise Failed(failures[0])
            if rows and predicate(rows[-1]):
                return rows[-1]
            page.wait_for_timeout(100)
        raise Failed(reason)

    def key(name, predicate):
        frame = rows[-1]["frame"]
        page.keyboard.press(name, delay=125)
        return wait(lambda row: row["frame"] > frame and predicate(row), "Key did not take effect: " + name)

    first = wait(lambda _: True, "No WaterLab samples from Shipping", 180)
    page.locator("#cover").wait_for(state="hidden", timeout=30000)
    page.locator("#waterlab summary").wait_for(state="visible", timeout=5000)
    row = wait(lambda r: r["time"] > first["time"] + .2 and r["frame"] > first["frame"], "Simulation stalled")
    validate(scene, row)
    require(tiers == {tier}, "Unexpected renderer or silent fallback")
    events = page.evaluate("window.waterFrames")
    require("ue-ready" in events and "ue-first-canvas-frame" in events, "Engine did not present a frame")
    require(page.locator('meta[name="ue-query-args"]').get_attribute("content") == "off", "Unsafe link arguments")
    if shots:
        shots.mkdir(exist_ok=True, parents=True)
        page.screenshot(path=shots / f"{scene}-{tier}.png")

    if scene in ("sink", "cove"):
        page.locator("#waterlab summary").click()
        page.get_by_role("button", name="Pause / resume").click()
        paused = wait(lambda r: r["paused"], "On-screen pause did not take effect")
        still = wait(lambda r: r["frame"] > paused["frame"], "No frames while paused")
        require(still["time"] == paused["time"], "Clock advanced while paused")
        page.locator("#waterlab summary").click()
        page.locator("#waterlab summary").blur()
        key("Space", lambda r: not r["paused"] and r["time"] > paused["time"])
    if scene == "sink":
        key("b", lambda r: r["broken"])
        key("r", lambda r: not r["broken"])
        key("2", lambda r: r["preset"] == 1 and r["removed"] > 0)
    elif scene == "breach":
        wait(lambda r: r["broken"], "Sink failed to break")
    elif scene == "drain":
        wait(lambda r: r["removed"] > 0, "Drain did not remove water")
    elif scene == "dive":
        key("u", lambda r: not r["underwater"])
    elif scene not in LAB:
        key("c", lambda r: r["camera"] != row["camera"])
        key("o", lambda r: r["optics"] != row["optics"])
    if scene == "outlet":
        pair = wait(lambda r: r["removed"] > 1, "No water transferred", 40)
        validate(scene, pair)
        require(abs(pair["removed"] - pair["received"]) < .001, "Unequal outlet transfer")
        closed = key("v", lambda r: r["closed"])
        settled = wait(lambda r: r["time"] > closed["time"] + 1.4, "Valve did not settle")
        later = wait(lambda r: r["time"] > settled["time"] + .3, "Clock stopped with valve shut")
        require(settled["removed"] == later["removed"], "Leak after valve closed")
        key("r", lambda r: r["removed"] == 0 and r["received"] == 0)
    if failures:
        raise Failed(failures[0])
    print(f"{tier} {scene} passed   ready {events['ue-ready']/1000:.2f} s   samples {len(rows)}", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--stage", type=Path)
    source.add_argument("--url")
    parser.add_argument("--engine", type=Path)
    parser.add_argument("--host-only", action="store_true",
                        help="Run the UE 5.9 Web Doctor and hash containers. Requires --url and --engine.")
    parser.add_argument("--browser", choices=("chrome", "msedge"), default="chrome")
    parser.add_argument("--tier", nargs="+", choices=("forward", "deferred"), default=["forward", "deferred"])
    parser.add_argument("--scene", nargs="+", choices=SCENES, default=list(SCENES))
    parser.add_argument("--shots", type=Path)
    args = parser.parse_args()
    if args.host_only:
        if not (args.url and args.engine):
            parser.error("--host-only requires --url and --engine")
        with address(args) as base:
            check_host(args.engine, base)
        return 0
    from playwright.sync_api import sync_playwright
    failed = 0
    with address(args) as base, sync_playwright() as api:
        browser = api.chromium.launch(channel=args.browser)
        for tier in args.tier:
            context = browser.new_context(viewport={"width": 1280, "height": 720})
            for scene in args.scene:
                page = context.new_page()
                try:
                    exercise(page, base, scene, tier, args.shots)
                except Exception as error:
                    failed += 1
                    print(tier, scene, "failed", str(error) if isinstance(error, Failed) else type(error).__name__, flush=True)
                finally:
                    page.close()
            context.close()
        browser.close()
    return int(failed > 0)


if __name__ == "__main__":
    sys.exit(main())
