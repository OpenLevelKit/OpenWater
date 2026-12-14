# Crossing the waterline

![View from the trough at sunset in the Tidepool Cove crossing sequence](surfacing.jpg)

[Watch the descent and return to the surface](dive-motion.webp) · 8 seconds

In [Tidepool Cove](Shore.md) or [Driftwood Inlet](Ocean.md), press **U** to switch to the waterline camera. Press **C** to move from the split view to 65 cm underwater, 54 cm above, then back to the waterline. Press **U** again to return to the previous shore camera. Try **Space** to freeze a wave across the lens.

```powershell
./Tools/creek.ps1 Play -Scene Shore -Underwater -EyeCM -65
./Tools/creek.ps1 Capture -Scene Shore -Underwater -EyeCM 0 -Height 2160 -SkipBuild
./Tools/creek.ps1 Reel -Scene Shore -Underwater -SkipBuild
```

The 16-second sequence dives and resurfaces in daylight, then repeats the crossing at sunset. With FFmpeg installed it writes `build/Shore/Dive/OpenWaterDive.mp4`. The output is an offline capture from the engine at 30 frames per simulated second. Use Profile to measure real GPU cost.

To inspect a crossing, replay the same camera and simulated time while writing only the requested PNGs. Frame numbers run from 0 through 479. The samples go to `build/Shore/Dive/Samples` and the controls to `build/Shore/Dive/NoView/Samples`. The full film is untouched.

```powershell
./Tools/creek.ps1 Reel -Underwater -SkipBuild -SampleFrames 80,81,82,83,84,85
./Tools/creek.ps1 Reel -Underwater -SkipBuild -SampleFrames 80,81,82,83,84,85 -NoView
```

The first dive used to refract a strip of sky through a rock at frame 82. The effect now feathers a 2.5 mm interval on each side of the waterline and ramps the screen offset over the first 12 cm of water travel. At 320 × 180 the affected patch went from 53 sky samples out of 63 to zero, matching the control. The [test](../Tools/check_dive.py) allows up to six. Run `python Tools/validate.py --suite dynamics` to exercise the crossing as well as the fixed-height checks.

### Compare the underside of the crest

```powershell
./Tools/creek.ps1 Reel -Underwater -SkipBuild -SampleFrames 82
./Tools/creek.ps1 Reel -Underwater -SkipBuild -NoBed -SampleFrames 82
python Tools/check_dive.py --reflection
```

Open `build/Shore/Dive/compare.html`. The slider compares the reflected sand with the ambient approximation at the same instant. For more controls, sample frame 82 with `-NoView` and `-Caustics` separately and rerun the Python command. The [gallery](gallery.html) links the local comparison alongside the dive film.

At 1920 × 1080, D3D12 SM6, the mean absolute RGB difference at 320 × 180 was 7.39 levels out of 255 below the crest and zero in a clear patch of sky. The regression requires at least 2 below the crest and at most 1.5 in the sky. This checks the location of the change. Slide between the images to judge its appearance.

## Adding the effect to a domain

Use an upright actor with unit scale. Translation and yaw are supported. Call **Set Underwater View** in Blueprint or [SetUnderwaterView](Automation.md) through Unreal MCP. It is off by default. The actor registers a [post-process material](https://dev.epicgames.com/documentation/en-us/unreal-engine/post-process-materials-in-unreal-engine) when a resident surface exists. Disabling the effect removes that pass. Switching to CPU removes the pass and keeps the preference for the next resident surface. Set Water Optics controls absorption and scattering above and below.

The [camera ray](../Tools/ViewRay.hlsl) begins at each pixel on the near plane. A crest can therefore cover part of the screen. The [underwater shader](../Tools/Underwater.hlsl) rejects dry points, views outside the grid and points above the maximum wind displacement. The remaining pixels use the simulated height plus the same short wind waves as the surface. No game-thread camera sample or full-field transfer is required.

For a submerged pixel the shader estimates how far the ray travels before it reaches visible geometry, leaves the grid or crosses the surface. Up to eight samples search the first 24 m for a crossing. Increasing the sample density near the eye on long rays resolves short exits through steep crests. A linear interpolation refines the first detected crossing. Transmittance in each channel is exp(−100 × path in metres × the sum of absorption and scattering per centimetre). An approximate ambient term supplies light scattered into the view.

At an upward crossing, the surface slope and wind detail determine the normal. A soft transition near the [critical angle](https://openstax.org/books/college-physics/pages/25-4-total-internal-reflection) of about 48.6° from the normal for water to air approximates Snell's window. The view blends a bent scene lookup with a reflected lookup towards the bottom. By default the reflection fades to ambient light at the edge of the image.

**Set Underwater Bed** optionally supplies an estimate when the reflected ray goes offscreen. Use a wrapping sRGB Texture2D with virtual streaming disabled, the tile width in metres and a brightness multiplier. The shader projects onto the local bed plane and samples the water depth there. It applies absorption and the same sunlight pattern or [projected light map](Caustics.md) as the visible bottom. It fades the estimate at dry cells and at the domain boundary. The sample shore uses a 1.54 m sand tile at 0.86 brightness. Try `-NoBed` to see the ambient result. Clear the texture in Blueprint or [MCP](Automation.md) to disable it in your own project.

The [moving light on the bottom](https://developer.nvidia.com/gpugems/gpugems/part-i-natural-effects/chapter-2-rendering-water-caustics) comes from an approximation. Under nearly vertical light, small waves displace a refracted ray in proportion to depth times the surface gradient. Seven directional waves supply local curvature. The reciprocal area change estimates how tightly rays bunch together. Limiting the gain and filtering unresolved wavelengths keeps fine highlights from flashing. This detail and a weaker warped pattern modulate the visible receiver.

## Test the transition

```powershell
./Tools/creek.ps1 Dive -SkipBuild
./Tools/creek.ps1 Profile -Scene Shore -Underwater -EyeCM -65 -Widths 384 -Height 1440 -Runs 3 -SkipBuild
./Tools/creek.ps1 Profile -Scene Shore -Underwater -EyeCM -65 -Widths 384 -Height 1440 -Runs 3 -NoView -SkipBuild
```

**Dive** captures three camera heights at the same time with no wind or wave forcing. Each capture has a control with the pass disabled. [The image check](../Tools/check_dive.py) compares rows at 320 × 180 and writes `build/Shore/Dive/Off/waterline.json`. The default shore reel also measures contrast in a submerged sand patch and across a crest. It checks a sunset view where a bright cyan patch previously appeared at the edge of the grid. The count fell from 110 to zero samples on Win64 D3D12 SM6 at 1920 × 1080 on a high-end desktop GPU.

### Timing and image results

A seventh view at −65 cm uses [projected sunlight](Caustics.md). Its lower half must change more than the upper half. A single GPU light map feeds both views of the interface.

In the original six controls, the above-water pair changed on 0 of 180 downsampled rows, the split view on 85 and the submerged pair on all 180. The row threshold is a mean absolute difference of five levels per channel. These counts use a still horizontal surface at the initial level.

On Win64 UE 5.9.0, D3D12 SM6, desktop GPU, the following 2560 × 1440 runs used the 384 × 288 grid, Rolling waves, Lumen and Nanite. For each case take the median of three independent 240-frame medians. `GPU/Postprocessing` covers the entire post-processing stage. These differences estimate the incremental cost of the effect. They include run-to-run variation.

| Eye height | Effect off | Effect on | Difference |
| --- | ---: | ---: | ---: |
| +54 cm | 0.0512 ms | 0.0728 ms | +0.0216 ms |
| −65 cm | 0.0515 ms | 0.1495 ms | +0.0980 ms |

The previous version spent 0.0787 ms above and 0.14465 ms underwater. Skipping wind evaluation when the camera is well above the surface reduced the former. These initial runs predate the optional seabed reflection and near-camera refinements. These measurements do not predict the cost of the entire frame.

### Water at distant world coordinates

Run `./Tools/creek.ps1 Precision -SkipBuild` for four native 1920 × 1080 renders. The camera looks up two degrees from 3.75 mm above a still surface. The second pair moves both camera and domain by (50,000.00125, −110,000.0025, 125,000.00375) m. The extreme altitude intentionally changes the sky and lighting. Each view gets a separate control with the post-process disabled.

The [near-plane shader](../Tools/ViewRay.hlsl) subtracts the [split domain origin](../Plugins/OpenWater/Source/OpenWater/Private/OpenWaterView.cpp) from the view's camera origin in Unreal's [DoubleFloat representation](https://dev.epicgames.com/documentation/en-us/unreal-engine/large-world-coordinates-rendering-in-unreal-engine-5). Only the local difference is converted to ordinary floats. Converting each absolute coordinate first rounded away part of the separation and left a dry strip below the water.

The [regression](../Tools/check_dive.py) reduces each frame to 320 × 180, takes the per-row mean absolute RGB change from its own control and finds the first row reaching half the mean change in rows 125–169. The near result must lie in rows 99–104. The distant one must match within one reduced row. On Windows, UE 5.9.0 build 61469031, desktop GPU D3D12 SM6, the old transition moved from row 102 to row 118. Both measured row 102 after the change. See `build/Shore/Dive/Off/Precision/precision.json`. This tests the waterline mask only. Absolute-world scenery textures, large-world lighting and off-domain water have separate precision limits.

### Incremental bed reflection cost

With the same GPU and resolution, camera 65 cm below the surface, the updated crossing shader ran eight times in ABBA BAAB order. A used `-NoBed` and B used the 1.54 m sand tile. Virtual shadows were active with [non-Nanite HZB disabled](Rendering.md#shadow-diagnostics). The median of the four 240-frame medians for the whole post-processing stage was 0.1561 ms with ambient light and 0.1580 ms with sand. The median of run p95s was 0.1737 and 0.4562 ms respectively. Total GPU run medians varied from 3.57 to 6.79 ms and the solver p95 also varied widely (0.046 to 1.54 ms) on the shared workstation. The profiles do not establish a reliable whole-frame cost.

### Looking through the next wave

From underwater, a ray can briefly enter the air and hit the front of a second wave. When the eight search samples skipped the air gap, the underwater pass treated the second wave as an opaque object. The result was a bright horizontal sliver. Narrowing the transition and matching the local mesh triangles both left that sliver in place.

On a desktop deferred renderer, when the search misses and the scene depth lies inside the domain, the shader checks the [Single Layer Water shading model](https://dev.epicgames.com/documentation/unreal-engine/single-layer-water-shading-model-in-unreal-engine) at that pixel. If the pixel is water it uses the interface branch and the visible depth as an upper bound on the path. This fixes the classification. The exact position of a crossing between samples is still an estimate. Forward and mobile renderers keep the original traversal.

Run the moving checks separately with FFmpeg after building WaterLab.

```powershell
./Tools/creek.ps1 Reel -Underwater -SkipBuild -SampleFrames 82,150,306,345,419,420
python Tools/check_dive.py --reel
```

At 320 × 180, the test reads a 124 × 17 region starting at (26, 92) in the sunset ascent. It checks contrast and absorption and allows up to 30 samples with green above 140. Frames 419 and 420 initially had 221 and 420 bright samples. Both had zero with the shading check. The full film and the sampled sequence use the same camera path, wave history and 30 fps clock.

For this change we profiled the rolling cove on Windows, D3D12 SM6, UE 5.9.0 build 61469031, desktop GPU. The grid was 384 × 288 at native 1920 × 1080, TSR history 200%. Each cell lists the median of three run medians and the median of their p95 values, in milliseconds. Each run measured 240 frames after 100 warm-up frames. We reversed the build order on the second pair.

| Eye height | Post-processing before | Post-processing after | GPU frame before | GPU frame after |
| --- | ---: | ---: | ---: | ---: |
| Waterline | 0.1631 / 0.1806 | 0.1679 / 0.1841 | 3.215 / 4.209 | 3.216 / 4.180 |
| 65 cm underwater | 0.1670 / 0.1724 | 0.1733 / 0.1797 | 2.984 / 3.911 | 2.988 / 4.123 |

These post-processing numbers include the engine's other effects. The larger change in submerged whole-frame p95 cannot be attributed solely to this shader.

## Limits

Transmission and the primary reflection use the visible screen. The optional bed tile cannot reproduce hidden rocks, shadows or overhangs. Hidden geometry, offscreen detail and some silhouettes can smear or disappear, particularly on steep crests. Rays can skip thin features between samples. Distant wind displacement is approximated during traversal. The effect treats a ray leaving the domain underwater as deep water. It does not simulate the offshore mesh or combine overlapping water domains. Ambient lighting and caustics are approximations. A single height per cell cannot represent a pocket of air under an overturning wave.
