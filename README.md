# OpenWater for Unreal Engine 5.9

OpenWater is a GPU-resident shallow water simulator and Single Layer Water renderer for Unreal Engine 5.9. Trace a river into a tidal basin, watch a boat wake reach the shore, dive through a wave or measure how much water escapes a broken sink. Use C++, Blueprint or Unreal MCP to set up an experiment.

**Free and open source under [MIT](LICENSE) for personal and commercial use.** [Donations and studio sponsorship](Docs/Licensing.md) are optional. No Fluid Flux purchase, license key or revenue threshold.

[Read the documentation](https://openlevelkit.dev/docs/) · [Install OpenWater](https://openlevelkit.dev/docs/installation/) · [Copy an agent prompt](https://openlevelkit.dev/prompts/)

**[Play WaterLab in your browser](https://openlevelkit.dev/play/)** · Choose one of 17 experiments in the [WebAssembly prerelease](Docs/Web.md). WebGPU renders the portable CPU simulation. Allow about 170 MB on the first launch.

**[Download for Windows](https://github.com/OpenLevelKit/OpenWater/releases/tag/v0.3.0-dev)** · Choose **Win64-Editor** for the OpenWater runtime plugin in UE 5.9.0 or **Win64-Shipping** to try WaterLab without the editor. Check the ZIP against the release's SHA-256 list before extracting. OpenWater Agents is available in the full source ZIP.

[Open the ten-film gallery](Docs/gallery.html) or [compare the reef, creek stones, wind waves, foam, spray and refraction](Tools/compare.html) in a local browser. Both work offline from the checkout. Drag across the paired clips or step one frame at a time to see the change in the reflections and foam. For a square edge or a grid on the water, [check a screenshot](Docs/Ripples.md#check-a-screenshot) or [match the symptom to a test](Docs/Ripples.md). After rendering a film or comparison, reopen the gallery for the 1080p version and the side-by-side controls.

On Windows, [make a single before-and-after video](Docs/Rendering.md#compare-revisions-in-motion) with `python Tools/film_review.py`.

![Daylight on the beach at Tidepool Cove, rendered in WaterLab with Lumen and Nanite](Docs/tidepool-cove.jpg)

[Watch the waves in daylight and at sunset](Docs/tidepool-motion.webp) · [Follow the launch through the cove](Docs/survey-motion.webp) · [Follow a moving basin](Docs/basin-motion.webp) · 8 seconds each

## Run the showcases on Windows

Use Unreal Engine 5.9, MSVC with the Windows SDK, PowerShell and a D3D12 SM6 GPU. The project includes the material and [CC0 scene assets](Docs/ThirdParty.md). Close WaterLab before rebuilding. Double-click **Play Tidepool Cove.cmd**, **Play Driftwood Inlet.cmd**, **Play Survey Launch.cmd**, **Play Fern Falls.cmd**, **Play Sliding Basin.cmd**, **Play Coupled Basins.cmd** or **Play Forest Creek.cmd**. You can also launch the scenes from the repository root.

```powershell
./Tools/creek.ps1 Play -Scene Shore
./Tools/creek.ps1 Play -Scene Inlet
./Tools/creek.ps1 Play -Scene Survey
./Tools/creek.ps1 Play -Scene Falls
./Tools/creek.ps1 Play -Scene Creek
./Tools/creek.ps1 Play -Tank
./Tools/creek.ps1 Play -Outlet
```

In [Tidepool Cove](Docs/Shore.md), **M** changes the wave maker and **T** switches between daylight and sunset. Try `./Tools/creek.ps1 Play -Scene Shore -Sunset -Waves Gentle` for a quieter beach. For [breaking crests](Docs/Breakers.md), try `./Tools/creek.ps1 Play -Scene Shore -Camera 1 -Breakers`.

![Driftwood Inlet with a sloping river entering the sea](Docs/driftwood-inlet.jpg)

[Watch the river meet the ocean](Docs/driftwood-motion.webp) · [Cross the waterline at sunset](Docs/dive-motion.webp) · 8 seconds each

In [Driftwood Inlet](Docs/Ocean.md), a 2.88 m³/s river flows through a gap in the rocks. Look down from camera 2 to see the tidal basin. Press **U** in any coastal scene to enter the [waterline view](Docs/Underwater.md). Press **C** to move below the surface and back up. Use `./Tools/creek.ps1 Reel -Scene Shore -Underwater -SkipBuild` for a daylight and sunset crossing. Add `-Portable` for a CPU grid or `-MobilePreview` for the [Windows mobile renderer](Docs/Underwater.md#crossing-on-a-cpu-grid).

![A falling sheet of water and spray at Fern Falls in UE 5.9](Docs/fern-falls.jpg)

[Watch the waterfall from four angles](Docs/fern-motion.webp) · [Compare the spray at the pool](Tools/compare.html#spray)

In [Fern Falls](Docs/Falls.md), watch a 3.42 m waterfall feed a pool. The same programmable source can dispense a [182 mL pour](Docs/Automation.md) into a sink. The simulation tracks how much water remains in the reservoir, how much is airborne and how much has landed. Below the impact, [rising bubbles](Docs/Foam.md) cloud the pool before they reach the foam.

In [Survey Launch](Docs/Wakes.md), a 2.44 m survey boat crosses the cove at 4 m/s. Press **C** for the tracking and overhead shots and **S** to toggle droplets. Run `./Tools/creek.ps1 Play -Scene Survey -NoLoad -SkipBuild` to see the identical route with the hull pressure switched off. Add `-Buoy` to follow a [free-floating marker](Docs/Buoyancy.md) or [watch the buoy in the wake](Docs/buoy-motion.webp). Run `./Tools/creek.ps1 Buoyancy -Record -SkipBuild` for matched recordings with measured immersion and tilt.

In the [Sliding Basin](Docs/Motion.md), a carriage starts, brakes and reverses with 126.66 litres on board. Try `./Tools/creek.ps1 Play -Tank -Camera 1` for the measuring window. Add `-NoSlosh` to repeat the same movement with the inertial forces disabled. Press **O** twice to see coffee.

In [Coupled Basins](Docs/Outlets.md), [watch a valve drain](Docs/outlet-motion.webp) the upper tank into a second pool directly below. Press **V** to close or reopen the valve and **R** to refill. Use `./Tools/creek.ps1 Drain` to measure the waterlines against both simulated levels.

In every showcase, [**click** the simulated surface](Docs/Queries.md) to make a wave or press **P** for a repeatable pulse. **C** cycles four cameras. **L** switches water reflections between Lumen, screen space and off. **N** switches the rocks, wood and pines between Nanite and fallback meshes. **O** changes the optics from clear water to tannin-stained water and coffee. **W** switches short wind waves on or off. **K** toggles [GPU-projected sunlight](Docs/Caustics.md) on the bed. **Space** pauses the simulation.

The launcher prefers an existing cooked game in Saved/StagedBuilds/Windows. After code changes, use the PowerShell command above to build and run the latest source or `./Tools/standalone.ps1` to cook, stage and test a fresh Win64 Development package.

![Forest Creek in Unreal with Lumen reflections and Nanite boulders](Docs/forest-creek.jpg)

For a fixed-camera test, run `./Tools/creek.ps1 Compare -SkipBuild` and open `build/Creek/compare.html`. Use `./Tools/creek.ps1 Reel -SkipBuild` with FFmpeg to make a 16-second 1080p flythrough. Add `-Scene Survey`, `-Scene Inlet`, `-Scene Falls` or `-Scene Shore` to either command to switch scenes. See the [rendering guide](Docs/Rendering.md) for data flow, material sources, GPU timings and limitations.

The launcher looks for the registered 5.9 installation, then the standard Epic Games directory. Set `$env:UE_59_ROOT` to the folder containing Engine to override it. Use `./Tools/lab.ps1 Editor` to work in the editor. The default map is empty by design. Press Play to spawn the diagnostic sample, or place an Open Water Domain actor yourself.

## Run the simulation lab

Fit a [narrow river or a square pool](Docs/Automation.md#fit-a-grid-to-a-river) to a custom grid in Blueprint, C++ or MCP. Unreal supports 32–1,024 columns and 24–1,024 rows. Omitting rows keeps the original 4:3 footprint. See [measured GPU costs](Docs/Rendering.md#fitting-the-creek-grid).

Double-click **Play WaterLab.cmd** or run `./Tools/lab.ps1 Play`. The lab shows the simulation clock and volume ledger alongside a simplified mesh.

![The diagnostic GPU preview after the raised sink opens onto a tiled floor](Docs/breach.png)

| Key | Action |
| --- | --- |
| 1, 2, 3 | Still sink, draining sink, automatic break after half a second |
| 4, 5 | Beach run-up and retreat, river around a rock into a wider basin |
| 6, 7 | Lake at rest, dam break |
| Space, R | Pause or resume, reset |
| B, F | Break the sink now, hold to fill |
| G, C | Toggle compute on supported hardware, switch water and coffee colors |

The default CPU path is useful for repeatable small-domain experiments. Try `./Tools/lab.ps1 Play -Scene 4 -GPU` for the diagnostic compute version of the river. Command-line scene numbers are zero-based. The preview uses procedural geometry and illustrative vertex colors. Foam highlights and coffee color are visual effects. The liquid dynamics stay the same.

## A lighter creek

[Portable water](Docs/Portable.md) carries depth, current and foam in its vertices. Try `./Tools/creek.ps1 Play -Portable` for the creek under desktop lighting or `./Tools/creek.ps1 Play -MobilePreview -Scene Shore` for the beach in the Windows ES3.1 preview. Use `-Scene Falls` for a waterfall, `-Scene Inlet` for river flow into the sea and `-Scene Survey` for the boat wake. The [preview image](Docs/portable-creek.jpg) was rendered on Windows. Physical phone and console testing is still outstanding.

## Use the plugin in your project

1. Copy [Plugins/OpenWater](Plugins/OpenWater) into a UE 5.9 C++ project's Plugins directory. Omit Binaries and Intermediate. Enable OpenWater, regenerate project files if needed and build the editor target.
2. Add **Open Water Domain**. Choose a preset, import an elevation array or sample simple collision. For the displaced water material, enable **Use GPU** and **Resident Surface**. Keep the actor upright and at unit scale. Press Play.
3. For agent control, optionally add [OpenWaterAgents](Plugins/OpenWaterAgents) to editor targets. It registers native tools through Epic's experimental ToolsetRegistry. Follow the [Blueprint, terrain and MCP guide](Docs/Automation.md).

To replay an event, [save the live water](Docs/Checkpoints.md) just before it happens. Blueprint can place the checkpoint bytes in a SaveGame. Agents can save and load local slots over MCP. Restore on either the CPU or resident GPU.

For [rainfall and impact rings](Docs/Rain.md), pass a weather rate to the surface and accumulate physical depth with a rain gauge. The two effects are independent and work on CPU and GPU water.

## Verify changes

To try a channel without launching Unreal, run `./Tools/test.ps1` and then `./build/water.exe river 96x24 60`. It prints the dimensions, elapsed simulation time and water balance as JSON. A single number such as `96` selects the default 72 rows.

On Windows, run `python Tools/validate.py` for the portable checks or `python Tools/validate.py --suite all` for the standard local regression run. To investigate [visible grids, rock edges and foam](Docs/Ripples.md#check-the-five-scenes), run `python Tools/validate.py --suite closeups`. Add `stereo` for [two-eye emulation](Docs/Transmission.md#two-eye-comparison) or `rays` on a DXR GPU for [hardware Lumen and path-traced water](Docs/RayTracing.md). See [test suites and reports](Docs/Automation.md#regression-suites) to run a subset or get the commands as JSON.

| Command | What it does |
| --- | --- |
| `./Tools/test.ps1` | Compile the independent C++ test runner and run 21 scenario checks, six finite pours, a radial impulse, three [wake tests](Docs/Wakes.md), repeated beach run-up and analytical refinement at four resolutions |
| `./Tools/lab.ps1 Test` | Build Win64 game and editor, run Unreal automation with RHI validation including GPU parity, a 150 s mass balance, resident simulation, asynchronous probes, water traces and terrain tests |
| `./Tools/lab.ps1 Test -SkipBuild -SM5` | Repeat the simulation, history and editor tests on D3D11 SM5 |
| `./Tools/lab.ps1 Test -SkipBuild -Vulkan` | Run the same suite on Windows Vulkan SM6. Allow extra time for the first shader compile |
| `./Tools/lab.ps1 Capture -MobilePreview -GPU -SkipBuild` | Request GPU simulation in a Windows D3D11 ES3.1 preview, verify the CPU fallback, water balance and rendered view |
| `./Tools/lab.ps1 MCP -SkipBuild` | Exercise the native protocol in a disposable editor with Python 3 |
| `./Tools/creek.ps1 Wake -SkipBuild` | Compare the launch against a pressure-free control. Verify field checksums with spray on and off |
| `./Tools/creek.ps1 Exchange -SkipBuild` | Verify river discharge, tidal reversal, the simulation clock, volume and images over three cycles |
| `./Tools/creek.ps1 Transmission -SkipBuild` | Check [submerged translucent meshes](Docs/Transmission.md) against an opaque reference, a solid bar and a marker in air |
| `./Tools/creek.ps1 Dive -SkipBuild` | Compare the same camera above, below and at the surface with and without underwater optics |
| `./Tools/creek.ps1 Delivery -SkipBuild` | Start and stop Fern Falls, verify six frames and compare measured pool volume to the released supply |
| `./Tools/creek.ps1 Pick -SkipBuild` | Check that clicks from above and below a wave return to the selected pixel and produce a visible response |
| `./Tools/creek.ps1 Swash -SkipBuild` | Track the shore with 64 GPU probes, check repeated run-up and retreat, visible foam changes, volume and simulation time |
| `./Tools/creek.ps1 Effects -SkipBuild` | Render the reference creek, a wave, tannins and coffee. After Compare, run `python Tools/check_render.py` with FFmpeg |
| `./Tools/creek.ps1 Profile -SkipBuild` | Record 240 GPU timing samples at each of five grid widths using UE's CSV profiler and Python 3. Add `-Runs 3` to summarize three matched runs |
| `./Tools/verify_plugin.ps1` | Build the runtime plugin in isolation for Win64 Editor, Game Development and Game Shipping. Load its editor ZIP in a fresh project |
| `./Tools/verify_release.ps1` | Recheck the [Windows release files](Docs/Release.md) and compare their SHA-256 checksums with the local validation record |
| `./Tools/lab.ps1 Capture -GPU -SkipBuild` | Render a live GPU frame to Saved/Lab.png |
| `./Tools/film.ps1 -SkipBuild` | Record 630 deterministic CPU frames under Saved/Film and encode build/WaterLab.mp4 with FFmpeg |

Use `python Tools/package.py` to make the runtime plugin and complete project source ZIPs. Both include the MIT license. The archive builder checks the inputs, relative documentation links, ZIP metadata and extracted data for private information.

For a [Windows release](Docs/Release.md), run `python Tools/validate.py --suite portable engine distribution`, then `./Tools/verify_release.ps1` before publishing. Review only the four ZIPs and checksum file in `build/release-<version>/`. Keep raw build outputs, logs and symbols local.

The CPU tests also run with a C++20 compiler on other hosts using the [CI commands](.github/workflows/solver.yml). The Unreal automation report goes to a fresh build/report-* directory. See [math, tolerances and local results](Docs/Numerics.md).

## Development status

The 0.3.0 development build was tested on Windows with UE 5.9.0 and a high-end desktop GPU. WaterLab is a sample host. The runtime plugin is independent of its HUD and editor tools. See [platform coverage and next milestones](Docs/Roadmap.md) for mobile, consoles, ocean coupling and rigid body interaction. The water is a single-valued height field. The showcases use Nanite on the surrounding rocks, logs and pines and a displaced procedural mesh for the water.

Check [what OpenWater can simulate](Docs/Limitations.md) before choosing a solver or platform. The [public video review and benchmark criteria](Docs/ReferenceReview.md) explain the visual targets and comparison method.

Contributions from humans and agents are welcome. Start with [CONTRIBUTING.md](CONTRIBUTING.md), [AGENTS.md](AGENTS.md) or the [OpenWater skill](.agents/skills/openwater/SKILL.md).

Edit the plugin guides in [Docs](Docs/). The [OpenLevelKit website](https://github.com/OpenLevelKit/OpenLevelKit) has its own repository. After committing guide changes, run `npm run sync:openwater` from the neighboring website checkout and review the changes there before publishing.
