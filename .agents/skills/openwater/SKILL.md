---
name: openwater
description: Build, test or control the OpenWater Unreal Engine 5.9 fluid plugin through Blueprint, native Unreal MCP or the portable solver. Use for WaterLab scenarios, terrain, drains, CPU and GPU regressions, and contributions to this free MIT-licensed project.
---

# OpenWater

Work from the repository containing WaterLab.uproject. See [MIT and sponsorship terms](../../../Docs/Licensing.md) before describing commercial rights. MIT allows free personal and commercial use. Donations and sponsorships are optional. Keep implementation independent of proprietary assets and code.

## Controlling an editor

Use the selected project's Unreal MCP connection. Discover `OpenWaterAgents.OpenWaterToolset` via `list_toolsets`, then use `describe_toolsets` with `include_schemas` for exact names. In search mode use `call_tool` with `toolset_name`, `tool_name` and `arguments`. Inspect `structuredContent.returnValue.error` as well as MCP errors. Prefer an existing matching domain from ListWater. PIE takes precedence over the editor world, so refresh IDs after transitions.

- To measure a spill, create a paused `sink` at width 64, call ControlWater with action `break`, then `step` for 0.25 seconds. InspectWater at u=0.64 and v=0.5 should show positive depth and near-zero volume error. See [the live client](../../../Tools/mcp_smoke.py).
- A step may consume less time than requested. Compare returned seconds and stop on no progress. Pause ticking before deterministic comparisons. Use `step` for CPU work. Select `resident` for the GPU surface and request `gpu_step` in 0.05 s increments. On either backend, call ProbeWater at u,v, then pass its ticket until ready. A CPU batch is ready on the first poll and refers to the original request time. While bSamplesStale is true, InspectWater reads an older CPU copy. Use `sync` only when a full blocking copy is warranted. See [controls](../../../Docs/Automation.md).
- Use [TraceWater](../../../Docs/Queries.md) for 1–64 world segments with startCm and endCm. Read ready, hits and seconds. If pending, poll the returned ticket with segments=[] on the same id. An expired ticket is an error. A miss has bHit=false. Use ImpulseWaterAlongSegment with a single segment to push the surface without waiting for a report. A resident trace and a point probe can run together.
- For a [translucent image below water](../../../Docs/Transmission.md), use SetWaterTranslucency with actorPath, enabled, slot and an optional componentName. Inspect submergedMeshes. Registration in the editor activates on a resident game domain. Test with `./Tools/creek.ps1 Transmission -SkipBuild`.
- Use SetWaterBuoyancy for [floating bodies](../../../Docs/Automation.md). Pass a separate actor's full scene path as actorPath. Offsets are root-local centimetres and radii use world metres. Check bRegistered and bSimulating separately in buoyancy state. Pass an empty spheres array to remove the binding.
- Use SetOceanEdge for an open basin on local −X. A paused resident lake at width 64 with enabled=true, meanMetres=0.93, amplitudeMetres=0.06 and periodSeconds=6 should report stats.seaLevelMetres near 0.96 after ten 0.05 s GPU steps and sync. An open boundary affects both addedLitres and removedLitres. Call SetUnderwaterView with enabled=true to follow the live surface from below. Check underwaterActive after enabling the resident surface. SetUnderwaterBed takes a wrapping sRGB Texture2D object path in texturePath, plus tileMetres and brightness. Pass an empty path to restore ambient reflection.
- Compare small waves on the same grid with SetSurfaceReconstruction off and on. Check stats.bReconstructSurface and the completed time. The [limited slopes](../../../Docs/Numerics.md#limited-surface-reconstruction) affect the physical wave and survive actor reset and checkpoint restore.
- Use SetWaveMaker for periodic waves on the negative X side of a lake or beach. Use SI units, keep bandMetres between two cells and half the grid width and set peakAcceleration to zero to stop. Use ImpulseWater for a radial kick without changing volume. The radius is in metres. PaintFlow uses a normalized radius and a signed depth rate. For a fixed total, use SetWaterDischarge with normalized u,v, radiusMetres and litresPerSecond. Negative drains and zero clears the disk. If a cell would exceed 2 m/s, the edit fails. Check addedLitres and removedLitres at the completed time.
- [DrainWaterTo](../../../Docs/Outlets.md) connects separate CPU grids or two resident ones for one interval. Use the actual IDs from ListWater. Set advanceSlices=4 on a paused resident pair to step both solvers, or omit it and manage both clocks yourself. Compare synchronized addedLitres and removedLitres on otherwise isolated pools. `./Tools/creek.ps1 Drain -SkipBuild` checks the two sight glasses against the GPU and a closed-valve control.
- PourWater emits a finite supply from a stationary lip along local +X. The [small pour recipe](../../../Docs/Automation.md) uses a paused sink and drops 182.35 mL into the pool. Check pourStoredLitres, pourAirborneLitres and pourLandedLitres at the completed clock. Compare with addedLitres. Set receivingPlaneMetres to the fixed landing plane in local Z, e.g. 0.205 for the sink. Do not schedule another pour while water is still in flight.
- MoveWaterDomain carries the filled grid with worldCm and yawDegrees. Set continuous=true when animating. Use SetContainerMotion to apply a physical acceleration in the local plane. Supply accelerationX and accelerationY in m/s², yawRateRadians in rad/s and yawAccelerationRadians in rad/s². Omitted terms default to zero. Call again with only id to release. SetWaterSides can draw the outer faces on the resident path. Check the [sliding basin](../../../Docs/Motion.md) with `./Tools/creek.ps1 Slosh -SkipBuild` and open `build/Creek/Tank/Check/index.html`.
- For [checkpoint replay](../../../Docs/Checkpoints.md), pause, use SaveWaterCheckpoint with id and a fresh lowercase slot, and note stats.seconds. ListWaterCheckpoints shows available slots. LoadWaterCheckpoint replaces the receiving simulation. Use trusted project slots and reserve replace=true for an intended overwrite. A resident save blocks on readback.
- Use BakeWaterLayer to select a local vertical interval below a ceiling or ignore a bridge actor by refPath. BakeWaterLayer and BakeWaterTerrain replace initial conditions and require visibility collision under every point. Use it only for requested edits. Flow brushes affect the current simulation and reset on reconstruction. Do not save a level or publish a patch without authorization.

## Checking a floating body

Use `./Tools/creek.ps1 Buoyancy -SkipBuild` for CPU and GPU drops and two free drifts beside the launch. Add `-Record` to review the six-second [wake comparison](../../../Docs/Buoyancy.md) at `build/Survey/Buoy/Film/index.html`. Compare sample age, vertical travel and tilt. Forces are one-way.

## Checking a wake

Use [StartWaterWake](../../../Docs/Automation.md) with a paused 64-cell lake in resident mode. Start at (0.25,0.5), end at (0.75,0.5) and use a two-second duration, 2.4 m length, 1 m beam and 0.24 m head. Check wakeProgress and wakeUV after advancing. Use a beam of at least four cells. Only one track can be pending per domain.

Use `./Tools/creek.ps1 Breakers -SkipBuild` for [airborne crests](../../../Docs/Breakers.md). Repeat with `-Portable` and `-MobilePreview`. Check that both crests change while the ledger agrees with hidden spray. Read `bBreakerSprayActive` through `SetBreakingWaves` or `InspectWater` on either backend.

Use `./Tools/creek.ps1 Wake -SkipBuild` to compare the [survey launch](../../../Docs/Wakes.md) with pressure disabled and with spray disabled. Review `build/Survey/wake.json`. Use `-Scene Survey` with Compare and Effects, then run `python Tools/check_render.py --scene Survey`.

## Checking the shore

For [Driftwood Inlet](../../../Docs/Ocean.md) use `./Tools/creek.ps1 Play -Scene Inlet`. Run `./Tools/creek.ps1 Exchange -SkipBuild` to check three tides, then inspect `build/Inlet/exchange.json`. Use the boundary ledger for volume and cross-section estimates for direction. After Compare and Effects with `-Scene Inlet`, use `python Tools/check_render.py --scene Inlet`.

Press U for the [waterline](../../../Docs/Underwater.md) on either coast. C changes eye height in this view. Use `./Tools/creek.ps1 Dive -SkipBuild` for six matched controls. The default `Reel -Scene Shore -Underwater` checks both crest contrast and sky leakage. For comparable profiles keep camera, eye height, waves, lighting, screen percentage and grid constant. Use -NoView for a baseline.

For a waterfall run `./Tools/creek.ps1 Play -Scene Falls`. Use `./Tools/creek.ps1 Delivery -SkipBuild` to verify flight, landing, cutoff and the pool ledger from six frames. See [Fern Falls](../../../Docs/Falls.md). Use Compare and Effects with `-Scene Falls`, then `python Tools/check_render.py --scene Falls`.

For foam seams, render `./Tools/creek.ps1 Reel -Scene Falls -SkipBuild -SampleFrames (360..479)` and run `python Tools/check_falls.py --foam-motion build/Falls/Samples`. Check the four-second shot for straight cuts, loss of fine bubbles and freezes.

Use `./Tools/creek.ps1 Play -Scene Shore` for [Tidepool Cove](../../../Docs/Shore.md). The M key cycles physical wave settings. The W key toggles small wind waves and T changes the lighting. For captures use `-Sunset`, `-Camera 0` through `3` and `-Waves Rolling`, `Oblique`, `Gentle`, `Short` or `Off`. Default captures share camera 0. After an editor build, use `./Tools/creek.ps1 Swash -SkipBuild` for the probe and image series. Run Compare and Effects with `-Scene Shore`, then `python Tools/check_render.py --scene Shore`. The offshore mesh is visual. Use the simulated grid for probes and volume checks.

For profiles specify the scene, grid widths, camera and height. Save the JSON settings with each timing. Check scheduled versus completed time. Compare matching scenes and hardware using the [benchmark criteria](../../../Docs/ReferenceReview.md).

## Working on rendering

Check repeating wave patterns with `./Tools/creek.ps1 Capture -Scene Shore -Underwater -Frame 343 -SkipBuild` and `python Tools/check_ripples.py`. [The test](../../../Docs/Ripples.md) requires both irregularity and visible detail. Inspect the same rock and the open water beside it at frame 250 too. Use `./Tools/creek.ps1 Capture -Scene Shore -Underwater -Frame 334 -ClipFrames 69 -SkipBuild` and `python Tools/check_ripples.py --crossing` to catch repetition during motion. [The offline player](../../../Tools/compare.html) lets you step through both waterline and foam changes.

Launch `./Tools/creek.ps1 Play` for Forest Creek. Use the mouse or P for a wave, C to change view, O for optics, L for reflections and N for rock, timber and pine geometry. Use SetWaterOptics to change extinction coefficients in inverse centimetres. Use SetWaterCaustics with sunX=0.4, sunY=0, sunZ=-1 and strength=0.82 for a downward beam. Check causticsActive on a resident domain. Use strength=0 to release the map. Use SetWindWaves for short visual waves. The maximum displacement is 0.12 m. Use SetWaveMaker when probes and volume tests need physical motion. Use SetBreakingWaves for airborne water on steep crests. Count breakerLitres once inside the domain total. Disabling stops launches and allows existing parcels to land. Review [rendering](../../../Docs/Rendering.md) before editing shader graphs. Compare matching frames with `./Tools/creek.ps1 Compare -SkipBuild` and collect GPU timestamps with `./Tools/creek.ps1 Profile -SkipBuild`. Run `./Tools/creek.ps1 Effects -SkipBuild` at default settings after Compare and use `python Tools/check_render.py` with FFmpeg to verify the rendered differences. Keep captures and raw profiles out of source packages.

## Checking the portable renderer

For [hardware ray tracing](../../../Docs/RayTracing.md) on D3D12, run `python Tools/validate.py --suite rays` explicitly. Start the editor with `./Tools/lab.ps1 Editor -RayTracing`. Send `resident` followed by `ray_mesh` to ControlWater and check `stats.bRayTracingSurface`. Use `procedural` to restore the original surface. For a frozen reference use `./Tools/creek.ps1 Capture -Scene Shore -Frame 343 -PathSamples 96`. Report offline samples separately from real-time frame costs.

For [CPU water](../../../Docs/Portable.md), run `./Tools/creek.ps1 Play -Portable` or `-MobilePreview`. Try `-Scene Falls`, `-Scene Shore`, `-Scene Inlet` or `-Scene Survey`. Run `./Tools/creek.ps1 Delivery -MobilePreview -SkipBuild` to verify the waterfall supply and compare the six captures. For the launch, use separate captures with `-NoLoad` and with `-MobilePreview -NoShallows` to isolate the pressure wake and the light on the bed. Run `python Tools/validate.py --suite mobile` and inspect `build/Shore/MobilePreview/coast.json`. Each run verifies the expected backend and water ledger. Use `ControlWater` with action `portable` for a paused CPU scene. Inspect `portableActive`, `stats.bGPUActive` and `stats.bResident`. The switch from resident mode reads back the state once. Describe ES3.1 captures as Windows previews. Report physical device performance only from tests on that device.

For mobile refraction, [compare the three paths](../../../Docs/Portable.md#mobile-water-paths). Use `-MobilePath Deferred` for full Single Layer Water, `DeferredFallback` for the control and `Forward` for mobile forward. Run `python Tools/check_mobile_water.py` after the three captures. Inspect `build/Shore/MobilePreview/water.json` for the edge strength, reflection and ledger. Confirm the effective shader path in `WaterLab: Mobile` before comparing captures.

## Changing the solver

For a machine-readable plan run `python Tools/validate.py --plan --suite all`. On Windows choose the relevant [suites](../../../Docs/Automation.md#regression-suites) and check the exit code and per-job logs in the printed report directory. Run one suite command at a time.

For a cross-scene comparison, run the appearance suite and save its six views with [compare_runs.py](../../../Docs/Ripples.md#compare-changes-across-all-five-scenes). Use a fresh folder for each revision.

Run `./Tools/test.ps1` for the portable suite. Use `./Tools/lab.ps1 Test` for the Win64 editor, game and RHI checks, then `./Tools/lab.ps1 MCP -SkipBuild` for protocol changes. Consult [numerics](../../../Docs/Numerics.md) for units and thresholds. Report which configurations actually ran. Submit a minimal reproducible case with changes to wetting, mass accounting or timing.
