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

To inspect a crossing, replay the same camera and simulated time while writing only the requested PNGs. Frame numbers run from 0 through 479. The samples go to `build/Shore/Dive/Samples` and the controls to `build/Shore/Dive/NoView/Samples`. These captures use `Saved/WaterSamples` and leave both the full movie and `Saved/DiveFilm` intact.

```powershell
./Tools/creek.ps1 Reel -Underwater -SkipBuild -SampleFrames 80,81,82,83,84,85
./Tools/creek.ps1 Reel -Underwater -SkipBuild -SampleFrames 80,81,82,83,84,85 -NoView
```

The first dive used to refract a strip of sky through a rock at frame 82. The effect feathers the waterline over 2.5 mm on each side for a ray exiting the surface. It ramps the screen offset over the first 12 cm of water travel. See the [near-plane test](#stereo-waterline) for downward rays. At 320 × 180 the affected patch went from 53 sky samples out of 63 to zero, matching the control. The [test](../Tools/check_dive.py) allows up to six. Run `python Tools/validate.py --suite dynamics` to exercise the crossing as well as the fixed-height checks.

### Compare the underside of the crest

```powershell
./Tools/creek.ps1 Reel -Underwater -SkipBuild -SampleFrames 82
./Tools/creek.ps1 Reel -Underwater -SkipBuild -NoBed -SampleFrames 82
python Tools/check_dive.py --reflection
```

Open `build/Shore/Dive/compare.html`. The slider compares the reflected sand with the ambient approximation at the same instant. For more controls, sample frame 82 with `-NoView` and `-Caustics` separately and rerun the Python command. The [gallery](gallery.html) links the local comparison alongside the dive film.

At 1920 × 1080, D3D12 SM6, the mean absolute RGB difference at 320 × 180 was 7.39 levels out of 255 below the crest and zero in a clear patch of sky. The regression requires at least 2 below the crest and at most 1.5 in the sky. This checks the location of the change. Slide between the images to judge its appearance.

### Filtering the reflected bottom

![The same patch of reflected sand in Unreal. Desktop and mobile preview show fewer bands after filtering](bed-reflection.png)

[Look up from below the waves at frame 150](../Tools/compare.html#reflection). The player shows a 1024 × 576 crop starting at (800, 0) from frames 120–239. The right side of the view used to show narrow, jagged bands as a ripple swept over a bright patch of sand. Disabling the optional bed tile still left the bands in place. A single ray was picking one bright or dark pixel out of a much larger reflection.

[Both underwater materials](../Tools/ViewWindow.hlsl) spread the reflected ray into a cone. The resident path estimates its angle from the same unresolved slopes that broaden the sunlight on the surface. The portable path uses the projected pixel width. Eight samples on two rotated rings integrate visible light, each clamped to the current eye. The pass skips these samples outside the image and where the view is fully transmitted. When the ray misses the screen, the same cone chooses the bed texture mip level and widens or fades the lines of light. The shader leaves the direct view of the bottom alone.

```powershell
./Tools/creek.ps1 Reel -Scene Shore -Underwater -SkipBuild -SampleFrames (147..152)
python Tools/check_dive.py --detail
```

The report is `build/Shore/Dive/Samples/detail.json`. Add `-MobilePreview` to the render command and `--portable --folder build/Shore/MobilePreview/Dive` to the checker for a Windows preview. Use `Portable` in place of `MobilePreview` in both for the desktop CPU surface. The [five-scene suite](Ripples.md#check-the-five-scenes) includes the resident check. The `dynamics` and `mobile` suites also include it in `motion.json`. The [crossing test](../Tools/check_dive.py) measures a native 516 × 361 region starting at (1054, 42) in frames 147–152. In frame 153 the camera begins to surface on the portable grid. It divides the RMS change in green between neighboring rows by the standard deviation in the patch. The ratio must be above 0.10 and below 0.46 on the GPU or 0.32 on the CPU. Brightness and contrast must also stay in range. A mean absolute change outside 2–36 levels between successive frames flags a freeze or a flash.

| Tidepool Cove, frame 150 at 1920 × 1080 | Step ratio, before → after | Steps of at least 14 levels, before → after |
| --- | ---: | ---: |
| D3D12 SM6 resident, 384 × 288 | 0.544 → 0.354 | 10,286 → 1,905 |
| D3D12 SM6 portable, 96 × 72 | 0.371 → 0.196 | 4,226 → 401 |
| D3D11 ES3.1 deferred fallback, 96 × 72 | 0.422 → 0.172 | 22,377 → 1,783 |

The resident row uses the lossless PNGs from the player. The other two rows use the same camera on the CPU grid. These captures used Windows UE 5.9.0-61469031, desktop GPU, rolling waves and the 1.54 m bed tile. The full deferred mobile preview gave the same counts as the fallback. With the revised material the ratio was 0.352 with hardware Lumen and 0.353 on Vulkan. Vulkan still logged [warnings at shutdown](Rendering.md#diagnostics-on-ue-590-desktop-gpu).

In a second capture, we checked every frame from 120 through 152. The revised reflection had fewer sharp steps in all 33 frames on both D3D12 resident and mobile preview. The average count fell from 5,074 to 598 on desktop and from 20,104 to 1,951 in preview.

To repeat the test at another resolution, pass `-Height 720`, `1440` or `2160` to the renderer and `--height` with the same number to the checker. We round the edges of the crop to native pixels. Each column contributes the sum of its squared vertical steps. Divide the mean of these sums by 360, the number of steps per column in the reference crop, then take the square root and divide by local contrast. Holding the denominator fixed prevents extra flat rows at high resolution from diluting a sharp edge.

| Native height | Resident, sharp steps before → after | Mobile preview, before → after |
| --- | ---: | ---: |
| 720 | 7.56% → 1.27% | 17.53% → 2.22% |
| 1080 | 5.34% → 0.89% | 15.09% → 1.33% |
| 1440 | 4.22% → 0.66% | 13.19% → 0.95% |
| 2160 | 3.08% → 0.40% | 10.70% → 0.62% |

Percentages count neighboring row pairs that differ by at least 14 green levels, averaged over frames 147–152. All eight earlier recordings failed the step ratio test. All eight revised recordings passed.

For a separate reference we temporarily integrated **160 samples** over the same disc. Sample `i` used angle `2.3999632 i` and radius `sqrt((i + 0.5) / 160)` for `i = 0…159`. This measures sampling error against a denser version of the same screen-space approximation. Hidden geometry is still missing.

| Frames 147–153 | One sample | Four samples | Eight samples |
| --- | ---: | ---: | ---: |
| Resident, mean absolute luma error | 2.35 | 0.81 | 0.51 |
| Resident, error in the frame-to-frame change | 3.47 | 1.25 | 0.81 |
| Mobile preview, mean absolute luma error | 6.01 | 1.89 | 1.09 |
| Mobile preview, error in the frame-to-frame change | 8.85 | 2.87 | 1.65 |

All errors use luma from the same crop, computed as 0.299 R + 0.587 G + 0.114 B on 8-bit channels. Four samples used quarter turns of (−0.19, 0.62). The eight-sample version preserved contrast. The standard deviation of green averaged 9.69 against 9.66 in the dense resident reference, and 21.47 against 21.37 in mobile preview.

#### Cost of filtering under a wave

We timed camera 0 in Tidepool Cove at mean water level and 65 cm below it. We changed only the underwater material. The one-sample version included the [portable clock correction](#light-at-the-32-second-boundary). The four- and eight-sample variants also filtered the light from outside the screen. We alternated the order of the three materials on successive passes. Each entry gives the median and p95 in milliseconds, aggregated separately by taking the median of four launches. Each launch measured 240 frames starting at frame 100.

| Mode | Eye | Post, one | Post, four | Post, eight | GPU, one | GPU, eight |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Resident | 0 cm | 0.19617 / 0.22395 | 0.24340 / 0.26705 | 0.25487 / 0.27905 | 3.211 / 3.997 | 3.226 / 4.040 |
| Resident | −65 cm | 0.19475 / 0.20045 | 0.24265 / 0.24935 | 0.25462 / 0.36195 | 3.017 / 3.903 | 3.070 / 3.958 |
| Portable | 0 cm | 0.15335 / 0.17630 | 0.15573 / 0.18055 | 0.15402 / 0.18515 | 2.938 / 3.775 | 2.949 / 3.777 |
| Portable | −65 cm | 0.18302 / 0.19800 | 0.18480 / 0.19990 | 0.18743 / 0.20360 | 2.840 / 3.669 | 2.822 / 3.690 |
| Mobile preview | 0 cm | 0.08367 / 0.09305 | 0.08632 / 0.09815 | 0.08593 / 0.10335 | 1.848 / 2.333 | 1.842 / 2.356 |
| Mobile preview | −65 cm | 0.09295 / 0.09915 | 0.09755 / 0.10420 | 0.10090 / 0.10830 | 1.852 / 2.386 | 1.844 / 2.475 |

All 72 launches used rolling waves at native 1920 × 1080 on the same desktop GPU and Windows UE 5.9.0-61469031. D3D12 SM6 used first-order reconstruction on the 384 × 288 resident grid and limited reconstruction on the 96 × 72 portable grid. Windows D3D11 ES3.1 preview used the latter grid and mobile deferred fallback with HDR. Post includes all post-processing. GPU covers the whole GPU frame.

```powershell
./Tools/creek.ps1 Profile -Scene Shore -Underwater -EyeCM -65 -Widths 384 -SkipBuild
```

Repeat with `-EyeCM 0` for the waterline. Use `-Widths 96` with either `-Portable` or `-MobilePreview` on the CPU grid. Keep the eye height fixed when comparing materials.

Eight samples reduced the resident sampling error from 0.81 to 0.51 levels compared with four, for 0.01147–0.01197 ms of extra median post-processing in this run. The whole frame varies independently. Small negative changes in the portable and preview GPU times are within the spread of the runs.

The higher resident post-processing p95 underwater warranted a repeat. One eight-sample run reached 1.002 ms there and another reached 1.410 ms at the waterline. We ran six more launches per resident setting, using each of the six possible material orders once per height. At −65 cm, all six eight-sample p95s fell between 0.2658 and 0.2680 ms. At the waterline at least one run of **each** material exceeded 1 ms at p95. We retained every run.

| All ten launches per resident setting | Post, one → eight, median | Post, one → eight, p95 | GPU, one → eight, median | GPU, one → eight, p95 |
| --- | ---: | ---: | ---: | ---: |
| Waterline | 0.19635 → 0.25528 | 0.22490 → 0.27945 | 3.22575 → 3.24602 | 4.01135 → 4.04480 |
| −65 cm | 0.19507 → 0.25465 | 0.20025 → 0.26690 | 3.02458 → 3.08793 | 3.90135 → 3.95885 |

Across all 2,400 measured frames per setting at the waterline, post-processing exceeded 0.4 ms in 84, 85 and 208 frames with one, four and eight samples respectively. At −65 cm the counts were 48, 60 and 104. These spikes clustered in a few launches. The median of run p95s hides those clusters. Check long captures on the target GPU before setting a frame budget.

## Adding the effect to a domain

Use an upright actor with unit scale. Translation and yaw are supported. Call **Set Underwater View** in Blueprint or [SetUnderwaterView](Automation.md) through Unreal MCP. It is off by default. The actor registers a [post-process material](https://dev.epicgames.com/documentation/en-us/unreal-engine/post-process-materials-in-unreal-engine) on a resident or supported portable surface. Check **Is Underwater View Active** after changing backend. A diagnostic mesh stores the preference without registering a pass. Disabling the effect removes the pass and clears the preference. Set Water Optics controls absorption and scattering above and below.

The [camera ray](../Tools/ViewRay.hlsl) begins at each pixel on the near plane. A crest can therefore cover part of the screen. The [underwater shader](../Tools/Underwater.hlsl) rejects dry points, views outside the grid and points above the maximum wind displacement. The remaining pixels use the simulated height plus the same short wind waves as the surface. No game-thread camera sample or full-field transfer is required.

For a submerged pixel the resident shader estimates how far the ray travels before it reaches visible geometry, leaves the grid or crosses the surface. Up to eight steps search the first 24 m. A [closer search](#the-second-outline-under-the-crest) then refines the first detected crossing. Transmittance in each channel is exp(−100 × path in metres × the sum of absorption and scattering per centimetre). An approximate ambient term supplies light scattered into the view.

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

### Stereo waterline

When the surface intersects the near plane the first pixels under it can show bare sand. A centered transition blended unattenuated bed color into fully submerged rays. The [shared composite](../Tools/ViewComposite.hlsl) now finishes the blend half a filter width before contact for a downward ray that sees the bed. The adjustment fades over the first 12 cm of travel, near the horizon and near the open edge of the domain. Rays exiting through the surface retain the centered transition.

Run `python Tools/validate.py --suite stereo` to compare both eyes with and without the effect. In the 1920 × 1080 Tidepool Cove capture at frame 343 the camera sits at mean water level, with the wave maker off and wind still enabled. Each 380 × 100 strip starts at row 770. The left begins at column 540 and the right at 1200. A pixel counts as exposed sand when its red value exceeds green by more than 6 and blue by more than 20. The control must still contain at least 12,000 sand pixels per strip. The active view allows 100.

| D3D12 stereo emulator | Earlier left / right | Revised left / right | Effect off, left / right |
| --- | ---: | ---: | ---: |
| Separate | 2,086 / 1,878 | 0 / 0 | 20,463 / 17,703 |
| Instanced | 2,084 / 1,876 | 0 / 0 | 20,466 / 17,702 |

The test also compares the sky and the lower water, independently for each eye, at the surface and 45 cm below it. See [the two-eye comparison](Transmission.md#two-eye-comparison) for submerged objects and supported view layouts.

#### Cost at mean water level

```powershell
./Tools/creek.ps1 Profile -Scene Shore -Stereo Instanced -Waves Off -Widths 384 -Underwater -EyeCM 0 -NoView -SkipBuild
./Tools/creek.ps1 Profile -Scene Shore -Stereo Instanced -Waves Off -Widths 384 -Underwater -EyeCM 0 -SkipBuild
```

These runs used the [same hardware, view modes and timing method](Transmission.md#stereo-timings) as the submerged marker. **Off** keeps the water mesh and disables the underwater pass. **On** includes the reflected sand. The wind still displaces the water across the lens with the wave maker off. Each entry shows median / p95 in milliseconds for the combined 1920 × 1080 output.

| Views | Underwater | All post-processing | GPU frame |
| --- | --- | ---: | ---: |
| Mono | Off | 0.0333 / 0.0343 | 2.9463 / 3.8108 |
| Mono | On | 0.1152 / 0.1841 | 3.0282 / 3.7763 |
| Separate | Off | 0.0360 / 0.0374 | 3.8104 / 4.6863 |
| Separate | On | 0.1273 / 0.1698 | 3.8605 / 4.7858 |
| Instanced | Off | 0.0365 / 0.0379 | 3.4983 / 4.3626 |
| Instanced | On | 0.1872 / 0.2633 | 3.6107 / 4.5207 |

The post-processing stage rose by about 0.082 ms in mono, 0.091 ms with separate views and 0.151 ms with instancing. The entire instanced frame was faster than the separate frame on this machine. The stage timers alone cannot predict the difference between those two modes on a headset.

### Water at distant world coordinates

Run `./Tools/creek.ps1 Precision -SkipBuild` for four native 1920 × 1080 renders. The camera looks up two degrees from 3.75 mm above a still surface. The second pair moves both camera and domain by (50,000.00125, −110,000.0025, 125,000.00375) m. The extreme altitude intentionally changes the sky and lighting. Each view gets a separate control with the post-process disabled.

The [near-plane shader](../Tools/ViewRay.hlsl) subtracts the [split domain origin](../Plugins/OpenWater/Source/OpenWater/Private/OpenWaterView.cpp) from the view's camera origin in Unreal's [DoubleFloat representation](https://dev.epicgames.com/documentation/en-us/unreal-engine/large-world-coordinates-rendering-in-unreal-engine-5). Only the local difference is converted to ordinary floats. Converting each absolute coordinate first rounded away part of the separation and left a dry strip below the water.

The [regression](../Tools/check_dive.py) reduces each frame to 320 × 180, takes the per-row mean absolute RGB change from its own control and finds the first row reaching half the mean change in rows 125–169. The near result must lie in rows 99–104. The distant one must match within one reduced row. On Windows, UE 5.9.0 build 61469031, desktop GPU D3D12 SM6, the old transition moved from row 102 to row 118. Both measured row 102 after the change. See `build/Shore/Dive/Off/Precision/precision.json`. This tests the waterline mask only. Absolute-world scenery textures, large-world lighting and off-domain water have separate precision limits.

### Incremental bed reflection cost

With the same GPU and resolution, camera 65 cm below the surface, the updated crossing shader ran eight times in ABBA BAAB order. A used `-NoBed` and B used the 1.54 m sand tile. Virtual shadows were active with [non-Nanite HZB disabled](Rendering.md#shadow-diagnostics). The median of the four 240-frame medians for the whole post-processing stage was 0.1561 ms with ambient light and 0.1580 ms with sand. The median of run p95s was 0.1737 and 0.4562 ms respectively. Total GPU run medians varied from 3.57 to 6.79 ms and the solver p95 also varied widely (0.046 to 1.54 ms) on the shared workstation. The profiles do not establish a reliable whole-frame cost.

### Looking through the next wave

From underwater, a ray can briefly enter the air and hit the front of a second wave. When the eight search samples skipped the air gap, the underwater pass treated the second wave as an opaque object. The result was a bright horizontal sliver. Narrowing the transition and matching the local mesh triangles both left that sliver in place.

On a desktop deferred renderer, the [underwater material](../Tools/Underwater.hlsl) checks the [Single Layer Water shading model](https://dev.epicgames.com/documentation/unreal-engine/single-layer-water-shading-model-in-unreal-engine) at the visible depth inside the grid. A water pixel tells us the ray has already left the water. This classification removed the bright sliver. Using the *second* wave's normal there could still leave a [dark strip](#the-dark-strip-under-the-wave). The resident forward renderer uses the height samples alone. The portable traversal is described below.

Run the moving checks separately with FFmpeg after building WaterLab.

```powershell
./Tools/creek.ps1 Reel -Underwater -SkipBuild -SampleFrames 82,95,97,99,100,103,105,147,148,149,150,151,152,306,345,417,418,419,420,421,422
./Tools/creek.ps1 Reel -Underwater -SkipBuild -NoView -SampleFrames 82,95,97,99,100,103,105
python Tools/check_dive.py --samples
```

At 320 × 180, the test reads a 124 × 17 region starting at (26, 92) during the sunset ascent. A change in wind can bring the eye out of the wave a frame or two earlier. In frames 417–422 the test follows the sunlit region down from row 72 to row 92. It expects one transition and checks the final two frames before the strip breaks the surface. A bright line inside the water cannot trigger the transition on its own.

The strip must retain contrast and blue absorption. It can contain at most 30 samples with green above 140 per frame. In the original recording the test selects frames 419 and 420, with 221 and 420 bright samples. With the shading fix both had zero. The full film and the sampled sequence use the same camera path, wave history and 30 fps clock.

For this change we profiled the rolling cove on Windows, D3D12 SM6, UE 5.9.0 build 61469031, desktop GPU. The grid was 384 × 288 at native 1920 × 1080, TSR history 200%. Each cell lists the median of three run medians and the median of their p95 values, in milliseconds. Each run measured 240 frames after 100 warm-up frames. We reversed the build order on the second pair.

| Eye height | Post-processing before | Post-processing after | GPU frame before | GPU frame after |
| --- | ---: | ---: | ---: | ---: |
| Waterline | 0.1631 / 0.1806 | 0.1679 / 0.1841 | 3.215 / 4.209 | 3.216 / 4.180 |
| 65 cm underwater | 0.1670 / 0.1724 | 0.1733 / 0.1797 | 2.984 / 3.911 | 2.988 / 4.123 |

These post-processing numbers include the engine's other effects. The larger change in submerged whole-frame p95 cannot be attributed solely to this shader.

### The dark strip under the wave

[Compare frame 83 and play through the dive](../Tools/compare.html#trough). Look for the reflection of sand on the underside of the wave. In the earlier film, a solid blue wedge separates it from the visible bed. The wedge remained with the sand reflection disabled. Marking the rays that missed the surface showed the same shape.

The [ray segment](../Tools/ViewSegment.hlsl) starts on the near plane and ends at the nearer of the scene and grid boundary. The [search](../Tools/ViewTravel.hlsl) tests the displaced surface along the ray. It evaluates the six wind waves at a sample only when their maximum amplitude can change whether the point is wet. An earlier estimate extrapolated the slope at the camera and faded it over 80 cm.

If the growing steps find only wet points but the depth buffer shows another water front face within 24 m, the search uses the near plane and that face as the ends of the interval. The same four midpoint tests used for ordinary crossings can locate air in between. This avoids reflecting from the wrong side of the next wave. A narrow gap can still escape the search. The shader then uses the visible face as an upper bound. The depth buffer identifies a shading model, so another overlapping water actor can give a false match.

Run `python Tools/validate.py --suite closeups` or use these commands after a WaterLab build.

```powershell
./Tools/creek.ps1 Reel -Scene Shore -Underwater -SampleFrames (30..85) -SkipBuild
python Tools/check_ripples.py --descent
```

The [check](../Tools/check_ripples.py) scans a 1024 × 396 patch at (410, 672) in a native 1920 × 1080 frame. It first scales the patch to a mean green level of 108, so haze and exposure do not move the thresholds. It counts columns with a drop of more than 16 green levels into 17 consecutive rows with a peak of at most 90 and a range of at most 5. Only groups of at least 32 columns count, bridging breaks of up to nine pixels, because separate dark ripples are not a strip. The reference is the mean four to six rows above the strip. The limit is 64 columns. The patch must retain brightness and contrast. At frame 84 a second check looks for a duplicate horizon at (40, 505). A narrow light or dark line that differs by over 22 luminance levels from both sides six pixels away must affect at most 40 of 394 columns.

The table predates the scaling and the run length. With both, the archived frame 83 gives 1,023 columns before the fix and 0 after it.

| Frame | Earlier strip, columns | Revised strip, columns |
| ---: | ---: | ---: |
| 82 | 889 | 2 |
| 83 | 1,020 | 4 |
| 84 | 993 | 2 |
| 85 | 485 | 4 |

We measured the first 120 lossless PNGs used in each panel. The earlier material is from `bbce49f`. The revised recording at `a37d72f` includes the surface search from `1cb9e92` and [filtered reflections](#filtering-the-reflected-bottom). Both ran on Windows UE 5.9.0 build 61469031, D3D12 SM6, desktop GPU with software Lumen, Nanite scenery and a 384 × 288 resident grid. Each panel preserves the 1024 × 576 area starting at (410, 504). The horizon check flagged 0 of 394 columns in the revised view. The [four revised close-ups](Ripples.md#the-straight-edge-below-the-near-rock) now track one dive. An experiment that searched every visible front face passed the dark-strip check but repeated the horizon in 228 columns.

#### Cost in the rolling surf

We alternated the `bbce49f` and `1cb9e92` underwater materials in the same WaterLab build at 100% input. Use the following commands for each material on the hardware above. Four launches per case, with material order reversed every other pair, give 16 launches. Each skips 100 warm-up frames and records 240. The numbers in milliseconds are the median of the run medians and the median of the run p95s.

```powershell
./Tools/creek.ps1 Profile -Scene Shore -Underwater -EyeCM 0 -Widths 384 -SkipBuild
./Tools/creek.ps1 Profile -Scene Shore -Underwater -EyeCM -65 -Widths 384 -SkipBuild
```

| Eye | Earlier post-processing | Revised post-processing | Earlier GPU frame | Revised GPU frame |
| --- | ---: | ---: | ---: | ---: |
| Waterline | 0.17695 / 0.19825 | 0.19700 / 0.22480 | 3.22850 / 3.95090 | 3.22432 / 3.99245 |
| 65 cm under | 0.18247 / 0.18980 | 0.19575 / 0.20200 | 3.00418 / 3.84220 | 3.01725 / 3.77820 |

The post-processing stage gained 0.02005 ms at the waterline and 0.01328 ms underwater at the median. Frame medians changed by less than 0.5% in either direction. The solver median stayed within 0.00005 ms at each height. Frame time covers the entire cove and includes run-to-run variation.

### The second outline under the crest

[Follow the rock through the wave](../Tools/compare.html#dive). In the original, a dark outline of the rock remains at the edge of the sky even as a second, refracted view moves across it. The earlier search scaled its sample positions by the distance to the scene behind the water. Neighboring rays marched through the same wave at different intervals depending on whether they ended on a rock or in the sky.

The [new search](../Tools/ViewTravel.hlsl) doubles its step length from the eye and clips the last step to the visible distance. The first pair of wet and dry samples brackets an exit. Up to four midpoint tests narrow this interval, stopping early below 0.32 cell widths. Linear interpolation gives the crossing. The portable shader follows [triangle boundaries](#reflected-sand-at-a-shallow-angle), then uses up to six growing steps and the same refinement.

To check the search against finer spacing we rendered 20 frames with a 4.5 cm reference step over the first 24 m. At 480 × 270 after area filtering, the full-frame mean absolute error in 8-bit luminance fell from 3.57 to 0.33 on the resident grid and from 1.36 to 0.10 on the desktop CPU grid. The portable pair kept the same earlier small waves to isolate the search change. The reference uses the same surface and optics. It estimates sampling error only.

The automated check compares frames 95, 97, 99, 100, 103 and 105 with their own `-NoView` controls. In the 268 × 142 patch at (484, 378), it locates the first drop of more than 21 luminance levels from the sky in each column. At least 200 columns must locate the rock. In the submerged view, measure the largest two-pixel step within two rows of that outline. Count the column if this exceeds every step four to eight rows away on either side by over 12 levels. Allow up to 22 columns. Check brightness and contrast separately to reject a missing view.

| WaterLab at 1920 × 1080 | 95 | 97 | 99 | 100 | 103 | 105 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Resident, earlier search | 187 | 136 | 54 | 44 | 118 | 223 |
| Resident, revised search | 0 | 0 | 0 | 0 | 0 | 0 |
| Desktop CPU, revised | 1 | 0 | 1 | 0 | 0 | 0 |
| Mobile deferred, all three paths | 3 | 7 | 1 | 11 | 13 | 5 |
| Mobile forward, with or without distortion | 3 | 8 | 1 | 12 | 14 | 5 |

We used Windows, UE 5.9.0 build 61469031, desktop GPU, D3D12 SM6 on desktop and D3D11 ES3.1 mobile preview. The resident grid has 384 × 288 cells. All CPU paths use 96 × 72. See `window` in the corresponding `Dive/motion.json` after running the sampled checks above or below. This test follows one rock during a dive. The [opening comparison](Ripples.md#the-straight-edge-below-the-near-rock) measures a separate edge in the reef itself.

### Cost of the revised crossing

We alternated the earlier and revised materials in the same WaterLab build at 65 cm below mean water level. The [surface comparison](Portable.md#cost-of-the-revised-reflections) describes the settings and order. The submerged views used Shore camera 0 with rolling waves and bed reflections. Run `./Tools/creek.ps1 Profile -Underwater -EyeCM -65 -Widths 384 -SkipBuild`. For CPU water choose `-Widths 96` and add `-Portable` or `-MobilePreview`.

| Path | Post-processing before | Post-processing after | GPU frame before | GPU frame after |
| --- | ---: | ---: | ---: | ---: |
| Resident, D3D12 | 0.1730 / 0.1774 | 0.1784 / 0.1831 | 3.0010 / 3.5007 | 3.0128 / 3.5343 |
| CPU, D3D12 | 0.1399 / 0.1442 | 0.1422 / 0.1467 | 2.7922 / 3.3608 | 2.7915 / 3.3331 |
| CPU, D3D11 ES3.1 | 0.0712 / 0.0759 | 0.0739 / 0.0789 | 2.0094 / 2.6554 | 2.0522 / 2.6301 |

Times are median / p95 in milliseconds. The resident solver measured 0.0434 / 0.0457 before and 0.0435 / 0.0456 after. The post-processing timer includes the rest of the image effects. It rose by about 0.0054 ms at the median on the resident path. CPU surfaces also use revised ripples, so those comparisons include more than the change to the surface search.

## Crossing on a CPU grid

For a desktop view with a CPU simulation use `-Portable`. For the Windows D3D11 ES3.1 preview use `-MobilePreview`. Both support **U**, **C**, **Space** and the fixed camera controls. The following commands use the 96 × 72 coast, including the same wave in the active view and the ambient reference.

```powershell
./Tools/creek.ps1 Play -Scene Shore -MobilePreview -Underwater -EyeCM -65 -SkipBuild
./Tools/creek.ps1 Dive -MobilePreview -SkipBuild
./Tools/creek.ps1 Precision -MobilePreview -SkipBuild
./Tools/creek.ps1 Reel -Underwater -MobilePreview -SkipBuild -SampleFrames 82,85,86,87,88,95,97,99,100,103,105,147,148,149,150,151,152,298,306,345,418,419,420
./Tools/creek.ps1 Reel -Underwater -MobilePreview -SkipBuild -NoView -SampleFrames 82,95,97,99,100,103,105
./Tools/creek.ps1 Reel -Underwater -MobilePreview -SkipBuild -NoBed -SampleFrames 82
python Tools/check_dive.py --portable --folder build/Shore/MobilePreview/Dive --samples
python Tools/check_dive.py --portable --folder build/Shore/MobilePreview/Dive --reflection
```

Open `build/Shore/MobilePreview/Dive/compare.html`. Look along the underside of the incoming crest. `Dive` includes a separate pair with and without the sand reflection at a camera depth of 65 cm. `Precision` compares a camera near the world origin with one 125 km higher. The [mobile suite](../Tools/validate.py) also samples the moving crossing on desktop CPU water and five mobile paths. Forward and simplified deferred each run with and without optional distortion. Full mobile deferred includes refraction.

The [portable view](../Tools/PortableUnderwater.hlsl) uses a single filtered texture for depth, two current components and surface height. The plugin allocates it on demand and releases it when the view is disabled. On mobile the view requires HDR and prefers RGBA16F. On desktop it prefers RGBA32F. Either format can serve as a fallback if the device can filter it. For a 96 × 72 grid these formats cost 54 and 108 KiB per update. Both leave the simulation in full precision. [Camera binding](../Plugins/OpenWater/Source/OpenWater/Private/OpenWaterView.cpp) shifts the vertical origin to the center cell's initial surface before packing height. This keeps a small wave on a high lake visible. Half precision still loses detail far from that local level.

The eye test follows the visible triangle, including its diagonal. The ray visits up to 32 [triangle boundaries](../Tools/PortableCrossing.hlsl) and then uses up to six more widely spaced samples. The camera and surface use the same [ripple spectrum](../Tools/PortableRipples.hlsl). Wind changes the portable normals, while the mesh height follows the solver. At a grazing angle the projected reflection of the bed can collapse to a thin line. The shader widens the filter using the slope under the ray and gives the scene lookup less weight when the reflected and direct rays almost coincide. The portable view uses the bottom lighting already present in the image. The resident view can also use the projected caustic map.

Some mobile renderers write depth at the face of a second wave. A narrow gap of air before that face can slip between height samples. If a ray ends at visible geometry within the first 24 m, the shader compares the height of the actual triangle there with scene depth. A match within roughly a pixel of the surface can recover the interface. An unrelated object very close to the surface may also pass this test.

### Check a moving CPU waterline

At frame 82, look for a bright diagonal at the underside of the wave. In the 930 × 96 region at (945, 718), count a column if one of its pixels is over 24 levels brighter than both pixels five rows above and below. The limit is 200 columns. The check is sensitive to a narrow bright line and ignores a single broad edge. Comparing with the scene depth triangle brought the full mobile deferred count from 239 to 96 and the desktop count from 63 to zero.

The following [moving checks](../Tools/check_dive.py) used the earlier six-edge search on Windows with UE 5.9.0 build 61469031, desktop GPU, 1920 × 1080, 96 × 72 Limited. See the [longer search](#reflected-sand-at-a-shallow-angle) for the current behavior. The crest counts use separate 770-column strips on frames 298 and 306. Exit rows track the connected underwater region at 320 × 180 on frames 418–420.

| View | Bright columns at entry | Crest columns | Exit rows |
| --- | ---: | ---: | ---: |
| Desktop CPU, D3D12 SM6 | 0 | 0 / 0 | 79 / 115 / 152 |
| Mobile forward | 48 | 0 / 0 | 79 / 115 / 153 |
| Mobile forward with distortion | 46 | 2 / 0 | 79 / 115 / 153 |
| Mobile deferred fallback | 49 | 0 / 0 | 79 / 115 / 153 |
| Mobile deferred fallback with distortion | 48 | 2 / 0 | 79 / 115 / 153 |
| Full mobile deferred | 59 | 18 / 0 | 79 / 114 / 153 |

All six paths had zero sky samples through the rock and zero cyan leaks in the sunset test. The fallback reflection changed the underside by 3.50 levels and the open sky by zero. With forcing off, the resident, desktop CPU and mobile fallback views each changed 0, 87 and 180 rows at the three camera heights. All three found the transition at row 102 near the origin and 125 km higher. The mobile results use the Windows D3D11 ES3.1 preview.

### Reflected sand at a shallow angle

[Compare the Windows mobile preview at frame 87](../Tools/compare.html#trough/mobile). Follow the thin dark wedge that covers the bottom of the sand reflection in the earlier view. The two full mobile deferred stills show the same 1024 × 576 area at (436, 372). The revised capture includes [reflection filtering](#filtering-the-reflected-bottom). On the desktop GPU grid a [larger strip](#the-dark-strip-under-the-wave) appeared a few frames earlier.

The CPU mesh uses two triangles per square cell. Testing only the first six triangle edges let a shallow ray skip a narrow gap of air before the next crest. Interpolating between the wrong samples moved the reflection up. Following only horizontal and vertical boundaries also missed crossings on the diagonal. The [edge walk](../Tools/PortableCrossing.hlsl) now checks up to 32 boundaries. A ray that heads down and reaches a depth greater than twice the cell width can switch to the longer steps after the sixth edge.

For frames 85–88 the [moving test](../Tools/check_dive.py) follows the transition from warm sand to blue-green water through a 120 × 48 crop. The centers in the original 1920 × 1080 image are (1308, 684), (1176, 673), (948, 659) and (978, 645). In each column it finds the last row with red above 14. The median must lie within six rows of the center. The top and bottom ten rows must still show reflected sand and deep water. Read `entry_edge_shift` in `Dive/motion.json`. Negative values mean the reflection ends high.

| View | Earlier offsets, pixels | Revised offsets, pixels |
| --- | --- | --- |
| Desktop CPU | −11, −13, −13, −9 | −4, 0, 1.5, 0 |
| Full mobile deferred | −10, −9, −13, −7 | 3.5, 1, 3, 1 |
| Mobile deferred fallback and forward, with or without distortion | −10, −14, −13, −8 | 3.5, 1, 3, 1 |

We also compared 40 consecutive frames (80–119) with a longer search. To reproduce the reference for this camera, set the edge loop cap to 288 and remove the early handoff on descending rays. Set `$env:OPENWATER_MATERIALS='portableview'` for the [reference material build](Rendering.md#rebuild-art-assets) only. Restore the source and rebuild with `$env:OPENWATER_MATERIALS='underwater,portableview'` to keep both copies of the shared shader in sync. Clear the variable afterward. Keep the same 24 m search range. This reference follows the triangles on the same mesh. The differences measure sensitivity to the search with the same lighting and fluid equations.

The trials used Tidepool Cove on Windows UE 5.9.0 build 61469031, desktop GPU, 96 × 72 Limited, 25 cm cells, rolling waves and reflected sand. Desktop used D3D12 SM6. The two Windows mobile previews used D3D11 ES3.1 with HDR. Each capture reported 296,720.300182 L at 3 s. For each pixel use 0.299 R + 0.587 G + 0.114 B, average each 4 × 4 block and compare at 480 × 270. The columns report mean absolute differences on a 0–255 scale across the whole frame. The motion test compares the change between adjacent frames with the same change in the reference.

| View | Image before | Image after | Motion before | Motion after |
| --- | ---: | ---: | ---: | ---: |
| Desktop CPU | 0.2798 | 0.0306 | 0.4425 | 0.0436 |
| Full mobile deferred | 0.4597 | 0.0081 | 0.7402 | 0.0124 |
| Mobile deferred fallback | 0.4776 | 0.0085 | 0.7644 | 0.0128 |

#### Time to find the reflection

We compared the six-edge search in [f0f898f](https://github.com/OpenLevelKit/OpenWater/commit/f0f898f9fa1b2f0ab0f5c852cd8ca01c67c3853b69ac9edcd19714cd878c1230) with the revised shader on the same Windows machine, scene and grid as the 40-frame comparison. We used native 1920 × 1080 with no dynamic resolution. The first camera stayed fixed at each eye height as the waves passed. All runs completed the scheduled 12.166667 seconds of simulation. This command measures full mobile deferred water at mean water level.

```powershell
./Tools/creek.ps1 Profile -Scene Shore -Underwater -EyeCM 0 -Widths 96 -MobilePath Deferred -SkipBuild
```

Repeat at `-EyeCM -65`. Use `-MobilePreview` for deferred fallback or `-Portable` for desktop CPU water in place of `-MobilePath Deferred`. We alternated shader order on successive pairs of launches and rotated the order of the three renderers. Each of the 48 runs measured 240 frames after 100 warmup frames. Each cell gives the median of four run medians and the median of their p95s, in milliseconds.

| View | Eye height | Post-processing before | Post-processing after | GPU frame before | GPU frame after |
| --- | ---: | ---: | ---: | ---: | ---: |
| Desktop CPU | 0 cm | 0.12020 / 0.14240 | 0.15302 / 0.17655 | 2.9599 / 3.7152 | 2.9627 / 3.7013 |
| Desktop CPU | −65 cm | 0.14285 / 0.14745 | 0.18345 / 0.19870 | 2.8134 / 3.5625 | 2.8436 / 3.6115 |
| Full mobile deferred | 0 cm | 0.06772 / 0.07845 | 0.08290 / 0.09210 | 1.2360 / 2.6247 | 1.1735 / 2.5632 |
| Full mobile deferred | −65 cm | 0.07355 / 0.07795 | 0.09148 / 0.09770 | 1.1126 / 2.5104 | 1.2634 / 2.5139 |
| Mobile deferred fallback | 0 cm | 0.06807 / 0.07815 | 0.08277 / 0.09350 | 1.7991 / 2.2689 | 1.7961 / 2.3236 |
| Mobile deferred fallback | −65 cm | 0.07425 / 0.07960 | 0.09185 / 0.09880 | 1.8230 / 2.3626 | 1.8325 / 2.4209 |

The median cost of post-processing increased by 0.01470–0.01793 ms in mobile preview and by 0.03282–0.04060 ms on desktop. The full deferred preview showed wider variation in GPU frame time. At −65 cm the median increased by 0.151 ms. The four revised run medians ranged from 1.100 to 1.385 ms while the post-processing medians stayed between 0.0909 and 0.0918 ms. The total frame time in this case was 2.247 / 2.692 ms before and 2.230 / 2.687 ms after. Measure again on target hardware before setting a mobile performance budget.

### Light at the 32-second boundary

The portable camera keeps its visual clock between 0 and 32 seconds to limit floating-point drift. A bright line reflected from the offscreen bed used to jump to a new position whenever that clock wrapped. The repeated ripples on the surface were already continuous. The [light pattern](../Plugins/OpenWater/Shaders/OpenWaterCausticPattern.ush) now combines each distortion's rate with the motion of the bed coordinates and rounds the resulting phase to whole turns per cycle. Rounding the motion alone leaves partial turns in the distortions. The simulation clock and the resident light animation keep their original rates.

Run `./Tools/lab.ps1 Test` and look for `OpenWater.GPU.PortableLight`. The [test shader](../Plugins/OpenWater/Shaders/OpenWaterWindTest.usf) samples the same expression as the camera at 1,024 points over 24 × 18 m. Half compare the wrap and its previous frame at 30 Hz. Half sample different phases. A constant pattern would fail the motion check. On Windows with UE 5.9.0-61469031 and desktop GPU, the maximum difference one period apart fell from 0.999997 to 0.000151 on D3D12 SM6. It measured 0.000126 on D3D11 SM5 and 0.000118 on Vulkan SM6. The limit is 0.002 on a unit scale. Mean absolute movement over one frame was 0.041 on all three.

```powershell
./Tools/creek.ps1 Capture -Scene Shore -Underwater -EyeCM -12 -Waves Off -Frame 946 -ClipFrames 30 -Portable -SkipBuild
```

Repeat with `-MobilePreview` in place of `-Portable`. These 1920 × 1080 captures cross 32 seconds on a 96 × 72 CPU grid with limited reconstruction. For a control we temporarily advanced only the reflected pattern by 32 seconds when its clock read less than one second, so the light continued through the boundary. We compared the upper 522 rows against that control at the same frame. This isolates a clock discontinuity from ordinary motion.

| Renderer | Mean luminance error, frames 961–975, before → after | Largest error | Pixels changing by ≥5 levels |
| --- | ---: | ---: | ---: |
| D3D12 SM6 portable | 0.689 → 0.011 | 22 → 2 | 4.99% → 0% |
| D3D11 ES3.1 mobile preview | 0.678 → <0.001 | 21 → 1 | 4.94% → 0% |

The measurements use 8-bit luminance from the original loop test, before [filtering the reflection](#filtering-the-reflected-bottom). Over the preceding 15 frames the mean error was at most 0.016 levels on both versions.

### Measure the upload and camera pass

```powershell
./Tools/creek.ps1 Profile -Scene Shore -Underwater -EyeCM -65 -Waves Off -MobilePreview -Widths 96 -SkipBuild
./Tools/creek.ps1 Profile -Scene Shore -Underwater -EyeCM -65 -Waves Off -MobilePreview -Widths 96 -NoView -SkipBuild
```

Using the same preview and hardware at native 1080p with deferred fallback and HDR, we interleaved four runs per setting in ABBA BAAB order, starting with the view off. Every run measured 240 frames after the first 100. Each pair gives the median of run medians and the median of run p95s, in milliseconds.

| Interval | View off | View on |
| --- | ---: | ---: |
| CPU field packing and upload submission | Inactive | 0.0349 / 0.0463 |
| GPU post-processing | 0.0116 / 0.0155 | 0.0713 / 0.0769 |
| GPU frame | 2.310 / 3.780 | 2.447 / 3.518 |
| Frame time | 2.736 / 3.845 | 2.697 / 3.704 |

The post-processing stage increased by about 0.060 ms at the median. The other phases varied between launches. These measurements cover a Windows preview at one depth and cannot establish a phone budget.

## Limits

Transmission and the primary reflection use the visible screen. The optional bed tile cannot reproduce hidden rocks, shadows or overhangs. Hidden geometry, offscreen detail and some silhouettes can smear or disappear, particularly on steep crests. Rays can miss thin features and wind displacement between height samples. The effect treats a ray leaving the domain underwater as deep water. It does not simulate the offshore mesh or combine overlapping water domains. Ambient lighting and caustics are approximations. A single height per cell cannot represent a pocket of air under an overturning wave.
