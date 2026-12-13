# Fern Falls

![OpenWater waterfall feeding the creek below a mossy cliff in UE 5.9](fern-falls.jpg)

Run **Play Fern Falls.cmd** on Windows or build and run from source with `./Tools/creek.ps1 Play -Scene Falls`. Press C for another angle, Space to freeze the release and O to change liquid optics. Try L to compare reflections or N to check the surrounding Nanite geometry.

## From the lip to the pool

The [scene](../Source/WaterLab/WaterLabCreek.cpp) starts with a 24 × 18 m receiving field. The default 288 × 216 grid resolves about 8.3 cm per cell. Water leaves a 2.14 m wide lip at 2.45 m/s and falls 3.42 m. It flies for about 0.835 s and travels 2.05 m along the local X axis before reaching the pool. The outlet near the other end of the creek requests the same flow rate. Actual withdrawal depends on the water available there.

The default reservoir lasts 1,800 simulated seconds. The [finite release model](Numerics.md#finite-pours) starts with a known volume. Only arrivals add water and horizontal momentum to the pool. The caller supplies the drop to a fixed plane. The model does not trace a moving vessel, detect collisions in flight or take water from a second upstream domain.

The runtime [builds the sheet and spray geometry](../Plugins/OpenWater/Source/OpenWater/Private/OpenWaterPourMesh.cpp) when the source changes. Materials animate the falling sheet and droplets. Impact also seeds the pool's advected foam. The spray is visual and contributes no extra volume. The pool uses the same [Single Layer Water material](Rendering.md) as Forest Creek.

## Reproduce the short release

After a build, run the following from the repository root with Python and FFmpeg on PATH.

```powershell
./Tools/creek.ps1 Delivery -SkipBuild
./Tools/creek.ps1 Compare -Scene Falls -SkipBuild
./Tools/creek.ps1 Effects -Scene Falls -SkipBuild
python Tools/check_render.py --scene Falls
./Tools/creek.ps1 Profile -Scene Falls -Widths 288,512 -Height 1440 -Runs 3 -SkipBuild
```

Delivery warms up while paused, opens the lip for 2.5 s and takes six full-field snapshots over five simulated seconds. [The regression](../Tools/check_falls.py) checks the release, first contact, cutoff, trailing water and final balance. It checks the rendered sheet and impact region in the same sequence. A separate frame at the end of the high camera move guards against a rock protruding through the moving sheet. The snapshots block on purpose. Use Profile for performance measurements.

## Measured delivery

Win64 UE 5.9.0 Development, D3D12 SM6, desktop GPU, 1920 × 1080, camera 0, Lumen and Nanite. The default grid supplied approximately 1,755.556 L/s. The nominal release was 4,388.889 L. All volumes below are litres. The model predicts the airborne volume. The receiving field independently measures additions and drainage.

| Simulated seconds | Airborne | Predicted arrivals to date | Measured additions | Drained |
| ---: | ---: | ---: | ---: | ---: |
| 0.4 | 702.222 | 0 | 0 | 702.222 |
| 1.5 | 1,465.913 | 1,167.421 | 1,167.421 | 2,633.333 |
| 2.0 | 1,465.913 | 2,045.199 | 2,045.198 | 3,511.110 |
| 3.0 | 588.135 | 3,800.755 | 3,800.753 | 5,266.666 |
| 3.5 | 0 | 4,388.889 | 4,388.888 | 6,144.443 |
| 5.0 | 0 | 4,388.889 | 4,388.888 | 8,634.369 |

The creek already held about 40,762 L before release, so drainage can exceed the supply. Peak relative balance error was 6.50 × 10⁻⁷ or less. The log and computed metrics are in build/Falls/Delivery.log and build/Falls/delivery.json. See [the timing results](Rendering.md#interval-totals-in-fern-falls) for a separate native 1440p run.

Run `./Tools/creek.ps1 Reel -Scene Falls -SkipBuild` to create a 16-second 1080p movie in build/Falls/OpenWaterFalls.mp4. Allow space for 480 intermediate PNGs in Saved/FallsFilm. The flythrough plays at 30 frames per second regardless of capture speed.
