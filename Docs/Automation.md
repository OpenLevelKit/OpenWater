# Blueprint and agent controls

## First domain

Enable OpenWater, add an **Open Water Domain** actor to a level and choose a preset and a width from 32 to 1,024. **Resolution Rows** accepts 24 to 1,024, or zero for the original floor(3 × width / 4). Use **Get Water Resolution** for the live grid dimensions. X and Y are actor-local, with (0,0) at the negative corner. Use unit scale to match the metres reported by the solver. The preview mesh has no collision. The CPU and diagnostic GPU paths use Surface Material or the diagnostic vertex colors. Enable Use GPU and Resident Surface for the plugin's Single Layer Water material.

In Blueprint, call Configure, Set Flow, Break Sink, Advance Water, Sample Water, Get Water Stats, Set Liquid Tint and Reset Water. A paused domain can still step. Set Flow paints a normalized disk of signed vertical depth rate, bounded to ±2 m/s. It overwrites rates inside the disk. A zero rate clears it. Add Water Impulse pushes outward for a positive speed or inward for a negative one. Its radius is in metres, from one cell width to the domain width, and peak speed has magnitude up to 4 m/s. A pulse adds horizontal momentum to wet cells without adding volume. It can be applied while paused. Set Wave Maker applies periodic X acceleration in a strip at the negative X boundary. Zero acceleration stops the forcing. Reset or changing terrain clears it. Sample Water returns depth, X velocity, Y velocity and bed elevation in SI units. Coordinates outside the normalized square return zero. Stats use litres and seconds.

Editing construction properties, reloading a level or starting play resets the simulation. Preset, resolution, initial terrain, tint and play settings can be saved with the actor. Use [Capture Water Checkpoint and Restore Water Checkpoint](Checkpoints.md) to keep the physical field, runtime brushes, broken walls and elapsed time across that reset.

## GPU state and probes

Call **Set Resident Surface** with true to initialize the field immediately. Check the return value. A running actor advances each Tick. To control time manually, pause the actor and call **Advance Resident** with 0 to 1 seconds. Use zero to push a brush or initialize a surface. Success means the work was queued. A frame can leave time outstanding when the CFL limit requires more than Max Resident Steps. The default is 16. Get Water Stats returns delayed GPU totals in litres and elapsed seconds. **Sample Water** and GetGrid use the last CPU snapshot. Check bSamplesStale.

For gameplay, call **Request Water Probes** with 1 to 64 normalized XY pairs on a CPU or resident GPU field. The CPU stores the ordered results and their timestamp immediately. An outstanding diagnostic compute step can make new requests unavailable. A positive ticket reserves the domain's single pending batch. A zero ticket means unavailable, busy or invalid input. Poll **Poll Water Probes** once per frame with that ticket. Pending never waits on the GPU. Ready consumes the ticket and returns the actual sample time and ordered (depth, velocity X, velocity Y, bed) vectors. For the local surface height in centimetres use 100 × (depth + bed). Unavailable means the request was canceled, failed or already consumed. Cancel Water Probes, a reset or leaving the backend discards the batch. Each probe uses its containing cell, clamped at u or v equal to 1.

**Sync Water Snapshot** blocks on the GPU and refreshes the entire CPU copy. Use it for validation or a handoff. Set Resident Surface with false performs that handoff and leaves the Use GPU preference intact. Advance Water also transfers back for a CPU step. Set Water Optics accepts two linear RGB coefficient triples in inverse centimetres. See [rendering](Rendering.md) for the defaults and the meaning of the channels.

## Fit a grid to a river

Set the local X axis along the channel. Square cells keep the same scale in both directions. A 24 m long channel at 6.25 cm per cell needs 384 columns. If the water and banks fit in 10 m, try 160 rows instead of the default 288. This removes 49,152 cells per step. Check the highest expected flood before cropping. A wet boundary can change the flow.

In Blueprint, pass **Rows** to **Configure** or **Load Terrain**. In Unreal MCP, these are the arguments for `CreateWater` on a 16 × 4 m preset river.

```json
{"scenario":"river","width":96,"rows":24}
```

The returned `width` and `height` are counts. Multiply each by `spacingMetres` to get the footprint. A preset stretches its example features to fit. To keep the same banks, sample or import the same terrain at the chosen spacing. See [creek timings](Rendering.md#fitting-the-creek-grid) and [checkpoint compatibility](Checkpoints.md).

## Your own terrain

1. Place the domain with local Z along gravity's opposite direction. Use width 64 and Cell Metres 0.25 for a 16 × 12 m footprint.
2. For data import, call Load Terrain in Blueprint or `LoadWaterTerrain` over MCP with width, rows, cell spacing, local water level and row-major float elevations in metres. Use index y × width + x. Any cell below the water plane starts wet. A wrong array size or invalid value fails without replacing the previous state.
3. For collision, call Sample Terrain in Blueprint or BakeWaterTerrain through MCP. The first simple visibility hit from above wins, including unintended roofs and props. Every sample must hit. One missing point cancels the entire bake. The brush ignores the domain itself. This is a synchronous setup operation, up to 49,152 traces. Keep it out of Tick.
4. Inspect the result at several points. A flat bed at −0.25 m and level 0 gives 0.25 m of water. Save the actor only when the edit is wanted. Re-bake after changing resolution or geometry. Custom with missing or mismatched samples starts dry. Hiding the bed assumes the actual geometry occludes the recessed dry mesh.

The following Python builds the arguments for `LoadWaterTerrain` on a domain you already created. Use its returned ID. For large datasets, Blueprint or C++ avoids sending the entire bed through a JSON message.

```python
width, rows = 96, 24
bed = [0.08 if y < 3 or y >= rows - 3 else -0.25
       for y in range(rows) for x in range(width)]
arguments = dict(id=domain_id, width=width, rows=rows, spacing=0.125,
                 level=0, elevations=bed)
```

This builds a 12 × 3 m channel with 25 cm of water and three dry rows on either side. The center should report `depthMetres` of 0.25. Reconfiguring to a different width with the same total cell count cannot silently reinterpret the old elevations. Supply the new bed explicitly.

### Bridges, caves and moving domains

**Select the bed before starting the flow.** A visibility trace from open sky normally chooses the first deck or roof. Call **Sample Terrain Layer** in Blueprint or `BakeWaterLayer` over MCP. Start between floor and roof, or ignore a separate bridge actor. Limits are local heights in metres, increasing from `bottomMetres` to `topMetres`, both within ±1,000 m. Use `ignoredActors: []` for the interval alone. An actor reference uses the `refPath` from an editor scene query. Excluding a building also excludes any floor that belongs to it.

For a deck 0.90 m above the origin, a clear opening below 0.5 m and a channel floor 1.25 m below the origin, the following MCP arguments place the surface at zero. Replace the example ID with an actual domain ID.

```json
{
  "id": "OpenWaterDomain_0",
  "spacing": 0.12,
  "level": 0,
  "bottomMetres": -2,
  "topMetres": 0.5,
  "ignoredActors": []
}
```

Alternatively, raise the top to 2 and pass `"ignoredActors": [{"refPath": "<bridge actor path>"}]`. The [MCP smoke test](../Tools/mcp_smoke.py) and [editor test](../Plugins/OpenWaterAgents/Source/OpenWaterAgents/Private/OpenWaterLayerTest.cpp) check both outcomes. The ordinary trace selects the deck and returns a dry bed. The lower interval or explicit exclusion gives 1.25 m of water. Incomplete coverage, invalid actors and a trace starting in a solid fail without replacing the previous water. Each cell still holds only one free surface. This works for open channels inside a cave, without ceiling pressure or automatic exchange with another floor.

**Drain into a second domain.** Use [Drain Water To](Outlets.md) for a one-way outlet between separate floors or stacked containers. Give it two CPU fields or two resident fields. With `advanceSlices=0` each call moves water at the current clocks. With `advanceSlices=4` one call also steps both resident solvers in four equal intervals. Keep the actors paused when the host supplies time.

**Move a filled container.** Use **Set Water Pose** or `MoveWaterDomain` with `worldCm` as an XYZ vector in Unreal centimetres and `yawDegrees` in degrees. A unit-scale upright domain carries its bed, water, local sources and solver clock to the new pose. It can stay GPU-resident. The same normalized sample continues to refer to the same local water. World-space rigid bodies keep their own transforms. Use `continuous=true` for animated motion and the default teleport behavior for one-off placement. **Set Container Motion** supplies physical forcing independently of the pose. See [the moving basin](Motion.md) for the units and order of operations. To follow a new section of landscape, resample it explicitly and expect a reset. Reports include `worldCm`, `yawDegrees` and `spacingMetres`.

The Win64 D3D12 editor regression rotates a box floor and a bridge by 37° about 50 km from the world origin. A second test in the same fixture checks a local bed at 500.25 m with 0.50 m of water through a resident step, a move during an outstanding probe and a synchronized handoff. For shallow flows, use a nearby vertical origin to preserve precision.

## Unreal MCP

WaterLab enables the editor-only OpenWaterAgents plugin. For another UE 5.9 project copy it alongside OpenWater and enable it only in editor targets. Use Epic's native Unreal MCP connection. Check Output Log for the server URL and port for the intended editor. On the tested build the local HTTP endpoint defaulted to `http://127.0.0.1:8000/mcp`. Use a trusted local client. The editor may expose other tools with project write access.

In tool search mode, call `list_toolsets`, then `describe_toolsets` with `{"toolset_names":["OpenWaterAgents.OpenWaterToolset"],"include_schemas":true}`. Use the returned schema. An example `call_tool` payload follows.

```json
{
  "toolset_name": "OpenWaterAgents.OpenWaterToolset",
  "tool_name": "CreateWater",
  "arguments": {"scenario":"sink","width":64,"x":0,"y":0,"z":0}
}
```

Read `structuredContent.returnValue`, including its error field. Domain reports contain the actor ID, scenario, width, height, running state, stats, optical coefficients and a CPU point sample. ProbeWater returns a ticket with its own sample and timestamp.

| Tool | Behavior |
| --- | --- |
| ListWater | Enumerate domains in PIE when active, otherwise in the editor world |
| ListWaterCheckpoints | List the project's local [water slots](Checkpoints.md#unreal-mcp) |
| SaveWaterCheckpoint | Capture completed solver state by id and slot. Uses a blocking resident snapshot. Set replace only for a deliberate overwrite |
| LoadWaterCheckpoint | Restore a trusted slot into the specified domain. Keeps the receiving pose, backend and running flag |
| CreateWater | Spawn paused at world centimetres. Optional rows set the footprint along local Y |
| MoveWaterDomain | Carry the local field to worldCm and yawDegrees. Set continuous for animated movement |
| SetContainerMotion | Local accelerationX and accelerationY in m/s², yawRateRadians in rad/s and yawAccelerationRadians in rad/s². Each call sets all four, with omitted values defaulting to zero |
| SetWaterSides | Enable the outer wet faces with enabled. Check stats.bWaterSidesActive on the resident renderer |
| ConfigureWater | Set scenario, width and optional rows, resetting state |
| InspectWater | Read stats and sample u,v in [0,1] |
| ControlWater | Use step, reset, play, pause, break, resident, ray_mesh, procedural, gpu_step, sync, portable, diagnostic, cancel_probe or cancel_trace. Play needs a ticking game world |
| ProbeWater | Request one sample with u,v and ticket=0. Poll with the same id and returned ticket until ready. A CPU sample stays at the request time even if you step before polling |
| TraceWater | [Trace up to 64 world segments](Queries.md) in centimetres. If pending, poll the same id and ticket with an empty segments array |
| SetWaterConstituents | Set [natural water colour](Rendering.md#colour-from-what-the-water-carries) from cdom440, particle550 and optional sediment440, per metre. A forest stream is 1.5, 0.5, 0. Read the resulting absorption and scattering in the report |
| SetWaterOptics | Supply absorbRed, absorbGreen, absorbBlue, scatterRed, scatterGreen, scatterBlue in [0,100] per cm |
| DrainWaterTo | Send water to receiverId using inletUV, exitUV, seconds, sillMetres, diameterMetres and dischargeCoefficient. Optional advanceSlices steps both resident solvers. [Example](Outlets.md#blueprint-and-mcp) |
| PourWater | Release a finite sheet from the lip at u,v along local +X. Supply dropMetres, speedMetresPerSecond, widthMetres, litresPerSecond and durationSeconds. Set receivingPlaneMetres for a raised surface |
| ImpulseWater | Apply a single pulse at u,v with radiusMetres and speedMetresPerSecond. A valid pulse over dry ground has no effect |
| ImpulseWaterAlongSegment | [Push at the first wet crossing](Queries.md) with segment, radiusMetres and speedMetresPerSecond. A miss leaves the water alone |
| StartWaterWake | Move a pressure field from (startU,startV) to (endU,endV). Supply durationSeconds, lengthMetres, beamMetres and headMetres. One track at a time. See [wake controls](Wakes.md) |
| SetWaterCaustics | Give sunlight a downward world direction of travel with sunX, sunY and sunZ. Strength from 0 to 1 controls projected sunlight. Zero releases the projection |
| SetWaterTranslucency | Assign a [submerged layer](Transmission.md) to a mesh slot. Supply actorPath, enabled, zero-based slot and optional componentName. Inspect submergedMeshes for registration and activation |
| SetWaterBuoyancy | Bind a scene actor to supports with offsetCm and radiusMetres. Pass an empty array to remove the binding. See the example below |
| SetMobileDistortion | Set enabled for an extra ripple pass on [mobile fallback water](Portable.md#mobile-water-paths). Inspect mobileDistortionEnabled for the preference and mobileDistortionActive for the live pass. Both desktop and full mobile water use their own refraction |
| SetRainRipples | Current source only. Set millimetresPerHour in [0,500] for [rain rings](Rain.md). Zero disables rings. Read rainMmPerHour in the report. |
| AddRainfall | Current source only. Add millimetres in [0,100] as one uniform deposit. Keep fractional rain in a [gauge](Rain.md#connect-a-rain-gauge). Sync resident data to check added litres. |
| SetWindWaves | Set maxHeightMetres in [0,0.12] to bound visual displacement. Zero disables wind waves. Inspect windHeightMetres to read the setting |
| SetUnderwaterView | Set enabled to request the [underwater pass](Underwater.md). Inspect underwaterEnabled for the preference and underwaterActive for the registered pass |
| SetUnderwaterBed | Give texturePath as the object path of a wrapping, non-virtual sRGB Texture2D or an empty string for ambient light. Set tileMetres (0.01 to 1000) and brightness (0 to 4) |
| SetOceanEdge | Set enabled, meanMetres (±10,000 m), amplitudeMetres (0–100 m) and periodSeconds (0.5–86,400 s) on local −X. Disable it to restore a wall |
| SetBreakingWaves | Set enabled to launch water from [breaking crests](Breakers.md). Use drawSpray to control display on resident or portable surfaces. Disabling launches keeps water in flight until contact |
| SetSurfaceReconstruction | Set enabled to preserve more wave amplitude between wet cells. Read stats.bReconstructSurface. Applies to subsequent CPU and GPU submissions and persists through actor reset and checkpoint restore. See [limited reconstruction](Numerics.md#limited-surface-reconstruction) |
| SetWaveMaker | Supply peakAcceleration in [0,8] m/s², periodSeconds in [0.5,30], bandMetres from two cells to half the grid width, and phaseLag in [−2π,2π] radians across Y. Zero acceleration stops the forcing |
| PaintFlow | Set u,v,radius and metresPerSecond for a temporary source or drain |
| SetWaterDischarge | Supply u, v, radiusMetres and litresPerSecond for a [fixed total flow](Numerics.md#total-discharge-across-grid-sizes). Negative drains, zero clears. Intersected cells are overwritten |
| SetWaterPreview | Set useGPU and linear red, green, blue in [0,1] |
| LoadWaterTerrain | Replace the bed with width × rows elevations. Supply spacing and level in local metres |
| BakeWaterTerrain | Supply spacing, level and optional halfRange in local metres |
| BakeWaterLayer | Supply spacing, level, bottomMetres, topMetres and ignoredActors |

Set Wind Waves adds short waves to the rendered surface. They do not change simulated depth or velocity. The default is zero in the runtime plugin.

For a [tidal test](Ocean.md), create a paused lake at width 64 and select resident mode. SetOceanEdge with enabled=true, meanMetres=0.93, amplitudeMetres=0.06 and periodSeconds=6. After ten 0.05 s GPU steps, sync once. Check stats.bOpenOcean, stats.seaLevelMetres near 0.96, positive addedLitres and the volume error. The stage follows the completed clock. Reports include oceanMeanMetres, oceanAmplitudeMetres and oceanPeriodSeconds. Resetting the terrain closes the edge.

For example, call SetUnderwaterBed with the target id, `texturePath="/Game/WaterLab/Scans/coast_sand_01_D.coast_sand_01_D"`, `tileMetres=1.54` and `brightness=0.86` in WaterLab. Inspect underwaterBedPath, bedTileMetres and bedBrightness. Projects using only the runtime plugin can supply their own texture.

SetUnderwaterView can be enabled before selecting a renderer. The preference survives a reset or backend change. Both a resident surface and a [portable surface](Underwater.md#crossing-on-a-cpu-grid) can register the pass. A diagnostic mesh keeps the preference with `underwaterActive=false`. A mobile preview requires HDR and a filterable floating point texture. Check the response after every switch. Set `enabled=false` to release the pass and disable the preference.

To make an existing physics actor [float](Buoyancy.md), pass its full scene path as actorPath. The editor's AddToSceneFromAsset returns this as `structuredContent.returnValue.refPath`. For a sphere of radius 20 cm centered on the primitive root, pass `spheres=[{"offsetCm":{"x":0,"y":0,"z":0},"radiusMetres":0.2}]`. The radius is in world metres, independent of actor scale. Each offset follows the actor transform. Inspect `buoyancy` in the report for registration, force, immersion, sample age and physics state. Use at most 64 supports across one domain. Avoid overlapping duplicate volumes. The component applies one-way forces during gameplay. Binding does not change the root's physics settings. A successful editor registration alone cannot make a static mesh simulate physics.

For a small pour, create a paused sink at width 64 and enable resident mode. Call PourWater with u=0.22, v=0.5, dropMetres=0.19, speedMetresPerSecond=0.54, widthMetres=0.023, litresPerSecond=0.35, durationSeconds=0.521 and receivingPlaneMetres=0.205. The equivalent Blueprint call is Start Water Pour. The flight takes about 0.197 s. Advance three 0.05 s steps and sync for a deterministic test. About 52.5 mL should be airborne with no new inflow. Advance another thirteen steps and sync. The added amount should now be 182.35 mL. See [the mass balance](Numerics.md#finite-pours).

The optional receivingPlaneMetres is the local Z coordinate of the fixed landing plane in metres. The default is 0. The visible lip sits at that level plus dropMetres. Set the plane near the receiving surface. Adjusting the plane alone moves the geometry vertically and leaves the range, flight time and water budget unchanged. For a larger example see [Fern Falls](Falls.md).

The stats fields pourStoredLitres, pourAirborneLitres and pourLandedLitres describe the current or last source at the reported completed time. Compare the expected landed amount with the measured addedLitres after accounting for any other inlets. Use pourFirstImpactSeconds for the absolute simulation time and pourImpactUV for the landing centre. A new pour requires the previous one to have finished on the confirmed clock. Reset clears it. The lip must be on the grid and the entire impact patch must land inside it. Valid ranges are 0.01–50 m drop, 0.05–10 m/s speed, at least 0.005 m width, 0.001–10,000 L/s flow and 0.001–3,600 s duration. The discharge divided by launch speed and width must fit the drop.

For a wake, create a paused lake at width 64, use `ControlWater` with `action="resident"` and pass its ID to `StartWaterWake`. Use the following arguments.

```json
{
  "id": "<domain ID>",
  "startU": 0.25, "startV": 0.5,
  "endU": 0.75, "endV": 0.5,
  "durationSeconds": 2, "lengthMetres": 2.4,
  "beamMetres": 1, "headMetres": 0.24
}
```

Issue twenty `gpu_step` calls of 0.05 seconds and one `sync` for a test. Expect `stats.bWakeActive` to be true, `wakeProgress` near 0.5 and `wakeUV` near `{ "x": 0.5, "y": 0.5 }`. Both volume counters should be zero. The reported position follows completed solver time. A second track can be rejected while the first is queued or active. Avoid `sync` during playback.

For a breaking crest, configure a paused lake at width 128, call `ControlWater` with `resident` and enable `SetBreakingWaves`. Apply `ImpulseWater` at (0.5, 0.5) with a 1.5 m radius and 4 m/s peak speed. Run four `gpu_step` calls of 0.05 s and `sync`. Read `stats.flyingParcels` and `stats.breakerLitres`. The water in flight already contributes to `stats.litres`. Disable the effect and continue stepping. After one second both airborne readings should be zero. The preference survives a reset. A reset clears all in-flight water and restores the initial condition.

For a wave experiment, create a paused lake at width 64. Pass its ID to SetWaveMaker with peakAcceleration 2, periodSeconds 4, bandMetres 3 and phaseLag 0.5. Step 0.12 s and inspect u=0.09, v=0.5. Expect a positive X velocity and no volume source. A report includes waveAcceleration, wavePeriodSeconds, waveBandMetres and wavePhaseLag. When disabled, waveAcceleration is zero. To run on the GPU use the same controls below.

For hardware ray tracing, start the editor with `./Tools/lab.ps1 Editor -RayTracing` on a compatible D3D12 machine. Send `ControlWater` with `resident`, then `ray_mesh`. The actor builds a static mesh once and evaluates world position offset from the live field. Check `stats.bRayTracingSurface`. Switching back with `procedural` keeps the field resident and avoids a readback. Resetting or leaving resident mode releases the ray mesh. Blueprint users can call **Set Ray Tracing Surface** after **Set Resident Surface**. This control selects geometry. The host still decides how to light the scene. See [hardware Lumen and path-traced stills](RayTracing.md) for launch flags and comparisons.

To switch to [shaded CPU water](Portable.md), send `ControlWater` with action `portable`. A successful reply has `portableActive=true`, `stats.bResident=false` and `stats.bGPUActive=false`. It reads back any active resident field once. Clear a custom surface override before requesting this mode. The `diagnostic` action restores the diagnostic material. Blueprint uses Set Portable Surface and Is Portable Surface Active.

Pause for a repeatable experiment. Use `step` for CPU work in (0,1] seconds. For live GPU data call `resident`, then repeat `gpu_step` with seconds=0.05. Use ProbeWater for a point or [TraceWater](Queries.md) for the first crossing along a segment. Both avoid copying the grid. Only use `sync` if an exact full-field snapshot is needed, then `diagnostic` to return to the diagnostic renderer. Check the simulated clock and stop if progress stalls. Compare stats.scheduledSeconds with seconds to see how far the latest report is behind. That gap includes readback latency. Use the timestamp of a probe queued after stepping to measure the completed simulation time more precisely. The bGPUActive flag describes the configured backend, bResident describes a live persistent field.

Run `./Tools/lab.ps1 MCP` on Windows with Python 3 to test against a separate disposable editor. [The smoke client](../Tools/mcp_smoke.py) uses an ephemeral loopback port and no third-party Python packages. It creates an unsaved sink, edits the preview, verifies a finite supply before and after landing, breaks the wall, measures the spill, switches to a lake, starts and stops a wave maker, adds a source, drains on the resident GPU, changes optics, compares a probe with a snapshot, applies a pulse and checks CPU handoff volume. It also checks the underwater pass across changes of backend and tests tidal inflow, the reported sea level and a moving pressure field. The client also checks projected sunlight and the optional seabed texture before and after a CPU handoff. It registers a translucent layer, rejects invalid edits and releases the slot. It moves the flooded domain, checks the high and low ends of an accelerating tank, switches the visible side faces and selects the riverbed beneath a bridge. It compares a live trace against a point probe while the domain moves between submission and collection. It also saves and restores the moving pressure field in a temporary local slot. Before editing, the client matches the MCP session ID with the new process's log. It asks that editor to discard its unsaved test scene and exit after the checks finish. The native automation suite checks incomplete terrain coverage and high elevations.

See [Epic's UE 5.9 release notes](https://dev.epicgames.com/documentation/unreal-engine/unreal-engine-5-9-release-notes) for the wider editor toolset system. Treat this integration as experimental.

## Regression suites

Use Python 3.10+ from the repository root. Inspect the commands without launching Unreal on any host. Run them on Windows with PowerShell and MSVC. Close WaterLab before running an engine suite. Install UE 5.9 for every suite except `portable`. Rendering tests need a suitable GPU and FFmpeg on PATH.

```powershell
python Tools/validate.py --plan --suite all
python Tools/validate.py
python Tools/validate.py --suite engine dynamics
python Tools/validate.py --suite closeups
python Tools/validate.py --suite appearance vulkan --skip-build
python Tools/validate.py --suite all
python Tools/validate.py --suite stereo
python Tools/validate.py --suite all rays stereo
```

| Suite | Scope |
| --- | --- |
| `portable` (default) | MSVC solver, graphics log checks, Python report tests, [release checker regressions](Release.md), [temporary build cleanup](Release.md#temporary-verification-builds), Windows solver binary scan and source ZIP checks |
| `engine` | [Dedicated server spill and one-hour channel replay](Checkpoints.md#dedicated-server), D3D12 SM6 and D3D11 SM5 automation with RHI validation, plus a live loopback MCP session |
| `dynamics` | [Narrow creek profile](Rendering.md#fitting-the-creek-grid), shoreline probes, breaking crests, waterfall delivery, tidal exchange, launch controls, buoyancy, slosh, [paired basins](Outlets.md), [matched waterline crossings](Underwater.md#the-second-outline-under-the-crest) and [cursor traces](Queries.md) |
| `closeups` | [D3D12 checks across five scenes](Ripples.md#check-the-five-scenes) for the underwater rock, exposed bed, [view beneath a crest](Underwater.md#the-dark-strip-under-the-wave), [reflected bottom](Underwater.md#filtering-the-reflected-bottom), repeated reflections and moving foam. Also included in `appearance`. |
| `appearance` | [Offline comparison clips](../Tools/compare.html), [sunlight on the wake](Ripples.md#resident-gpu-water), daylight camera 0 comparisons and effect checks across the five showcases, [refraction over a submerged creek stone](Ripples.md#the-stone-in-forest-creek), [views with the surface hidden](Ripples.md#inspect-the-bed-at-the-same-instant), [the slope of the submerged sand](Ripples.md#the-diagonal-below-the-north-point), the [opening rock at 720p through 2160p](Ripples.md#the-rock-at-different-resolutions) and [ripple tests](Ripples.md) at the waterline, in a moving sunset shot and [across the waterfall foam](Ripples.md#straight-cuts-through-foam) |
| `vulkan` | Windows Vulkan SM6 automation, [Survey Launch highlights](Ripples.md#resident-gpu-water), the opening descent, reflected bottom, sunset breakers and the first creek shot |
| `mobile` | Seven Windows ES3.1 diagnostics, the 720p opening, [narrow creek profiles](Rendering.md#fitting-the-creek-grid), the [CPU creek, waterfall and coasts](Portable.md) with desktop and mobile lighting, three liquids, pulse and wake controls, a buoy, wet sand, ripple repetition, [sun glints](Ripples.md#sunlight-beside-the-launch), shallow light, [river mouth foam](Portable.md#foam-at-the-river-mouth), [four moving island reflections](Portable.md#the-island-reflection), [six CPU waterline crossings](Underwater.md#check-a-moving-cpu-waterline), [22 seconds of swash](Shore.md#wave-detail-and-cost) and [three tides](Ocean.md) |
| `stereo` | Optional [two-eye emulation](Transmission.md#two-eye-comparison) on Windows D3D12. Both separate and instanced stereo check submerged objects, the waterline and the view from below. |
| `rays` | Optional [D3D12 hardware ray tracing](RayTracing.md) tests, native MCP, the 1080p opening descent, sunset breakers, creek motion, [sunlight on the wake](Ripples.md#resident-gpu-water), nine views including [film stills](RayTracing.md#match-a-frame-from-a-film), material checks and wave controls. Invoke explicitly, even with `all` |
| `distribution` | Isolated Win64 plugin build and editor ZIP launch, ten cooked game stills including a CPU creek, tank reversal and connected basins, the moving creek, [sunlight on the wake](Ripples.md#resident-gpu-water), [staged game checks](Ripples.md#check-the-windows-build), a Shipping capture and [release checksums](Release.md) |

Add `stereo` or `rays` explicitly to include them with `all`. The [runner](../Tools/validate.py) shares the editor and Development game builds across suites. Distribution also builds Shipping. Use `--skip-build` only with matching binaries for every requested configuration. Commands run serially because captures share file names and a GPU. The runner stops at the first failure and returns a nonzero exit code. It prints the path of `build/validation/<UTC time>/report.json` before the first job. Each step records its arguments, result and log name relative to that report. Durations include startup and compilation. Use the dedicated [GPU profiles](Rendering.md#compare-gpu-profiles) to measure frame cost. Logs, reports, screenshots and staged games stay local.
