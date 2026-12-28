# Portable water on the CPU

OpenWater is free under the [MIT license](Licensing.md), including for commercial use. The portable surface renders the same depth and flow data on a small CPU grid. It needs a graphics device for drawing but no compute shader for the simulation. The Windows preview below uses the mobile renderer.

![Forest Creek rendered in the Windows ES3.1 preview with the CPU driving the stream](portable-creek.jpg)

[Run WaterLab in the browser](Web.md) to try the same CPU simulation through WebGPU. For upright tanks, the portable path can also draw a [side window](Motion.md#reading-the-window) or [transfer water through a valve](Outlets.md).

## Try it in WaterLab

Run these commands from the repository root on a Windows UE 5.9 development machine. Close WaterLab between runs.

```powershell
./Tools/lab.ps1 Build
./Tools/creek.ps1 Play -Portable -SkipBuild
./Tools/creek.ps1 Play -MobilePreview -SkipBuild
```

Press P or click the water to disturb it. C changes the camera and O cycles clear water, tannins and coffee. W adds wind detail. The Windows D3D12 path keeps desktop lighting. The Windows D3D11 ES3.1 path uses the mobile renderer and a separate clear-stream optical preset. Both paths use conventional geometry for the trees, logs and rocks. A change of backend affects lighting and materials as well as simulation resolution.

Press **U** in a coastal scene to cross the surface. The [underwater camera](Underwater.md#crossing-on-a-cpu-grid) supports both CPU paths. Its texture upload is independent of the optional refraction draw.

## Mobile water paths

For a close look at a partially submerged rock, run the same camera with three ES3.1 preview paths.

```powershell
foreach ($path in 'Forward','DeferredFallback','Deferred') {
    $view=@{Action='Capture'; SkipBuild=$true; MobilePath=$path; Scene='Shore'; HideBreakers=$true; HideFoam=$true; Camera=1; Frame=211}
    ./Tools/creek.ps1 @view
    if ($path -ne 'Deferred') { ./Tools/creek.ps1 @view -MobileDistortion }
}
```

The wave is white with [foam](Foam.md) at this rock. `-HideFoam` sets `OpenWater.PortableFoam 0` to show the water beneath it. The foam simulation keeps running. `-MobilePath` implies `-MobilePreview`. WaterLab applies startup overrides to that process only. The preview uses mobile HDR, disables framebuffer fetch and omits the editor's GBuffer visualizers, which require desktop scene textures. Each run checks Unreal's effective shader path in the log. The normal `-MobilePreview` still uses the deferred fallback.

| Path | Renderer | Water | Folder under `build/Shore/MobilePreview` |
| --- | --- | --- | --- |
| Forward | Mobile forward | Simplified | `Forward/` |
| DeferredFallback | Mobile deferred | Simplified | Current folder |
| Deferred | Mobile deferred | Full Single Layer Water | `Deferred/` |

On UE 5.9, the full pass needs [mobile deferred shading](https://dev.epicgames.com/documentation/unreal-engine/mobile-feature-levels-and-rendering-modes-in-unreal-engine) with multiple passes on a non-OpenGL platform. With `r.Mobile.ShadingPath=1` and `r.Mobile.AllowFramebufferFetch=0`, the last two runs differ by `r.Water.SingleLayer.MobileFallback` (1 or 0). The full pass can refract scene color behind the water and show screen-space reflections. Extra color and depth copies cost bandwidth. Measure on the target device before switching a shipping project. These commands exercise D3D11 on Windows.

On either simplified path, add `-MobileDistortion` to bend the image behind the ripples. In a game, call `SetMobileDistortion(true)` on the domain or turn on **Mobile Distortion**. The option starts off. Check `IsMobileDistortionActive()` for the actual draw. It needs mobile HDR, refraction quality above zero, distortion enabled and the normal post-translucency pass order. It skips desktop and full mobile water. A second draw shares the surface vertices, indices, clock and wave bands. The distortion pass uses the change in refraction between a flat interface and a ripple. A soft limit keeps the nearest highlights from stretching across the screen. It can also bend visible reflections and overlapping translucency. It cannot generate new reflections.

Run `python Tools/check_mobile_water.py` after all five captures or include them in `python Tools/validate.py --suite mobile`. The check writes [the measurements](../Tools/check_mobile_water.py) to `build/Shore/MobilePreview/water.json`. Near the center rock it looks for a two-pixel luminance step that persists in one direction over at least 52 of 64 rows. It tries 33 slopes in a 350 × 96 crop. Separate checks require water contrast, a visible reflection below the distant island, unchanged dry sand and rock, and identical water accounting. Blurring the shot or moving the camera should fail.

[Watch four seconds at the rock](../Tools/compare.html#mobile). At frame 211, with foam hidden, the strongest straight step was 13 levels on both simplified paths and 2 with full water. The full and simplified deferred paths differed by 5.68 levels on average at the submerged rock and 0.002 in the dry controls. Switch **Compare with** to **Simplified with refraction** for the optional layer. With that layer, the step measured 2 on forward and deferred. All five paths reported the same 23 hidden parcels carrying 8.42 litres.

To follow the rock through a wave, keep the camera fixed and record frames 151–270. Compare the exposed face at 183–195 with the submerged face at 209–230. Include `-Portable` for the same CPU simulation with desktop lighting. The mobile suite records all four clips.

```powershell
$view=@{Action='Capture'; Scene='Shore'; Camera=1; Frame=151; ClipFrames=120; HideBreakers=$true; HideFoam=$true; SkipBuild=$true}
./Tools/creek.ps1 @view -MobilePath DeferredFallback
./Tools/creek.ps1 @view -MobilePath DeferredFallback -MobileDistortion
./Tools/creek.ps1 @view -MobilePath Deferred
./Tools/creek.ps1 @view -Portable
python Tools/check_mobile_water.py --motion --portable
```

The check writes `build/Shore/MobilePreview/rock-motion.json`. For the three mobile renders alone, omit `--portable`. Use `--export` in place of `--motion` to check motion and replace the three mobile PNGs and the four-second movie in `Docs/`. The dry face stays sharp in all four views. Values are two-pixel luminance steps on a 0–255 scale.

The table was measured before the wave turned white here, so it needed no `-HideFoam`.

| CPU grid, 96 × 72 | Exposed median | Submerged mean | Submerged peak |
| --- | ---: | ---: | ---: |
| Simplified deferred | 35 | 5.05 | 12 |
| Simplified deferred with distortion | 26 | 0.82 | 2 |
| Full mobile deferred | 25 | 0.64 | 2 |
| Desktop D3D12 SM6 | 45 | 2.45 | 5 |

### The island reflection

[Drag across the far rock at frame 217](../Tools/compare.html#channel). The two full mobile renders show the same 640 × 360 crop starting at (804, 222). Two effects stood out while the wave passed the island.

* The old refraction offset could pull dark pieces of the rock into a distant wave. On the CPU surface, the [portable refraction shader](../Tools/PortableRefraction.hlsl) limits the offset with both slope and distance. For a perspective camera, the squared view depth in units of two metres enters the denominator under a square root. Near the camera the ripples still bend light around the submerged edge. The optional distortion layer for simplified water uses its own projection.
* Screen-space reflections left speckles on the water behind the near rock. On the full mobile path the material estimates normal variance across a pixel from screen derivatives. It adds that variance to the squared width of the specular highlight and limits the clear-water roughness to 0.13. Foam can be rougher. WaterLab sets **Screen Space Reflections → Max Roughness** to 0.35 on this camera path, so the captured sky takes over sooner. For a similar look in your project, tune this setting on your camera and leave `r.SSR.MaxRoughness=-1`. The plugin does not change your camera or global console settings.

| Windows render, 1920 × 1080 | Mean isolated points | Peak share | Mean dark pixels on far wave | Peak count |
| --- | ---: | ---: | ---: | ---: |
| Full mobile, before | 6.56% | 15.93% | 98.41 | 169 |
| Full mobile, revised | 1.55% | 3.24% | 0.73 | 5 |
| Desktop CPU, before | 0.53% | 1.33% | 115.68 | 195 |
| Desktop CPU, revised | 0.55% | 1.23% | 4.36 | 25 |

In the 35 sampled frames, the test counts pixels more than 20 levels away from their four neighbors' mean in a 150 × 42 patch at (1116, 356). In the 22 submerged frames, it also counts pixels more than 40 levels below the median of a 45 × 50 patch at (1215, 305). These are indicators for this fixed camera. The test also checks island contrast, visible detail on dry stone and water, continuous motion and the volume ledger. Disabling reflections removes the island image. At frame 211 the revised full mobile view still darkens the distant water by 21.41 levels compared with simplified water.

These comparisons use UE 5.9.0 build 61469031 on Windows, desktop GPU, with D3D11 ES3.1 for mobile and D3D12 SM6 for desktop. The mobile pair uses the same sky capture, solver and wave settings. The full mobile render combines the camera and material changes from `46764e7`. Some grain remains at grazing angles. Screen traces can miss objects outside the view.

A repeat on the revised cove showed a narrow dark rim on the desktop CPU path as the island disappeared behind the wave. With a three-metre distance scale the peak reached 31–32 pixels across three launches. Changing that scale to two metres brought it to 14 on two launches. The mean fell from 5.55–5.64 to 2.00. Full mobile deferred went from 5 at peak to 2. The threshold stayed at 30. These counts include dark pixels still attached to the edge. Check the actual clip before interpreting them as detached fragments.

### Cost of the revised reflections

For this comparison we loaded the water, distortion and underwater materials from `62c2263` (A) and `46764e7` (B) into one instrumented WaterLab build. Each view ran in order A B B A B A A B. Full mobile water used the standard reflection cutoff for A and 0.35 for B, selected at launch. Lighting, grid and solver settings stayed fixed between runs. Each launch measured frames 100–339 at native 1920 × 1080. All 64 launches, including [the underwater views](Underwater.md#cost-of-the-revised-crossing), completed the scheduled 12.166667 s of water time. Cells show the median of four run medians / the median of four p95s in milliseconds. Windows UE 5.9.0 build 61469031, desktop GPU.

| View and GPU timer | Timer before | Timer after | GPU frame before | GPU frame after |
| --- | ---: | ---: | ---: | ---: |
| Survey desktop, Single Layer Water | 0.3506 / 0.3658 | 0.3503 / 0.3697 | 3.2594 / 3.8369 | 3.2452 / 3.8115 |
| Survey simplified, translucency | 0.0799 / 0.0844 | 0.0799 / 0.0847 | 2.0392 / 2.7365 | 2.0873 / 2.7147 |
| Survey with distortion, translucency | 0.0880 / 0.0953 | 0.0878 / 0.0925 | 2.1253 / 2.7844 | 2.2033 / 2.8617 |
| Inlet simplified, translucency | 0.0407 / 0.0476 | 0.0412 / 0.0475 | 1.9593 / 2.5223 | 2.0082 / 2.5821 |
| Shore full, mobile scene | 0.3524 / 0.5666 | 0.3764 / 0.7049 | 1.2945 / 2.7576 | 1.3259 / 2.9099 |

The first four timers changed by at most 0.0005 ms at the median. The full mobile view cost 0.024 ms more in `GPU/MobileSceneRender` and 0.0314 ms more for the whole GPU frame at the median. Unreal did not expose a separate Single Layer Water timer in this preview. These passes include other scene work. Whole-frame medians varied between 2.11 and 2.34 ms across the eight launches with distortion. A difference in frame time here is an unreliable estimate of the shader's cost on a phone.

All five views above use the same 96 × 72 CPU grid. The desktop path uses D3D12 SM6. The mobile preview uses D3D11 ES3.1. To profile the current materials, run the following from the same build.

```powershell
$p=@{Action='Profile'; Widths=96; SkipBuild=$true; Runs=4}
./Tools/creek.ps1 @p -Scene Survey -Portable
./Tools/creek.ps1 @p -Scene Survey -MobilePreview
./Tools/creek.ps1 @p -Scene Survey -MobileDistortion
./Tools/creek.ps1 @p -Scene Inlet -MobilePreview
./Tools/creek.ps1 @p -Scene Shore -MobilePath Deferred -Camera 1 -HideBreakers
```

### Earlier mobile renderer timings

WaterLab on Windows, UE 5.9.0 build 61469031, D3D11 ES3.1, desktop GPU, 1920 × 1080 native. The Shore camera above used the 96 × 72 CPU grid with limited reconstruction. Repeat with `Profile -Widths 96` in place of `Capture` and omit `-Frame 211`. We rotated the order across three launches per path, skipped the first 100 frames and measured 240 per launch. Cells show the median of run medians and the median of run p95s in milliseconds.

| Mobile path | CPU integration | GPU time, whole frame | Frame time |
| --- | ---: | ---: | ---: |
| Forward | 0.520 / 0.657 | 1.178 / 2.839 | 2.437 / 3.138 |
| DeferredFallback | 0.519 / 0.630 | 1.140 / 2.774 | 2.250 / 2.927 |
| Deferred | 0.522 / 0.653 | 1.289 / 2.835 | 2.434 / 3.095 |

### Cost of mobile refraction

The optional layer uses the [same projection](../Tools/WaterProjection.hlsl) as desktop water with two changes. It omits the uniform shift through flat water because the image already contains reflections. It limits the change in ray slope near the eye. The lit mesh supplies interpolated depth and velocity directly. This eliminates a second 108 KiB texture upload per 96 × 72 frame and the vertex texture fetch. This layer changes the image only. It leaves the solver and the water ledger alone.

We compared three ways to bend the image over the 22 submerged frames. The extra texture and pixel normal offset averaged 1.50 levels and peaked at 6. Reusing the mesh with the original formula averaged 1.68 and peaked at 7. The shared mesh and the ripple projection averaged 0.95 and peaked at 3.

We built `5cff1b2` (texture) and `d5276f7` (shared mesh) from separate source archives. Both use the same wave order, camera, machine and 1080p settings above. Each row shows the median of four run medians and the median of four run p95s in milliseconds. We alternated the revisions, skipped 100 warm-up frames and sampled 240 per run. The CPU column covers the requested distortion update. GPU translucency includes other draws.

| Renderer and method | CPU distortion | GPU translucency | GPU time, whole frame | Frame time |
| --- | ---: | ---: | ---: | ---: |
| Forward, texture | 0.0270 / 0.0352 | 0.0641 / 0.0716 | 2.250 / 3.100 | 2.407 / 3.193 |
| Forward, shared | 0.0027 / 0.0043 | 0.0640 / 0.0709 | 2.203 / 3.122 | 2.263 / 3.090 |
| DeferredFallback, texture | 0.0276 / 0.0367 | 0.0650 / 0.0769 | 2.226 / 3.098 | 2.344 / 3.046 |
| DeferredFallback, shared | 0.0027 / 0.0044 | 0.0646 / 0.0736 | 2.223 / 3.077 | 2.264 / 3.130 |

The CPU update took about a tenth as long. GPU translucency was nearly unchanged. Frame time varied more. The median improved in both interleaved tests, while the deferred p95 increased by 0.084 ms. One deferred texture run had a 4.23 ms median. An earlier set of three consecutive runs per revision showed the shared version taking 0.38–0.41 ms longer per frame. Repeat the comparison on your target hardware before budgeting the effect.

### Keeping the near wave in front

Mobile forward and deferred fallback both blend Single Layer Water in translucency. A distant wave could draw a thin, bright diagonal over a nearer crest. Turning off temporal antialiasing, wind detail or camera effect cannot fix the order of the surfaces. The [simplified renderer](../Plugins/OpenWater/Source/OpenWater/Private/OpenWaterMobileSurface.cpp) visits rows from both edges toward the eye, and columns in each row the same way. A straight ray moves monotonically along each horizontal axis. This gives a back-to-front traversal in one pass without a distance sort. Each view gets an index buffer. The vertices and UVs are shared. The full water pass still uses its own depth tests.

The CPU views expose a read-only C++ `GetPortableSurface()` for the current positions in local centimetres, normals, UVs, vertex colors and water material. Consume it on the game thread before stepping, rebuilding or changing backend. The offshore strip uses this view to match the nearest column. The traversal orders waves within one grid. It cannot order arbitrary intersecting translucent meshes from other actors.

Here is the cost at Shore camera 1 on the same Windows machine, grid and resolution as above, without distortion. We alternated the two methods in the same build, running four launches per method and renderer. Times are median / p95 in milliseconds, each the median across launches after the same 100-frame warm-up and 240 measured frames. CPU upload includes preparing the moving vertices and queuing their transfer. GPU translucency includes other translucent draws in the scene.

| Renderer and order | CPU upload | GPU translucency | GPU time, whole frame | Frame time |
| --- | ---: | ---: | ---: | ---: |
| Forward, fixed | 0.189 / 0.318 | 0.059 / 0.065 | 2.114 / 4.491 | 3.565 / 4.579 |
| Forward, per view | 0.044 / 0.063 | 0.059 / 0.066 | 2.545 / 3.835 | 2.912 / 3.815 |
| DeferredFallback, fixed | 0.191 / 0.314 | 0.060 / 0.071 | 2.201 / 5.029 | 3.525 / 4.708 |
| DeferredFallback, per view | 0.043 / 0.060 | 0.060 / 0.068 | 2.577 / 4.079 | 2.887 / 3.826 |

The median frame was about 18% shorter on both paths. The GPU translucency measurements were nearly unchanged. The whole-frame GPU median increased by 0.38–0.43 ms while its p95 decreased. An individual GPU pass and the whole frame answer different performance questions. Check both on hardware.

### Colour over the bed

Simplified mobile water blends the scene behind it with a single gray opacity, so absorption alone cannot tint the bed. The creek gravel, mossy rock and fallen trunk materials have a **WaterTintPerCm** parameter for this case. Set it to Absorption + Scattering on a material instance and the mobile shader restores the ratio between the channels for light going down and back. Black, the default, changes nothing. Desktop shaders leave it out.

Set the tint only when [IsUsingSingleLayerWaterFallback](https://dev.epicgames.com/documentation/en-us/unreal-engine/single-layer-water-shading-model-in-unreal-engine) is true for the current shader platform. Full mobile water already tints the bed and would do it twice. The material assumes a resting water level at world Z = 0 and a camera above the surface.

## Fern Falls

Run `./Tools/creek.ps1 Play -Scene Falls -MobilePreview -SkipBuild` to watch the 3.42 m drop hit a 96 × 72 pool. For a controlled release, use `./Tools/creek.ps1 Delivery -MobilePreview -SkipBuild`. [The delivery check](Falls.md) follows a known supply through the air into the pool and compares six frames against the empty lip. Use `-Portable` for D3D12 desktop lighting.

## WaterLab on the coast

The daylight mobile scenes use a [sky capture](../Source/WaterLab/WaterLabLighting.cpp) 1.28 m above the pool at (−1.45, 0) m. Its 4.5 m distance threshold excludes nearby waves and rocks. This puts the local sky and coast in the reflection even on simplified water. Switching to sunset restores the sunset environment and the normal sky distance.

Run these after building WaterLab. Substitute `-Portable` for `-MobilePreview` to keep the desktop renderer. Close the game between interactive runs.

```powershell
./Tools/creek.ps1 Play -Scene Inlet -MobilePreview -SkipBuild
./Tools/creek.ps1 Capture -Scene Shore -Camera 3 -MobilePreview -SkipBuild
./Tools/creek.ps1 Capture -Scene Survey -MobilePreview -SkipBuild
./Tools/creek.ps1 Capture -Scene Survey -MobilePreview -NoLoad -SkipBuild
./Tools/creek.ps1 Capture -Scene Survey -MobilePreview -NoShallows -SkipBuild
```

Use `./Tools/creek.ps1 Swash -MobilePreview -SkipBuild` to measure the [moving shoreline](Shore.md#wave-detail-and-cost) or `./Tools/creek.ps1 Exchange -MobilePreview -SkipBuild` to check the [river mouth](Ocean.md) across three tides. The beach switches on limited reconstruction so that waves reach the sand on the smaller grid.

[Breaking waves](Breakers.md#portable-display) add airborne water at steep, compressing wave fronts. Use `./Tools/creek.ps1 Breakers -MobilePreview -SkipBuild` to compare visible and hidden spray against a calm cove. For a live view use `./Tools/creek.ps1 Play -Scene Shore -Camera 1 -MobilePreview -Breakers -SkipBuild`.

The three coasts use 96 × 72 cells over 24 × 18 m. The creek uses 64 × 48 over the same footprint. [WaterLab](../Source/WaterLab/WaterLabOffshore.cpp) extends the coast to the horizon with a second mesh. Ten rows of triangles follow the live edge and blend to a stationary continuation. Only the 1,760 near vertices need updates. The first 72 points share positions, normals, field coordinates and colors with the water. The continuation adds no water or gameplay probes. The [inlet](Ocean.md) still accounts for tidal exchange at the edge.

At the coast, one bilinear 96 × 72 RGBA half-float texture carries depth, wetness, a recent high-water mark and bed height for the sand and stones. This costs 54 KiB per upload. The CPU maintains the history in float and makes a copy for the render thread. The marks retreat at 1.8 cm/s and wetness falls by 0.14 per second when dry. A film on the sand retains a soft edge as it drains. This extra texture belongs to the sample host.

On the mobile renderer the [bed material](../Tools/PortableShallows.hlsl) shifts the sand grain and modulates sunlight on the sand and rock. It estimates how a bundle of sun rays spreads or contracts from six curved wave components. The pattern follows the sun and completed water time, with less detail at a distance. This approximation cannot move a rock silhouette or replace [resident projected light](Caustics.md). Use `-NoShallows` to compare the same view with this effect off. The switch keeps wetness and water optics.

The [survey launch](Wakes.md) follows four wet triangle intersections on the CPU. The moving pressure patch still drives the solver. `-NoLoad` takes that pressure off the water, leaving the boat in view. `-Buoy` adds a separate floating test body. The boat in the sample follows a prescribed course. Airborne bow spray requires the resident renderer.

## Use in a project

1. Add an Open Water Domain. Start with a width of 32 or 64. Select a built-in bed or load your own.
2. Call **Set Portable Surface** with Enabled set to true. Check the return value and **Is Portable Surface Active**. Clear any custom surface override first. The call switches off GPU simulation. If a resident field was active, the handoff waits once for a full snapshot. Avoid switching on every tick.
3. Use Set Water Optics or Set Wind Waves, add sources or impulses, then advance the domain. For ordinary play enable Running. For scripted playback pause it and check the actual time returned by Advance Water.
4. On a supported desktop GPU call Set Resident Surface with Enabled set to true to upload the state and resume the resident solver. The portable preference remains available when leaving resident mode. To return to the unlit diagnostic material on a CPU domain, call Set Portable Surface with Enabled set to false.

When a domain requests GPU residency but the world lacks the required feature level or texture formats, OpenWater can use the lightweight surface if the material is available and no custom surface is assigned. This does not rescale a user's grid. Large domains cost more to advance and upload on a CPU. Check Can Use GPU, Is Portable Surface Active and the simulation clock separately.

Through [Unreal MCP](Automation.md) call ControlWater with action `portable`. Verify `portableActive`, `stats.bGPUActive` and `stats.bResident`. Use `step` to advance a paused CPU domain. Use `resident` to resume on a compatible GPU or `diagnostic` to inspect the simple mesh.

## What the material reads

The [domain](../Plugins/OpenWater/Source/OpenWater/Private/OpenWaterDomain.cpp) updates one mesh section during an ordinary CPU step. The water vertices follow bed height plus depth. Vertex colors carry four normalized bytes. Red stores depth up to 0.5 m, green and blue store the two velocity components up to approximately ±4 m/s and the lower half of alpha describes the wet edge. The upper half carries the foam concentration in 128 increments. Quantization only affects shading. Samples, flow and volume calculations use the full simulation state.

The [ripple expression](../Tools/PortableRipples.hlsl) uses four directions in each of three dispersive bands, fades unresolved detail and carries smaller ripples with the current. [Compare the reflection as the boat turns](Ripples.md#sunlight-beside-the-launch). It repeats on a 32 s visual clock. Eight longer waves with curved fronts contribute to the wind normal. The expression samples no simulation textures. The wind changes normals while the simulated surface sets vertex height. Single Layer Water and the environment still have rendering costs.

[Foam](../Plugins/OpenWater/Source/OpenWater/Public/OpenWaterFoam.h) forms at converging currents, eddies, falling water, moving hulls and waves running up the shore. A current moving into shallower water can aerate even at constant speed. We use the velocity along the depth gradient to estimate this effect in water shallower than 28 cm. A uniform sheet of constant thickness stays clear. A retreating sheet with no swirl or compression carries existing bubbles without adding more. Converging currents and eddies load the water with [bubbles that rise into foam](Foam.md). The CPU carries both downstream, and foam bursts with a mean life of 1.75 s. The two buffers and a velocity cache total 32 bytes per cell, or 216 KiB at 96 × 72. Very thin films fade the foam and dry cells clear it. This visual history resets when the surface is rebuilt. It does not change the ledger. The [material](../Tools/PortableWater.hlsl) adds moving bubbles where the concentration is high enough. It estimates the coverage of a second overlapping layer in shallow water without taking another sample.

### Foam at the river mouth

At Driftwood Inlet, look between the two boulders as the current reaches the next wave. The bright patch should grow there while individual strands of foam still show in the stream below the camera.

```powershell
./Tools/creek.ps1 Capture -Scene Inlet -MobilePreview -SkipBuild -Frame 469 -ClipFrames 36
python Tools/check_portable.py --mobile --impact
```

As the gaps between bubbles become smaller than a pixel, the mobile material increases the estimated overlap of the patches. It uses the existing surface derivatives to blend from 6 to 21 mm per pixel. The correction vanishes where there is no foam and at full coverage. It adds no texture lookups or simulation state.

At 320 × 180 after area filtering, the [test](../Tools/check_portable.py) counts pixels with all three channels above 193. The 27 × 13 patch at (156, 89) covers the impact and the 46 × 45 patch at (141, 111) covers the upstream flow. The impact must average at least 3.5 percentage points more whitewater than the current, which must stay below 4%. The test also checks the increase from the first nine frames to the last nine and the change between adjacent frames.

| Mobile shading, frames 469–504 | Upstream | Impact | First nine, impact | Last nine, impact |
| --- | ---: | ---: | ---: | ---: |
| Revised ripples alone | 2.22% | 3.62% | 0.00% | 9.37% |
| Extra overlap everywhere | 5.12% | 9.43% | 1.01% | 18.68% |
| Overlap from pixel footprint | 2.24% | 7.87% | 1.33% | 14.78% |
| With [entrained bubbles](Foam.md) | 2.61% | 13.77% | 3.29% | 26.50% |

These runs used the same daylight camera, tide and 96 × 72 CPU grid in UE 5.9.0, Windows D3D11 ES3.1 deferred fallback, desktop GPU, native 1920 × 1080. The percentages measure visible whitewater at this exposure. Read `build/Inlet/MobilePreview/Frame469/Clip36/impact.json` for each frame. Use the [boundary ledger](Ocean.md) for the volume of water.

## Reproduce the checks

```powershell
python Tools/validate.py --suite mobile --skip-build
./Tools/creek.ps1 Compare -SkipBuild
```

The mobile suite runs seven Windows ES3.1 diagnostics. Both CPU paths then run four creek controls, a finite waterfall, three coast views, the shoreline and tidal motion tests, the unloaded launch, [one second of highlights](Ripples.md#sunlight-beside-the-launch) and a separate float. The mobile preview also checks both [solver settings](Shore.md#wave-detail-and-cost) on the sunset shoreline at frame 340 and switches off the light pattern for a second look at the launch. The comparison page in `build/Creek/compare.html` offers both CPU renders when their Clear.png files exist. Use [the image checker](../Tools/check_portable.py) on matching 1920 × 1080 views. It checks contrast, the position of a pulse and the relative colors and brightness of the liquids. For the coast it writes a second report under `build/Shore/<mode>/coast.json`. Use the indicated cameras and frame numbers.

For a visual regression, save a snapshot after each successful mobile suite. Use `--mobile` for Windows ES3.1 or `--portable` for the CPU grid with D3D12. Use the same switch both times. Open the second folder's `index.html` to drag between runs at the same camera. This covers five scenes, including the waterfall at two seconds. When both snapshots have the first dive frame, `index.html#opening` also shows [the near rock](Ripples.md#the-straight-edge-below-the-near-rock) from that CPU path. The ES3.1 comparison adds the sunset frame. Retain the logs to check matching settings.

```powershell
python Tools/compare_runs.py build/review/first --mobile
# Rebuild with your change and run the suite again.
python Tools/validate.py --suite mobile
python Tools/compare_runs.py build/review/second --mobile --before build/review/first
```

On Windows UE 5.9.0 with a high-end desktop GPU, the two CPU paths agreed at 3.000000 s on a 64 × 48 grid over 24 × 18 m. With the [fixed discharge](Numerics.md#total-discharge-across-grid-sizes), the Windows ES3.1 image at frame 135 recorded 4.500000 s, 49,672.244668 L and a ledger residual of 0.00282127 L. The earlier normalized source painted 1,912.5 L/s at width 64. The new source and drain each request 1,750 L/s within 0.01 L/s at widths 32, 64, 65, 96 and 192. The editor test `OpenWater.Editor.Portable` also checks queued GPU work during a mode switch, a CPU drain step and preservation of every cell on returning to the GPU.

### What catches a regression

On Windows UE 5.9.0 build 61469031, desktop GPU, at 1920 × 1080, the D3D11 ES3.1 preview gave these results. The [ripple check](Ripples.md) measures repetition and contrast together so a blurred image cannot pass by removing detail.

| View | Earlier or disabled | Revised |
| --- | --- | --- |
| Inlet, peak correlation in three patches starting at (770,154) | 0.524 | 0.172 |
| Inlet, RMS ripple contrast in 8-bit levels | 2.81 | 3.99 |
| Sunset frame 340, sharp samples in a 240 × 256 patch at (16,794) | 2,204 | 570 |
| Survey, sand correlation starting at (966,788) | 0.472 with straight wave fronts | 0.140 |
| Survey, RMS contrast on the bed | 0.85 with light disabled | 3.23 |
| Survey, share of bright pixels behind the launch | 0% without pressure | 29.52% |

The sunset row above used first-order waves. To compare today's default beach with that control, run both captures, keeping the cut and lighting fixed.

```powershell
./Tools/creek.ps1 Reel -Scene Shore -MobilePreview -SampleFrames 340 -SkipBuild
./Tools/creek.ps1 Reel -Scene Shore -MobilePreview -SampleFrames 340 -Solver FirstOrder -SkipBuild
```

With limited reconstruction a sheet of water enters more of this crop and reflects the sky. The [coast check](../Tools/check_portable.py) keeps the old limits for the first-order view and counts sharp edges in both. On the setup above the first-order patch had 570 sharp samples and contrast 18.76. The default had 128 and 34.11. Its upper right quarter brightened by 41.38 luminance levels relative to first order. The nearer lower left quarter darkened by 13.23. The paired check rejects a change in both quadrants that looks like brighter exposure alone.

Lighting changes alone can trigger a pattern. The beach test counts luminance jumps of at least 22 levels over three pixels after a light Gaussian blur. The wake test uses area-filtered 320 × 180 views. Pressure changed the RGB channels by a mean 27.91 levels behind the stern and 0.025 levels offshore. The hull pitched 3.29° at 3 s. Removing pressure left it level. The D3D12 CPU scene gave a 25.61% wake, also zero with pressure disabled.

## Profile the CPU and renderer separately

```powershell
./Tools/creek.ps1 Profile -Scene Survey -MobilePreview -Runs 3 -SkipBuild
./Tools/creek.ps1 Profile -Scene Survey -MobilePreview -NoShallows -Runs 3 -SkipBuild
./Tools/creek.ps1 Profile -Scene Shore -Portable -Widths 64,96 -SkipBuild
```

Look under `build/Survey/MobilePreview` and its `NoShallows` subdirectory for the per-run JSON files. `CPUIntegration` and `CPURefresh` are separate game thread intervals. The latter includes `CPUFoam` and `CPUUpload`. Upload measures submission of the mesh update. It excludes the render thread and GPU transfer. `Coast` covers the host's near strip, sand and stone updates. D3D12 reports the Single Layer Water pass. The mobile preview reports broader engine passes. Zero resident substep slots are expected on CPU. A profile requires the simulation to reach 365/30 seconds at the final time check. Excessive grid sizes can exhaust the CPU step budget. Reduce the width or measure at a shorter fixed interval.

On this desktop we alternated the light pattern on, off, off, on, on, off at the Survey camera, 96 × 72, 1920 × 1080 native input. Each launch measures frames 100–339. Each pair below gives the run medians and p95s in ms, in order of capture. This is UE 5.9.0 build 61469031, Windows D3D11 ES3.1 preview, desktop GPU.

| Lighting | Base pass, median / p95 | GPU frame, median / p95 |
| --- | --- | --- |
| On | 0.065 / 0.071 | 1.373 / 3.157 |
| Off | 0.058 / 0.064 | 1.614 / 3.384 |
| Off | 0.060 / 0.070 | 2.494 / 3.533 |
| On | 0.068 / 0.301 | 2.655 / 3.672 |
| On | 0.068 / 0.884 | 2.618 / 4.074 |
| Off | 0.058 / 0.067 | 2.415 / 3.775 |

The base pass includes the rest of the scene. Its median rose by about 0.009 ms with the light enabled. The large variation in slower frames and whole-frame times limits what can be attributed to this shader. The logs record requested desktop quality settings even in the mobile preview. Verify the actual renderer in `settings.rhi`.

In a separate paired test on the same setup we kept the lighting on, walked the vertices in rows, skipped color calculations for dry cells and left texture coordinates in place on ordinary updates. Across three Survey runs per version, the median / p95 of `CPURefresh` fell from 0.273 / 0.450 ms to 0.247 / 0.418 ms. The solver went from 0.358 / 0.543 ms to 0.363 / 0.533 ms. Matched ES3.1 stills differed by less than 0.003 of an 8-bit level on average per color channel at the launch and beach. The inlet frames matched exactly.

For a separate CPU test, run `./Tools/test.ps1` then `./build/water.exe --bench-foam`. In three runs on the test CPU using MSVC /O2, the median extra time for foam with the run-up term was 0.029 ms on River 64 × 48 and 0.079 ms on Beach 96 × 72. The solver medians were 0.135 and 0.441 ms. Testing squared speed first and skipping the Froude number where no foam can form reduced the initial 0.036 and 0.105 ms foam costs with the same accumulated concentrations. Tracking [bubbles below the surface](Foam.md) roughly doubled the foam cost on the beach and tripled it on the river. Three alternating runs of each build on one desktop CPU gave medians of 0.032 and 0.094 ms on the river, and 0.089 and 0.189 ms on the beach, before and after. The solver took 0.14 and 0.53 ms. This benchmark excludes the engine, mesh, rendering and any boat pressure. It advances 60 warm-up and 240 measured steps at 30 Hz per scene.

[Unreal's mobile rendering paths](https://dev.epicgames.com/documentation/unreal-engine/rendering-features-reference) vary by platform and renderer. Windows ES3.1 emulation does not measure battery use, sustained frame time, hardware bandwidth or a phone's memory consumption. The full forest uses desktop-quality scans. Budget the environment independently when preparing a device build. Android, iOS and console builds remain untested.
