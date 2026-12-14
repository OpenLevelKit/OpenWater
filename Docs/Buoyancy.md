# Floating bodies

Add spherical supports to an Unreal physics body. The supports read the simulated water level and horizontal current at their centers. The water pushes the body. These forces are one-way, so moving the body alone does not displace water or generate a wake. The [Survey Launch](Wakes.md) uses a separate pressure source.

## Try the wake

```powershell
./Tools/creek.ps1 Play -Scene Survey -Buoy
./Tools/creek.ps1 Buoyancy -SkipBuild
./Tools/creek.ps1 Buoyancy -Record -SkipBuild
```

The last command requires FFmpeg. Open `build/Survey/Buoy/Film/index.html` to scrub both 180-frame recordings with their measured vertical travel, tilt, immersion and sample age. `-Scene Survey -Buoy` also works with Capture, Reel and Profile. Profile adds the CPU timer `OpenWater/GameThread/Buoyancy`. The timer covers support processing, force submission and readback requests. GPU probe work is separate.

For a moving view run `./Tools/creek.ps1 Reel -Scene Survey -Buoy -SkipBuild`. In the final shot of `build/Survey/Buoy/OpenWaterSurvey.mp4`, watch the marker as the stern passes and the wake reaches its supports. The camera starts above the cabin and drops toward the water as the waves settle.

## Blueprint and C++

1. Give the floating actor a movable primitive root with physics simulation, gravity and a mass in kilograms. Use an upright, unit-scale Open Water Domain. Its **Buoyancy** component manages all supports.
2. Call **Set Buoyant Body** on that component with the actor and an array of [spheres](../Plugins/OpenWater/Source/OpenWater/Public/OpenWaterBuoyancyComponent.h). Offset Cm is root-local and follows actor scale. Radius Metres is a world-space radius. Use 0.01–10 m and at most 64 supports total per domain. Spread the supports apart to resist tipping. Keep them disjoint because their volumes add.
3. Read **Get Buoyancy State**. Registered, simulating, sampled and wet have distinct meanings. Check Water Seconds and Frames Old before using the forces to drive other effects. A body with no usable wet sample receives no force.
4. Replace all supports by calling Set Buoyant Body again. Call **Remove Buoyant Body** to unbind. The component stops ticking when the last binding is gone. Water reset clears samples and keeps the bindings.

For AI control use [SetWaterBuoyancy over Unreal MCP](Automation.md). Binding in an editor world does not turn on physics.

## Forces and timing

[Archimedes' principle](https://openstax.org/books/university-physics-volume-1/pages/14-4-archimedes-principle-and-buoyancy) gives upward force ρgV. The [support model](../Plugins/OpenWater/Source/OpenWater/Public/OpenWaterBuoyancy.h) integrates the circular cross section between the bed and free surface, clipped to the sphere. Clipping at the bed matters in shallow water. Subtracting two [spherical caps](https://mathworld.wolfram.com/SphericalCap.html) gives an independent test of the result.

Drag is linear in the difference between water velocity and rigid-body velocity at each support. The coefficient is displaced mass times Drag Rate, capped by the support's mass share divided by the physics interval. Default density is 1,000 kg/m³ and drag rate is 6 s⁻¹. The component converts newtons to Unreal force units and calls [AddForceAtLocation](https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Engine/Components/UPrimitiveComponent/AddForceAtLocation) at each center. Water velocity is horizontal. Do not count submerged mesh volume separately.

CPU sampling uses the current field. Resident sampling batches all supports independently of the public probe ticket. The component keeps at most one pending batch and never synchronizes the full grid. It recomputes support pose and rigid-body velocity every pre-physics tick. On a paused field it reuses the exact result for the same cell and water revision with zero latency. A change of cell triggers a new request. Zero-duration edits such as an impulse also change the revision. On a changing field it discards readings older than eight ticks or displaced farther than the larger of one radius and two cells. Samples more than 0.25 s behind the scheduled water time or outside the domain are always discarded. Fast motion can therefore temporarily lose support. Match the grid and support size to expected speeds.

## Regression

[The four checks](../Tools/check_float.py) compare a 20 cm radius sphere in a one-metre tank on the CPU and GPU, then compare a 14.48 kg buoy beside a moving launch with and without hull pressure. The tank is translated and yawed 37°. Its sphere moves onto a dry strip and then outside the domain. A simultaneous public GPU probe must still return one metre.

On Windows UE 5.9.0, desktop GPU, D3D12 SM6, fixed 30 Hz, the tank runs reached a minimum center height of −0.139 m. Both settled within 0.01 mm of half immersion. The paused tank check requires zero latency on every settled sample. In a recorded run beside the launch, four 12 cm supports produced 12.26 cm peak vertical travel and 12.70° peak tilt. Their median sample age was two frames and p95 was three. A run without recording gave 12.06 cm and 13.04° with a median age of three and p95 of four. The pressure-free control stayed within 0.01 mm and 0.01°. [Portable tests](../Tests/water.cpp) also check roll torque, partial immersion, current response and force balance at 30, 60 and 120 Hz. These timings and movements depend on the scenario, device and physics step.

## Profiling four supports

```powershell
./Tools/creek.ps1 Profile -Scene Survey -Buoy -Widths 384 -Runs 3 -SkipBuild
```

In three 1920 × 1080 Survey runs on Windows, UE 5.9.0 build 61469031, D3D12 SM6, desktop GPU, the game thread spent 0.038 ms (p95 0.052) in the component. The GPU spent 0.0075 ms (p95 0.0158) in `OpenWaterProbes` on active frames. There were 119, 119 and 120 active frames of 240 per run. The 384 × 288 solver measured 0.0379 ms (p95 0.0390). These figures are medians across the runs. They describe the timed component and compute passes only. They exclude the cost of rendering the added scenery and integrating the body in Chaos.
