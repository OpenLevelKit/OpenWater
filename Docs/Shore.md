# Tidepool Cove

Watch a wave slow over the shoals, split around the reef, then spread across sand. Press **Space** to pause, **T** to switch the light and **L** to compare reflections while the water stays in place.

![A low sun reflected in the same simulated surf at frame 343](tidepool-sunset.jpg)

## Play on Windows

Use a UE 5.9 C++ installation with a D3D12 SM6 GPU. Double-click [Play Tidepool Cove.cmd](../Play%20Tidepool%20Cove.cmd) to use an existing staged build. If no staged build exists, the launcher builds the sample. To use the latest source directly, run one of these from the project root.

```powershell
./Tools/creek.ps1 Play -Scene Shore
./Tools/creek.ps1 Play -Scene Shore -Waves Oblique -Camera 1 -Sunset
```

| Control | Result |
| --- | --- |
| C | Cycle between the beach, low shore, overhead and reef cameras |
| U | Enter or leave the [waterline view](Underwater.md). While active, C selects the submerged, air and split views |
| M | Change the wave maker. Switching it off lets existing waves continue |
| W | Toggle short wind waves. This only changes the rendered surface |
| T | Switch between daylight and sunset. Allow a moment for indirect lighting to settle |
| Left click or P | Push water at the initial plane under the cursor or at a fixed position |
| L | Switch the water reflection pass between Lumen, screen space and off |
| N | Compare the Nanite rocks and pines with fallback geometry |
| O | Switch among clear coastal water, tannins and coffee |
| Space | Freeze the wave clock, physics and surface history |

### Wave settings

The wave maker accelerates water in a band at the seaward edge. The alongshore phase lag changes the arrival angle. Use the same numbers in Blueprint or the [SetWaveMaker MCP tool](Automation.md) on a domain of suitable size.

| `-Waves` | Peak acceleration (m/s²) | Period (s) | Band width (m) | Phase lag (rad) |
| --- | ---: | ---: | ---: | ---: |
| Rolling | 3.15 | 4.5 | 4.5 | 1.25 |
| Oblique | 3 | 4.3 | 4.2 | 2.6 |
| Gentle | 2.45 | 4.9 | 5.5 | 1.95 |
| Short | 3.1 | 3.45 | 3.4 | 1.7 |
| Off | 0 | | | |

## What is simulated

The [beach](../Source/WaterLab/WaterLabShore.cpp) spans 24 × 18 m. It uses 384 × 288 cells at 6.25 cm spacing. Twelve large reef rocks have corresponding rises in the bed. Three of them sit on sloping clusters of smaller stones. These break up the straight submerged silhouettes at the waterline and near the end of the sunset shot. The north point reuses six of the scattered cobbles. In its shelter, shoal relief tapers to 40% between 1.6 and 3.6 m north of the centre line. This gentler bank keeps a steep ridge from hiding a strip of sand in the opening shot. The sand height feeds both the visible mesh and the simulation. The visual rocks and smaller pebbles do not have exact hulls in the water. The sample counts 390 Nanite rock instances and 30 Nanite pines. The liquid is a displaced grid rendered with Unreal's Single Layer Water shading model.

The wave maker adds momentum without a water source. This scene keeps all four walls closed and can reflect outgoing waves. [Driftwood Inlet](Ocean.md) combines a river with an open ocean edge. [Offshore geometry](../Source/WaterLab/WaterLabOffshore.cpp) extends the view towards the horizon. It samples the simulated edge, then blends into [24 directional swells](../Tools/Offshore.hlsl) over 5.5 m. The wave fronts curve, and a second harmonic lifts the crests. Both terms contribute to the slope. The first offshore row shares the simulated height, boundary slope, wind and [short-wave spectrum](Ripples.md). That extension has no volume, collision, probes or feedback into the solver. The depth-averaged field has one surface height per cell. Add [breaking waves](Breakers.md) for water that leaves the crest and lands ahead of it. A continuous overturning sheet remains outside the model. Expect some steep fronts and visible reflection changes near screen edges.

The default clear-water absorption is (0.009, 0.003, 0.0022) and scattering is (0.00031, 0.0012, 0.0014), both in inverse centimetres. Wetness and foam persist between frames. See the [rendering guide](Rendering.md) for the GPU data layout and [asset credits](ThirdParty.md) for the source photography.

## Reproduce the captures

After a successful build, run from the project root with Python and FFmpeg on PATH.

```powershell
./Tools/creek.ps1 Swash -SkipBuild
./Tools/creek.ps1 Compare -Scene Shore -SkipBuild
./Tools/creek.ps1 Effects -Scene Shore -SkipBuild
python Tools/check_render.py --scene Shore
./Tools/creek.ps1 Reel -Scene Shore -SkipBuild
./Tools/creek.ps1 Capture -Scene Shore -Sunset -Height 2160 -SkipBuild
./Tools/creek.ps1 Profile -Scene Shore -Widths 384,512 -Height 1440 -Runs 3 -SkipBuild
```

- **Breakers** uses the closer beach camera. Run `./Tools/creek.ps1 Breakers -SkipBuild` to compare two crests, a hidden-spray control and calm water.
- **Swash** follows the two-centimetre depth contour on a 64-point transect at 16 cm spacing. It requests probes every sixth frame for 22 simulated seconds. The test requires at least three advances past 17.76 m and returns to 16.80 m, less than 1 ms of clock error at sample time and relative volume error below 0.00002. Ten matching images check motion against the land and changes in bright coverage. Inspect `build/Shore/swash.json`.
- **Compare** produces `build/Shore/compare.html`. Slide the divider across the water to compare Lumen, screen space, disabled reflections, disabled indirect light, fallback geometry and wind. **Effects** adds optics and a pulse. The image test uses the default camera, frame and lighting.
- **Reel** produces `build/Shore/OpenWaterShore.mp4` using 480 frames at 1920 × 1080. The four shots last four seconds each. The last two switch to sunset. Pass `-Sunset` for sunset throughout. Allow about 2 GB for the intermediate PNGs in Saved/ShoreFilm.
- **Capture** takes `-Camera 0` through `3`, `-Frame 90` through `3600` and output heights 720, 1080, 1440 or 2160. Default frame 343 uses a fixed 1/30 s step. Custom captures use subdirectories under build/Shore.
- **Profile** records native-resolution GPU timestamps over 240 frames per run. With multiple runs the summary includes all run statistics and the median of each statistic across matching runs. The script checks the viewport, lighting settings, resident state, Nanite instance count and completed time. See [benchmark criteria](ReferenceReview.md) before comparing results.

## Wave detail and cost

For the small [portable beach](Portable.md), WaterLab enables [limited surface reconstruction](Numerics.md) by default. It lets more of the wave reach the sand at 25 cm spacing. Other scenes and the 6.25 cm resident beach start with the first-order solver. The plugin itself still defaults to first order. Choose explicitly with `-Solver Limited` or `-Solver FirstOrder` for Play, Capture, Reel, Swash or Profile. Profile reports record the setting. The two choices write to separate subdirectories.

```powershell
./Tools/creek.ps1 Swash -MobilePreview -SkipBuild
./Tools/creek.ps1 Swash -Portable -SkipBuild
./Tools/creek.ps1 Swash -Solver Limited -SkipBuild
./Tools/creek.ps1 Profile -Scene Shore -Solver FirstOrder -Widths 96,384 -Runs 3 -SkipBuild
./Tools/creek.ps1 Profile -Scene Shore -Solver Limited -Widths 96,384 -Runs 3 -SkipBuild
```

The same 22 s run-up test applies to both backends. Each run below completed 110 samples. We measured the last wet probe along the transect and counted complete cycles using the two thresholds above. The bright fraction is the share of the beach patch with all three channels above 190 in the 320 × 180 analysis image. A change of over two percentage points is required. The first row is a failing control from before the foam and wave changes.

| WaterLab, Rolling waves | Grid | Front range | Cycles | Bright fraction |
| --- | --- | --- | ---: | --- |
| Earlier ES3.1 preview, first order | 96 × 72 | 16.16–17.92 m | 2 | 0% |
| ES3.1 preview, limited | 96 × 72 | 15.84–18.24 m | 3 | 0.01–2.53% |
| D3D12 CPU, limited | 96 × 72 | 15.84–18.24 m | 3 | 0.60–8.03% |
| D3D12 GPU, first order | 384 × 288 | 15.68–18.72 m | 4 | 0.22–8.55% |
| D3D12 GPU, limited | 384 × 288 | 15.68–18.72 m | 4 | 0.22–9.24% |

Both resident modes produced the same extrema. The front changed at 28 of 110 sample times, with 8.49 cm RMS difference across the series. The two CPU paths agreed on the front at every sample. The [portable foam](Portable.md) affects brightness without moving the probes. Inspect the ten frames in `build/Shore/<mode>/Swash` and the adjacent `swash.json`.

### Cost per frame

Windows UE 5.9.0 build 61469031, desktop CPU and GPU, camera 0, 1920 × 1080 with 100% input. The CPU ran under the Windows D3D11 ES3.1 preview. The GPU ran under D3D12 SM6 with Lumen, Nanite scenery and 200% TSR history. We alternated first order and limited in the order A, B, B, A, A, B. For each launch, measure 240 frames after 100 warm-up frames. Each entry is the median of the three run medians and the median of their p95s, in milliseconds.

| Solver interval | First order | Limited |
| --- | ---: | ---: |
| CPU integration, 96 × 72 | 0.4007 / 0.5486 | 0.4952 / 0.6553 |
| GPU solver, 96 × 72 | 0.0104 / 0.0110 | 0.0110 / 0.0117 |
| GPU solver, 384 × 288 | 0.0432 / 0.0454 | 0.0517 / 0.0548 |

These intervals exclude the CPU mesh refresh, the GPU meter, surface preparation and rendering. At 384 × 288 the whole GPU frame went from 3.513 / 4.456 to 3.539 / 4.402 ms. The CPU and GPU measurements use different renderers and do not predict costs on a phone.
