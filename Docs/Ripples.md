# Keeping the solver grid out of reflections

At a fixed camera and solver step, compare the shape of the edge, the light on it and the bed behind it. Several unrelated effects can look like a square.

| What you see | What to check |
| --- | --- |
| A straight dark wall under one rock | [Compare the rock and its shadow](#the-straight-edge-below-the-near-rock). Check the [virtual shadow map settings](#check-the-shadow-separately) too. |
| A flat top across a submerged stone, still visible with reflections off | [Check refraction through shallow water](#the-stone-in-forest-creek). |
| Small diamonds or a quilt in the reflected sky | [Inspect the ripple slopes](#what-was-happening) and [sun on the wake](#sunlight-beside-the-launch). For broad diamonds, [check the wind crests](#wind-waves-behind-the-breaking-crest). |
| White stripes running down a breaking wave | [Check how the foam moves on the slope](#foam-on-a-steep-wave). |
| A straight cut through the bubbles | [Follow the foam past the cell boundary](#straight-cuts-through-foam). |
| A dark wedge beneath a wave | [Compare the underside of the crest](../Tools/compare.html#trough) and [check how the camera finds the surface](Underwater.md#the-dark-strip-under-the-wave). |
| Jagged bands in sand reflected above the camera | [Check the light reflected by the underside](Underwater.md#filtering-the-reflected-bottom) and [the portable camera’s 32-second loop](Underwater.md#light-at-the-32-second-boundary). |
| An extra outline as the eye enters the water | [Compare the two sides of the waterline](Underwater.md#the-second-outline-under-the-crest). |

## Check the five scenes

From the repo root on Windows with Unreal, Python and FFmpeg installed, run `python Tools/validate.py --suite closeups`. The runner builds WaterLab, renders the cove controls first and checks all five scenes at 1920 × 1080 on D3D12 SM6. Use `--skip-build` with matching editor and game binaries. The [appearance suite](Automation.md#regression-suites) already includes these jobs. Use `--plan` to inspect the exact commands without starting Unreal.

| Where to look | Frame numbers | Measurements under `build/` |
| --- | --- | --- |
| [Tidepool Cove near rock](../Tools/compare.html#ledge) | 0–85 | `Shore/Dive/Samples/opening.json` and `descent.json` |
| [First dive beneath a wave](../Tools/compare.html#trough) | 82–85 | `trough` and `skyline` in `Shore/Dive/Samples/descent.json` |
| [Reflected bottom](../Tools/compare.html#reflection) | 147–152 | `Shore/Dive/Samples/detail.json` |
| [Right bank](../Tools/compare.html#ledge/normals) | 0, 24 | `Shore/Dive/NoView/NoSurface/WorldNormal/Samples/shelf.json` |
| [Survey Launch](../Tools/compare.html#sun) | 90–209 | `Survey/Frame90/Clip120/glare.json` |
| [Forest Creek](../Tools/compare.html#stone) | 0–119 | `Creek/Samples/stone.json` |
| [Driftwood Inlet](#the-swell-outside-driftwood-inlet) | 0–119 | `Inlet/Samples/inlet.ripples.json` |
| [Fern Falls](../Tools/compare.html#foam) | 360–479 | `Falls/Samples/foam-motion.json` |
| [Cove at eye level](../Tools/compare.html#waterline) | 334–402 | `Shore/Dive/Eye0/Frame334/Clip69/crossing.ripples.json` |
| [Breaking wave](../Tools/compare.html#face) and sunset | 248–276 and five frames from 459–479 | `Shore/Breakers/Samples/crest.ripples.json` and `sunset.ripples.json` |

The links open reference views and measurement notes. Use the generated PNGs and JSON for the build you just tested. Film indices and fixed camera steps use [different clocks](RayTracing.md).

## Check a screenshot

Use a local PNG, Python and FFmpeg. Pick a rectangle that spans the suspect edge and leaves out the horizon, UI and other strong features. The last four numbers give the left column, top row, width and height in pixels. The origin is the upper left of the PNG. The rectangle must fit inside it and exceed 14 pixels on each axis.

```powershell
python Tools/check_ripples.py Docs/ledge-original.png --region 92 251 368 300
python Tools/check_ripples.py Docs/ledge-revised.png --region 92 251 368 300
```

The command prints JSON and leaves the PNG untouched. In the [original crop](ledge-original.png), `brighter_right` reports 184 rows at column 340. For each column the tool counts how often the pixel 14 places to the right is at least 13 levels brighter. It reports the midpoint of the first span with the largest count. The rows can be disjoint. `darker_right` reverses the test. `brighter_down` and `darker_down` find horizontal edges. A missing edge has count zero and a null position.

For a grid in a bright reflection, select just the water. Inspect [`highlights.axes`](#sunlight-beside-the-launch) together with detail and contrast. A straight wake can also produce a high score. Use matched crops with the same camera, exposure and scale. To find the cause, compare the rock with the surface hidden or vary reflection and refraction independently. Only the calibrated WaterLab tests below have pass limits.

## The straight edge below the near rock

| Original | Revised |
| --- | --- |
| ![A vertical step beneath the boulder in the first frame](ledge-original.png) | ![Water passing over a lower, stepped ledge](ledge-revised.png) |
| ![The exposed face extends to the bottom of the picture](ledge-dry-original.png) | ![Smaller stones and gaps in the sand under the same wave](ledge-dry-revised.png) |

[Open Tidepool Cove at frame 0](../Tools/compare.html#ledge). Drag the divider across the near rock. The dark wall below it came from the shape of the reef. Changing the water alone left the silhouette visible. The [original](ledge-original.png) and [revised](ledge-revised.png) pictures are 1024 × 576 native crops starting at (0, 492) in two WaterLab renders, before the camera starts its descent. The four-second clip follows all 120 frames of the first shot. Choose [Both beds, surface hidden](../Tools/compare.html#ledge/bed) to line up the [earlier boulder](ledge-dry-original.png) and the [revised ledge](ledge-dry-revised.png) at frame 0. The edge in the old water view and the edge of the exposed boulder both run down the left third of the image.

```powershell
./Tools/creek.ps1 Reel -Underwater -SkipBuild -SampleFrames (0..85)
python Tools/check_ripples.py --opening
python Tools/check_ripples.py --descent
```

To catch a vertical wall anywhere under the rock, start at (92, 743) and measure a 368 × 300 patch. At each column, count how many rows become brighter by more than 12 levels when moving 14 pixels to the right. Keep the highest count in each frame. The [test](../Tools/check_ripples.py) allows up to 115 rows in one frame and 82 on average. It also checks contrast at the exposed face, under the ledge and on the sand, and tracks change across the first second.

| First 30 frames | Frame 0 | Mean rows | Most rows | Frames over 115 |
| --- | ---: | ---: | ---: | ---: |
| Original | 184 | 209.43 | 222 | 30 |
| Revised | 52 | 60.73 | 77 | 0 |

All 30 counts decreased. The original strongest edge at frame 0 ran through column 340. This measurement is specific to the framing and daylight exposure. It does not classify real rock shapes in other scenes. See `build/Shore/Dive/Samples/opening.json` for individual frames. The comparison used Windows UE 5.9.0 build 61469031, desktop GPU, D3D12 SM6, 1920 × 1080, Lumen, Nanite scenery and a 384 × 288 grid. The original used revision `8887374` with capture instrumentation. The revised view uses the film from `a37d72f` and includes changes to the rock, lighting, wind, surface shading, underwater crossing and temporal antialiasing. Counts here come from native PNGs in the first shot of each recording. Separate runs can differ by a few rows. [Follow the same shot beneath the crest](../Tools/compare.html#dive).

The descent test keeps measuring the same patch in frames 30–85. The rock face moves out of view, so the ledge check follows the edge and contrast in the shadow. The same limits of 115 rows per frame and 82 rows on average apply. In the older film, all of frames 0–61 exceeded 115. Frame 34 reached 245. In the revised film all 86 frames stayed below the limit. The second interval peaked at 106, also at frame 34. For that interval the average fell from 141.52 to 69.62. Across the two intervals 84 of 86 counts fell. See `descent.json` in the same folder. An independent [check at the underside of the wave](Underwater.md#the-dark-strip-under-the-wave) follows the reflected sand in frames 82–85. [Play the two crossings](../Tools/compare.html#trough).

The revised rock, wave underside, underwater outline and [reflected sand](../Tools/compare.html#reflection) are crops of one recording. The earlier panels isolate different changes. Run `python Tools/gallery.py --check-pairs` to verify the stills, frame counts and seek points. The checker aligns the revised rock with the underside for frames 0–119 and with the outline for frames 30–119. It compares the outline with the reflected sand for frames 120–149. After area filtering the common regions to 96 × 54, the mean absolute luma error must stay at or below one 8-bit level in every frame. The largest differences in the bundled clips were 0.44, 0.67 and 0.34.

## The diagonal below the north point

Follow the sand under the rock on the [far right of the opening shot](../Tools/compare.html#ledge/shelf). A sharp diagonal persisted with shadows, reflections and the underwater pass disabled. With the water hidden, the [WorldNormal view](../Tools/compare.html#ledge/normals) showed a ridge in the bed. Both comparisons use 1024 × 576 native crops starting at (896, 492) in the two renders listed below. Nearby sand hid a strip of the slope behind it. Lowering the relief in the shelter of the headland removed that edge. The rock still casts a shadow.

```powershell
./Tools/creek.ps1 Reel -Underwater -SkipBuild -BedNormals -SampleFrames 0,24
python Tools/check_ripples.py --shelf
```

`-BedNormals` hides the Single Layer Water surface, turns off the underwater view and selects Unreal's WorldNormal visualization. Use it in the desktop editor host for Play, Capture or Reel with selected frames. The images go under `NoSurface/WorldNormal`, separate from the normal lighting controls. On the dive path, look in `build/Shore/Dive/NoView/NoSurface/WorldNormal/Samples`. The appearance suite checks the renderer log as well as the pixels.

For this camera only, start at (1630, 936) in a native 1920 × 1080 frame and measure 201 × 128 pixels. Follow the old ridge at local y = 29 + 0.33x, searching up to 25 rows either side. Count columns where the green channel rises by more than 24 levels over eight rows. Keep the largest count along any one line. Up to 100 columns may have a step. The mean blue value must reach 215 and the green standard deviation must reach 4 to reject ordinary lighting and flat images.

| D3D12 SM6, Windows UE 5.9.0, desktop GPU | Frame 0 | Frame 24 |
| --- | ---: | ---: |
| Before the gentler bank, `73385f4` | 197 | 159 |
| Revised north point, `f7aed11` | 41 | 14 |

The simulation and sand mesh use the same bed. The main rock keeps its solver radius, and six cobbles from the original 390 wet rock instances form the new base. The changed bathymetry can affect later waves, so rerun the swash, crest and foam checks when editing the shelf.

## The rock at different resolutions

Use the same opening, camera and simulation. The script verifies each PNG's native size before measuring the same angular region on a 1920 × 1080 grid. Row counts in this comparison are in 1080p units.

```powershell
foreach ($h in 720,1080,1440,2160) {
    ./Tools/creek.ps1 Reel -Underwater -SkipBuild -SampleFrames ((0..29)+(147..152)) -Height $h
    python Tools/check_ripples.py --opening --height $h
    python Tools/check_dive.py --detail --height $h
}
./Tools/creek.ps1 Reel -Underwater -SkipBuild -SampleFrames ((0..29)+(147..152)) -MobilePreview -Height 720
python Tools/check_ripples.py --opening --mobile --height 720
python Tools/check_dive.py --detail --portable --folder build/Shore/MobilePreview/Dive --height 720
./Tools/creek.ps1 Reel -Underwater -SkipBuild -SampleFrames ((0..29)+(147..152)) -RayTracing
python Tools/check_ripples.py --opening build/Shore/RayTracing/Dive/Samples
python Tools/check_dive.py --detail --folder build/Shore/RayTracing/Dive
```

On the same Windows system as the opening comparison, each row covers 30 frames. Both Lumen modes use the GPU simulation with D3D12 SM6. The Windows mobile preview uses D3D11 ES3.1 and the 96 × 72 CPU grid. Its different lighting and refraction have [their own thresholds](../Tools/check_ripples.py).

| Renderer | Native height | Mean rows | Most rows |
| --- | ---: | ---: | ---: |
| Software Lumen | 720p | 57.93 | 78 |
| Software Lumen | 1080p | 60.90 | 78 |
| Software Lumen | 1440p | 61.93 | 77 |
| Software Lumen | 2160p | 64.17 | 79 |
| Hardware Lumen | 1080p | 59.80 | 75 |
| Mobile preview | 720p | 25.43 | 48 |

## Beside the same rock at water level

[Drag across the waterline](../Tools/compare.html#waterline). The [original](waterline-original.png), [first surface fix](waterline-early.png) and [revised water and reef](waterline-revised.png) are native crops from our own UE renders. Each shows the same 1280 × 720 area starting at (112, 360) of a 1920 × 1080 capture. The intermediate view keeps the original reef so you can separate the change to the water from the change to the near rock.

Every shot opens with motion controls. Some alternate shaders and exposed beds are stills only. **Play** starts a four-second loop at 30 frames/s. Drag the divider during playback, lower the speed, or use **−1** and **+1** to pause and step. **Still** returns to the native PNGs. The player decodes all moving versions of a shot from the same video frame. The compressed clips show motion. We measure the uncompressed engine frames.

In [Tidepool Cove · mobile](../Tools/compare.html#mobile), start with [simplified water](mobile-fallback.png). The ripples move, but the submerged rock still has a straight edge. Compare with [full water](mobile-full.png) or [simplified water with refraction](mobile-bend.png). Switch comparisons during playback or while paused to keep the same frame. All three use the same rocks, camera, solver, light and mobile deferred renderer on Windows. The 1088 × 612 crops start at (604, 110). The still shows frame 211. To regenerate the three stills and synchronized video, record the [mobile motion controls](Portable.md#mobile-water-paths) and run `python Tools/check_mobile_water.py --export` with FFmpeg and FFprobe installed.

[Follow the moving reflection](../Tools/compare.html#channel) behind the rock. The [island test](Portable.md#the-island-reflection) checks for pieces of the far rock that detach in the wave and for speckles across the reflection.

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

## Wind waves behind the breaking crest

[Compare the moving reflection](../Tools/compare.html#crest) in the third shot of Tidepool Cove with breakers. Start at frame 266. The [earlier render](crest-original.png) shows a line of blue diamonds behind the crest. The [new render](crest-revised.png) covers the same 768 × 432 pixels, starting at (1152, 284). The loop covers frames 240–359 at 30 fps.

Turning off wind removed the diamonds but also took away much of the moving reflection. Six straight waves could line up in both the vertical displacement and its slope. The [wind shader](../Plugins/OpenWater/Shaders/OpenWaterWind.ush) keeps the two longest waves and curves each of the four shorter crests independently. It differentiates the curve when calculating the normal. The grid filter uses the shortest local wavelength along each front. The original height bound still applies. The water, offshore transition, tank sides, submerged layers, view below the surface and projected sunlight use the same displacement. The solver, spray, volume and gameplay queries are unchanged.

```powershell
./Tools/creek.ps1 Reel -Scene Shore -Breakers -SkipBuild -SampleFrames (248..276)
python Tools/check_ripples.py --crest
```

The test measures 29 consecutive native 1920 × 1080 frames. It subtracts two Gaussian blurs, with standard deviations of 2.55 and 12.5 pixels, to isolate the size of the visible pattern. For a patch starting at (1365, 440), it compares the same pixels with offsets along both diagonals. The stronger peak measures repetition along either direction. A high score for the weaker peak means a pattern repeats along both diagonals.

| Wind | Mean stronger peak | Mean weaker peak | Mean RMS contrast |
| --- | ---: | ---: | ---: |
| Straight crests | 0.597 | 0.466 | 9.78 |
| Curved short crests | 0.354 | 0.294 | 9.41 |

These are matched Windows UE 5.9.0 renders with D3D12 SM6, software Lumen, Nanite scenery, 200% TSR history, a 384 × 288 resident grid and a high-end desktop GPU. The mean limits are 0.50 and 0.38 and the single-frame limits are 0.64 and 0.53. Contrast must stay within 5–18 levels in each frame and average at least 8. The median absolute change in contrast must reach 0.04. Measurements use the uncompressed frames from the two loops. The original sequence first fails at frame 253. Inspect the motion too. A trial with a shared phase distortion broke up the diamonds but produced curved stripes.

### Cost of the wind change

We profiled the two sets of five water materials and their shared wind shader from `cc2e431` (A) and `e9a2736` (B) in one WaterLab build. Each view ran in order A B B A B A A B. Each run measured 240 frames after 100 warm-up frames. All 24 runs advanced the full 12.167 s requested. The GPU ran the first-order solver at 384 × 288 with 6.25 cm cells on a 24 × 18 m domain.

These are Windows UE 5.9.0 build 61469031 results on a high-end desktop GPU, D3D12 SM6, software Lumen and Nanite scenery. Input and output were 1920 × 1080 with fixed 100% screen percentage and 200% TSR history. Entries give median / p95 in milliseconds, taking the median of each statistic over four launches. The GPU frame includes the rest of the scene. The underwater timer includes all post-processing.

| Cove view and measured pass | A pass | B pass | A GPU frame | B GPU frame |
| --- | ---: | ---: | ---: | ---: |
| Sunset breaker, Single Layer Water | 0.3752 / 0.4101 | 0.3754 / 0.4109 | 4.1676 / 6.0881 | 4.1558 / 6.0909 |
| 65 cm underwater, post-processing | 0.1807 / 0.1859 | 0.1832 / 0.1881 | 4.6524 / 5.6266 | 4.8903 / 5.6596 |
| Daylight, projected sunlight | 0.0690 / 1.2186 | 0.0701 / 0.6021 | 5.2704 / 6.5434 | 5.1964 / 6.6130 |

The median cost of the breaking-wave water pass changed by 0.0002 ms. Underwater post-processing rose by 0.0025 ms and the median GPU frame there rose by 0.238 ms. Solver medians across these views stayed between 0.0435 and 0.0437 ms. Projected sunlight had large spikes in both versions. It took over 0.3 ms in 54 of 960 frames with straight crests and 66 of 960 with curved crests. The lower median of the four p95s hides that increase in frequency. The runs do not establish a consistent whole-frame speedup.

```powershell
./Tools/creek.ps1 Profile -Scene Shore -Breakers -Sunset -Camera 1 -Widths 384 -SkipBuild
./Tools/creek.ps1 Profile -Scene Shore -Underwater -EyeCM -65 -Widths 384 -SkipBuild
./Tools/creek.ps1 Profile -Scene Shore -Caustics -Widths 384 -SkipBuild
```

## The swell outside Driftwood Inlet

```powershell
./Tools/creek.ps1 Reel -Scene Inlet -SampleFrames (0..119) -SkipBuild
python Tools/check_ripples.py --inlet
```

Watch the daylight ocean between the headlands. The camera moves for four seconds. The wind check uses the same two diagonal directions, filters and repetition limits as [the sunset breaker](#wind-waves-behind-the-breaking-crest), starting the 562 × 186 filter window at (994, 157). Keep the horizon, islands and the breaking front out of the measured centre.

Daylight has less contrast than the low sun. The inlet must retain 4–18 levels of RMS contrast per frame, a mean of at least 5 and a median absolute change of at least 0.02 between consecutive frames. The crest keeps its own higher contrast requirements. Missing frames, frozen contrast, repeated diamonds and loss of detail all fail the check.

In 120 native frames from WaterLab `f7aed11` on Windows UE 5.9.0 with D3D12 SM6, software Lumen, Nanite scenery and a high-end desktop GPU, the stronger and weaker diagonal peaks averaged 0.3360 and 0.1842. The highest individual peaks were 0.5527 and 0.3314. Mean RMS contrast was 6.24, with a median change of 0.043.

## Compare the same motion across renderers

The `appearance`, `vulkan`, `rays` and `distribution` [validation suites](Automation.md#regression-suites) compare 366 frames per renderer. They sample the opening and descent at frames 0–85, the [reflection below the wave](Underwater.md#filtering-the-reflected-bottom) at 147–152, the sunset wave at 248–276 and five reflections at 459–479. They also check [Forest Creek](#the-stone-in-forest-creek) at 0–119 and [sunlight under the launch](#resident-gpu-water) at 90–209. Use `python Tools/validate.py --suite all rays` on a Windows DXR machine for all four. Hardware Lumen uses the real-time renderer for these frames. Path-traced stills provide a [separate reference](RayTracing.md).

| UE 5.9.0, Windows, 1080p | Frame 0 rows | Most in 0–29 | Most in 30–85 | Reflection, 147–152 | Crest, stronger / weaker | Later reflection |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| D3D12, software Lumen | 51 | 78 | 104 | 0.322–0.354 | 0.357 / 0.285 | 0.257 |
| Vulkan, software Lumen | 52 | 78 | 104 | 0.322–0.353 | 0.358 / 0.285 | 0.258 |
| D3D12, hardware Lumen | 53 | 75 | 106 | 0.322–0.352 | 0.357 / 0.285 | 0.271 |
| D3D12, staged game | 53 | 77 | 104 | 0.322–0.354 | 0.357 / 0.285 | 0.254 |

These tables use the sample captures from `aef323b`. The [film](#the-straight-edge-below-the-near-rock) was recorded separately on the same shader revision. The reflection column gives the range of [step ratios](Underwater.md#filtering-the-reflected-bottom) under the wave. The two crest scores and the later correlation are means. All paths use the same limits, including the 115-row maximum. Inspect the [moving shadow](../Tools/compare.html#ledge) if a new GPU fails.

| Same run | Creek columns, mean / peak | Highlight score, mean / peak | Highlight detail | Contrast |
| --- | ---: | ---: | ---: | ---: |
| D3D12, software Lumen | 29.52 / 51 | 0.1166 / 0.1897 | 7.70 | 48.02 |
| Vulkan, software Lumen | 29.12 / 51 | 0.1094 / 0.1933 | 7.91 | 48.13 |
| D3D12, hardware Lumen | 21.09 / 47 | 0.1149 / 0.1870 | 7.77 | 48.67 |
| D3D12, staged game | 30.22 / 56 | 0.1164 / 0.1978 | 7.71 | 48.00 |

The creek test counts columns across the submerged stone. The wake test measures the alignment of reflected sunlight. Every frame stayed below 85 columns and a direction score of 0.24 in the respective views. Detail and contrast are means over 120 frames. These runs used the revised short waves on a high-end desktop GPU, SM6, a 192 × 144 grid in the creek and 384 × 288 in the cove and under the launch. The Vulkan run still produced the [shutdown warnings](Rendering.md#diagnostics-on-ue-590-desktop-gpu).

To repeat just the Vulkan or hardware Lumen captures in an existing build, use `-Vulkan` or `-RayTracing` in place of `-Packaged` in the commands below, add `-SkipBuild` and substitute the matching `Vulkan` or `RayTracing` directory in the checker commands.

## Check the Windows build

Run `python Tools/validate.py --suite distribution` to build, stage and check the Windows game. To test a game already staged by `./Tools/standalone.ps1`, run these commands at the repository root. The frames go in a separate `Packaged` folder. Each capture requires a fresh sequence and checks the game's log for the rendering and simulation settings.

```powershell
python Tools/check_render.py --packaged
./Tools/creek.ps1 Reel -Underwater -Packaged -SampleFrames ((0..85)+(147..152))
python Tools/check_ripples.py --opening build/Shore/Packaged/Dive/Samples
python Tools/check_ripples.py --descent build/Shore/Packaged/Dive/Samples
python Tools/check_dive.py --detail --folder build/Shore/Packaged/Dive
./Tools/creek.ps1 Reel -Scene Shore -Breakers -Packaged -SampleFrames ((248..276)+@(459,464,469,474,479))
python Tools/check_ripples.py --crest build/Shore/Packaged/Breakers/Samples
python Tools/check_ripples.py --sunset build/Shore/Packaged/Breakers/Samples
./Tools/creek.ps1 Reel -Scene Creek -Packaged -SampleFrames (0..119)
python Tools/check_ripples.py --creek build/Creek/Packaged/Samples
./Tools/creek.ps1 Capture -Scene Survey -Frame 90 -ClipFrames 120 -Packaged
python Tools/check_ripples.py --glare build/Survey/Packaged/Frame90/Clip120
```

The daylight check uses the existing staged stills for the creek reflection, submerged sand in the cove and [highlights beside the launch](#resident-gpu-water). Look for `build/cooked-appearance.json`. Use `Capture` with `-ClipFrames` to follow a fixed camera through a cut in the scripted film. Omit `-ClipFrames` for one frame. Only the staged Windows D3D12 game supports `-Packaged` here.

In the Win64 Development game the opening frame measured 56 aligned rows. The first 30 frames averaged 61.40 and reached 82. The next 56 averaged 69.80 and reached 99. The sunset crest averaged 9.48 levels of RMS contrast. Correlation across the five later views averaged 0.267 and peaked at 0.395. The same limits apply in the editor and game.

## Watch a wave pass the lens

```powershell
./Tools/creek.ps1 Capture -Scene Shore -Underwater -Frame 334 -ClipFrames 69 -SkipBuild
python Tools/check_ripples.py --crossing
```

The [motion check](../Tools/check_ripples.py) inspects the same three patches as the still at frame 343. It follows the wave from frames 334 to 402, including the moments when the camera crosses the surface. Check the native images and `crossing.ripples.json` under `build/Shore/Dive/Eye0/Frame334/Clip69`.

| Same 69 frames, 1920 × 1080 | Mean peak correlation | Worst frame | Mean RMS contrast | Frames above 0.38 |
| --- | ---: | --- | ---: | ---: |
| Original water and reef | 0.267 | 0.449 at 343 | 3.055 | 3 |
| Revised water and reef | 0.174 | 0.316 at 334 | 2.710 | 0 |

We rendered two 120-frame clips starting at 283, then measured the same interval in both. The original used revision `8887374` with capture instrumentation and the sample's Enhanced Input class settings. The revision with curved wind crests used `e9a2736`. Both runs used the 384 × 288 resident grid, D3D12 SM6, Lumen, a Windows test system and UE 5.9.0 build 61469031. We changed rendering, scenery and antialiasing between builds. The later table isolates some of those effects. Small differences between runs are expected. With the later [short-wave directions](#resident-gpu-water), the 69-frame command above measured 0.172 mean correlation, a peak of 0.314 at frame 334 and 2.774 levels of contrast.

Repetition fell in 64 of the 69 frames. Reject a series if any peak exceeds 0.38, the mean exceeds 0.23, or mean contrast falls below 2.3 levels. Per-frame contrast can vary from 1.2 to 7 as water crosses the camera. Median frame-to-frame change in contrast must be at least 0.025 levels. Repeating the same still cannot pass.

## Look through the water at the east ledge

```powershell
./Tools/creek.ps1 Capture -Scene Shore -Camera 3 -Frame 343 -HideBreakers -SkipBuild
python Tools/check_ripples.py --ledge
```

A straight dark patch can come from the bed even when the surface itself is continuous. With the camera held still, hiding the water showed a broad slab on the right. Shortening its sides, turning its face and leaving room between the smaller stones lets light reach the sand. The simulation still uses the original radius and height of the reef. The visible rocks approximate the bed.

In a 1920 × 1080 frame, take the median brightness of the sunlit floor at (342, 840), 452 × 226 pixels. In the 920 × 226 patch at (850, 840) a pixel is clear down to 17/105 (about 16%) below the reference and dark four levels below that. Interpolate in between. The cutoff scales because brighter light raises the sand and its shadow together. On Windows with UE 5.9.0 build 61469031, D3D12 SM6, desktop GPU, Lumen and Nanite, the dark fraction fell from 0.639 to 0.332 with earlier fixed cutoffs of 17 and 21 levels. Both 384 × 288 runs reported 180 parcels with 3.514 litres in flight.

The test requires a fraction between 0.18 and 0.49, variation in the darker area and a visible rock face at (1270, 534). Removing the main rock alone put coverage at 0.273 but failed the face check. This threshold is specific to the daylight shot. Keep shadows enabled.

## Sunlight beside the launch

### Resident GPU water

[Drag across the sunlight](../Tools/compare.html#sun) just below the hull in Survey Launch. Play the clip to watch the wake cross the bright patch. The earlier ripples passed the still check at frame 90 but the highlights lined up in 48 of the next 119 frames. The [motion test](../Tools/check_ripples.py) follows all four seconds at 30 fps.

```powershell
./Tools/creek.ps1 Capture -Scene Survey -Frame 90 -ClipFrames 120 -SkipBuild
python Tools/check_ripples.py --glare
./Tools/creek.ps1 Capture -Scene Survey -Frame 90 -ClipFrames 120 -Vulkan -SkipBuild
python Tools/check_ripples.py --glare build/Survey/Vulkan/Frame90/Clip120
```

The patch uses the same direction score as the CPU test below. Lower scores mean less alignment along pairs of perpendicular axes. The controls keep the wake, projection and camera fixed. **First 48-wave model** uses the earliest directions with the current projection. **Earlier ripples** uses the shader from `8d2420a`. Columns for detail and contrast are means over 120 frames at native 1920 × 1080 with Lumen, Windows UE 5.9.0, desktop GPU.

| Directions | Mean score | Peak score | Frames above 0.24 | Detail | Contrast |
| --- | ---: | ---: | ---: | ---: | ---: |
| First 48-wave model, D3D12 SM6 | 0.2093 | 0.3456 | 26 | 7.36 | 49.59 |
| Earlier ripples, D3D12 SM6 | 0.2326 | 0.3227 | 48 | 7.42 | 49.81 |
| Revised, D3D12 SM6 | 0.1158 | 0.1859 | 0 | 7.67 | 48.26 |
| Revised, Vulkan SM6 | 0.1094 | 0.1920 | 0 | 7.87 | 48.37 |

The shader still uses eight directions in each of six bands. Within a band it advances by 5π/8, visiting each sector once. Between bands it rotates by the golden angle, about 137.5°. Each direction varies by at most 0.109 radians. Increasing the slope amplitudes by 8% kept contrast in the reflected sky at the waterline without extra waves or texture reads. The tests require a mean direction score at most 0.17, detail between 6 and 18, and contrast between 24 and 68. Motion must stay between 2 and 36 levels per frame. Once the wake clears, frames 166–195 also have to pass the CPU motion limit of 20.

The [daylight check](../Tools/check_render.py) still tests camera 0 at frame 90 with wind, hull pressure and spray disabled individually as well as the unmodified shot. Inspect `highlights` in `build/Survey/appearance.json` or `build/Survey/Vulkan/appearance.json`. The rows below compare earlier development stages. Both the projection and temporal antialiasing changed over that period.

| Windows UE 5.9.0, desktop GPU, 1080p | Direction score | Luminance contrast |
| --- | ---: | ---: |
| Original surface with TAA, D3D12 SM6 | 0.2531 | 34.32 |
| First ripple revision with TSR, D3D12 SM6 | 0.3268 | 50.55 |
| Before the motion test, D3D12 SM6 | 0.2263 | 51.85 |
| Before the motion test, Vulkan SM6 | 0.2165 | 51.94 |
| Before the motion test, Win64 Development game, D3D12 SM6 | 0.2148 | 51.80 |
| Revised, D3D12 SM6 | 0.0789 | 53.61 |
| Revised, Vulkan SM6 | 0.0812 | 53.68 |
| Revised, Win64 Development game, D3D12 SM6 | 0.0711 | 53.54 |

The first two versions failed the 0.24 limit. On the version just before the motion test, the highest score among all eight editor views was 0.2282, with hull pressure disabled on Vulkan. With the revised directions the highest score in those eight views was 0.1092, with hull pressure disabled on D3D12. These 384 × 288 simulations used Lumen.

### CPU water

[Play the matched clips](../Tools/compare.html#glare). Look below the hull at frame 90. Drag the divider across the glare. At 184 the boat has turned away and the wake has cleared the brightest water. The [old](glare-original.png) and [new](glare-revised.png) crops start at (316, 390) in native 1920 × 1080 renders. Each shows 832 × 468 pixels from Survey Launch, camera 0, frames 90–209 at 30 fps.

Turning off hull pressure left the grid in the highlights. Turning off sunlight on the bed did too. Several short waves in the [portable normals](../Tools/PortableRipples.hlsl) were travelling in nearly the same directions. The revised expression groups the same twelve waves into three bands. Each band covers four directions about 45° apart, turns relative to its neighbors and bends the crests independently. The 32 s loop, simulation and grid resolution are unchanged.

```powershell
./Tools/creek.ps1 Capture -Scene Survey -MobilePreview -SkipBuild -Frame 166 -ClipFrames 30
python Tools/check_portable.py --mobile --glare
./Tools/creek.ps1 Capture -Scene Survey -Portable -SkipBuild -Frame 166 -ClipFrames 30
python Tools/check_portable.py --glare
```

The [test](../Tools/check_portable.py) follows one second as the boat clears the sun. It also checks frame 90 with and without pressure in the coastal suite. The crop is 264 × 202 pixels at (590, 625). It was at (590, 570) for every glint table on this page, where wake foam now covers the glints. A Gaussian filter with σ = 1.7 pixels suppresses pixel shimmer for measurement only. For each pixel, form the pair (Ixx − Iyy, 2 Ixy) from second differences of luminance. Treat this as a complex number and square it. Ridges at right angles now reinforce one another, even on a diagonal. Divide the magnitude of the weighted sum by the sum of the weighted magnitudes. The weights taper to zero at the crop edges. The resulting score approaches one for a grid or a single strong direction.

| CPU grid, frames 166–195 | Mean score, old → new | Worst frame, old → new | Mean contrast, old → new |
| --- | ---: | ---: | ---: |
| Windows D3D11 ES3.1 | 0.326 → 0.075 | 0.372 → 0.121 | 38.29 → 37.53 |
| Windows D3D12 SM6 | 0.283 → 0.106 | 0.356 → 0.151 | 51.25 → 50.94 |

WaterLab used UE 5.9.0, desktop GPU, the 96 × 72 CPU grid and revisions `62c2263` and `f854be0`. Contrast is the standard deviation of the filtered 8-bit luminance. The mean score must stay at or below 0.17 and each frame at or below 0.24. Separate limits on contrast, curvature and frame-to-frame change reject blur, a frozen highlight or added noise. Find the per-frame values in `build/Survey/<mode>/Frame166/Clip30/glare.json`. This is a test for this camera. Long parallel crests can be physically appropriate in a different shot.

## Foam on a steep wave

[Open Tidepool Cove at frame 250](../Tools/compare.html#face). Drag the divider across the green face under the white crest. Watch the shot at normal speed, then choose [Both path traced](../Tools/compare.html#face/traced) to examine the same instant with 96 samples per pixel. Each side is a 1024 × 576 crop starting at (896, 504) in a 1920 × 1080 frame. The four-second clip uses standard Lumen, frames 240–359 at 30 fps.

The solver was carrying foam over the crest. The stripes came from how the material mapped fine bubbles onto the water. In a steep front, a change in surface height could cancel the change in a horizontal coordinate. This stretched a patch of bubbles into a stripe. Stopping local drift still left the stripes. Removing the height term alone moved the problem to other frames.

The [material](../Tools/Foam.hlsl) now uses the slope of the simulated surface and the wind waves, before adding the finer ripples. As the front steepens, it fades out the height offset and samples upstream along the current. Each of two overlapping patterns moves at the local drift rate when it is most visible. Its travel eases off as it fades. This limits the time traced upstream to less than 0.32 s, even where the velocity changes sharply. In gentler water the two patterns keep their original motion, with a bound on the elevation offset. The change leaves the simulation and transported density alone. It adds no texture lookups to the foam code and keeps the same number of noise samples per phase.

```powershell
./Tools/creek.ps1 Reel -Scene Shore -Breakers -SkipBuild -SampleFrames (248..276)
python Tools/check_ripples.py --crest
./Tools/creek.ps1 Reel -Scene Falls -SkipBuild -SampleFrames (360..479)
python Tools/check_falls.py --foam-motion build/Falls/Samples
```

The [wave test](../Tools/check_ripples.py) follows a sloping strip in all 22 frames from 248 to 269, including the time between the two steepest fronts. It takes the difference between Gaussian filters at 1.35 and 7 pixels and compares those details with copies shifted eight pixels down or across. Offsets of up to eight pixels along the other axis catch slanted streaks. We use the larger positive normalized correlation in each frame. A stripe repeats along its length, so lower is better. To check that bubbles still move together, the test also searches for matching details within 18 pixels in the preceding frame. Here a near-zero score can mean flicker and a perfect score can mean a frozen image.

| Matched D3D12 renders | Earlier material | Revised material |
| --- | ---: | ---: |
| Mean stripe correlation, 22 frames | 0.285 | 0.079 |
| Peak stripe correlation | 0.810 | 0.151 |
| Mean detail contrast, RMS levels | 6.12 | 5.70 |
| Mean match to previous frame | 0.206 | 0.533 |
| Standard Lumen, frame 250 | [0.810](face-original.png) | [0.083](face-revised.png) |
| Path tracer, frame 250 | [0.748](face-path-original.png) | [0.066](face-path-revised.png) |

Only the water material changed between the two sets of images (`85be3ce` and `fb6eb51`). We rendered them on Windows UE 5.9.0 with a high-end desktop GPU, D3D12 SM6, Nanite scenery and a 384 × 288 resident grid. The last two rows measure stripe correlation. The [gallery check](../Tools/gallery.py) verifies the order of the stills in both pairs. The [ray tracing suite](RayTracing.md) separately measures the face in frame 248 with standard Lumen, hardware Lumen and the path tracer.

The limit is 0.25 in any frame and 0.16 on average. Real-time detail contrast must stay between 3.5 and 14 levels and average at least 5.5. The brighter path-traced still must stay between 7 and 24. The average match between successive frames must be above 0.27 and below 0.90. A version that used three-dimensional noise reached 0.105 for stripe correlation but only 0.223 for tracking. A separate version that always traced upstream lost detail in the waterfall pool. On [the full 120-frame pool shot](#straight-cuts-through-foam) the revised material kept the median number of sharp points near the original (133 versus 136.5) and reduced the worst aligned count from 91 to 70.

### GPU cost of the foam correction

The first correction read the fully detailed refraction slope. It passed the visual checks, but the median Single Layer Water time rose by 4.7% to 6.1% across three views. The final material uses the slope before the short ripples. The [surface normal](../Tools/WaterNormal.hlsl) exposes its squared length as a scalar. The foam can now use the broader wave shape without depending on 48 ripple components. The normal and the refracted ray retain the full detail.

These are matched Windows UE 5.9.0 build 61469031 launches on a high-end desktop GPU, D3D12 SM6, software Lumen, Nanite scenery and the first-order GPU solver. Input and output were 1920 × 1080, TSR history 200%. Each launch warmed up for 100 frames and measured 240. We alternated materials in the order ABBA BAAB, with A from `85be3ce` and B from `fb6eb51`. Entries give medians of the per-launch median / p95, in milliseconds. Only the water material changed between A and B.

| Scene, camera and grid | A water | B water | A GPU frame | B GPU frame |
| --- | ---: | ---: | ---: | ---: |
| Sunset breaker, 1, 384 × 288 | 0.3800 / 0.5545 | 0.3843 / 0.6082 | 3.4153 / 4.0981 | 3.4240 / 4.1689 |
| Fern Falls, 3, 288 × 216 | 0.3590 / 0.5676 | 0.3636 / 0.5784 | 4.3496 / 5.2817 | 4.3742 / 5.3171 |
| Survey Launch, 0, 384 × 288 | 0.5528 / 0.8280 | 0.5582 / 0.8086 | 3.6220 / 4.1311 | 3.6338 / 4.1549 |

The water pass added 0.004–0.006 ms at the median. Its p95 was less stable. On the breaker it rose by 0.054 ms. On the first eight Falls launches, the p95 went from 0.4294 to 0.5805 ms, with individual control runs ranging from 0.426 to 0.711 ms. We repeated that sequence twice more at Falls. The table includes all 24 Falls launches and eight for each other view. For every launch the solver completed the scheduled 12.167 s. These are local measurements, with no corresponding timings on mobile or console hardware.

```powershell
./Tools/creek.ps1 Profile -Scene Shore -Breakers -Sunset -Camera 1 -Widths 384 -SkipBuild
./Tools/creek.ps1 Profile -Scene Falls -Camera 3 -Widths 288 -SkipBuild
./Tools/creek.ps1 Profile -Scene Survey -Widths 384 -SkipBuild
```

## Straight cuts through foam

Choose **Fern Falls · foam** in the [offline comparison](../Tools/compare.html#foam). Look at the right edge and the middle of the foam raft. The [original](foam-original.png), [first correction](foam-early.png) and [detailed surface](foam-revised.png) show the same 640 × 360 pixels at (1272, 654) of frame 421. We changed only the pool surface material between shots. These are native crops of our own UE 5.9 renders.

The cuts persisted when we turned off the local drift of the foam texture. [Value noise](../Tools/ValueNoise.hlsl) interpolates four random values at the corners of a square. Adjacent squares must agree at their two shared corners. Reordering a calculation like `(b+1)*scale` into `b*scale+scale` can introduce a rounding difference. The hash amplifies a tiny difference into a jump in brightness. Marking just the two scaled corner coordinates `precise` restored continuity in this view. A separate integer hash also removed the discontinuities but moved the larger patches.

The [foam shader](../Tools/Foam.hlsl) now distorts fine bubbles separately from the larger folds. It filters the fine pattern using the pixel footprint and skips the closest detail beyond 8.5 mm per pixel. The history texture, drift velocity, grid spacing and simulation time are unchanged. The same corner calculation feeds the portable surface, falling sheet, breaker spray, wet sand and tank windows.

```powershell
./Tools/creek.ps1 Reel -Scene Falls -SkipBuild -SampleFrames 366,400,421
python Tools/check_falls.py --foam build/Falls/Samples
```

[The test](../Tools/check_falls.py) examines a 696 × 416 patch at (1208, 643) of each 1080p frame. It looks for points that differ by over 16 luminance levels from the mean of their four neighbors. A point counts if eight more sharp points with residuals over 9 line up with it across at least 56 pixels, allowing one pixel of displacement. The mean count must be at most 12, every count at most 30 and luminance standard deviation between 30 and 64. Fern fronds crossing the patch are masked, because their edges are straight. The contrast check rejects a uniform surface.

An earlier version asked for only four more points. Dense froth met that by chance, and the original 640 × 360 crop below scored 65 against a limit of 80. It now scores 39 and fails. The counts in this table and the two paragraphs after it use the earlier rule.

| Frame | Original count | First correction | Revised count | Original / revised contrast |
| ---: | ---: | ---: | ---: | ---: |
| 366 | 66 | 0 | 4 | 49.64 / 46.80 |
| 400 | 150 | 0 | 0 | 46.81 / 42.20 |
| 421 | 62 | 0 | 3 | 52.02 / 45.93 |

The [foam comparison](../Tools/compare.html#foam) plays reel frames 360 through 479. Its control uses the pool material from revision `807359f` in an isolated copy of the same WaterLab build. Over these 120 frames the mean count fell from 43.33 to 6.64. A total of 29 frames exceeded 80 aligned points in the control and none did in the revision. The camera passes a fern at the beginning, and the dense raft leaves the sample area towards the end. Contrast fell below 30 in both clips during the shot. The original three-frame test above uses times when the raft is visible.

Run the full four seconds with the appearance suite or check this shot on its own.

```powershell
./Tools/creek.ps1 Reel -Scene Falls -SkipBuild -SampleFrames (360..479)
python Tools/check_falls.py --foam-motion build/Falls/Samples
```

This includes the three close views above. Across the shot, the mean, 95th percentile and maximum counts must stay at or below 6, 25 and 60. With [entrained bubbles](Foam.md) we measured 1.30, 12 and 26. Under the earlier rule the original gave 43.33, 143 and 201 and the revision 6.64, 42 and 74. Frame 384 had the highest original count. These Windows captures used a 288 × 216 resident grid, D3D12 SM6, Lumen, a high-end desktop GPU and UE 5.9.0 build 61469031.

The moving shot must keep mean contrast between 26 and 52, median sharp points at or above 60 before the alignment test, and a mean absolute change over 0.25 luminance levels between each pair of crops. In the revised sequence these measured 33.04, 139 and a minimum of 6.33. Blurring the three close views with a one-pixel Gaussian left contrast above 40 but eliminated all sharp points. Small bubbles can line up by chance. Inspect motion and the original pixels before judging a failure. The test cannot establish photorealism.

### Cost of close foam

We interleaved three launches of each of four surface variants with the same spray and the 288 × 216 solver. Each launch measured 240 frames after 100 warm-up frames. Windows UE 5.9.0 build 61469031, D3D12 SM6, desktop GPU, software Lumen, Nanite scenery, 1920 × 1080 at 100% input and 200% TSR history. Use `./Tools/creek.ps1 Profile -Scene Falls -Camera 3 -Widths 288 -Runs 3 -SkipBuild` to profile this view. The other five materials still used the earlier noise during this comparison.

| Surface | Single Layer Water median / p95 ms | Solver median / p95 ms | GPU frame median / p95 ms |
| --- | ---: | ---: | ---: |
| Original | 0.3148 / 0.5842 | 0.0342 / 0.0368 | 4.4684 / 5.7785 |
| Revised, one extra detail band | 0.3340 / 0.5504 | 0.0341 / 0.0362 | 4.6342 / 5.9105 |
| Two extra detail bands | 0.3387 / 0.6853 | 0.0341 / 0.0352 | 4.5089 / 5.7880 |
| One extra band plus earlier distance cutoffs | 0.3409 / 0.6090 | 0.0340 / 0.0357 | 4.4298 / 5.7030 |

Each number is the median of the corresponding per-launch statistic. One original run reached 9.90 ms per frame at the median, while the other two were close to 4.46 ms. The revised water pass added 0.0192 ms at the median in this comparison. Whole-frame differences include other GPU activity.

## Compare changes across all five scenes

After the [appearance suite](Automation.md#regression-suites) passes, save its five daylight frames and the waterline cameras at frames 0 and 343 in a new directory. Rerun the suite with the next build, then save a second snapshot with the first as a reference.

```powershell
python Tools/validate.py --suite appearance
python Tools/compare_runs.py build/review/first
# Change the renderer and rerun the same suite before taking the next snapshot.
python Tools/validate.py --suite appearance
python Tools/compare_runs.py build/review/second --before build/review/first
```

Open `build/review/second/index.html#opening`. Select a camera, press **Detail** for a closer look and drag to compare. The labels link to native PNGs. Use `#eye343`, `#creek`, `#shore`, `#inlet`, `#falls` or `#survey` to link to another shot. The opening appears when both snapshots contain it. Keep the two folders together.

The [snapshot tool](../Tools/compare_runs.py) checks the native dimensions and refuses to replace a saved directory. Each snapshot includes `inputs.json` with relative source paths, SHA-256 file hashes and whatever view, grid and graphics backend the associated launch logs recorded. The tool verifies saved hashes before making a comparison. Older snapshots without a manifest get dimension checks only. A matching hash establishes that the saved file is unchanged. Check the logs separately to confirm that both captures used the intended camera, settings and simulation time.

## Compare a camera across renderers

To tell whether a feature follows the camera, the renderer or the water surface, save the same shot from several paths. Start with a successful `appearance` run. Add only the other suites you ran from the same build. For example, after `python Tools/validate.py --suite all rays`, run

```powershell
python Tools/compare_runs.py build/review/renderers --renderers vulkan rays distribution mobile
```

Open `build/review/renderers/index.html#opening`. Drag the divider across the rock in the left third of the image, select **Detail** and change the comparison on the right. The reference uses D3D12 SM6 and software Lumen. All the PNGs are native 1920 × 1080 captures. The command checks dimensions before writing a new directory. It saves each source path and SHA-256 hash in `inputs.json`. Keep that file and the session logs to check the settings and capture times. An older file at the same path can still be a valid PNG.

| Address | Film or capture frame | What to inspect |
| --- | ---: | --- |
| `#opening` | 0 | Submerged rock and its shadow |
| `#entry` | 82 | Silhouette at the waterline |
| `#reflection` | 150 | [Light reflected from the bed](Underwater.md#filtering-the-reflected-bottom) |
| `#crest` | 248 | Foam under the breaking crest |
| `#sunset` | 469 | Glints near the wet edge |
| `#creek` | 30 | Top of the submerged stone |
| `#wake` | 90 | Reflected sun beside the launch |

The `vulkan`, `rays` and `distribution` options add Windows Vulkan SM6, D3D12 hardware Lumen and the staged Windows game to all seven views. The `rays` option also adds path-traced stills at the opening and the crest. The `mobile` option adds the 96 × 72 CPU grid with D3D12 and five Windows ES3.1 previews for the three dive views. They share the camera with the 384 × 288 grid. Differences in surface height can shift the moment the lens enters the water. These previews cannot establish how a phone will perform.

## What was happening

We reproduced a diagonal quilt across the reflection with wind displacement disabled and again with the underwater post-process disabled. Disabling reflections hid the pattern. Keeping reflections and removing just the old fine ripple slopes also removed it. The coarse solver was identical in these controls. A few regular waves with a common phase distortion remained conspicuous when the camera filtered the other frequencies. The submerged rock also remained perfectly sharp because the material had no refraction input.

## Surface treatment

- The [shared slope calculation](../Plugins/OpenWater/Shaders/OpenWaterRipples.ush) distributes 48 gravity-capillary waves across six octaves. Each octave uses eight slightly jittered directions, one per 22.5° sector modulo 180°. The sectors rotate between octaves. Each wave has a curved phase. The highlight direction and the pixel filter account for the derivative of that curve. The angular frequency obeys ω² = 9.81 k + 0.000073 k³, with wave number k in radians per metre. A separate pair of windows carries fine eddies with the local current.
- Each wave is filtered using the pixel extent in its direction. Variance removed from the normals increases the material roughness. This is an approximation inspired by [Bruneton, Neyret and Holzschuch on ocean lighting](https://onlinelibrary.wiley.com/doi/full/10.1111/j.1467-8659.2009.01618.x). A steep view can preserve short waves along the image plane while filtering similar waves running into the distance.
- The [surface](../Tools/WaterNormal.hlsl), [offshore continuation](../Tools/OffshoreNormal.hlsl), [underwater crossings](../Tools/Underwater.hlsl) and [projected sunlight](../Plugins/OpenWater/Shaders/OpenWaterLight.usf) use the same spectrum with different footprints. A [smaller expression](../Tools/PortableWater.hlsl) uses 12 waves and the CPU mesh.
- [Projected refraction](../Tools/Refraction.hlsl) uses the simulated water depth. For perspective views, it estimates where light transmitted through a level surface and through the wavy surface would hit a horizontal bed. Both use a refractive index of 1.333. The single screen sample retains part of the baseline displacement and emphasizes the variation around it. [The material](../Tools/WaterInterface.hlsl) uses the first three octaves, moving eddies and 19% of the finer slopes to bend the image. Reflections keep the full spectrum.
- At shallow viewing angles a tiny change of normal can switch a reflection between bright sky and a dark bank. Within about 7.5° of horizontal, the real-time shader gradually reduces the tilt of the reflected normal and adds roughness. The solver, geometry and [path-traced normals](RayTracing.md) stay unchanged.
- `RippleRefraction` defaults to 0.069. Set it to zero in a material instance to disable the offset. The screen-space shift fades in shallow water and compresses near each screen edge. Behind rocks and near the limits of the image, the actual refracted point may be missing. Orthographic views omit the projected offset. The portable material keeps [pixel normal offset](https://dev.epicgames.com/documentation/en-us/unreal-engine/refraction-using-pixel-normal-offset-in-unreal-engine).
- [Damp sand](../Tools/WetSand.hlsl) integrates a small neighborhood of the wetness history. Water only fractions of a centimetre deep leaves a partial mark. These changes do not feed back into the conserved state.

WaterLab uses [Temporal Super Resolution](https://dev.epicgames.com/documentation/unreal-engine/temporal-super-resolution-in-unreal-engine) on desktop. The surface materials flag pixel animation so Unreal can treat highlights that move independently of geometry. The [sample host](../Config/DefaultEngine.ini) enables Single Layer Water reflection denoising, the depth prepass and filtered virtual shadow maps. Rebuilding the shader permutations can take time after changing the settings. The plugin leaves the renderer configuration of other projects alone.

### Check the shadow separately

To reproduce the sample's real-time desktop settings, compare the following values with the `WaterLab:` lines in a fresh capture log. The [render checks](../Tools/render_checks.ps1) require all four for the resident real-time comparison. The depth prepass and virtual shadow map settings go together in this host. Compiling support for the filter and turning it on at runtime are separate steps. A different project may have a different renderer or budget.

```ini
r.Water.SingleLayer.DepthPrepass=1
r.Water.SingleLayer.ShadersSupportVSMFiltering=1
r.Water.SingleLayer.VSMFiltering=1
r.Water.SingleLayer.Reflection.Denoising=1
```

These flags confirm the requested rendering path. A geometric edge still casts a shadow. To isolate that case, change the obstacle while keeping the lens, wave, sunlight and time fixed. Check the exposed face as well as the submerged shadow, as in the [east ledge test](#look-through-the-water-at-the-east-ledge).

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
| Projected refraction and grazing reflections | 0.215 | 2.371 |
| Resolution-corrected projection | 0.219 | 2.370 |
| Shallow refraction and revised short waves | 0.203 | 2.007 |
| Acceptance range | ≤ 0.38 | 1.95–6.00 |

Two more tests use the same fixed camera and frame. All coordinates are pixels from the upper left at 1920 × 1080.

- In a 336 × 76 area at (1496, 526), compare each reflection pixel with its four direct neighbors. The standard deviation of this difference fell from 6.83 to 2.15 levels. Reject residuals outside 1.2–4.2, contrast below 8.5 or average brightness below 55. Disabling reflections gave a deceptively low residual of 0.76 and a mean of 33.
- In a 544 × 92 area at (835, 982), apply a 1.65 px Gaussian filter and compare luminance changes across five pixels vertically and horizontally. Excessive downward refraction stretched the sand into vertical streaks. The ratio of vertical to horizontal variation fell to 0.557 in one rejected trial. The current material gave 0.934. Require 0.80–1.65 and a luminance standard deviation of 2.4–5.5.

The left edge of the image also showed a nearly straight wall below the water. Moving the nearest rock alone moved that edge. The [sample reef](../Source/WaterLab/WaterLabShore.cpp) now uses a less stretched profile with smaller sloping stones at its base. The crest height parameter, flow obstacles and rise of the solver bed stay fixed. [Reef materials](../Tools/build_materials.py) add world-scale rock grain and reduce specular reflection under the water. The stones are visual details, so small ones do not block flow.

These are local measurements of repetition and retained contrast. They cannot determine whether a moving scene looks realistic. The [appearance suite](Automation.md#regression-suites) also checks the response to reflections, sunlight, optical changes and pressure or wave impulses. Keep corresponding shots and GPU profiles together.

The [creek check](../Tools/check_render.py) counts isolated peaks in a 390 × 218 reflection patch at (770, 652). A sample more than 20 levels above or below the mean of its four nearest neighbors counts as a peak. The fraction dropped from 4.49% to 0.60% and the luminance standard deviation went from 28.3 to 24.6. The check rejects more than 2.5% isolated peaks or a standard deviation below 15. This also catches a loss of contrast from indiscriminate smoothing.

## The stone in Forest Creek

[Watch the top of the submerged stone](../Tools/compare.html#stone), slightly to the right of center. In the earlier version the top was cut straight across. Choose **Refraction fix alone** to keep the revised shader on both sides and compare the [stone placement](#inspect-the-bed-at-the-same-instant). Choose [Both beds, surface hidden](../Tools/compare.html#stone/bed) to see the two exposed rocks. All stills show frame 30 in a 768 × 432 crop starting at (524, 378). The clip covers frames 0–119 at 30 fps.

Turning reflections off preserved the cut. Suppressing the shift from the flat water surface revealed the outline, while removing all refraction also took away the motion of the bed.

[The shader](../Tools/WaterProjection.hlsl) estimates where a refracted ray reaches a horizontal bed. Actual geometry can interrupt that ray. A long offset at a shallow angle can miss a stone entirely, then catch it on many neighboring pixels at once. For a grazing view through a thin layer, shift weight from the flat ray to the difference between the wave and flat rays. The ripples keep moving, without dragging the whole bed over the stone. The solver, simulation resolution and number of scene texture reads stay the same. The same projection is used by [submerged layers](Transmission.md). [Single Layer Water](https://dev.epicgames.com/documentation/en-us/unreal-engine/single-layer-water-shading-model-in-unreal-engine) relies on screen-space color. An object hidden by another object or outside the frame can still be missing.

This is a screen-space approximation. Write `c` for the cosine of the incidence angle and `d` for the water depth divided by the view-space distance along the optical axis, both lengths in centimetres. The flat fraction is `smoothstep(0.04, 0.16, c² + 2d²)`. A close view through deep water keeps the original offset. A look straight down also keeps it. A surface that only distorts the ripples already has zero flat weight, so the mobile pass needs no new calculation.

```powershell
./Tools/creek.ps1 Compare -Scene Creek -SkipBuild
./Tools/creek.ps1 Effects -Scene Creek -SkipBuild
python Tools/check_render.py --scene Creek
./Tools/creek.ps1 Reel -Scene Creek -SkipBuild -SampleFrames (0..119)
python Tools/check_ripples.py --creek
```

The moving check reads a 128 × 64 patch starting at (914, 573) in the native 1920 × 1080 frames. The blue channel loses its lead over red as water gives way to stone. For each row, count columns where this difference drops by at least 14 over the next four rows. Keep the largest count. The check allows up to 85 columns per frame and a mean of 72 over four seconds. It also checks color, contrast and change between consecutive frames. See `build/Creek/Samples/stone.json`.

Hiding the surface showed that the rock itself also had a level top. In the [creek and waterfall scenes](../Source/WaterLab/WaterLabCreek.cpp) each loose stone now rests against the local bed slope, measured across its diameter. Its vertical scale is bounded by its width and its center can rise at most 35% of its half-height above the gravel. The larger islands that obstruct the simulated flow keep their original heights and footprints. WaterLab reported 369 wet Nanite instances and 49,527.3247 litres at 2.9333 seconds in both desktop captures.

These are four runs of the first 120 frames on Windows, UE 5.9.0 build 61469031, D3D12 SM6, desktop GPU, software Lumen, Nanite scenery and the 192 × 144 resident solver. The camera and random seed match. The table isolates the shallow refraction change and the loose stones before the later [rotation of short waves](#resident-gpu-water). Lighting can vary slightly from run to run.

| Refraction | Loose stones | Mean columns | Peak columns | Frames above 85 |
| --- | --- | ---: | ---: | ---: |
| Earlier | Earlier | 103.16 | 116 | 112 |
| Earlier | Follow the bed | 99.30 | 115 | 106 |
| Revised | Earlier | 47.94 | 92 | 2 |
| Revised | Follow the bed | 28.11 | 59 | 0 |

The current comparison clip also includes the revised short waves. In that recording the same test measured a mean of 29.71 columns and a peak of 49. A separate D3D12 run measured 29.90 and 51. Both passed all 120 frames.

### Inspect the bed at the same instant

```powershell
./Tools/creek.ps1 Reel -Scene Creek -SkipBuild -HideSurface -SampleFrames 0,30,113
./Tools/creek.ps1 Reel -Underwater -SkipBuild -NoView -HideSurface -SampleFrames 0
./Tools/creek.ps1 Capture -Scene Creek -SkipBuild -InputPercent 50 -HideSurface
```

Look in `build/Creek/NoSurface/Samples` or `build/Shore/Dive/NoView/NoSurface/Samples`. The first command includes frame 113, where the earlier bed still failed with the revised projection. The second shows the rock at the start of the dive with the underwater camera effect off. The last checks that the control works with upscaling.

`-HideSurface` sets `r.Water.SingleLayer 0` for the desktop real-time view. The solver continues to run. Wet materials, spray and other geometry can still draw. It works with Play, Capture and selected frames in Reel. In a recorded view, inspect the WaterLab line for the active value in the log. A normal capture checks for 1. The control checks for 0.

## Keep the reef in place when resolution changes

UE 5.9 scales a surface distortion by the output dimensions. The material's view size follows the internal resolution, which can be smaller when using an upscaler. Dividing by the latter alone made the refraction grow as the input resolution fell. [The projection](../Tools/WaterProjection.hlsl) produces a view angle. [The screen offset](../Tools/Refraction.hlsl) accounts for the current render fraction. The portable normal offset now applies the same size conversion.

```powershell
./Tools/creek.ps1 Capture -Underwater -Frame 343 -InputPercent 50 -SkipBuild
./Tools/creek.ps1 Capture -Underwater -Frame 343 -InputPercent 100 -SkipBuild
python Tools/check_ripples.py --scale
```

Both captures produce 1920 × 1080 PNGs. The option fixes the input percentage for desktop Play or Capture and disables dynamic resolution. The log check verifies both settings. Keep this separate from `-TsrHistory`, which controls the history buffer. The other visual checks use the project's automatic input setting by default.

In the waterline shot, look for the smaller blue stone just to the right of the submerged ledge. After area filtering to 320 × 180, we locate its lower edge by the drop in blue relative to green across twelve columns starting at x = 109. Require three rows at or above an eight-level difference followed by three below it. Both edges must lie in rows 127–133 and agree to within one row. One row covers six output pixels.

| Input | Earlier row | Corrected row | Corrected repetition | Corrected sand gradient ratio |
| --- | ---: | ---: | ---: | ---: |
| 50% | 119 | 130 | 0.220 | 0.957 |
| 100% | 135 | 130 | 0.217 | 0.929 |

These paired renders used the same camera, frame, Windows GPU and UE version as the cost comparison below. They check two fixed fractions. For separate and instanced eyes see the [stereo marker test](Transmission.md#two-eye-comparison). A changing resolution during play and physical mobile hardware require their own checks.

### Cost of the shallow-water correction

We compared the water, offshore and submerged materials from `572e788` and `8d2420a` on the earlier creek bed. Only the materials changed. Each of the three views ran eight times, alternating versions in the order A B B A B A A B. Each launch recorded 240 frames starting at frame 100. The pairs below give the median of the four run medians and the median of the four p95s, in milliseconds. These are native 1920 × 1080, Windows UE 5.9.0 build 61469031, D3D12 SM6, software Lumen, Nanite scenery, desktop GPU.

| View | Water before | Water after | GPU frame before | GPU frame after |
| --- | ---: | ---: | ---: | ---: |
| Forest Creek 192 × 144 | 0.2870 / 0.3916 | 0.2952 / 0.4446 | 4.1624 / 5.2675 | 4.2245 / 5.3479 |
| Cove waterline 384 × 288 | 0.2325 / 0.3054 | 0.2287 / 0.3085 | 3.2077 / 4.0323 | 3.2237 / 4.0180 |
| Survey Launch 384 × 288 | 0.5479 / 0.7932 | 0.5537 / 0.7932 | 3.6165 / 3.9697 | 3.6227 / 4.0718 |

The largest increase in the median Single Layer Water pass was 0.0082 ms in the creek. Its p95 rose by 0.0530 ms. The median solver cost stayed within 0.0003 ms in every view. The 24 runs each completed 12.1667 simulated seconds. For a new GPU, repeat with `./Tools/creek.ps1 Profile -Scene Creek -Widths 192 -SkipBuild`, then change the scene to `Shore -Underwater -EyeCM 0` or `Survey` and the width to 384.

### Cost of redistributing the highlights

We repeated the same 24 runs with the four water materials from `8d2420a` and `bd6ea04`. Each pair gives the median and p95 in milliseconds, aggregated across four launches per version as above. Every run finished on schedule.

| View | Water before | Water after | GPU frame before | GPU frame after |
| --- | ---: | ---: | ---: | ---: |
| Forest Creek 192 × 144 | 0.2932 / 0.4832 | 0.2897 / 0.5197 | 4.1849 / 5.2784 | 4.1979 / 5.3109 |
| Cove waterline 384 × 288 | 0.2268 / 0.3035 | 0.2301 / 0.3040 | 3.2148 / 4.0060 | 3.2180 / 4.0347 |
| Survey Launch 384 × 288 | 0.5537 / 0.8591 | 0.5558 / 0.8311 | 3.6213 / 4.2409 | 3.6257 / 4.2219 |

The median Single Layer Water pass changed by less than 0.004 ms in every view. Its p95 rose by 0.0365 ms in the creek and fell by 0.0280 ms beside the boat. Variability between launches makes these small differences weak evidence of any speed change.

## Cost of projected refraction

On the same Windows PC with UE 5.9.0 build 61469031, D3D12 SM6, desktop GPU, we compared the curved-highlight material against projected refraction plus grazing-angle filtering. Each entry is the median and p95 in milliseconds, taking the median of those statistics across three launches of 240 measured frames after 100 warm-up frames. The 1080p image, 100% input, 200% TSR history, camera 0, software Lumen and both reef profiles stayed fixed. Grid sizes describe the simulation.

| View and grid | Single Layer Water before | Single Layer Water after | GPU frame before | GPU frame after |
| --- | ---: | ---: | ---: | ---: |
| Forest Creek 192 × 144 | 0.291 / 0.531 | 0.287 / 0.519 | 4.230 / 5.738 | 4.189 / 5.637 |
| Cove waterline 384 × 288 | 0.229 / 0.302 | 0.233 / 0.412 | 3.225 / 4.038 | 3.212 / 4.193 |
| Cove above water 384 × 288 | 0.409 / 0.657 | 0.413 / 0.562 | 3.490 / 4.113 | 3.541 / 4.170 |

Median water cost stayed within 0.004 ms in this sample. The slower waterline frames warrant attention. The water pass p95 rose by 0.111 ms there. Solver medians stayed within 0.0003 ms. Treat these as end-to-end pass timings on this one GPU. They cannot isolate a single shader instruction or predict mobile performance.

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
