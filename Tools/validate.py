"""Run the Windows regression suites serially. Use --plan to inspect commands on any OS."""
import argparse
from datetime import datetime, timezone
import json
import os
import shutil
import subprocess
import sys
import time

from check_dive import DETAIL_FRAMES, DIVE_FRAMES, PORTABLE_FRAMES, WINDOW_FRAMES
from check_falls import FOAM_SEQUENCE
from check_mobile_water import MOTION_START, MOTION_COUNT
from check_portable import IMPACT_FRAMES
from check_rays import CAMERAS as RAY_CAMERAS
from check_stereo import MODES as STEREO_MODES
from check_ripples import (CREEK_FRAMES, CREST_FRAMES, CROSSING_FRAMES, DESCENT_FRAMES,
                           GLARE_FRAMES, INLET_FRAMES, LAUNCH_FRAMES, OPENING_FRAMES, SUNSET_FRAMES)
from openwater_version import ROOT, VERSION

SUITES = ("portable", "engine", "dynamics", "appearance", "vulkan", "mobile", "distribution")
EXTRA_SUITES = ("rays", "stereo")
SCENES = ("Creek", "Shore", "Falls", "Inlet", "Survey")


def plan(suites, skip_build=False):
    """Share the Development targets and add Shipping for distribution."""
    ps = [shutil.which("pwsh.exe") or "powershell.exe", "-NonInteractive", "-NoLogo", "-File"]
    lab = ps + ["Tools/lab.ps1"]
    creek = ps + ["Tools/creek.ps1"]
    python = [sys.executable]

    def capture_frames(view, frames, mode, height=1080):
        host="-Packaged" if mode=="Packaged" else "-SkipBuild"
        capture=f"./Tools/creek.ps1 Reel {view} {host} -SampleFrames {frames}"
        if mode and mode!="Packaged":
            capture+=" -"+mode
        if height!=1080:
            capture+=f" -Height {height}"
        return ps[:-1]+["-Command",capture]

    def opening(name, height=1080, mode="", *, descent=False):
        last=DESCENT_FRAMES[-1] if descent else OPENING_FRAMES[-1]
        frames=f"(({OPENING_FRAMES.start}..{last})+({DETAIL_FRAMES.start}..{DETAIL_FRAMES[-1]}))"
        dive=f"build/Shore/{mode}/Dive" if mode else "build/Shore/Dive"
        check=python+["Tools/check_ripples.py","--opening"]
        detail=python+["Tools/check_dive.py","--detail","--folder",dive]
        source=[]
        if mode=="MobilePreview":
            check+=["--mobile"]
            detail+=["--portable"]
        elif mode in ("RayTracing","Vulkan","Packaged"):
            size=f"{height}p/" if height!=1080 else ""
            source=[f"{dive}/{size}Samples"]
            check+=source
        elif mode:
            raise ValueError(f"Unknown opening renderer {mode}")
        if height!=1080:
            check+=["--height",str(height)]
            detail+=["--height",str(height)]
        yield name+"-frames", capture_frames("-Underwater",frames,mode,height)
        yield name+"-ledge", check
        if descent:
            yield name+"-descent", python+["Tools/check_ripples.py","--descent"]+source
        yield name+"-detail", detail

    def sunset_reel(name, mode=""):
        frames=",".join(map(str,(*CREST_FRAMES,*SUNSET_FRAMES)))
        source=[f"build/Shore/{mode}/Breakers/Samples"] if mode else []
        yield name+"-frames", capture_frames("-Scene Shore -Breakers",frames,mode)
        yield name+"-crest", python+["Tools/check_ripples.py","--crest"]+source
        yield name+"-ripples", python+["Tools/check_ripples.py","--sunset"]+source

    def creek_reel(name, mode=""):
        frames = f"({CREEK_FRAMES.start}..{CREEK_FRAMES[-1]})"
        source = [f"build/Creek/{mode}/Samples"] if mode else []
        yield name+"-frames", capture_frames("-Scene Creek",frames,mode)
        yield name+"-stone", python+["Tools/check_ripples.py","--creek"]+source

    def launch_glare(name, mode=""):
        # The four-second reel cuts away at 120. Keep camera 0 on the
        # same patch until the hull and its wake have both passed.
        start,count = LAUNCH_FRAMES.start,len(LAUNCH_FRAMES)
        host = "-Packaged" if mode=="Packaged" else "-SkipBuild"
        capture = creek + ["Capture","-Scene","Survey",host,"-Frame",str(start),"-ClipFrames",str(count)]
        if mode and mode!="Packaged":
            capture.append("-"+mode)
        output = f"build/Survey/{mode+'/' if mode else ''}Frame{start}/Clip{count}"
        yield name+"-glare-frames", capture
        yield name+"-glare-check", python + ["Tools/check_ripples.py","--glare",output]

    def motion_controls(name, mode):
        yield from creek_reel(name+"-creek",mode)
        yield from opening(name+"-opening",mode=mode,descent=True)
        yield from sunset_reel(name+"-sunset",mode)
        yield from launch_glare(name,mode)

    def crossing(name,options="",folder=None,reflection=False):
        samples = (*OPENING_FRAMES,*PORTABLE_FRAMES) if folder else DIVE_FRAMES
        ids = ",".join(map(str,samples))
        yield name+"-frames", ps[:-1]+["-Command",
                f"./Tools/creek.ps1 Reel -Underwater -SkipBuild {options} -SampleFrames {ids}"]
        control = ",".join(map(str,(82,*WINDOW_FRAMES)))
        yield name+"-window-control", ps[:-1]+["-Command",
                f"./Tools/creek.ps1 Reel -Underwater -SkipBuild {options} -NoView -SampleFrames {control}"]
        flag = ["--portable","--folder","build/Shore/"+folder+"/Dive"] if folder else []
        yield name+"-crossing", python+["Tools/check_dive.py","--samples"]+flag
        if folder:
            mobile = ["--mobile"] if folder.startswith("MobilePreview") else []
            yield name+"-opening", python+["Tools/check_ripples.py","--opening","build/Shore/"+folder+"/Dive/Samples"]+mobile
        if reflection:
            yield name+"-ambient", ps[:-1]+["-Command",
                f"./Tools/creek.ps1 Reel -Underwater -SkipBuild {options} -NoBed -SampleFrames 82"]
            yield name+"-reflection", python+["Tools/check_dive.py","--reflection"]+flag

    if "portable" in suites:
        yield "solver", ps + ["Tools/test.ps1"]
        yield "render-logs", ps + ["Tests/test_render_checks.ps1"]
        yield "metrics", python + ["Tests/test_metrics.py"]
        yield "release-checks", python + ["Tests/test_release.py"]
        yield "wasm-checks", python + ["Tests/test_wasm.py"]
        yield "publication-checks", python + ["Tests/test_publish_release.py"]
        yield "windows-paths", ps + ["Tests/test_windows_paths.ps1"]
        yield "verification-cleanup", python + ["Tests/test_verification.py"]
        yield "solver-privacy", python + ["Tools/release_check.py", "build/water.exe"]
        yield "archives", python + ["Tools/package.py"]
    if set(suites) - {"portable"} and not skip_build:
        yield "build", lab + ["Build"]
    if "engine" in suites:
        yield "server", lab + ["Server","-SkipBuild"]
        yield "d3d12", lab + ["Test", "-SkipBuild"]
        yield "d3d11", lab + ["Test", "-SM5", "-SkipBuild"]
        yield "mcp", lab + ["MCP", "-SkipBuild"]
    if "dynamics" in suites:
        yield "narrow-creek", creek + ["Profile","-Scene","Creek","-Widths","384","-GridRows","160","-SkipBuild"]
        for action in ("Swash", "Breakers", "Delivery", "Exchange", "Wake", "Buoyancy", "Slosh", "Drain", "Dive", "Precision", "Pick"):
            yield action.lower(), creek + [action, "-SkipBuild"]
        # PowerShell -File does not bind native command-line arrays.
        yield "outlet-frame", ps[:-1] + ["-Command",
                "./Tools/creek.ps1 Reel -Outlet -SkipBuild -SampleFrames 232"]
        yield "outlet-grate", python + ["Tools/check_outlet.py","--reel","build/Creek/Outlet/Samples/Frame0232.png"]
        yield from crossing("dive",reflection=True)
    for suite in ("appearance", "vulkan"):
        if suite not in suites:
            continue
        vk = suite == "vulkan"
        if vk:
            yield "vulkan-sm6", lab + ["Test", "-Vulkan", "-SkipBuild"]
            yield from motion_controls("vulkan","Vulkan")
        for scene in ("Survey",) if vk else SCENES:
            name = f"{suite}-{scene.lower()}"
            for mode in ("Compare", "Effects"):
                args = creek + [mode, "-Scene", scene, "-SkipBuild"]
                yield f"{name}-{mode.lower()}", args + (["-Vulkan"] if vk else [])
            check = python + ["Tools/check_render.py", "--scene", scene]
            yield name, check + (["--vulkan"] if vk else [])
    falls = f"({FOAM_SEQUENCE.start}..{FOAM_SEQUENCE[-1]})"
    if "closeups" in suites or "appearance" in suites:
        # Run the same 1080p edge and ripple checks once in either suite.
        yield "cove-bed", capture_frames("-Underwater -NoView -HideSurface","0","")
        yield "cove-normals", capture_frames("-Underwater -BedNormals","0,24","")
        yield "cove-shelf", python+["Tools/check_ripples.py","--shelf"]
        yield from opening("opening",descent=True)
        yield from launch_glare("appearance")
        yield "creek-bed", capture_frames("-Scene Creek -HideSurface","0,30,113","")
        yield from creek_reel("creek")
        inlet = f"({INLET_FRAMES.start}..{INLET_FRAMES[-1]})"
        yield "inlet-frames", capture_frames("-Scene Inlet",inlet,"")
        yield "inlet-reflections", python+["Tools/check_ripples.py","--inlet"]
        yield "falls-frames", capture_frames("-Scene Falls",falls,"")
        yield "falls-foam", python+["Tools/check_falls.py","--foam-motion","build/Falls/Samples"]
        eye = creek + ["Capture", "-Scene", "Shore", "-Underwater", "-SkipBuild"]
        yield "crossing-frames", eye + ["-Frame", str(CROSSING_FRAMES[0]), "-ClipFrames", str(len(CROSSING_FRAMES))]
        yield "crossing-ripples", python + ["Tools/check_ripples.py", "--crossing"]
        waterline = eye + ["-Frame", "343"]
        yield "waterline-frame", waterline
        yield "waterline-ripples", python + ["Tools/check_ripples.py"]
        yield "ledge-frame", creek + ["Capture","-Scene","Shore","-SkipBuild","-Camera","3","-Frame","343","-HideBreakers"]
        yield "ledge-shadow", python + ["Tools/check_ripples.py","--ledge"]
        yield from sunset_reel("sunset")
    if "appearance" in suites:
        yield "comparison-clips", python + ["Tools/gallery.py","--check-pairs"]
        yield "transmission", creek + ["Transmission","-SkipBuild"]
        for pct in (50, 100):
            for mode in ("Layer","Solid"):
                yield f"transmission-{mode.lower()}-{pct}", creek + ["Capture","-LayerMode",mode,"-SkipBuild",
                        "-Waves","Off","-Frame","343","-InputPercent",str(pct)]
        yield "transmission-scale", python + ["Tools/check_transmission.py","--scale"]
        for height in (720,1440,2160):
            yield from opening(f"opening-{height}",height)
        for pct in (50, 100):
            yield f"waterline-{pct}", waterline + ["-InputPercent", str(pct)]
        yield "waterline-scale", python + ["Tools/check_ripples.py", "--scale"]
    if "mobile" in suites:
        for i in range(7):
            yield f"preview-{i}", lab + ["Capture", "-MobilePreview", "-GPU", "-SkipBuild", "-Scene", str(i)]
        rock = creek + ["Capture","-SkipBuild","-Scene","Shore","-HideBreakers","-HideFoam","-Camera","1"]
        for path in ("Forward","DeferredFallback","Deferred"):
            view = rock + ["-Frame","211","-MobilePath",path]
            yield "mobile-water-"+path.lower(), view
            if path!="Deferred":
                yield "mobile-water-"+path.lower()+"-distortion", view+["-MobileDistortion"]
        yield "mobile-water-check", python + ["Tools/check_mobile_water.py"]
        clip = rock + ["-Frame",str(MOTION_START),"-ClipFrames",str(MOTION_COUNT)]
        for path in ("DeferredFallback","Deferred"):
            yield "mobile-wave-"+path.lower(), clip+["-MobilePath",path]
        yield "mobile-wave-distortion", clip+["-MobilePath","DeferredFallback","-MobileDistortion"]
        yield "portable-wave", clip+["-Portable"]
        yield "mobile-wave-check", python + ["Tools/check_mobile_water.py","--motion","--portable"]
        yield from opening("mobile-opening-720",720,"MobilePreview")
        for name,mode in (("portable", "-Portable"), ("mobile", "-MobilePreview")):
            check = python + ["Tools/check_portable.py"] + (["--mobile"] if mode=="-MobilePreview" else [])
            yield name+"-creek", creek + ["Effects", mode, "-SkipBuild"]
            yield name+"-creek-check", check
            for case in ("Tank", "Outlet"):
                yield name+"-"+case.lower(), creek+["Capture", mode, "-"+case, "-Camera", "1",
                                                    "-Frame", "222", "-SkipBuild"]
            yield name+"-narrow-creek", creek+["Profile",mode,"-Scene","Creek","-Widths","64","-GridRows","32","-SkipBuild"]
            yield from crossing(name+"-dive",mode,"Portable" if mode=="-Portable" else "MobilePreview",
                                reflection=mode=="-MobilePreview")
            for action in ("Delivery","Swash","Exchange","Breakers","Dive","Precision"):
                yield name+"-"+action.lower(), creek + [action,mode,"-SkipBuild"]
            for scene in ("Shore","Inlet","Survey"):
                yield name+"-"+scene.lower(), creek + ["Capture", mode, "-Scene", scene, "-SkipBuild"]
            survey=creek+["Capture",mode,"-Scene","Survey","-SkipBuild"]
            yield name+"-survey-unloaded", survey+["-NoLoad"]
            yield name+"-survey-buoy", survey+["-Buoy"]
            yield name+"-glare-frames", survey+["-Frame",str(GLARE_FRAMES.start),"-ClipFrames",str(len(GLARE_FRAMES))]
            yield name+"-glare-check", check+["--glare"]
            if mode=="-MobilePreview":
                for path in ("Forward","Deferred"):
                    yield from crossing("mobile-dive-"+path.lower(),"-MobilePath "+path,"MobilePreview/"+path)
                yield from crossing("mobile-dive-bend","-MobileDistortion","MobilePreview/Distortion")
                yield from crossing("mobile-dive-forward-bend","-MobilePath Forward -MobileDistortion",
                                    "MobilePreview/Forward/Distortion")
                yield "mobile-survey-shade", survey+["-NoShallows"]
                yield "mobile-impact-frames", creek+["Capture",mode,"-Scene","Inlet","-SkipBuild",
                        "-Frame",str(IMPACT_FRAMES.start),"-ClipFrames",str(len(IMPACT_FRAMES))]
                yield "mobile-impact-check", check+["--impact"]
                yield "mobile-falls-frames", ps[:-1]+["-Command",
                        f"./Tools/creek.ps1 Reel -Scene Falls -MobilePreview -SkipBuild -SampleFrames {falls}"]
                yield "mobile-falls-contact", python+["Tools/check_falls.py","--landing-motion","build/Falls/MobilePreview/Samples"]
                sunset = creek + ["Reel",mode,"-Scene","Shore","-SkipBuild","-SampleFrames","340"]
                yield "mobile-film", sunset
                yield "mobile-film-control", sunset+["-Solver","FirstOrder"]
            yield name+"-coast-check", check + ["--coast"]
            yield name+"-profile", creek+["Profile",mode,"-Scene","Survey","-SkipBuild"]
    if "stereo" in suites:
        for mode in STEREO_MODES:
            name = "stereo-"+mode.lower()
            view = creek+["Capture","-Scene","Shore","-Waves","Off","-Frame","343","-SkipBuild","-Stereo",mode]
            for pct in (50,100):
                for layer in ("Layer","Solid"):
                    yield f"{name}-{layer.lower()}-{pct}",view+["-InputPercent",str(pct),"-LayerMode",layer]
            shot = view+["-InputPercent","100"]
            yield name+"-empty",shot+["-LayerMode","Empty"]
            for z in (0,-45):
                dive = shot+["-Underwater","-EyeCM",str(z)]
                yield f"{name}-eye{z}",dive
                yield f"{name}-eye{z}-control",dive+["-NoView"]
        yield "stereo-check",python+["Tools/check_stereo.py"]
    if "rays" in suites:
        yield "dxr-tests", lab + ["Test", "-RayTracing", "-SkipBuild"]
        yield "dxr-mcp", lab + ["MCP", "-RayTracing", "-SkipBuild"]
        yield from motion_controls("dxr","RayTracing")
        still = creek + ["Capture", "-Scene", "Shore", "-SkipBuild"]
        path = ["-PathSamples", "96"]
        for title, shot in RAY_CAMERAS.items():
            view = creek + ["Capture", "-SkipBuild", "-Scene", shot.scene,
                            "-FilmFrame" if shot.film else "-Frame", str(shot.frame)]
            if shot.option:
                view.append("-"+shot.option)
            yield f"dxr-{title}-lumen", view
            yield f"dxr-{title}-hardware", view + ["-RayTracing"]
            yield f"dxr-{title}-path", view + path
        yield "dxr-raw", still + ["-Frame", "343", "-RawPath"] + path
        yield "dxr-flat", still + ["-Frame", "343", "-FlatControl"] + path
        yield "dxr-earlier", still + ["-Frame", "247"] + path
        yield "dxr-images", python + ["Tools/check_rays.py"]
    if "distribution" in suites:
        yield "isolated", ps + ["Tools/verify_plugin.ps1"]
        yield "cooked", ps + ["Tools/standalone.ps1", "-SkipBuild"]
        yield "cooked-daylight", python + ["Tools/check_render.py", "--packaged"]
        for case in ("tank","outlet"):
            yield "cooked-"+case, python + [f"Tools/check_{case}.py", "--packaged"]
        yield from motion_controls("cooked","Packaged")
        yield "shipping", ps + ["Tools/standalone.ps1", "-Shipping"] + (["-SkipBuild"] if skip_build else [])
        yield "release-checksums", ps + ["Tools/verify_release.ps1", "-Record"]


def run(steps, folder):
    folder.mkdir(parents=True)
    report = dict(version=VERSION, status="running", planned=len(steps), steps=[])
    output = folder / "report.json"

    def save():
        temp = output.with_suffix(".tmp")
        temp.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
        temp.replace(output)

    print(output, flush=True)
    for name, command in steps:
        step = dict(name=name, command=command, log=f"{name}.log", status="running")
        report["steps"].append(step)
        save()
        start = time.monotonic()
        print(f"Running {name}", flush=True)
        with (folder / step["log"]).open("wb") as stream:
            try:
                env = None
                if name in ("isolated", "release-checksums"):
                    env = dict(os.environ, OPENWATER_VALIDATION_RUN=folder.name)
                code = subprocess.run(command, cwd=ROOT, env=env, stdout=stream, stderr=subprocess.STDOUT).returncode
            except OSError as error:
                stream.write(str(error).encode("utf-8"))
                code = 1
            except KeyboardInterrupt:
                step["status"] = report["status"] = "interrupted"
                save()
                return 130
        step.update(seconds=round(time.monotonic()-start, 3), exit_code=code,
                    status="failed" if code else "passed")
        if code:
            report["status"] = "failed"
            save()
            print(f"Check {folder / step['log']}", file=sys.stderr)
            return 1
    report["status"] = "passed"
    save()
    print(f"Passed {len(steps)} checks", flush=True)
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--suite", nargs="+", choices=(*SUITES, *EXTRA_SUITES, "closeups", "all"), default=["portable"])
    parser.add_argument("--skip-build", action="store_true", help="Reuse current editor and game targets")
    parser.add_argument("--plan", action="store_true", help="Print the job list as JSON without running anything")
    args = parser.parse_args()
    # DXR needs compatible hardware. Stereo builds extra shader permutations.
    cases = list(args.suite)
    if "all" in cases:
        cases = [*SUITES, *(name for name in EXTRA_SUITES if name in cases)]
    steps = list(plan(cases, args.skip_build))
    if args.plan:
        print(json.dumps(dict(steps), indent=2))
        return 0
    stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%S.%fZ")
    return run(steps, ROOT / "build" / "validation" / stamp)


if __name__ == "__main__":
    sys.exit(main())
