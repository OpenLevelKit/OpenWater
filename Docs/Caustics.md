# Projected sunlight

Water can concentrate sunlight into moving patterns on the bed. Press **K** in WaterLab to switch from the inexpensive animated pattern to a GPU projection. For a repeatable comparison run the following from the repository root.

```powershell
./Tools/creek.ps1 Compare -Scene Survey
./Tools/creek.ps1 Effects -Scene Survey -SkipBuild
python Tools/check_render.py --scene Survey
./Tools/creek.ps1 Play -Scene Shore -Caustics -SkipBuild
```

Open `build/Survey/compare.html`, choose **Projected sunlight** and slide over the sand beside the launch. Press **U** while playing a coastal scene to go underwater. The wake, wind and local depth affect the light. A dry cell receives no contribution.

## Use in a project

1. Enable the resident surface on an Open Water Domain. Keep the actor upright and at unit scale.
2. Pass the forward vector of your directional light component to **Set Water Caustics**. Use the world direction in which the light travels. The vector must point down. WaterLab uses strength 0.82. Pass a value in [0,1]. Zero releases the additional texture and returns to the simple artistic pattern.
3. Call the setter again when the sun changes direction. An already-resident paused pool can update its lighting without a simulation step. The setting survives a reset and CPU handoff. Only the resident GPU path allocates the projection.
4. Use the stock Single Layer Water and underwater materials or sample **Caustic Field** at domain UVs. The RGBA16F channels hold relative power, free surface Z, bed Z and the contribution weight. Heights are local metres. For your own receiver an example multiplier is `1 + strength * weight * (power - 1)`. Exclude points above the surface and avoid applying the light twice.

For [Unreal MCP](Automation.md), use the following arguments with the **SetWaterCaustics** tool. Replace the id with the one returned by CreateWater. Inspect `causticsActive`, `causticStrength` and `sunTravel` in the response.

```json
{"id":"OpenWaterDomain_0","sunX":0.4,"sunY":0,"sunZ":-1,"strength":0.82}
```

## What the GPU computes

The [render graph](../Plugins/OpenWater/Source/OpenWater/Private/OpenWaterLight.cpp) runs two compute passes after surface export. Both read the resident simulation. Neither modifies the solver buffers or requires a CPU readback.

1. [RefractCS](../Plugins/OpenWater/Shaders/OpenWaterLight.usf) samples 4 × 4 rays per simulation cell. It combines free-surface gradients with the [wind waves](../Plugins/OpenWater/Shaders/OpenWaterWind.ush) and [ripples](../Plugins/OpenWater/Shaders/OpenWaterRipples.ush) used in the surface material. The filter width follows the projection resolution. Each ray refracts into water with a relative index of 1/1.333. It estimates the drop to the bed, samples the bed at that hit and corrects the intersection once.
2. A ray contributes to four adjacent bins using bilinear weights. The host chooses the largest subdivision count `s` up to 32 that keeps 16 × width × height × s² within an unsigned 32-bit sum. Each ray contributes s² before edge clipping. Atomic addition makes that sum independent of arrival order. A 512 × 384 grid keeps 32 subdivisions. At 1,024 × 1,024 the choice is 15, so even if all rays converge on one bin their total cannot exceed 3,774,873,600.
3. **ResolveCS** divides by 4 × s² to give unit power on a uniform receiver, caps the value at six and fades the contribution near the domain boundary, dry ground, thick foam, deep water and the horizon. The mask tapers over a longer distance when the rays enter at an angle.
4. The [surface material](../Tools/Caustic.hlsl) estimates which part of the bed is visible through a flat interface. The [underwater pass](../Tools/Underwater.hlsl) samples the same map at the scene hit. Both reduce high frequencies at oblique angles.

A 384 × 288 domain projects 1,769,472 rays to 768 × 576 texels. A persistent color texture costs 3.375 MiB and a transient accumulator costs 1.6875 MiB before alignment. There is no extra pass or allocation at strength zero.

The method uses a height field and one incident direction. It approximates visibility and does not trace against individual meshes, the Lumen scene or overhanging geometry. The receiving surface follows the simulated bed. A prop above the bed can show an offset projection. Hard light caps, edge clipping and attenuation are intentional artistic limits. The simulation's water volume balance is independent of light energy.

For background see [Rendering Water Caustics in GPU Gems](https://developer.nvidia.com/gpugems/gpugems/part-i-natural-effects/chapter-2-rendering-water-caustics) and [Ray Tracing Gems II, chapter 30](https://developer.download.nvidia.com/ray-tracing-gems/rtg2-chapter30-preprint.pdf). OpenWater uses its own forward projection and integer accumulation. It requires no hardware ray tracing.

## Numerical and optical checks

`OpenWater.GPU.GridSize` fills a 1024 × 1024 pool with half a metre of water at 12.5 cm spacing. It checks for 8,192 m³ and mean interior irradiance within 1% of unity, excluding a 32-texel rim of the 2048 × 2048 projection. It passed on Windows UE 5.9.0 with D3D12 SM6, D3D11 SM5 and Vulkan SM6 on the desktop GPU. The D3D11 and Vulkan runs both measured 0.999636. See [grid sizes and memory](Rendering.md#fitting-the-creek-grid).

`OpenWater.GPU.Caustics` reads an isolated test texture. On D3D12 SM6 in a 128 × 96 level pool, the interior mean was **0.999971** with variance 0.037392. Changing from a vertical beam to a slanted one changed power by 0.281279 on average. The test also checks repeatability, invalid directions, a dry basin, release on CPU handoff and bitwise equality of the water cells after changing the lighting.

At 0.2 s, a radial impulse changed power by 0.329006 within 1.5 m of its centre, averaged across texels. Outside a radius of 3 m the measured change was zero. The control used the same waves, lighting and clock. In the [waterline test](Underwater.md), switching to projection changed the lower part of the submerged view by 9.36 channel levels on a 0–255 scale and the upper part by 0.35.

## Cost in Survey Launch

```powershell
./Tools/creek.ps1 Profile -Scene Survey -Height 1440 -Widths 384 -SkipBuild
./Tools/creek.ps1 Profile -Scene Survey -Height 1440 -Widths 384 -Caustics -SkipBuild
```

The projected variant writes to `build/Survey/Projected/1440p`. Its profile requires both the requested strength in the log and a nonzero `GPU/OpenWaterCaustics` timer. Archive the two reports between trials.

| Time in milliseconds, median / p95 | Simple pattern | Projected sunlight |
| --- | ---: | ---: |
| OpenWater solver | 0.0381 / 0.0391 | 0.0380 / 0.0391 |
| Projection pass | Off | 0.0439 / 0.0450 |
| Single Layer Water | 0.3988 / 0.6982 | 0.4030 / 0.5274 |
| Whole scene on GPU | 4.0426 / 5.0903 | 4.0860 / 5.0661 |
| Frame | 5.4480 / 6.5484 | 5.6224 / 6.7310 |

WaterLab used Windows UE 5.9.0 build 61469031, desktop GPU, D3D12 SM6, native 2560 × 1440, Lumen, Nanite scenery, camera 0, a 384 × 288 grid, moving pressure and spray. Eight fresh runs used the order ABBA BAAB, where A was simple. Each run measured 240 frames after skipping 100. Each entry is the median of the four run statistics. All eight runs completed the scheduled 12.166667 s. The change in median whole-scene GPU time was +0.0434 ms, about 1.1% on this machine. Do not generalize these timings to other hardware.
