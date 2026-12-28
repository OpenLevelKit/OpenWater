# Wakes from moving pressure

![The survey launch lifts its bow over its wake at Tidepool Cove](survey-launch.jpg)

[Watch the daylight and sunset passes](survey-motion.webp) · 8 seconds rendered in WaterLab

Use **Start Water Wake** on an Open Water Domain to drive a traveling wave through a river or pool. The wake changes the momentum stored on the grid. It can deflect around terrain, reach the shore and keep traveling after the source stops. A dry basin stays dry. No inlet or drain is involved.

## Prescribing a path

Use normalized endpoints (startU, startV) and (endU, endV) between 0 and 1. The path is a straight line at constant speed. Width and length are full diameters in metres. Head is the pressure at the centre expressed as a height of water. A higher head gives a deeper depression. See [the MCP example](Automation.md) for an editor recipe.

| Input | Accepted range |
| --- | --- |
| durationSeconds | 0.05 to 3,600 s |
| Track distance and speed | At least one cell and at most 20 m/s |
| beamMetres | At least four cells |
| lengthMetres | At least the beam and at most the longer domain dimension |
| headMetres | Positive and at most the smaller of 2 m and half the beam |

Keep a margin around the path. The footprint is clipped at the domain edge. A domain accepts one track at a time. Use the return value to detect rejection. Reset clears the track. Resident submissions start on the scheduled clock, after any work already queued. The GPU evaluates the pressure on the completed substep clock. Read `bWakeActive`, `WakeProgress` and `WakeUV` from Get Water Stats to follow the last completed result. The final position remains available after the track ends.

## Solver

Let *s* and *n* be the longitudinal and transverse offsets in metres from the moving centre. For length *L* and beam *B*, define

```text
r² = (2s/L)² + (2n/B)²
H  = head × fade × max(0, 1 − r²)³
Δ(h u) = −g h ∇H Δt
```

The [CPU reference](../Plugins/OpenWater/Source/OpenWater/Public/OpenWaterWake.h) and [compute shader](../Plugins/OpenWater/Shaders/OpenWater.usf) differentiate the polynomial analytically. Both evaluate the centre and fade at the midpoint of the active fraction of the step. A cubic smoothstep ramps pressure up and down over the shorter of one quarter of the travel time or the time to travel half a hull length. The solver limits step size to resolve the moving load. Depth changes through the existing fluxes.

This is a prescribed pressure approximation. It has no feedback from the pressure field into steering and no propeller, contact forces or displaced solid volume. The depression depends on speed, resolution and surrounding water. A fixed pressure shape need not maintain a rigid hull profile. See the [comparison of static and dynamic pressure models in the Journal of Fluid Mechanics](https://www.cambridge.org/core/journals/journal-of-fluid-mechanics/article/influence-of-static-versus-dynamic-pressure-distribution-strategies-for-modelling-nonlinear-waves-generated-by-ships/61331ACF6FD86F38DD4AFD291462257F). The compact profile and tests here are independent implementations.

## Reproduce the solver checks

`./Tools/test.ps1` includes a 16 × 12 m flat basin with 0.5 m of water. A 2.4 × 1 m pressure patch with 0.24 m peak head travels 8 m at 4 m/s. At 1.5 s the centre is at (10, 6) m. Measure the off-axis wake between x = 5 and 8 m, at least 0.6 m from the track. Reverse the trip and compare reflected depths and momenta. Also check invalid inputs, overlapping trips, reset, restart, water balance and a dry run.

| CPU grid | Crest | Trough depth below rest | Largest off-axis change astern |
| --- | ---: | ---: | ---: |
| 64 × 48 | 5.00 cm | 11.85 cm | 3.39 cm |
| 128 × 96 | 7.49 cm | 18.36 cm | 5.56 cm |
| 192 × 144 | 8.83 cm | 20.80 cm | 7.08 cm |

These are regression measurements. The strong resolution dependence matters when choosing a grid. The four-cell minimum still smooths the wake significantly.

`./Tools/lab.ps1 Test` includes `OpenWater.GPU.Wake`. On Windows UE 5.9.0, D3D12 SM6, desktop GPU, the 128 × 96 axial pass after 24 steps of 0.0625 s had mean absolute depth error 3.88 × 10⁻⁸ m against the CPU, relative volume error 1.51 × 10⁻⁸ and peak change 18.35 cm. At step 45 the peak change was 3.84 cm. The same frame 24 comparison on D3D11 SM5 and Windows Vulkan SM6 gave mean depth errors of 4.78 × 10⁻⁸ and 4.26 × 10⁻⁸ m respectively. The oblique test combines tide, a finite pour and a wake at a late simulation time with a deliberately limited first step budget.

## Play Survey Launch

See [floating bodies](Buoyancy.md) for an independent physics marker that responds to the wake and a paired video test against the pressure-free launch.

On Windows, use **Play Survey Launch.cmd** after cooking, or start the current source build in PowerShell.

```powershell
./Tools/creek.ps1 Play -Scene Survey
./Tools/creek.ps1 Play -Scene Survey -NoSpray -SkipBuild
./Tools/creek.ps1 Play -Scene Survey -NoLoad -SkipBuild
```

A 2.44 × 1 m autonomous launch follows an 11 m track in Tidepool Cove at 4 m/s. After the crossing it turns and comes back. **C** cycles four cameras. **S** toggles spray. **M** changes the wave maker. **T** toggles sunset. **W** toggles wind ripples. **Space** pauses playback. For a clean control the wave maker starts off. The small 1.6 cm wind ripples only affect appearance.

The [model](../Source/WaterLab/WaterLabLaunch.cpp) belongs to WaterLab. The pressure, foam and spray live in the plugin. The [launch vertex shader](../Tools/Launch.hlsl) samples the live field fore and aft on both sides to estimate pitch, roll and heave. It also uses the GPU time offset to correct for unfinished work. This gives the boat a visible response without waiting for readbacks. The prescribed path stays fixed even when the surface moves.

### How the trail forms

The [surface pass](../Plugins/OpenWater/Shaders/OpenWater.usf) estimates bubble production from the pressure footprint, speed relative to the water, local flow and surface slope. Part of it is carried down as [bubbles that surface later](Foam.md). The material breaks the advected density into patches. Two outer bands drift outward, bounded by the local shallow-water wave speed. The positive divergence thins the bands. Transverse drift fades over two seconds. Quieter foam follows the horizontal current. These visual approximations do not enter the mass or momentum equations.

When **Wake Spray** is enabled on a resident domain, the first active passage seeds 2,048 quads. A [vertex shader](../Tools/WakeSpray.hlsl) computes their position on short ballistic arcs using the completed clock, the current water height and velocity. Dry samples suppress emission. The section hides after the trip and the same geometry serves later passages. Disable `bWakeSpray` to skip the droplets while keeping pressure and surface foam. With `-NoLoad` WaterLab moves the same model without starting a pressure track.

## Test the rendered passage

```powershell
./Tools/creek.ps1 Wake -SkipBuild
./Tools/creek.ps1 Compare -Scene Survey -SkipBuild
./Tools/creek.ps1 Effects -Scene Survey -SkipBuild
python Tools/check_render.py --scene Survey
```

The first command starts three fresh game processes at 30 simulation frames per second and writes `build/Survey/wake.json`. At six fixed times the test takes blocking snapshots. It verifies track position, pressure timing, zero added or removed water, residual volume error and the wave more than 1.6 m behind the centre. It compares CRC32 checksums of all 110,592 cells between the spray-on and spray-off passages on the same GPU. Each cell contains depth, both momentum components and bed elevation. Checksums are compared within the run. They need not be portable across drivers or devices.

Still captures, the reel and the three controls give the renderer at least 150 frames to settle before the simulation clock starts. At frame 90 each control and appearance test also checks the sunlit deck. In the 46 × 19 patch of the reduced image, at least 170 pixels must have all channels above 166 and fewer than 100 can have all channels below 32. This caught a dark deck on a first Vulkan capture even though the frame as a whole looked similar.

For the clear daylight appearance cases, at least 35% of the 63 × 27 patch below the hull must have both green and blue above red by more than ten levels. The missing-water Vulkan capture measured zero and a rendered repeat measured 67%. Tannin and coffee cases use their own color checks.

UE 5.9.0 on Windows, desktop GPU, D3D12 SM6, 384 × 288 grid at 6.25 cm spacing, 0.235 m peak head and 1920 × 1080 output gave these results.

| Simulation time | Boat Y | Pressure active | Peak absolute level change | Peak change astern |
| ---: | ---: | :---: | ---: | ---: |
| 0.5 s | −5.5 m | No | 0.00 cm | 0.00 cm |
| 1.5 s | −3.5 m | Yes | 27.38 cm | 1.63 cm |
| 2.3 s | −0.3 m | Yes | 31.25 cm | 4.07 cm |
| 3.0 s | 2.5 m | Yes | 32.31 cm | 7.12 cm |
| 3.8 s | 5.5 m | No | 14.36 cm | 9.73 cm |
| 4.8 s | 5.5 m | No | 8.82 cm | 1.37 cm |

The control stayed level at the recorded precision. All six spray-on and spray-off checksums agreed. The largest volume residual in the loaded run was 3.04 × 10⁻⁸ of the initial pool volume. A wake remained after the pressure stopped at 3.75 s.

Open `build/Survey/compare.html` after Compare. Slide between the loaded run and the control or isolate the droplets. The image checks use a fixed 320 × 180 area reduction on a 0–255 channel scale. In the water patch, disabling pressure changed the mean absolute channel value by 60.29, compared with 0.02 for a repeated render. At the bow, disabling spray changed it by 7.20 compared with 0.05 for the repeat. This checks that each effect is visible in the intended area. It does not measure physical accuracy.

## GPU time for a passage

In the same scene at 2560 × 1440, with Lumen, Nanite scenery and native screen percentage, the median whole-scene GPU cost of pressure and spray together was 0.0582 ms above the control. The control includes the moving boat. The difference includes extra shading of the disturbed water and changes to reflection and shadow workloads.

| Mode | Solver | Surface export | Single Layer Water | Whole GPU | Frame |
| --- | ---: | ---: | ---: | ---: | ---: |
| No pressure | 0.0379 / 0.0388 | 0.0079 / 0.0085 | 0.369 / 0.566 | 3.986 / 4.988 | 5.440 / 6.349 |
| Pressure | 0.0381 / 0.0391 | 0.0078 / 0.0082 | 0.392 / 0.620 | 3.995 / 5.016 | 5.366 / 6.475 |
| Pressure and spray | 0.0380 / 0.0389 | 0.0076 / 0.0082 | 0.395 / 0.624 | 4.044 / 5.073 | 5.568 / 6.723 |

Each pair gives median / p95 milliseconds. The host used UE 5.9.0 build 61469031, Windows D3D12 SM6, desktop GPU, camera 0, clear daylight, a 384 × 288 grid and eight integration slots per 1/30 s frame. Projected caustics were off. Three runs per mode used 240 frames each after skipping 100 frames. The order rotated by one place each round. Values are medians of the three run statistics. Every process reported 12.166667 s scheduled and completed. The solver timings differ by only tenths of a microsecond. Use the whole-scene GPU numbers when budgeting the visual effect.

```powershell
./Tools/creek.ps1 Profile -Scene Survey -Height 1440 -Widths 384 -NoLoad -SkipBuild
./Tools/creek.ps1 Profile -Scene Survey -Height 1440 -Widths 384 -NoSpray -SkipBuild
./Tools/creek.ps1 Profile -Scene Survey -Height 1440 -Widths 384 -SkipBuild
```

Save each `profile-384.json` before repeating the sequence. The three locations are `build/Survey/NoLoad/1440p`, `build/Survey/NoSpray/1440p` and `build/Survey/1440p`. Use `python Tools/profile.py --combine` within each mode. The automated percentage comparison requires identical render settings and rejects comparisons across these three modes.
