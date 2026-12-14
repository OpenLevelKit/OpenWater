# Keeping the solver grid out of reflections

## Reproduce the waterline

Use WaterLab on Windows with UE 5.9, a D3D12 SM6 GPU and FFmpeg. This view uses the moving wave preset with the camera at zero centimetres above mean level.

```powershell
./Tools/creek.ps1 Capture -Scene Shore -Underwater -Frame 343 -SkipBuild
python Tools/check_ripples.py
```

Open `build/Shore/Dive/Eye0/Frame343/Lumen.png` at 100%. Watch the reflected sky to the right of the near rock. Look for repeating diamonds, bright steps in the reflection and an unnaturally straight underwater silhouette. Repeat at frame 250 and play the waterline reel to check a different part of the wave. This gate uses frame 343. A second test follows the approaching swell in the closing sunset shot. Keep the same [breaker settings](Breakers.md) and frame indices.

```powershell
./Tools/creek.ps1 Reel -Scene Shore -Breakers -SkipBuild -SampleFrames 459,464,469,474,479
python Tools/check_ripples.py --sunset
```

The sunset test uses three adjacent patches starting at (552, 872). For each frame it requires a mean contrast of 3.5–32 levels and a mean peak correlation no higher than 0.44. The average across the five frames must be at most 0.31. The last wave catches the sun and has substantially higher contrast. A test with an alternative set of wave directions passed at the waterline (0.235) but failed across the sunset (0.327). Removing the fine slopes dropped the contrast below one level in the first three sunset frames. These limits apply to the specified cameras and exposure.

## Compare changes across all five scenes

After the [appearance suite](Automation.md#regression-suites) passes, save its five daylight frames and the frame 343 waterline in a new directory. Rerun the suite with the next build, then save a second snapshot with the first as a reference.

```powershell
python Tools/validate.py --suite appearance
python Tools/compare_runs.py build/review/first
# Change the renderer and rerun the same suite before taking the next snapshot.
python Tools/validate.py --suite appearance
python Tools/compare_runs.py build/review/second --before build/review/first
```

Open `build/review/second/index.html`. Select a camera, press **Detail** for a closer look and drag to compare. The labels link to native PNGs. Keep the two folders together. The [snapshot tool](../Tools/compare_runs.py) checks each PNG's dimensions and refuses to replace a saved directory. It cannot verify whether you changed the camera, settings or timing between builds. Use the associated Unreal logs to establish that the scenes are comparable.

## What was happening

We reproduced a diagonal quilt across the reflection with wind displacement disabled and again with the underwater post-process disabled. Disabling reflections hid the pattern. Keeping reflections and removing just the old fine ripple slopes also removed it. The coarse solver was identical in these controls. A few regular waves with a common phase distortion remained conspicuous when the camera filtered the other frequencies. The submerged rock also remained perfectly sharp because the material had no refraction input.

## Surface treatment

- The [shared slope calculation](../Plugins/OpenWater/Shaders/OpenWaterRipples.ush) distributes 48 gravity-capillary waves across six octaves. Each octave uses eight slightly jittered directions, one per 22.5° sector modulo 180°. The sectors rotate between octaves. Each wave has a curved phase. The highlight direction and the pixel filter account for the derivative of that curve. The angular frequency obeys ω² = 9.81 k + 0.000073 k³, with wave number k in radians per metre. A separate pair of windows carries fine eddies with the local current.
- Each wave is filtered using the pixel extent in its direction. Variance removed from the normals increases the material roughness. This is an approximation inspired by [Bruneton, Neyret and Holzschuch on ocean lighting](https://onlinelibrary.wiley.com/doi/full/10.1111/j.1467-8659.2009.01618.x). A steep view can preserve short waves along the image plane while filtering similar waves running into the distance.
- The [surface](../Tools/WaterNormal.hlsl), [offshore continuation](../Tools/OffshoreNormal.hlsl), [underwater crossings](../Tools/Underwater.hlsl) and [projected sunlight](../Plugins/OpenWater/Shaders/OpenWaterLight.usf) use the same spectrum with different footprints. A [smaller expression](../Tools/PortableWater.hlsl) uses 12 waves and the CPU mesh.
- [Pixel normal offset](https://dev.epicgames.com/documentation/en-us/unreal-engine/refraction-using-pixel-normal-offset-in-unreal-engine) bends the scene behind the surface. `RippleRefraction` defaults to 0.069. Set it to zero in a material instance to disable the offset. Shallow water and steep slopes limit the displacement. Screen edges, occlusion and translucent objects remain constraints of the screen-space approximation.
- [Damp sand](../Tools/WetSand.hlsl) integrates a small neighborhood of the wetness history. Water only fractions of a centimetre deep leaves a partial mark. These changes do not feed back into the conserved state.

WaterLab uses [Temporal Super Resolution](https://dev.epicgames.com/documentation/unreal-engine/temporal-super-resolution-in-unreal-engine) on desktop. The surface materials flag pixel animation so Unreal can treat highlights that move independently of geometry. The [sample host](../Config/DefaultEngine.ini) enables Single Layer Water reflection denoising, the depth prepass and filtered virtual shadow maps. Rebuilding the shader permutations can take time after changing the settings. The plugin leaves the renderer configuration of other projects alone.

## Regression

[The image test](../Tools/check_ripples.py) takes three adjacent 256 × 192 crops from a native 1920 × 1080 PNG. It subtracts two Gaussian-filtered luminance images to isolate ripple detail. It measures how well the interior of each patch matches itself at nonzero shifts larger than 16 pixels. A repeated lattice gives a high normalized correlation. A perfectly flat surface has little contrast.

On a Windows test system with D3D12 SM6, UE 5.9.0 build 61469031 and the same 384 × 288 solver, the fixed view gave these results.

| Waterline at frame 343 | Mean peak correlation | RMS contrast in 8-bit levels |
| --- | ---: | ---: |
| Original surface and TAA | 0.459 | 3.041 |
| Reflections on, fine ripples removed | 0.096 | 1.515 |
| Revised surface and TSR, original reef | 0.276 | 2.123 |
| Revised surface and TSR, western ledge | 0.280 | 2.095 |
| Both ledges, revised directions and curved highlights | 0.261 | 2.304 |
| Acceptance range | ≤ 0.38 | 1.95–6.00 |

The left edge of the image also showed a nearly straight wall below the water. Moving the nearest rock alone moved that edge. The [sample reef](../Source/WaterLab/WaterLabShore.cpp) now uses a less stretched profile with smaller sloping stones at its base. The crest height parameter, flow obstacles and rise of the solver bed stay fixed. [Reef materials](../Tools/build_materials.py) add world-scale rock grain and reduce specular reflection under the water. The stones are visual details, so small ones do not block flow.

These are local measurements of repetition and retained contrast. They cannot determine whether a moving scene looks realistic. The [appearance suite](Automation.md#regression-suites) also checks the response to reflections, sunlight, optical changes and pressure or wave impulses. Keep corresponding shots and GPU profiles together.

The [creek check](../Tools/check_render.py) counts isolated peaks in a 390 × 218 reflection patch at (770, 652). A sample more than 20 levels above or below the mean of its four nearest neighbors counts as a peak. The fraction dropped from 4.49% to 0.60% and the luminance standard deviation went from 28.3 to 24.6. The check rejects more than 2.5% isolated peaks or a standard deviation below 15. This also catches a loss of contrast from indiscriminate smoothing.

## Cost of curved highlights

These captures compare the previous 48-wave material to the same number of waves with stratified directions and the local phase derivative. The solver, both reef profiles, lens, 200% TSR history and reflection settings stayed fixed. The waterline correlation changed from 0.272 to 0.261 and the sunset average from 0.274 to 0.247.

Each entry below gives the median and p95 in milliseconds. For each version we took the median of three independent launches per scene, each measuring 240 frames after 100 warm-up frames. The second version ran in the reverse scene order. Windows, desktop GPU, UE 5.9.0 build 61469031, D3D12 SM6, 1920 × 1080 at 100% input, camera 0.

| View and grid | Single Layer Water before | Single Layer Water after | GPU frame before | GPU frame after |
| --- | ---: | ---: | ---: | ---: |
| Forest Creek 192 × 144 | 0.283 / 0.500 | 0.284 / 0.535 | 4.167 / 5.652 | 4.167 / 5.685 |
| Cove waterline 384 × 288 | 0.218 / 0.289 | 0.222 / 0.300 | 3.184 / 4.102 | 3.207 / 4.322 |
| Cove with projected sunlight 384 × 288 | 0.392 / 0.611 | 0.410 / 0.614 | 3.515 / 3.785 | 3.553 / 4.354 |

Sunlight projection rose from 0.062 / 0.064 to 0.069 / 0.071 ms. The cove solver median was 0.043 ms in both versions. Whole-frame timings include other passes, and other GPU work was active. Use the water passes for estimating the incremental cost on this machine.

## Comparing temporal history cost

The sample keeps the engine's desktop quality setting. For a smaller history buffer, request 100% on the command line. This leaves both the input resolution and the water grid unchanged. Use 200% for the higher-detail comparison. This option applies to desktop Play, Capture and Profile. Output from explicit overrides goes in a separate `TSR100` or `TSR200` subdirectory.

```powershell
./Tools/creek.ps1 Capture -Scene Shore -Underwater -Frame 343 -TsrHistory 100 -SkipBuild
python Tools/check_ripples.py build/Shore/Dive/Eye0/TSR100/Frame343/Lumen.png
./Tools/creek.ps1 Profile -Scene Shore -Underwater -Widths 384 -TsrHistory 100 -Runs 4 -SkipBuild
```

An alternating comparison used four launches per setting in the order 200, 100, 100, 200, 100, 200, 200, 100. Each launch measured 240 frames after 100 warm-up frames on the same Windows test system, UE 5.9.0 build 61469031, D3D12 SM6, at 1920 × 1080 with native input. The grid was 384 × 288. Lumen, Nanite, denoising and the reflection resolution stayed fixed. This is the waterline view before the reef scenery changes.

| History | Solver ms | Single Layer Water ms | Whole GPU ms | Range of GPU medians |
| --- | ---: | ---: | ---: | ---: |
| 200% | 0.044 / 0.047 | 0.212 / 0.291 | 5.55 / 8.51 | 5.13–5.59 |
| 100% | 0.044 / 0.046 | 0.213 / 0.290 | 4.32 / 6.84 | 3.28–4.75 |

Each pair is the median of the four run medians and the median of their p95 values. Other GPU work was active on this machine. Lumen and shadow timing varied between launches, so the difference in whole-scene time cannot be attributed solely to TSR. Both settings measured 0.276 correlation at the waterline. In the creek the fraction of isolated peaks was 0.60% at 200% and 0.96% at 100%. Choose using moving highlights and representative profiling on the intended platform.
