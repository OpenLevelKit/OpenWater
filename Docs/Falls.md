# Fern Falls

![OpenWater waterfall feeding the creek below a mossy cliff in UE 5.9](fern-falls.jpg)

Run **Play Fern Falls.cmd** on Windows or build and run from source with `./Tools/creek.ps1 Play -Scene Falls`. Press C for another angle, Space to freeze the release and O to change liquid optics. Try L to compare reflections or N to check the surrounding Nanite geometry.

## From the lip to the pool

The [scene](../Source/WaterLab/WaterLabCreek.cpp) starts with a 24 × 18 m receiving field. The default 288 × 216 grid resolves about 8.3 cm per cell. Water leaves a 2.14 m wide lip at 2.45 m/s and falls 3.42 m. It flies for about 0.835 s and travels 2.05 m along the local X axis before reaching the pool. The lip and a circular outlet at the other end of the creek both request 1,755.556 L/s. The [outlet brush](Numerics.md#total-discharge-across-grid-sizes) covers a radius of 1.2 m, with partial areas at its edges. Actual withdrawal depends on the water available there.

The default reservoir lasts 1,800 simulated seconds. The [finite release model](Numerics.md#finite-pours) starts with a known volume. Only arrivals add water and horizontal momentum to the pool. The caller supplies the drop to a fixed plane. The model does not trace a moving vessel, detect collisions in flight or take water from a second upstream domain.

The runtime [builds the sheet and spray geometry](../Plugins/OpenWater/Source/OpenWater/Private/OpenWaterPourMesh.cpp) when the source changes. Materials animate the falling sheet and droplets. Impact also seeds the pool's advected foam. The spray is visual and contributes no extra volume. The pool uses the same [Single Layer Water material](Rendering.md) as Forest Creek.

### What you see in flight

[Play the four-second comparison](../Tools/compare.html#spray) or open [the original](spray-original.png) and [the revised frame](spray-revised.png). Both crops show frame 421 from camera 3. Look at the space between the strands and the fern on the right.

A vertex on the sheet represents water of a particular age. [The motion shader](../Tools/PourMotion.hlsl) works backwards to the release time. Small variations in the horizontal launch velocity stay with each parcel. Lip height varies across the crest and tapers to zero by impact. The sheet follows the nominal ballistic trajectory while the solver delivers the original outlet flux.

[The sheet shader](../Tools/Pour.hlsl) starts with the flow rate divided by the lip width and horizontal speed. It scales that thickness by the ratio of launch speed to current speed. Faster water makes a thinner sheet. An irregular set of eddies breaks up the edges and stretches patches of entrained air as the sheet accelerates. Two fine patterns run at different angles in release coordinates so their edges do not line up in rows. They fade with the pixel footprint. The material uses full precision for the release time and noise coordinates. This is an opaque, masked approximation. Light does not trace through a volume of spray.

[Small drops](../Tools/Spray.hlsl) leave the lip and stretch along their velocity. The effect reuses the impact spray's draw call and adds no water to the ledger. At drops of 0.5 m or less there are no extra quads. Taller falls add up to twice the splash count, capped at 6,400 additional quads. The four corners of each splash now read the same local pool height and current from their launch point. An earlier version read the lower corner of the grid for every drop. The engine test `OpenWater.Simulation.SprayAnchors` catches that mistake.

### On a CPU grid

The [portable paths](Portable.md) use the same lip, duration and flight under gravity. The sheet and spray receive the current and water level at the center of the landing strip and 37.5% of the lip width to either side. The material interpolates between the samples across the strip. This approximates a narrow region around impact and cannot resolve a different current under each droplet. The ES3.1 shader uses completed CPU time directly. On the resident renderer the material still samples the local field and accounts for any time the solver has yet to complete.

### At the pool

The last part of a thick sheet continues through the local pool surface by a small, varying distance. The mask fills some gaps near impact, then the shading loses white air with depth. The former straight cut at 1.2 cm exposed rectangular streaks through the CPU water surface. Narrow pours keep the shallow overlap. The pool still receives the same water and momentum.

[Droplets](../Tools/Spray.hlsl) stretch with their velocity on the way up and back down. The [spray material](../Tools/build_materials.py) limits the radius of a drop to 0.0028 times its distance from the camera, or 0.106 for the broader mist. [The light pattern](../Tools/SprayLight.hlsl) gives each drop a bright rim and a translucent center. The material uses per-vertex diffuse lighting and an emissive term. The wake has a separate material.

The [portable pool](../Tools/PortableWater.hlsl) carries the concentration of air with the current. It opens small gaps in the surface foam near the camera. On mobile a dense patch also scatters blue light under the foam. This reduces the visibility of the rectangular underside of the sheet without painting the gaps white. The underside of a rock can still look sharp through simplified mobile water. Try [mobile distortion](Portable.md#mobile-water-paths) for that case.

### Check the approach to the pool

Run these from the repository root after a build. Both shots run from frame 360 to 479 at 1920 × 1080.

```powershell
./Tools/creek.ps1 Reel -Scene Falls -SkipBuild -SampleFrames (360..479)
python Tools/check_falls.py --foam-motion build/Falls/Samples
./Tools/creek.ps1 Reel -Scene Falls -MobilePreview -SkipBuild -SampleFrames (360..479)
python Tools/check_falls.py --landing-motion build/Falls/MobilePreview/Samples
```

[The image check](../Tools/check_falls.py) inspects the descending jets in a 792 × 144 region at (420, 128). A 12 × 12 patch is flat and bright if its mean exceeds 180 and its standard deviation falls below two levels on a 0–255 scale. The second measure is the mean absolute difference between vertically adjacent pixels. Excess noise fails too.

| 120-frame average | Flat and bright | Vertical difference |
| --- | ---: | ---: |
| D3D12 SM6, 288 × 216 resident, original | 21.99% | 0.782 |
| D3D12 SM6, 288 × 216 resident, revised | 0.93% | 1.979 |
| D3D11 ES3.1, 96 × 72 CPU, original | 38.06% | 0.583 |
| D3D11 ES3.1, 96 × 72 CPU, revised | 8.18% | 1.291 |

All four runs used UE 5.9.0 on the Windows test system. The mobile preview uses a different pool resolution and lighting. The figures describe these views only.

On mobile, follow both ends of the falling sheet. A straight edge showed through the foam even when the central contact strip looked good. The test averages signed three-pixel differences over 52 rows and checks 15 slopes. The original version averaged 11.94 levels but peaked at 46.48 in frame 453. An intermediate version with new spray still passed the three center checks but peaked at 56.33 levels in frame 428. The revised version averaged 8.60 levels across the 120 frames with a maximum of 16.35. The limits are 13 on average and 22 in any frame. Adjacent views of the jets must also change by at least one level on average.

For a quick check, render only `-SampleFrames 366,421,475` with `-MobilePreview` and run `python Tools/check_falls.py --reel build/Falls/MobilePreview/Samples`. Within the 768 × 48 center strip at (484, 315), the fraction of horizontal pairs four pixels apart differing by more than 14 levels measured 0.513%, 0.262% and 1.279%. Each must stay at or below 1.8%, with mean luminance between 165 and 224 and contrast between 3 and 24. That fraction includes the edges of fine bubbles. As foam moves through the strip it can exceed 1.8% at other times. The two side checks cover the whole shot.

## Reproduce the short release

After a build, run the following from the repository root with Python and FFmpeg on PATH.

```powershell
./Tools/creek.ps1 Delivery -SkipBuild
./Tools/creek.ps1 Delivery -Portable -SkipBuild
./Tools/creek.ps1 Delivery -MobilePreview -SkipBuild
./Tools/creek.ps1 Compare -Scene Falls -SkipBuild
./Tools/creek.ps1 Effects -Scene Falls -SkipBuild
python Tools/check_render.py --scene Falls
./Tools/creek.ps1 Profile -Scene Falls -Widths 288,512 -Height 1440 -Runs 3 -SkipBuild
```

Delivery warms up while paused, opens the lip for 2.5 s and takes six readings of the full field over five simulated seconds. [The regression](../Tools/check_falls.py) checks the release, first contact, cutoff, trailing water and final balance. It checks the rendered sheet and impact region in the same sequence. A separate frame at the end of the high camera move guards against a rock protruding through the moving sheet. The snapshots block on purpose. Use Profile for performance measurements.

## Measured delivery

Win64 UE 5.9.0 Development, D3D12 SM6, desktop GPU, 1920 × 1080, camera 0, Lumen and Nanite. The default grid supplied approximately 1,755.556 L/s. The nominal release was 4,388.890 L. All volumes below are litres. The model predicts the airborne volume. The receiving field independently measures additions and drainage.

| Simulated seconds | Airborne | Predicted arrivals to date | Measured additions | Drained |
| ---: | ---: | ---: | ---: | ---: |
| 0.4 | 702.222 | 0 | 0 | 702.223 |
| 1.5 | 1,465.913 | 1,167.421 | 1,167.421 | 2,633.335 |
| 2.0 | 1,465.913 | 2,045.199 | 2,045.198 | 3,511.114 |
| 3.0 | 588.135 | 3,800.755 | 3,800.754 | 5,265.665 |
| 3.5 | 0 | 4,388.890 | 4,388.888 | 6,141.453 |
| 5.0 | 0 | 4,388.890 | 4,388.888 | 8,584.177 |

The creek already held about 40,762 L before release, so drainage can exceed the supply. Peak relative balance error was 3.06 × 10⁻⁷. The log and computed metrics are in build/Falls/Delivery.log and build/Falls/delivery.json. See [the timing results](Rendering.md#interval-totals-in-fern-falls) for a separate native 1440p run.

### Check the same release at a smaller width

Previously, summing the outlet's painted depth rates selected a different supply at each width. The 96 × 72 CPU field released 4,500 L in the same interval. With fixed discharge, both the Windows D3D12 and D3D11 ES3.1 CPU runs measured 4,388.890 L added, 8,526.324 L drained and peak relative error of 2.32 × 10⁻⁷. The receiving bed, wet cells and amount available to drain still vary with resolution.

The delivery test rejects a rate more than 0.01 L/s from the reference, checks the measured additions against the ballistic arrivals and runs the same image gates across all three paths. The six PNGs are in `build/Falls/Delivery`, `build/Falls/Portable/Delivery` and `build/Falls/MobilePreview/Delivery`. Frame 12 shows the first falling water. At frame 90 the lip has shut off. Compare frames 105 and 150 to check that the sheet disappears.

## Detail and rendering cost

For the foam in front of the pool, see the [moving close-up comparison and performance measurements](Ripples.md#straight-cuts-through-foam).

At 1080p, Delivery examines a 188 × 373 pixel area at (862, 305) in frames 45 and 60. The [image check](../Tools/check_falls.py) subtracts the mean of each row and measures correlation with the image 24 pixels lower. A long, rigid column gives a high value. We require 0.12–0.68, mean luminance 118–192 and contrast 20–60 on an 8-bit scale. The other bounds reject white sheets and uncorrelated noise. The first version with rigid streaks failed this test.

| Time | First correlation | Current correlation | Current mean | Current contrast |
| --- | ---: | ---: | ---: | ---: |
| 1.5 s | 0.724 | 0.343 | 167.03 | 29.49 |
| 2.0 s | 0.733 | 0.374 | 154.51 | 35.84 |

### Cost of the finer spray and foam

We rendered `4d62521` and then swapped in the spray, falling sheet and portable surface materials from `6925462`. Only those three assets changed. The 24 launches used the order ABBA BAAB for each view. Both versions completed the scheduled 12.166667 seconds of simulation. We used UE 5.9.0 build 61469031 on Windows, desktop GPU and 1920 × 1080 at 100% input. Desktop used D3D12 SM6 with software Lumen, Nanite scenery, 200% TSR history and the 288 × 216 resident solver. Preview used the D3D11 ES3.1 deferred fallback with a 96 × 72 CPU grid.

```powershell
./Tools/creek.ps1 Profile -Scene Falls -Camera 0 -Widths 288 -SkipBuild
./Tools/creek.ps1 Profile -Scene Falls -Camera 3 -Widths 288 -SkipBuild
./Tools/creek.ps1 Profile -Scene Falls -Camera 3 -MobilePreview -Widths 96 -SkipBuild
```

Each column gives the median across four launches of the run median and p95 in milliseconds. Each launch measured frames 100 through 339. Pass timings include other objects in that pass. The integration time for the preview comes from the game thread.

| View | Work | Original median / p95 | Revised median / p95 |
| --- | --- | ---: | ---: |
| Desktop 0 | Solver | 0.0340 / 0.0360 | 0.0341 / 0.1320 |
| Desktop 0 | Base pass | 0.0641 / 0.0701 | 0.0657 / 0.0708 |
| Desktop 0 | Translucency | 0.0283 / 0.0303 | 0.0285 / 0.0305 |
| Desktop 0 | Single Layer Water | 0.2002 / 0.4393 | 0.1986 / 0.4578 |
| Desktop 0 | GPU frame | 4.1756 / 6.5048 | 4.2532 / 6.5636 |
| Desktop 3 | Solver | 0.0350 / 0.0367 | 0.0341 / 0.0353 |
| Desktop 3 | Base pass | 0.0609 / 0.0692 | 0.0645 / 0.0686 |
| Desktop 3 | Translucency | 0.1311 / 0.4223 | 0.1192 / 0.2633 |
| Desktop 3 | Single Layer Water | 0.3479 / 1.6801 | 0.3702 / 0.7530 |
| Desktop 3 | GPU frame | 6.1518 / 9.4132 | 4.8898 / 7.0389 |
| Preview 3 | CPU solver | 0.5050 / 0.6582 | 0.5122 / 0.6449 |
| Preview 3 | Base pass | 0.1621 / 0.3186 | 0.1833 / 0.3640 |
| Preview 3 | Translucency | 0.1920 / 0.3709 | 0.1225 / 0.1363 |
| Preview 3 | GPU frame | 2.5895 / 4.5879 | 2.5777 / 4.0034 |

At close range the scene spent less time in the translucency pass with the smaller mist. The base pass and desktop water pass took longer. Whole-frame results varied substantially. For example, the four revised desktop camera 3 GPU medians ranged from 4.48 to 8.48 ms. Treat those as observations on this workstation. The preview cannot predict phone performance.

### Earlier cost of adding the falling drops

For this earlier GPU comparison, we corrected the impact lookup on both sides, then changed the material and added the falling drops. Win64 UE 5.9.0 build 61469031, desktop GPU, D3D12 SM6, 1080p, 100% input with 200% TSR history, camera 0, software Lumen, Nanite, 288 × 216. Run `./Tools/creek.ps1 Profile -Scene Falls -Widths 288 -Runs 3 -SkipBuild`. The table gives the median of each statistic over three launches in milliseconds. Each launch measured 240 frames after 100 warm-up frames.

| GPU timing | Before median / p95 | After median / p95 |
| --- | ---: | ---: |
| OpenWater solver | 0.0341 / 0.0353 | 0.0341 / 0.0353 |
| Depth prepass | 0.0424 / 0.0507 | 0.0427 / 0.0510 |
| Base pass | 0.0621 / 0.0665 | 0.0624 / 0.0669 |
| Translucency | 0.0249 / 0.0262 | 0.0282 / 0.0296 |
| Single Layer Water | 0.1989 / 0.2171 | 0.2001 / 0.2228 |
| GPU frame | 3.7476 / 4.4283 | 3.7481 / 4.5175 |

The rendering rows include the rest of the scene. The frame median changed little, with a higher p95 in this run. Repeat on the target device to budget a particular effect.

Run `./Tools/creek.ps1 Reel -Scene Falls -SkipBuild` to create a 16-second 1080p movie in build/Falls/OpenWaterFalls.mp4. Allow space for 480 intermediate PNGs in Saved/FallsFilm. The flythrough plays at 30 frames per second regardless of capture speed.
