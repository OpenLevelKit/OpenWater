# Wakes from moving pressure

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
