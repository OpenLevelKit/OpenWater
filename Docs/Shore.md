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

The [beach](../Source/WaterLab/WaterLabShore.cpp) spans 24 × 18 m. It uses 384 × 288 cells at 6.25 cm spacing. Twelve large reef rocks have corresponding rises in the bed. Two of them sit on sloping clusters of smaller stones. These break up the straight submerged silhouettes that were visible at the waterline and near the end of the sunset shot. The visual rocks and smaller pebbles do not have exact hulls in the water. The sample counts 390 Nanite rock instances and 30 Nanite pines. The liquid is a displaced grid rendered with Unreal's Single Layer Water shading model.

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
- **Capture** takes `-Camera 0` through `3`, `-Frame 90` through `3600` and output heights 1080, 1440 or 2160. Default frame 343 uses a fixed 1/30 s step. Custom captures use subdirectories under build/Shore.
- **Profile** records native-resolution GPU timestamps over 240 frames per run. With multiple runs the summary includes all run statistics and the median of each statistic across matching runs. The script checks the viewport, lighting settings, resident state, Nanite instance count and completed time. See [benchmark criteria](ReferenceReview.md) before comparing results.
