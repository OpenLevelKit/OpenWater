"""Exercise native UE 5.9 MCP on a new disposable WaterLab editor process."""
import atexit
import json
import math
import socket
import subprocess
import sys
import time
import urllib.request
import uuid
from pathlib import Path

from openwater_version import VERSION

if len(sys.argv) < 3:
    raise SystemExit("Use Tools/lab.ps1 MCP")
editor, project, *ray_args = sys.argv[1:]
with socket.socket() as sock:
    sock.bind(("127.0.0.1", 0))
    port = sock.getsockname()[1]

log = Path("build/mcp.log")
with log.open("wb") as output:
    process = subprocess.Popen(
        [editor, project, *ray_args, "-unattended", "-NoCrashDialog", "-RenderOffscreen", "-nosound",
         "-NoLiveCoding", "-ModelContextProtocolStartServer", "-stdout", "-FullStdOutLogOutput",
         f"-ModelContextProtocolPort={port}"],
        stdout=output, stderr=subprocess.STDOUT,
    )

@atexit.register
def cleanup():
    if process.poll() is None:
        process.terminate()
        process.wait(timeout=15)

deadline = time.monotonic() + 240
while time.monotonic() < deadline and process.poll() is None:
    trace = log.read_text(errors="replace")
    if f"Starting MCP server on port {port}" in trace and "Completed OnFilesLoaded.Broadcast" in trace:
        break
    time.sleep(0.2)
else:
    raise RuntimeError("Editor startup failed, see build/mcp.log")

endpoint = f"http://127.0.0.1:{port}/mcp"
headers = {"Content-Type":"application/json", "Accept":"application/json, text/event-stream"}
sequence = 0
def request(method,params):
    global sequence
    sequence += 1
    body = dict(jsonrpc="2.0",method=method,params=params)
    if not method.startswith("notifications/"):
        body["id"]=sequence
    req = urllib.request.Request(endpoint,json.dumps(body).encode(),headers)
    local = urllib.request.build_opener(urllib.request.ProxyHandler({}))
    with local.open(req,timeout=12) as reply:
        if reply.headers.get("Mcp-Session-Id"):
            headers["Mcp-Session-Id"]=reply.headers["Mcp-Session-Id"]
        if "id" not in body: return
        raw = reply.read().decode()
        if raw.startswith("event:") or raw.startswith("data:"):
            raw = next(line[5:] for line in raw.splitlines() if line.startswith("data:"))
        data = json.loads(raw)
        if "error" in data: raise RuntimeError(data["error"])
        return data["result"]

init = request("initialize",dict(protocolVersion="2025-06-18",capabilities={},clientInfo=dict(name="WaterLab",version=VERSION)))
headers["MCP-Protocol-Version"]=init["protocolVersion"]
request("notifications/initialized",{})

# Only edit a session tied to the disposable child. Keep the same session for
# the entire run, including shutdown, regardless of how long the calls take.
session = headers["Mcp-Session-Id"]
for _ in range(50):
    if process.poll() is not None:
        raise RuntimeError("Disposable editor exited during MCP startup")
    if f"Session initialized: {session}" in log.read_text(errors="replace"):
        break
    time.sleep(.1)
else:
    raise RuntimeError("Cannot confirm the MCP session in the disposable editor log")

def call(name, **kwargs):
    if process.poll() is not None or headers.get("Mcp-Session-Id")!=session:
        raise RuntimeError("Lost the disposable editor session")
    for _ in range(25):
        reply = request("tools/call",dict(name=name,arguments=kwargs))
        # The server explicitly declined the call before executing it.
        if not (reply.get("isError") and "running a slow task" in str(reply) and
                "This call made no changes" in str(reply)):
            return reply
        time.sleep(.2)
    raise RuntimeError("Editor still busy")

toolset = "OpenWaterAgents.OpenWaterToolset"
def water(name, **args):
    reply = call("call_tool",toolset_name=toolset,tool_name=name,arguments=args)
    if reply.get("isError"): raise RuntimeError(reply)
    value = reply["structuredContent"]["returnValue"]
    if isinstance(value,dict) and value.get("error"): raise RuntimeError(value)
    return value

water("ListWater")
actor = water("CreateWater",scenario="river",width=96,rows=24)
key = actor["id"]
assert (actor["width"],actor["height"])==(96,24)

def rejected(tool,reason,**args):
    try:
        water(tool,id=key,**args)
    except RuntimeError as error:
        assert reason in str(error), error
    else:
        raise AssertionError(f"{tool} accepted {args}")


# A non-square, odd-sized bed with a step in the last row catches x/y swaps.
elevations=[-.25]*(35*29)
elevations[-1]=-.125
terrain=dict(width=35,rows=29,spacing=.125,level=0)
custom=water("LoadWaterTerrain",id=key,**terrain,elevations=elevations)
assert (custom["width"],custom["height"],custom["depthMetres"])==(35,29,.25)
rejected("LoadWaterTerrain","elevation count",**terrain,elevations=elevations[:-1])
for rows in (23,1025):
    rejected("ConfigureWater","dimensions",scenario="river",width=35,rows=rows)
assert water("InspectWater",id=key,u=1,v=1)["depthMetres"]==.125
assert water("ConfigureWater",id=key,scenario="sink",width=64)["height"]==48
# Use ordinary scene objects created through the editor's native toolset.
def place(shape,name,position,scale,yaw=0):
    created = call("call_tool",toolset_name="EditorToolset.LevelToolset",tool_name="AddToSceneFromAsset",
                   arguments=dict(assetPath=f"/Engine/BasicShapes/{shape}.{shape}",name="WaterLab"+name,
                                  xform=dict(rotation=dict(pitch=0,yaw=yaw,roll=0),
                                             translation=position,scale3D=scale)))
    if created.get("isError"):
        raise RuntimeError(created)
    return created["structuredContent"]["returnValue"]["refPath"]


path = place("Sphere","Float",dict(x=0,y=0,z=135),dict(x=.4,y=.4,z=.4))
sphere = dict(offsetCm=dict(x=0,y=0,z=0),radiusMetres=.2)
bound = water("SetWaterBuoyancy",id=key,actorPath=path,spheres=[sphere])
[body] = bound["buoyancy"]
assert body["actorPath"]==path and body["state"]["bRegistered"]
try:
    water("SetWaterBuoyancy",id=key,actorPath=path,spheres=[{**sphere,"radiusMetres":0}])
except RuntimeError as error:
    assert "RadiusMetres" in str(error) or "radii" in str(error)
else:
    raise AssertionError("Accepted an invalid flotation support")
[body] = water("InspectWater",id=key)["buoyancy"]
assert abs(body["spheres"][0]["radiusMetres"]-.2)<.0001
assert not water("SetWaterBuoyancy",id=key,actorPath=path,spheres=[])["buoyancy"]
texture = "/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"
settings = dict(id=key,actorPath=path,enabled=True,slot=0,texturePath=texture,imageScale=1.8,opacity=.43)
[layer] = water("SetWaterTranslucency",**settings)["submergedMeshes"]
assert layer["actorPath"]==path and layer["texturePath"]==texture and not layer["active"]
assert abs(layer["imageScale"]-1.8)<1.e-5 and layer["componentName"]
for invalid in (dict(slot=100),dict(opacity=1.1),dict(imageScale=0),dict(texturePath="bad-asset")):
    try:
        water("SetWaterTranslucency",**{**settings,**invalid})
    except RuntimeError as exc:
        assert any(message in str(exc) for message in ("mesh slot","object path","Opacity","ImageScale"))
    else:
        raise AssertionError("Accepted an invalid layer")
assert water("InspectWater",id=key)["submergedMeshes"]==[layer]
released = water("SetWaterTranslucency",id=key,actorPath=path,enabled=False,componentName=layer["componentName"])
assert not released["submergedMeshes"]
print("MCP translucent layer passed")
preview = water("SetWaterPreview", id=key, useGPU=False, red=0.1, green=0.3, blue=0.5)
assert not preview["stats"]["bGPUActive"]
water("ControlWater",id=key,action="break")
water("ControlWater",id=key,action="step",seconds=0.25)
spill = water("InspectWater",id=key,u=0.64,v=0.5)
assert spill["depthMetres"] > 0 and spill["stats"]["bBroken"]

# Moving the flooded domain must carry the breach and clock. The new bed
# beneath a bridge only replaces it after every cell has collision coverage.
origin = dict(x=2700.25,y=-4070.5,z=82000.125)
moved = water("MoveWaterDomain",id=key,worldCm=origin,yawDegrees=37)
assert moved["worldCm"]==origin and abs(moved["yawDegrees"]-37)<.001
assert moved["stats"]["seconds"]==spill["stats"]["seconds"] and moved["stats"]["bBroken"]
def slab(name,top):
    return place("Cube",name,{**origin,"z":origin["z"]+top-10},dict(x=9,y=7,z=.2),37)


slab("Floor",-125)
bridge = slab("Bridge",90)
layer = dict(id=key,spacing=.1,level=0,bottomMetres=-2,topMetres=2)
water("ConfigureWater",id=key,scenario="lake",width=73,rows=27)
narrow=water("BakeWaterLayer",**layer,ignoredActors=[dict(refPath=bridge)])
assert (narrow["width"],narrow["height"])==(73,27) and abs(narrow["depthMetres"]-1.25)<.001
water("ConfigureWater",id=key,scenario="lake",width=64)
above = water("BakeWaterLayer",**layer,ignoredActors=[])
assert abs(above["bedMetres"]-.9)<.001 and above["depthMetres"]==0
below = water("BakeWaterLayer",**layer,ignoredActors=[dict(refPath=bridge)])
assert abs(below["depthMetres"]-1.25)<.001 and abs(below["spacingMetres"]-.1)<1.e-5
assert below["stats"]["seconds"]==0

def segment(x, y, top=100, bottom=-100):
    return dict(startCm=dict(x=x,y=y,z=origin["z"]+top),endCm=dict(x=x,y=y,z=origin["z"]+bottom))


pair = [segment(origin["x"],origin["y"]),segment(origin["x"]+1000,origin["y"])]
traced = water("TraceWater",id=key,segments=pair)
assert traced["ready"] and traced["seconds"]==0
hit, miss = traced["hits"]
assert hit["bHit"] and abs(hit["fraction"]-.5)<1.e-6 and abs(hit["depthMetres"]-1.25)<1.e-5
assert abs(hit["surfaceUV"]["x"]-.5)<.00001 and abs(hit["surfaceUV"]["y"]-.5)<.00001
assert hit["normal"]["z"]>.9999 and abs(hit["positionCm"]["z"]-origin["z"])<.0001
assert not miss["bHit"] and miss["fraction"]==-1
try:
    water("TraceWater",id=key,segments=[*pair,segment(0,0,0,0)])
except RuntimeError as error:
    assert "nonzero" in str(error)
else:
    raise AssertionError("Accepted a zero-length water segment")
# An upright tank accelerating along local X tilts toward -X even at yaw 37.
water("ControlWater",id=key,action="resident")
assert water("SetWaterSides",id=key,enabled=True)["stats"]["bWaterSidesActive"]
tank = water("SetContainerMotion",id=key,accelerationX=1.5)
assert tank["stats"]["bResident"] and tank["accelerationX"]==1.5
for _ in range(8):
    water("ControlWater",id=key,action="gpu_step",seconds=.05)
stats = water("ControlWater",id=key,action="sync")["stats"]
left,right = [water("InspectWater",id=key,u=u,v=.5)["depthMetres"] for u in (.06,.94)]
assert stats["bWaterSidesActive"] and not water("SetWaterSides",id=key,enabled=False)["stats"]["bWaterSidesActive"]
assert left>1.32 and right<1.18 and abs(stats["errorLitres"])<.1
rotating = water("SetContainerMotion",id=key,yawRateRadians=.75,yawAccelerationRadians=.2)
assert rotating["yawRateRadians"]==.75 and rotating["accelerationX"]==0
assert water("SetContainerMotion",id=key)["yawRateRadians"]==0
print(f"MCP slosh {left:.3f} m versus {right:.3f} m")
water("ConfigureWater",id=key,scenario="lake",width=64)
assert not water("InspectWater",id=key)["stats"]["bReconstructSurface"]
assert water("SetSurfaceReconstruction",id=key,enabled=True)["stats"]["bReconstructSurface"]
breaking = water("SetBreakingWaves",id=key,enabled=True)["stats"]
assert breaking["bBreakingWaves"] and breaking["breakerLitres"]==0 and breaking["flyingParcels"]==0
maker = water("SetWaveMaker",id=key,peakAcceleration=2.0,periodSeconds=4.0,bandMetres=3.0,phaseLag=.5)
assert maker["waveAcceleration"] == 2.0 and maker["wavePeriodSeconds"] == 4.0
water("ControlWater",id=key,action="step",seconds=.12)
driven = water("InspectWater",id=key,u=.09,v=.5)
assert driven["velocityX"]>.1 and abs(driven["stats"]["errorLitres"])<.1
assert driven["stats"]["bReconstructSurface"]
assert not water("SetSurfaceReconstruction",id=key,enabled=False)["stats"]["bReconstructSurface"]
assert not water("SetBreakingWaves",id=key,enabled=False)["stats"]["bBreakingWaves"]
assert water("SetWaveMaker",id=key,peakAcceleration=0)["waveAcceleration"]==0
queued = water("ProbeWater",id=key,u=.09,v=.5)["ticket"]
assert queued>0
water("PaintFlow",id=key,u=0.2,v=0.5,radius=0.05,metresPerSecond=0.1)
result = water("ControlWater",id=key,action="step",seconds=0.05)
assert result["stats"]["addedLitres"] > 0
earlier = water("ProbeWater",id=key,ticket=queued)
assert earlier["ready"] and abs(earlier["seconds"]-.12)<1.e-6
for field in ("depthMetres","velocityX","velocityY","bedMetres"):
    assert abs(earlier[field]-driven[field])<1.e-6, (field,earlier,driven)
print("MCP CPU probe",earlier["seconds"],"polled at",result["stats"]["seconds"],flush=True)
# One physical brush on both grids. Edit after the resident upload too.
for width in (64,96):
    water("ConfigureWater",id=key,scenario="lake",width=width)
    water("SetWaterDischarge",id=key,u=.35,v=.51,radiusMetres=.4,litresPerSecond=100)
    fill=water("ControlWater",id=key,action="step",seconds=.05)["stats"]
    assert abs(fill["addedLitres"]-5)<.001
    water("ControlWater",id=key,action="resident")
    water("SetWaterDischarge",id=key,u=.35,v=.51,radiusMetres=.4,litresPerSecond=-75)
    water("ControlWater",id=key,action="gpu_step",seconds=.04)
    drain=water("ControlWater",id=key,action="sync")["stats"]
    assert abs(drain["addedLitres"]-5)<.002 and abs(drain["removedLitres"]-3)<.002
    assert abs(drain["errorLitres"])<.1
    water("ControlWater",id=key,action="diagnostic")
    print("discharge",width,fill["addedLitres"],drain["removedLitres"],flush=True)
water("ConfigureWater",id=key,scenario="drain",width=64)
preference = water("SetUnderwaterView",id=key,enabled=True)
assert preference["underwaterEnabled"] and not preference["underwaterActive"]
sand_path = "/Game/WaterLab/Scans/coast_sand_01_D.coast_sand_01_D"
bed = water("SetUnderwaterBed",id=key,texturePath=sand_path,tileMetres=1.54,brightness=.86)
assert bed["underwaterBedPath"] == sand_path and abs(bed["bedTileMetres"]-1.54)<.0001
assert abs(bed["bedBrightness"]-.86)<.0001
for texture, tile, reason in (("bad-path",1,"object path"), (sand_path,0,"tileMetres")):
    try:
        water("SetUnderwaterBed",id=key,texturePath=texture,tileMetres=tile)
    except RuntimeError as error:
        assert reason in str(error)
    else:
        raise AssertionError("Accepted invalid underwater bed")
assert water("InspectWater",id=key)["underwaterBedPath"] == sand_path
assert water("ControlWater",id=key,action="resident")["underwaterActive"]
if ray_args:
    assert water("ControlWater",id=key,action="ray_mesh")["stats"]["bRayTracingSurface"]
for _ in range(10):
    moved = water("ControlWater",id=key,action="gpu_step",seconds=0.05)
if ray_args:
    assert moved["stats"]["bRayTracingSurface"]
    resumed = water("ControlWater",id=key,action="procedural")["stats"]
    assert resumed["bResident"] and not resumed["bRayTracingSurface"] and resumed["bSamplesStale"]
    print("MCP ray surface toggle passed")
stream = water("SetWaterConstituents",id=key,cdom440=1.5,particle550=.5)
assert abs(stream["absorption"]["b"]-.01448)<2.e-4
optics = water("SetWaterOptics",id=key,absorbRed=.004,absorbGreen=.013,absorbBlue=.033,
               scatterRed=.002,scatterGreen=.001,scatterBlue=.0006)
assert optics["stats"]["bSamplesStale"]
chop = water("SetWindWaves",id=key,maxHeightMetres=.05)
assert abs(chop["windHeightMetres"]-.05)<1.e-6 and chop["stats"]["bResident"]
rings = water("SetRainRipples",id=key,millimetresPerHour=36)
assert rings["rainMmPerHour"]==36 and rings["stats"]["addedLitres"]==chop["stats"]["addedLitres"]
lighting = water("SetWaterCaustics",id=key,sunX=.4,sunY=0,sunZ=-1,strength=.82)
assert lighting["causticsActive"] and abs(lighting["causticStrength"]-.82)<1.e-6
assert lighting["stats"]["scheduledSeconds"] == chop["stats"]["scheduledSeconds"]
ticket = water("ProbeWater",id=key,u=.36,v=.5)["ticket"]
assert ticket>0
# Match the resident probe at the same cell centre. Move the domain
# between dispatch and polling to verify world-space submission coordinates.
cs, sn = math.cos(math.radians(37)), math.sin(math.radians(37))
def rotate(x, y):
    return x*cs-y*sn, x*sn+y*cs


dx, dy = rotate(-21.25,1.25)
stream = [segment(origin["x"]+dx,origin["y"]+dy),pair[1]]
queued = water("TraceWater",id=key,segments=stream)
assert not queued["ready"] and queued["ticket"]>0
water("MoveWaterDomain",id=key,worldCm={**origin,"z":origin["z"]+800},yawDegrees=-11,continuous=True)
for _ in range(100):
    probe = water("ProbeWater",id=key,ticket=ticket)
    if probe["ready"]: break
    time.sleep(.02)
else:
    raise RuntimeError("Timed out polling GPU probe")
assert abs(probe["seconds"]-.5)<.001
for _ in range(100):
    measured = water("TraceWater",id=key,segments=[],ticket=queued["ticket"])
    if measured["ready"]: break
    time.sleep(.02)
else:
    raise RuntimeError("Timed out polling GPU traces")
assert abs(measured["seconds"]-probe["seconds"])<1.e-6
hit, miss = measured["hits"]
assert hit["bHit"] and not miss["bHit"] and abs(hit["depthMetres"]-probe["depthMetres"])<1.e-5
vx, vy = rotate(probe["velocityX"],probe["velocityY"])
velocity = hit["velocityMetresPerSecond"]
assert abs(velocity["x"]-vx)<1.e-5 and abs(velocity["y"]-vy)<1.e-5
z = origin["z"]+100*(probe["depthMetres"]+probe["bedMetres"])
assert abs(hit["positionCm"]["z"]-z)<.001
water("MoveWaterDomain",id=key,worldCm=origin,yawDegrees=37)
cancel = water("TraceWater",id=key,segments=pair)
water("ControlWater",id=key,action="cancel_trace")
try:
    water("TraceWater",id=key,segments=[],ticket=cancel["ticket"])
except RuntimeError as error:
    assert "expired" in str(error)
else:
    raise AssertionError("Canceled trace was still available")
assert water("InspectWater",id=key)["stats"]["bSamplesStale"]
gpu = water("ControlWater",id=key,action="sync")
point = water("InspectWater",id=key,u=.36,v=.5)
for field in ("depthMetres","velocityX","velocityY","bedMetres"):
    assert abs(point[field]-probe[field]) < 1.e-5
assert gpu["stats"]["bResident"] and not gpu["stats"]["bSamplesStale"]
assert abs(gpu["stats"]["seconds"]-0.5)<0.001 and gpu["stats"]["removedLitres"]>1
water("ImpulseWater",id=key,u=.36,v=.5,radiusMetres=.2,speedMetresPerSecond=.35)
wave = water("ControlWater",id=key,action="sync")
assert abs(wave["stats"]["litres"]-gpu["stats"]["litres"])<1.e-6
after = water("InspectWater",id=key,u=.42,v=.5)
assert after["velocityX"]>.1
touched = water("ImpulseWaterAlongSegment",id=key,segment=stream[0],radiusMetres=.2,speedMetresPerSecond=-.35)
assert touched["stats"]["bSamplesStale"] and touched["stats"]["bResident"]
contact = water("ControlWater",id=key,action="sync")
assert abs(contact["stats"]["litres"]-wave["stats"]["litres"])<1.e-6
assert water("InspectWater",id=key,u=.42,v=.5)["velocityX"]<after["velocityX"]-.1
portable = water("ControlWater",id=key,action="portable")
assert portable["portableActive"] and not portable["stats"]["bResident"] and not portable["stats"]["bGPUActive"]
assert abs(portable["stats"]["litres"]-wave["stats"]["litres"])<.001
assert abs(portable["stats"]["seconds"]-wave["stats"]["seconds"])<1.e-5
assert portable["underwaterEnabled"] and portable["underwaterActive"] and not portable["causticsActive"]
assert portable["underwaterBedPath"] == sand_path
assert not water("SetUnderwaterView",id=key,enabled=False)["underwaterActive"]
assert water("SetUnderwaterView",id=key,enabled=True)["underwaterActive"]
assert not portable["mobileDistortionEnabled"]
bend = water("SetMobileDistortion",id=key,enabled=True)
assert bend["mobileDistortionEnabled"] and not bend["mobileDistortionActive"]  # Desktop editor
assert bend["underwaterActive"]
assert bend["stats"]["seconds"]==portable["stats"]["seconds"]
assert bend["stats"]["litres"]==portable["stats"]["litres"]
assert not water("SetMobileDistortion",id=key,enabled=False)["mobileDistortionEnabled"]
handoff = water("ControlWater",id=key,action="diagnostic")
assert not handoff["portableActive"]
assert not handoff["stats"]["bResident"] and not handoff["underwaterActive"]
assert handoff["underwaterBedPath"] == sand_path
assert handoff["underwaterEnabled"] and not handoff["causticsActive"]
assert abs(handoff["stats"]["litres"]-gpu["stats"]["litres"])<0.001
water("ConfigureWater",id=key,scenario="sink",width=64)
assert water("ControlWater",id=key,action="resident")["underwaterActive"]
assert water("InspectWater",id=key)["causticsActive"]
cleared = water("SetUnderwaterBed",id=key,texturePath="")
assert cleared["underwaterActive"] and not cleared["underwaterBedPath"]
assert not water("SetWaterCaustics",id=key,sunX=0,sunY=0,sunZ=-1,strength=0)["causticsActive"]
assert not water("SetUnderwaterView",id=key,enabled=False)["underwaterActive"]
issued = water("PourWater",id=key,u=.22,v=.5,dropMetres=.19,speedMetresPerSecond=.54,
               widthMetres=.023,litresPerSecond=.35,durationSeconds=.521,receivingPlaneMetres=.205)
assert abs(issued["stats"]["pourStoredLitres"]-.18235)<1.e-6
assert .196 < issued["stats"]["pourFirstImpactSeconds"] < .197
for _ in range(3):
    water("ControlWater",id=key,action="gpu_step",seconds=.05)
air = water("ControlWater",id=key,action="sync")["stats"]
assert abs(air["pourAirborneLitres"]-.0525)<1.e-6 and air["addedLitres"]==0
for _ in range(13):
    water("ControlWater",id=key,action="gpu_step",seconds=.05)
delivery = water("ControlWater",id=key,action="sync")["stats"]
assert delivery["pourAirborneLitres"]==0 and abs(delivery["addedLitres"]-.18235)<1.e-5
assert abs(delivery["errorLitres"])<.001
# Launch by impulse on a resident lake. A backend change while paused
# must transfer the airborne reservoir as well as the wet cells.
water("ConfigureWater",id=key,scenario="lake",width=128)
water("ControlWater",id=key,action="resident")
water("SetBreakingWaves",id=key,enabled=True)
water("ImpulseWater",id=key,u=.5,v=.5,radiusMetres=1.5,speedMetresPerSecond=4)
for _ in range(4):
    water("ControlWater",id=key,action="gpu_step",seconds=.05)
spray = water("ControlWater",id=key,action="sync")["stats"]
assert spray["flyingParcels"]>0 and spray["breakerLitres"]>0 and abs(spray["errorLitres"])<.1
hidden = water("SetBreakingWaves",id=key,enabled=True,drawSpray=False)["stats"]
assert spray["bBreakerSprayActive"] and not hidden["bBreakerSprayActive"]
assert hidden["breakerLitres"]==spray["breakerLitres"]
assert water("SetBreakingWaves",id=key,enabled=True)["stats"]["bBreakerSprayActive"]
water("SetBreakingWaves",id=key,enabled=False)
carry = water("ControlWater",id=key,action="portable")["stats"]
assert not carry["bBreakingWaves"] and carry["breakerLitres"]==spray["breakerLitres"]
assert carry["litres"]==spray["litres"] and carry["bBreakerSprayActive"]
for _ in range(20):
    settled = water("ControlWater",id=key,action="step",seconds=.05)["stats"]
assert settled["flyingParcels"]==0 and settled["breakerLitres"]==0 and abs(settled["errorLitres"])<.1
assert not settled["bBreakerSprayActive"]
print("Breaker handoff",spray["flyingParcels"],spray["breakerLitres"],settled["errorLitres"])
water("ControlWater",id=key,action="diagnostic")
water("ConfigureWater",id=key,scenario="lake",width=64)
water("ControlWater",id=key,action="resident")
sea = water("SetOceanEdge",id=key,enabled=True,meanMetres=.93,amplitudeMetres=.06,periodSeconds=6)
assert sea["stats"]["bOpenOcean"] and abs(sea["stats"]["seaLevelMetres"]-.93)<1.e-6
for _ in range(10):
    water("ControlWater",id=key,action="gpu_step",seconds=.05)
tide = water("ControlWater",id=key,action="sync")["stats"]
assert abs(tide["seaLevelMetres"]-.96)<1.e-6 and tide["addedLitres"]>10 and abs(tide["errorLitres"])<.1
assert not water("SetOceanEdge",id=key,enabled=False)["stats"]["bOpenOcean"]
water("ConfigureWater",id=key,scenario="lake",width=64)
water("ControlWater",id=key,action="resident")
track = water("StartWaterWake",id=key,startU=.25,startV=.5,endU=.75,endV=.5,durationSeconds=2,
              lengthMetres=2.4,beamMetres=1,headMetres=.24)
assert track["stats"]["bWakeActive"]
for _ in range(20):
    water("ControlWater",id=key,action="gpu_step",seconds=.05)
wake = water("ControlWater",id=key,action="sync")["stats"]
assert abs(wake["wakeProgress"]-.5)<1.e-5 and abs(wake["errorLitres"])<.1
assert wake["addedLitres"]==wake["removedLitres"]==0
# Verify the slot store through Unreal's server. Use a new file for each run.
slot = "wake-"+uuid.uuid4().hex
packet = Path(project).parent/"Saved"/"OpenWater"/"Checkpoints"/f"ow-{slot}.owcp"
assert not packet.exists()
for invalid in ("../wake", "Upper", "a"*49):
    rejected("SaveWaterCheckpoint","lowercase",slot=invalid)
rejected("LoadWaterCheckpoint","Missing",slot=slot)
assert water("SetSurfaceReconstruction",id=key,enabled=True)["stats"]["bReconstructSurface"]
saved = water("SaveWaterCheckpoint",id=key,slot=slot)
try:
    assert saved["stats"]["seconds"]==wake["seconds"] and slot in water("ListWaterCheckpoints")
    original = packet.read_bytes()
    assert original.startswith(b"OWCP")
    water("ControlWater",id=key,action="gpu_step",seconds=.05)
    rejected("SaveWaterCheckpoint","Slot exists",slot=slot)
    assert packet.read_bytes()==original
    assert not water("SetSurfaceReconstruction",id=key,enabled=False)["stats"]["bReconstructSurface"]
    restored = water("LoadWaterCheckpoint",id=key,slot=slot)
    assert restored["stats"]["bReconstructSurface"]
    assert restored["stats"]["bResident"] and restored["stats"]["wakeProgress"]==wake["wakeProgress"]
    assert restored["stats"]["seconds"]==wake["seconds"]
    water("ControlWater",id=key,action="gpu_step",seconds=.05)
    updated = water("SaveWaterCheckpoint",id=key,slot=slot,replace=True)
    assert updated["stats"]["seconds"]>wake["seconds"]
    changed = packet.read_bytes()
    assert changed!=original
    water("ControlWater",id=key,action="portable")
    water("ConfigureWater",id=key,scenario="drain",width=32)
    assert water("InspectWater",id=key)["stats"]["bReconstructSurface"]
    assert not water("SetSurfaceReconstruction",id=key,enabled=False)["stats"]["bReconstructSurface"]
    packet.write_bytes(changed[:-1])
    rejected("LoadWaterCheckpoint","Invalid",slot=slot)
    with packet.open("wb") as stream:
        stream.truncate(1024*1024*24+192+8+1)  # One byte beyond a full square, jets, row count and drain reserve.
    rejected("LoadWaterCheckpoint","oversized",slot=slot)
    assert water("InspectWater",id=key,u=.5,v=.5)["width"]==32
    packet.write_bytes(changed)
    cpu = water("LoadWaterCheckpoint",id=key,slot=slot)
    assert cpu["width"]==64 and not cpu["stats"]["bResident"] and cpu["stats"]["bWakeActive"]
    assert cpu["stats"]["seconds"]==updated["stats"]["seconds"] and cpu["stats"]["bReconstructSurface"]
    print(f"MCP checkpoint {len(changed)} bytes, restored wake {cpu['stats']['wakeProgress']:.3f}")
finally:
    packet.unlink(missing_ok=True)
# A dry receiver gets exactly what the raised drain takes from the sink.
upper = water("CreateWater",scenario="sink",width=64,z=450)
lower = water("CreateWater",scenario="dam",width=67,z=50)
outlet = dict(inletUV=dict(x=.36,y=.5),exitUV=dict(x=.75,y=.5),seconds=.02,
              sillMetres=.1,diameterMetres=.06)
first, second = upper["id"],lower["id"]
water("ControlWater",id=first,action="resident")
for other,reason in ((first,"distinct"),(second,"matching")):
    try:
        water("DrainWaterTo",id=first,receiverId=other,**outlet)
    except RuntimeError as error:
        assert reason in str(error)
    else:
        raise AssertionError("Invalid outlet pair")
water("ControlWater",id=second,action="resident")
for _ in range(3):
    send = water("DrainWaterTo",id=first,receiverId=second,**outlet)
assert send["stats"]["bSamplesStale"]
source,dest = [water("ControlWater",id=i,action="sync")["stats"] for i in (first,second)]
assert source["removedLitres"]>.05 and abs(source["removedLitres"]-dest["addedLitres"])<1.e-5
assert source["seconds"]==dest["seconds"]==0
assert water("InspectWater",id=second,u=.75,v=.5)["depthMetres"]>0
for step,coefficient in enumerate((.61,0),1):
    previous=source["removedLitres"]
    water("DrainWaterTo",id=first,receiverId=second,advanceSlices=4,dischargeCoefficient=coefficient,**outlet)
    source,dest = [water("ControlWater",id=i,action="sync")["stats"] for i in (first,second)]
    assert max(abs(s["seconds"]-step*.02) for s in (source,dest))<1.e-6
    assert abs(source["removedLitres"]-dest["addedLitres"])<1.e-5
    if coefficient:
        assert source["removedLitres"]>previous
    else:
        assert abs(source["removedLitres"]-previous)<1.e-6
for i in (first,second):
    water("ControlWater",id=i,action="portable")
portable = water("DrainWaterTo",id=first,receiverId=second,**outlet)
assert portable["stats"]["removedLitres"]>source["removedLitres"]
print(f"MCP outlet {source['removedLitres']:.6f} L delivered {dest['addedLitres']:.6f} L")
caught = water("AddRainfall", id=first, millimetres=1)["stats"]
assert caught["seconds"] == portable["stats"]["seconds"]
assert caught["addedLitres"] > portable["stats"]["addedLitres"]
print("MCP rain depth and optical controls passed")
print(json.dumps(dict(spill=spill,layer=below,source=result,resident=gpu,probe=probe,traces=measured,delivery=delivery,tide=tide,wake=wake),indent=2))
closed = call("call_tool",toolset_name="EditorToolset.EditorAppToolset",tool_name="ExitEditor",
              arguments={"bDiscardUnsavedChanges":True})
if closed.get("isError"):
    raise RuntimeError(closed)
if process.wait(timeout=90):
    raise RuntimeError("Unreal exited with an error, see build/mcp.log")
