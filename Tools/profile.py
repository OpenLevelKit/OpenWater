"""Summarize CPU and GPU timestamps from a WaterLab development capture, with no raw host metadata."""
import csv
from itertools import islice
import json
import math
import re
from pathlib import Path
import statistics
import sys

from unreal_log import read_log, stereo_mode

def profile(path, width, projected=False, buoy=False, breakers=False, layer=False, outlet=False,
            portable=False, coast=False, mobile=False, distortion=False, underwater=False, grid_rows=None):
    csv.field_size_limit(64 * 1024 * 1024)
    with path.open(encoding="utf-8-sig", newline="") as stream:
        rows = list(islice(csv.DictReader(stream), 100, 340))
    if len(rows) != 240:
        raise RuntimeError(f"Short capture in {path.name}")
    results = {}
    names = ("GPU/OpenWaterSolver", "GPU/OpenWaterSurface",
                 "GPU/SingleLayerWaterDepthPrepass", "GPU/SingleLayerWater",
                 "GPU/LumenReflections", "GPU/NaniteVisBuffer", "GPU/NaniteBasePass", "GPU/ShadowDepths",
                 "GPU/ShadowProjection", "GPU/Postprocessing", "GPUTime", "FrameTime",
                 "GameThreadTime", "RenderThreadTime", "RHIThreadTime")
    if portable:
        names=("OpenWater/GameThread/CPUIntegration", "OpenWater/GameThread/CPURefresh",
               "FrameTime", "GameThreadTime", "RenderThreadTime", "GPUTime")
        # These two intervals are included in CPURefresh.
        names+=tuple(key for key in ("OpenWater/GameThread/CPUFoam","OpenWater/GameThread/CPUUpload")
                     if key in rows[0])
        if "GPU/Postprocessing" in rows[0]:
            names+=("GPU/Postprocessing",)
        if coast:
            names+=("WaterLab/GameThread/Coast",)
        if mobile:
            names+=("GPU/MobileSceneRender",)
        else:
            names+=("GPU/SingleLayerWater","GPU/SingleLayerWaterDepthPrepass")
        if distortion:
            names+=("OpenWater/GameThread/CPUDistortion",)
        if underwater:
            names+=("OpenWater/GameThread/CPUUnderwater",)
    # A masked waterfall and its translucent spray touch different passes.
    # Include the available whole-scene timings for matched comparisons.
    optional = ("GPU/Prepass", "GPU/Basepass", "GPU/Translucency", "GPU/TranslucentLighting")
    names += tuple(key for key in optional if key in rows[0])
    if outlet:
        names += ("GPU/OpenWaterOutlet",)
    if layer:
        names += ("GPU/OpenWaterDepth",)
    if breakers:
        names += ("OpenWater/GameThread/CPUBreakerUpload" if portable else "GPU/OpenWaterBreakers",)
    if projected:
        names += ("GPU/OpenWaterCaustics",)
    if buoy:
        names += ("OpenWater/GameThread/Buoyancy",)
    for name in names:
        if name not in rows[0]:
            raise RuntimeError(f"Missing timestamps for {name}")
        values = sorted(float(row[name]) for row in rows)
        if any(not math.isfinite(v) or v < 0 for v in values) or statistics.median(values) == 0:
            raise RuntimeError(f"Missing timestamps for {name}")
        results[name] = dict(median=round(statistics.median(values), 5),
                             p95=values[math.ceil(.95 * len(values)) - 1])
    # Count actual dispatches of intermittent passes. Including idle
    # zeros would erase both the meter and the probe cost.
    periodic = ["OpenWaterMeter"] if "GPU/OpenWaterMeter" in rows[0] else []
    if buoy and not portable:
        periodic.append("OpenWaterProbes")
    for counter in periodic:
        name = "GPU/"+counter
        if name not in rows[0]:
            raise RuntimeError(f"Missing timestamps for {name}")
        values = sorted(float(row[name] or 0) for row in rows)
        if any(not math.isfinite(v) or v < 0 for v in values):
            raise RuntimeError(f"Invalid {name} timings")
        active = [v for v in values if v > 0]
        if len(active) < 10:
            raise RuntimeError(f"Insufficient {name} timings")
        results[name] = dict(median=round(statistics.median(active), 5),
                             p95=active[math.ceil(.95 * len(active)) - 1], active_frames=len(active))
    return dict(width=width, height=grid_rows if grid_rows is not None else width*3//4, cell_metres=24/width,
                first_frame=100, sample_frames=len(rows), milliseconds=results)

def grid_height(text, width):
    grid=re.search(r"WaterLab: Grid (\d+) x (\d+), cell ([\d.]+) m",text)
    if (not grid or int(grid[1])!=width or not 32<=width<=1024 or
            not 24<=int(grid[2])<=1024 or abs(float(grid[3])-24/width)>1.e-6):
        raise ValueError("Missing or inconsistent simulation dimensions")
    return int(grid[2])

def metadata(path, width=None):
    text = read_log(path)
    def match(pattern):
        found = re.search(pattern,text)
        if not found:
            raise ValueError(f"Missing {pattern} in {path.name}")
        return found.groups()
    scene,x,y,camera,optics = match(r"WaterLab: View (\w+) (\d+) x (\d+), camera=(\d), optics=(\d)")
    scheduled,completed,slots = match(r"WaterLab: Profile scheduled=([\d.]+) seconds=([\d.]+) slots=(\d+)")
    scheduled,completed = float(scheduled),float(completed)
    portable = "WaterLab: Portable active=" in text
    if portable:
        match(r"WaterLab: Portable active=1 gpu=0 resident=0 ")
        if int(slots) or abs(scheduled-365/30)>.001:
            raise ValueError("Expected a CPU profile at the fixed final step")
    elif not 1 <= int(slots) <= 64:
        raise ValueError("Invalid resident substep budget")
    scale = float(match(r"WaterLab: r.ScreenPercentage=([\d.]+)")[0])
    dynamic = int(match(r"WaterLab: r.DynamicRes.OperationMode=(\d+)")[0])
    if scale!=100 or dynamic!=0 or abs(scheduled-completed)>.001:
        raise ValueError("Profile requires native resolution and completed solver work")
    if re.search(r"Failed to compile Material|Ensure condition failed|LogTemp: Error:",text):
        raise ValueError("Check render errors in "+path.name)
    if not portable and not all("WaterLab: "+setting+"=1" in text for setting in (
        "r.Lumen.Reflections.Allow","r.Lumen.DiffuseIndirect.Allow","r.DynamicGlobalIlluminationMethod",
        "r.Water.SingleLayer.Reflection","r.ReflectionMethod","r.Nanite")):
        raise ValueError("Expected the default Lumen and Nanite settings")
    settings = dict(scene=scene,substep_slots=int(slots),camera=int(camera),optics=int(optics),output=[int(x),int(y)],
                    screen_percent=scale,dynamic_resolution=False,
                    engine=match(r"LogInit: Engine Version: (\S+)")[0],
                    gpu=match(r"LogRHI:\s+Name: ([^\r\n]+)")[0].strip(),
                    driver=match(r"LogRHI:\s+Driver Version: ([^\r\n]+)")[0].strip(),
                    rhi=match(r"LogRHI: RHI (\w+) with Feature Level (\w+) is supported and will be used"),
                    scheduled_seconds=scheduled,completed_seconds=completed)
    stereo = stereo_mode(text)
    if stereo:
        settings["stereo"] = stereo
    if width is not None:
        settings["grid_rows"]=grid_height(text,width)
    if portable:
        settings["portable"]=True
        if settings["rhi"][1]=="ES3_1":
            deferred,fetch,fallback,hdr = match(r"WaterLab: Mobile deferred=([01]) fetch=([01]) fallback=([01]) hdr=([01])\b")
            settings["mobile"] = dict(deferred=bool(int(deferred)), framebuffer_fetch=bool(int(fetch)),
                                      water_fallback=bool(int(fallback)), hdr=bool(int(hdr)))
            if "WaterLab: Mobile distortion " in text:
                enabled,active = match(r"WaterLab: Mobile distortion enabled=([01]) active=([01])\b")
                if enabled!=active or (active=="1" and fallback=="0"):
                    raise ValueError("Unexpected mobile distortion")
                settings["mobile"]["distortion"] = active=="1"
            if "WaterLab: Mobile SSR camera roughness=" in text:
                settings["mobile"]["camera_ssr_roughness"] = float(match(r"WaterLab: Mobile SSR camera roughness=([\d.]+)")[0])
            for key in ("r.Mobile.AntiAliasing","r.SSR.Quality","r.SSR.MaxRoughness","r.Mobile.ScreenSpaceReflections.Intensity"):
                if "WaterLab: "+key+"=" in text:
                    settings["mobile"][key] = float(match(r"WaterLab: "+re.escape(key)+r"=([-\d.]+)")[0])
        if scene in ("Shore","Inlet","Survey"):
            receivers=int(match(r"WaterLab: Portable bed [^\r\n]+ receivers=(\d+)")[0])
            settings["shallow_receivers"]=receivers
    if "WaterLab: Solver " in text:
        settings["solver"] = match(r"WaterLab: Solver (FirstOrder|Limited)\b")[0]
    if "WaterLab: Paired basins " in text:
        from check_outlet import snapshot
        closed,ray=map(int,match(r"WaterLab: Paired basins 100 x 75 closed=([01]) sides=1 ray=([01])"))
        data = snapshot(text,380,closed)
        if not closed and not 48<data["out"]<54:
            raise ValueError("Unexpected outlet flow during profiling")
        settings["paired"] = dict(width=100,height=75,closed=bool(closed),ray=bool(ray))
    if "WaterLab: Tank " in text:
        w,h,drive,ray=map(int,match(r"WaterLab: Tank (\d+) x (\d+) drive=([01]) sides=1 ray=([01])"))
        seconds,error=map(float,match(r"WaterLab: Stroke seconds=([\d.]+) [^\r\n]*?error=([-\d.]+) stale=0"))
        if abs(seconds-380/30)>.0001 or abs(error)>.001:
            raise ValueError("Tank is behind schedule or lost water")
        settings["tank"] = dict(width=w,height=h,drive=bool(drive),ray=bool(ray))
    if "WaterLab: Transmission " in text:
        mode,active = match(r"WaterLab: Transmission (\w+) active=([01])")
        if (mode.endswith("Layer") or mode=="Faint") != bool(int(active)):
            raise ValueError("Wrong transmission mode")
        settings["transmission"] = mode
    if "WaterLab: Breaker spray=" in text:
        settings["breaker_spray"] = bool(int(match(r"WaterLab: Breaker spray=([01])")[0]))
    if "WaterLab: Displaced ray mesh created" in text:
        settings["ray_surface"] = True
        settings["hardware_lumen"] = bool(int(match(r"WaterLab: r\.Lumen\.HardwareRayTracing=([01])")[0]))
    if "WaterLab: r.AntiAliasingMethod=" in text:
        keys = ("r.AntiAliasingMethod","r.TSR.History.ScreenPercentage",
                "r.Water.SingleLayer.Reflection.Denoising","r.Water.SingleLayer.Reflection.DownsampleFactor",
                "r.Water.SingleLayer.ShadersSupportVSMFiltering","r.Water.SingleLayer.VSMFiltering",
                "r.Water.SingleLayer.DepthPrepass")
        settings["quality"] = {name: float(match(r"WaterLab: "+re.escape(name)+r"=([\d.]+)")[0]) for name in keys}
        # Older profiles recorded the factor without the checkerboard mode.
        for name in ("r.Water.SingleLayer.Reflection.DownsampleCheckerboard",
                     "r.Water.SingleLayer.RefractionDownsampleFactor"):
            if "WaterLab: "+name+"=" in text:
                settings["quality"][name] = float(match(r"WaterLab: "+re.escape(name)+r"=([\d.]+)")[0])
    if "WaterLab: r.Shadow.Virtual." in text:
        settings["virtual_shadows"] = bool(int(match(r"WaterLab: r\.Shadow\.Virtual\.Enable=([01])")[0]))
        settings["non_nanite_hzb"] = bool(int(match(r"WaterLab: r\.Shadow\.Virtual\.NonNanite\.UseHZB=([01])")[0]))
    if "WaterLab: Caustics" in text:
        active,strength=match(r"WaterLab: Caustics projected=([01]) strength=([\d.]+)")
        if bool(int(active)) != (float(strength)>0):
            raise ValueError("Unexpected projection strength")
        if int(active):
            settings["caustic_strength"]=float(strength)
    if scene in ("Shore","Inlet","Survey"):
        waves,sunset=match(r"WaterLab: Waves (\w+), sunset=(\d)")
        settings.update(waves=waves,sunset=bool(int(sunset)))
        if "WaterLab: Dive" in text:
            eye,active=match(r"WaterLab: Dive z=([-\d.]+) view=([01])")
            settings.update(eye_cm=float(eye),underwater=bool(int(active)))
            if int(active) and "WaterLab: Bed reflection=" in text:
                enabled,tile,gain=match(r"WaterLab: Bed reflection=([01]) tile=([\d.]+) gain=([\d.]+)")
                settings["reflected_bed"] = dict(tile_metres=float(tile), brightness=float(gain)) if int(enabled) else None
    if scene=="Creek" and "WaterLab: Creek supply=" in text:
        supply,demand=map(float,match(r"WaterLab: Creek supply=([\d.]+) demand=([\d.]+)"))
        settings.update(supply_m3_per_s=supply,demand_m3_per_s=demand)
    if scene=="Inlet":
        supply,initial,amplitude,period=map(float,match(
            r"WaterLab: Inlet supply=([\d.]+) initial=([\d.]+) amplitude=([\d.]+) period=([\d.]+)"))
        settings.update(supply_m3_per_s=supply,initial_m3=initial,tide_amplitude_m=amplitude,tide_period_s=period)
    if scene=="Survey":
        load,length,beam,head,speed,spray=map(float,match(
            r"WaterLab: Launch load=([01]) length=([\d.]+) beam=([\d.]+) head=([\d.]+) speed=([\d.]+) spray=([01])"))
        if "WaterLab: Flotation" in text:
            mass,points=match(r"WaterLab: Flotation mass=([\d.]+) litres=[\d.]+ points=(\d+)")
            settings["buoy"] = dict(mass_kg=float(mass), points=int(points))
        settings.update(wake=bool(load),spray=bool(spray),length_m=length,beam_m=beam,head_m=head,speed_m_s=speed)
    if scene=="Falls":
        rate,duration,contact=map(float,match(r"WaterLab: Falls flow=([\d.]+) duration=([\d.]+) first=([\d.]+)"))
        settings.update(litres_per_second=rate,duration_seconds=duration,flight_seconds=contact)
    return settings

def matched(captures):
    """Reject different workloads before combining or comparing timings."""
    if len(captures) < 2:
        raise ValueError("Supply at least two captures")
    metadata = [{k: v for k,v in capture.items() if k not in ("milliseconds", "per_run_milliseconds")}
                for capture in captures]
    template = metadata[0]
    if "settings" not in template or any(record != template for record in metadata[1:]):
        raise ValueError("Mixed settings or missing metadata in profile series")
    passes = [capture["milliseconds"] for capture in captures]
    if any(record.keys() != passes[0].keys() for record in passes[1:]):
        raise ValueError("GPU passes differ between captures")
    for record in passes:
        for name, stats in record.items():
            if any(not math.isfinite(stats[k]) or stats[k] <= 0 for k in ("median", "p95")):
                raise ValueError(f"Invalid {name} timings in profile series")
    return template, passes


def combine(captures):
    """Take the median of each statistic across independent runs."""
    template, passes = matched(captures)
    if "runs" in template:
        raise ValueError("Cannot combine an already aggregated report")
    result = {}
    for name in passes[0]:
        result[name] = {k: round(statistics.median(record[name][k] for record in passes), 5)
                        for k in ("median", "p95")}
    return dict(**template, runs=len(passes), aggregation="median of runs",
                milliseconds=result, per_run_milliseconds=passes)


def compare(before, after):
    _, (baseline, candidate) = matched([before, after])
    changes = {}
    for name in baseline:
        changes[name] = {k: round(100 * (candidate[name][k] / baseline[name][k] - 1), 2)
                         for k in ("median", "p95")}
    return changes


if __name__ == "__main__":
    if sys.argv[1] == "--compare":
        before, after = (json.loads(Path(p).read_text(encoding="utf-8")) for p in sys.argv[2:])
        print(json.dumps({"time_change_percent":compare(before, after)}, indent=2))
        sys.exit(0)
    if sys.argv[1] == "--combine":
        output, *inputs = sys.argv[2:]
        captures = [json.loads(Path(path).read_text(encoding="utf-8")) for path in inputs]
        summary = combine(captures)
    else:
        capture, width, output, *log = sys.argv[1:]
        settings = metadata(Path(log[0]),int(width)) if log else {}
        summary = profile(Path(capture), int(width),
                          grid_rows=settings.pop("grid_rows",None),
                          portable=settings.get("portable",False), coast="shallow_receivers" in settings,
                          mobile=settings.get("rhi",("", ""))[1]=="ES3_1",
                          distortion=settings.get("mobile",{}).get("distortion",False),
                          underwater=settings.get("underwater",False),
                          projected=any(k in settings for k in ("caustic_strength","tank","paired")),
                          outlet="paired" in settings and not settings["paired"]["closed"],
                          buoy="buoy" in settings, breakers=(settings.get("breaker_spray",False)
                              if settings.get("portable") else "breaker_spray" in settings),
                          layer=settings.get("transmission") in ("Layer", "PosedLayer", "Faint"))
        if log:
            summary["settings"] = settings
            summary["substep_slots"] = summary["settings"].pop("substep_slots")
            if not settings.get("portable") and "GPU/OpenWaterMeter" not in summary["milliseconds"]:
                raise ValueError("Missing OpenWater meter GPU timer")
    Path(output).write_text(json.dumps(summary, indent=2) + "\n", encoding="utf-8")
    solver="OpenWater/GameThread/CPUIntegration" if summary.get("settings",{}).get("portable") else "GPU/OpenWaterSolver"
    print(summary["width"], "x", summary["height"], "solver median / p95 ms", summary["milliseconds"][solver])
