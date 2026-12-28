# Forest Creek and the resident water renderer

[Forest Creek](../Source/WaterLab/WaterLabCreek.cpp) is a reproducible 24 × 18 m scene. The default water field has 192 × 144 cells with 12.5 cm pitch. The terrain defines a curved channel, ten shallow obstacles, an upstream source and a downstream withdrawal. The remaining perimeter reflects water. Rock collision is approximate. The small decorative stones, trees and fallen timber do not each displace water.

For a sloping beach, periodic forcing and adjustable daylight, see [Tidepool Cove](Shore.md). [Fern Falls](Falls.md) uses the same runtime plugin to feed the creek from a 3.42 m waterfall.

## Try it

From the project root on Windows with UE 5.9 and a D3D12 SM6 GPU, run `./Tools/creek.ps1 Play`. The first launch may compile shaders. Use `-SkipBuild` after a successful editor build.

| Input | Result |
| --- | --- |
| C or `-Camera 0` through `-Camera 3` | Switch between four creek views |
| L | Cycle water reflections through the project default, screen space and disabled |
| N | Toggle Nanite and fallback proxies for the rocks, timber and pines |
| O or `-Optics 0` through `-Optics 2` | Clear, tannin-stained or coffee optics |
| Left mouse button | Push the water outward under the cursor. The [cursor](Queries.md#try-it-in-waterlab) intersects the live solver surface from above or below |
| P | Trigger a fixed impulse visible in the first view |
| W | Toggle short wind waves |
| Space | Freeze the simulation and material wave clock |

`./Tools/creek.ps1 Compare -SkipBuild` launches five separate processes. Open `build/Creek/compare.html` to slide between the results. Each run requests 1/30 s per frame and captures the same frame at 1920 × 1080. The script checks the actor's resident state, render proxy types, project settings and console variables in the log. These checks can catch renderer configuration errors. They do not judge the artistic quality of the images.

| File | Change from Lumen.png |
| --- | --- |
| SSR.png | Force water screen-space reflections with r.Water.SingleLayer.Reflection 3 |
| Caustics.png | Refract sunlight through the resident field and accumulate it on the bed |
| NoReflections.png | Disable that water reflection pass with r.Water.SingleLayer.Reflection 0 |
| NoGI.png | Disable Lumen diffuse indirect lighting, leave reflections enabled |
| Fallback.png | Request conventional fallback geometry for rocks, timber and pines |

To check interactions and optics, run `./Tools/creek.ps1 Effects -SkipBuild`. It captures Clear.png, Ripple.png, Tannins.png and Coffee.png. With both Compare and Effects rendered at their defaults, use `python Tools/check_render.py` with FFmpeg installed. This camera-specific smoke test checks repeatability, localized reflection changes, diffuse lighting, a visible wave and basic hue and attenuation trends. Keep the same camera, lighting and resolution when comparing runs. The metrics are saved in build/Creek/appearance.json.

The baseline enables Lumen GI and reflections, mesh distance fields, virtual shadow maps and Nanite through [WaterLab project settings](../Config/DefaultEngine.ini). It uses r.Water.SingleLayer.Reflection 1. Forest Creek checks 369 Nanite instances for 367 rock placements and two logs. It also checks the 92 pines. Tidepool Cove checks 390 rock and 30 pine instances. Fern Falls checks 454 rock and timber instances and 92 pines. [Driftwood Inlet](Ocean.md) checks 442 rocks and logs and 94 pines. The fallback capture requires zero Nanite proxies in both groups. Ferns use conventional geometry. The water uses a displaced procedural grid. The material audit in UE 5.9.0 build 61469031 rejects the Single Layer Water shading model on Nanite meshes. See `Engine/Source/Runtime/Engine/Public/Rendering/NaniteResourcesHelper.h` in a licensed engine installation. Copying the plugin to another project does not change that project's rendering settings.

Epic describes [Single Layer Water](https://dev.epicgames.com/documentation/en-us/unreal-engine/single-layer-water-shading-model-in-unreal-engine) and [Lumen's mirror reflection constraint for this shading model](https://dev.epicgames.com/documentation/unreal-engine/lumen-global-illumination-and-reflections-in-unreal-engine). The default comparison uses the host's Lumen settings. The optional [hardware tracing suite](RayTracing.md) compares both Lumen backends with path-traced stills. Expect some shimmer at grazing angles and changes to reflections near screen edges.

Use `./Tools/creek.ps1 Reel -SkipBuild` with FFmpeg on PATH to capture 480 frames in four moving shots. Each shot includes a separate 30-frame warm-up. The first two shots trigger simulated impulses. Allow about 2 GB for intermediate PNGs under Saved/CreekFilm. The result is a 16-second 1080p H.264 movie in build/Creek. Playback cadence is independent of rendering speed.

Use `./Tools/creek.ps1 Capture -Underwater -FilmFrame 0 -SkipBuild` to replay a [single frame on the moving camera](RayTracing.md#match-a-frame-from-a-film). For a sequence without cuts, set a starting frame and count. For example, `./Tools/creek.ps1 Capture -Scene Shore -Underwater -Frame 334 -ClipFrames 69 -SkipBuild` captures frames 334 through 402 from the waterline camera. The files land in `build/Shore/Dive/Eye0/Frame334/Clip69`. Frame numbers follow the still capture clock. The setting accepts 2–480 real-time frames and works with either solver. Every requested frame must be new. Allow room for two sets of lossless PNGs in Saved and build. To sample the moving film instead, use Reel with `-SampleFrames`. The film uses its own numbering, camera paths and warm-up intervals. Selected frames pass through `Saved/WaterSamples` before WaterLab copies them to the requested `build` directory. This keeps a lower-resolution or hidden-surface control from replacing frames in the last full film. Treat `Saved/WaterSamples` as shared scratch space. Use the scene’s `Samples` folder under `build` for the test images.

The Reel command runs [the film check](../Tools/check_film.py) after encoding. Run it again with `python Tools/check_film.py build/Creek/OpenWater.mp4` or pass several MP4 paths. Both FFmpeg and FFprobe must be on PATH. It checks all 480 decoded frames and the playback rate, then measures brightness, repeated frames and single-frame flashes on 96 × 54 luma images. It excludes camera cuts. A bright shift that persists on surfacing counts as motion, while an immediate reversal can indicate a flash. The per-shot results are next to each film in `*.motion.json`. Inspect the peak frames in context for artifacts the measurements miss.

### Compare revisions in motion

The [offline film gallery](gallery.html) uses a 1600 × 900 poster and the middle two seconds of each of the four shots at 12 fps. When you have rendered a full film, use `python Tools/gallery.py dive` to update the dive preview from that MP4. Use `python Tools/gallery.py --render tank` to build, render and refresh the tank in one step. Omit the scene keys to refresh all ten films. The script requires FFmpeg with the animated WebP encoder. It checks all 480 frames before replacing a preview. The source archive includes each gallery poster and WebP preview. A local copy of the page detects the 1080p films and comparisons under `build`.

Check the [close-up comparisons](../Tools/compare.html#ledge) separately with `python Tools/gallery.py --check-pairs`. The source archive includes their four-second MP4s and PNGs. Each player entry lists the stills in video order, followed by any still-only alternatives. The checker decodes every panel, tests motion independently and compares the frame shown on opening with the corresponding PNG. The indicated frame must be a closest match on a 96 × 54 luminance image, with at most one level of mean absolute error. For responsive stepping, each comparison starts with a keyframe and has another at least every half second. With libx264 at 30 fps use `-g 15` or a shorter interval. The appearance suite checks both seek points and image alignment.

For a single side-by-side film, run `python Tools/film_review.py` on Windows with FFprobe and FFmpeg including `drawtext` and `libx264`. It uses the installed Segoe UI, Consolas and Georgia fonts. The script verifies the inputs and creates `build/review/OpenWater-before-after.mp4`. In the same folder, `OpenWater-ledge.png` and `OpenWater-stone.png` pair each view with its exposed bed. The four panels in each PNG keep the original pixels from the [cove](../Tools/compare.html#ledge/bed) and the [creek](../Tools/compare.html#stone/bed). It keeps all 120 frames of each pair at 30 fps and places the original on the left. The two mobile shots use the Windows preview. The three-way comparison of mobile rendering paths stays in the interactive player. The 52-second film shows thirteen changes recorded during development, ending with [sand reflected in a wave](../Tools/compare.html#reflection). For two particular builds, [save and compare the seven native views](Ripples.md#compare-changes-across-all-five-scenes).

## Windows graphics backends

The default showcase uses D3D12 SM6. For a separate Windows Vulkan SM6 run add `-Vulkan` to Play, Capture, Compare, Effects, Reel or Profile. The command targets Vulkan SM6 for that process and places evidence under `build/<scene>/Vulkan`. Run the appearance checks against that directory with `--vulkan`. Leave time for a first shader compile. Use `python Tools/validate.py --suite vulkan` to include the [moving rock and sunset controls](Ripples.md#compare-the-same-motion-across-renderers).

```powershell
./Tools/lab.ps1 Test -Vulkan
./Tools/creek.ps1 Compare -Scene Survey -SkipBuild -Vulkan
./Tools/creek.ps1 Effects -Scene Survey -SkipBuild -Vulkan
python Tools/check_render.py --scene Survey --vulkan
```

### Diagnostics on UE 5.9.0, desktop GPU

- Two first-frame D3D12 read page faults occurred in different scenes. The [shadow diagnostics](#shadow-diagnostics) identify the active shader. The sample now selects a different shadow visibility test for conventional meshes. The cause remains open.
- In a separate RHI validation run, some GPU readbacks lacked the required copy-source usage flag. The solver and probe buffers now declare the flag. The automation suite runs with RHI validation and the launchers reject RHI errors even if the process returns success. There is no evidence connecting that validation error to the page fault.
- On shutdown, Windows Vulkan reported two subresource allocator warnings for a stock Unreal template with no OpenWater plugin. With the plugin loaded, a diagnostic scene also reported two, Survey reported five or six depending on the run and Inlet reported six. No individual allocation was identified. The launcher reports these counts only if the engine logged its exit request first. It fails on unfreed resources before that point, on a missing shutdown marker with these warnings, or on an explicit leak at any time. In matched Survey captures, a process-only `r.Vulkan.EnableTransientResourceAllocator=0` removed all five warnings. The default allocator rendered the same scene with five warnings. Keep the default allocator for normal use. The comparison identifies an allocator interaction and leaves the allocation lifetime unresolved.
- A first Vulkan capture had an unusually dark deck. Four repeats at frames 90, 91, 92 and 96 showed a lit deck. Another first launch captured the hull over bare sand while the deck was lit. The [fixed camera checks](Wakes.md) now test deck brightness and clear water coverage separately.

Scripted captures hold the first view while Unreal compiles scene assets and shaders and finishes [pipeline precaching](https://dev.epicgames.com/documentation/en-us/unreal-engine/pso-precaching-for-unreal-engine). After eight steady frames WaterLab drains outstanding [streaming](https://dev.epicgames.com/documentation/en-us/unreal-engine/texture-streaming-configuration-in-unreal-engine) requests for the camera. Pending work restarts the warm-up. After 32 steady frames, the sample uses Unreal's [`r.ResetViewState`](https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-console-commands-reference) at a multiple of 64, then holds the camera for another 128 frames before stepping. Check the ticks in `WaterLab reset view` and `WaterLab first view ready`. A ten-minute wait fails the capture. The automated delay leaves interactive play, CSV profiles and other hosts alone.

Survey Launch also gives the scene at least 320 startup ticks before the reset. The Clear control deliberately delays readiness by 256 ticks. During development on UE 5.9.0, desktop GPU at 1080p, changing the simulation start from tick 192 to 448 changed the mean absolute difference at the bow on Vulkan from 0.14 to 3.74 levels. Resetting the view reduced it to 0.17. On D3D12, even with the reset, the same change produced 1.19 levels of variation in the sunlight on the water. The longer startup window usually puts both starts at tick 448. A cold compile can still take longer. The image comparison checks the actual differences regardless of timing.

A previous Forest Creek comparison had different light on the trees and water despite matching solver time, volume and camera. The mean absolute difference in the water crop reached 18 levels on an 8-bit scale. We saw 37 assets outstanding with the shader and pipeline counters both zero on a separate launch. After the change five repeats differed from the first by 0.27–0.46 levels in the same crop (1080p D3D12, desktop GPU, UE 5.9). The source of the original outlier remains unproven. Keep the unchanged-camera repeat in the appearance tests so lighting variation cannot pass as a water response.

### Shadow diagnostics

On UE 5.9.0-61469031, Windows D3D12 SM6, desktop GPU, a Survey launch without hull pressure and a Fern Falls coffee capture both stopped in frame 1. Each Aftermath dump reported one active compute hash, `1436734275071385212`, and a graphics read address translation failure. Neither identified a faulty allocation. The active markers included virtual shadow map work and asynchronous Lumen integration. Earlier debug and RHI validation replays of Survey completed successfully.

To resolve the hash, a local diagnostic commandlet used NullRHI and the UE 5.9 global shader map for PCD3D_SM6. It enumerated global compute permutations with the same renderer settings, extracted the DXBC containers and used the installed [Aftermath SDK](https://docs.nvidia.com/nsight-aftermath/SDK/index.html) to compute their binary hashes. Of 8,910 variants, including 18 from OpenWater, one matched. It was `FCullPerPageDrawCommandsCs`, permutation 3 in `VirtualShadowMapBuildPerPageDrawCommands.usf`. See the installed `Renderer/Private/VirtualShadowMaps/VirtualShadowMapArray.cpp` for the switch between batched shadow culling with and without hierarchical depth. A matching active shader alone does not establish whether the cause is scene data, engine code or the driver. For investigation follow [Epic's GPU crash guidance](https://dev.epicgames.com/documentation/en-us/unreal-engine/dealing-with-a-gpu-crash-when-using-unreal-engine).

[WaterLab](../Config/DefaultEngine.ini) sets `r.Shadow.Virtual.NonNanite.UseHZB=0`. This skips the hierarchical depth test for conventional shadow casters and can add shadow rendering work. Virtual shadow maps, Nanite culling and Lumen remain enabled on the desktop showcase. The setting applies to the sample host only. The runtime plugin never changes consuming projects or drivers. Keep profiles with different shadow settings separate, including older captures that did not record them.

## How it works

1. Set **Use GPU** and **Resident Surface** on an Open Water Domain, or call Set Resident Surface with true. Set up the terrain first. Keep the actor upright and at unit scale. The diagnostic renderer remains available when the resident backend is unavailable. Supports Resident Surface checks compute, filtering and typed UAV stores. Check the activation return value and bResident.
2. [OpenWaterGPU.cpp](../Plugins/OpenWater/Source/OpenWater/Private/OpenWaterGPU.cpp) uploads the starting field once. The render graph keeps a pooled structured buffer between submissions. Each step reduces the fastest signal, computes a stable timestep, then swaps buffers. See [numerics](Numerics.md). A change to sources or the wall uploads rate and elevation pairs, 8 bytes per cell.
3. [SurfaceCS](../Plugins/OpenWater/Shaders/OpenWater.usf) writes WaterField, a linear RGBA32F texture. R contains water depth in metres, G and B are local X and Y velocity in m/s and A is bed height in metres. UVs point to cell centres. The material offsets each grid vertex by 100 × (R + A) centimetres in Z and masks dry pixels.
4. SurfaceHistory is an RGBA16F texture for advected foam coverage, wetness, recent high water in metres and an internal timing offset. EntrainedAir is an RG16F texture for coarse and fine [bubbles below the surface](Foam.md). The persistent state uses 32 bytes per cell, WaterField uses 16, SurfaceHistory uses 8 and EntrainedAir uses 4. A scratch field adds 32 during integration and temporary copies of the history and bubbles use another 12. At 192 × 144 this totals 2.74 MiB before resource alignment, mesh buffers, staging and graph overhead.
5. A GPU summary of 16 bytes (32 when tracking breakers) is requested approximately every quarter second of scheduled time, more often while resolving a delayed breach. The GPU reduces up to 128 partial totals, clears interval counters and returns one summary. The breaker summary adds a parcel count and airborne depth. The render thread combines completed intervals in double precision. The CPU sees delayed totals. A [probe](Automation.md) returns 16 bytes per requested point plus 16 bytes for timing. A blocking snapshot copies the whole 32-byte-per-cell state on demand or when switching away from the resident backend. A breaker snapshot also includes 16 bytes per launch site. Keep full snapshots out of Tick.

## Water appearance

See [surface detail and refraction](Ripples.md) for the waterline controls, reflection settings and the image test for repeating wave patterns.

[OpenWater.GPU.Wind](../Plugins/OpenWater/Source/OpenWater/Private/OpenWaterWindTest.cpp) checks the [shared displacement shader](../Plugins/OpenWater/Shaders/OpenWaterWind.ush) on the active graphics backend. Run `./Tools/lab.ps1 Test` and search `build/automation.log` for `Wind peak`. The [test shader](../Plugins/OpenWater/Shaders/OpenWaterWindTest.usf) evaluates 1,024 positions and times per grid pitch. Four nearby height readings give an independent central difference on the CPU. With fixed depth fade and a spacing of 1/512 m on each side, the maximum component error must remain below 0.003. It also checks the height bound, relief and suppression of unresolved waves at a 2 m pitch. The synchronous readback runs only in editor automation.

After changing a material shader, run `python Tests/test_metrics.py MaterialTests`. This compares the expanded source of each custom expression with the text stored in the UE 5.9 editor assets in this checkout. For example, editing [WaterProjection.hlsl](../Tools/WaterProjection.hlsl) requires rebuilding water, offshore, submerged and bend. A stale asset fails the test even when another material already includes the edit. This quick check covers HLSL files and their includes. Run Compare in Unreal to check graph wiring and compilation.

The [material generator](../Tools/build_materials.py) builds M_OpenWater under the plugin content root. The graph uses depth-dependent Single Layer Water absorption and scattering, [normal detail](../Tools/WaterNormal.hlsl) from free-surface slopes and a filtered gravity-capillary wave spectrum. [Wind waves](../Tools/WindWaves.hlsl) optionally add six small directional waves to the mesh and its shading normals. Their combined amplitude is bounded in metres, with depth and grid spacing filters. The cove uses 0.093 m, Forest Creek defaults to zero. Press W to toggle. This detail does not enter depth probes, the shoreline mask or the volume ledger. Fine ripples use two overlapping advection phases to follow the current without stretching the detail indefinitely. By default [light concentration](../Tools/Caustic.hlsl) uses an artistic pattern. Press **K** for [projected sunlight](Caustics.md) driven by simulated slopes, short waves, flow and the direction of the sun. The compute shader traces back along the velocity field to move a scalar foam layer. Compression and shear load the water with [bubbles that rise into foam](Foam.md). Shallow fast flow whitens the surface directly. The wet-neighbor test excludes height steps onto dry land. Foam bursts with a mean life of 1.75 s. [Foam detail](../Tools/Foam.hlsl) uses flow-warped noise at four scales to break coverage into gaps, thin streaks and bubbles. As a thin film drains, gaps open and coverage fades over the last 2.4 cm of depth. Fine detail filters out as the pixel footprint grows. A wet mark recedes at 0.018 m/s and fades on a dry cell over about seven seconds. The showcase's rock and timber materials use that data plus a baseline darkening at the waterline. These presentation fields do not change the water mass.

An engine test reads the history texture of a 64 × 48 pool. A 2 m/s pulse must produce peak foam above 0.03 after five 30 Hz frames, dropping below a quarter of that peak after 165 more. The local SM6 run gave 0.1696 and 0.0198. The [bubble loads](Foam.md) must also start at zero, rise during the pulse, drain with the coarse class first when read after 105 frames and clear on reset. The test also checks finite bounded values, retained wetness after draining, eventual drying and clear state on reset.

For a river, lake or sea, describe [what the water carries](#colour-from-what-the-water-carries). For anything else, Set Water Optics takes linear RGB coefficients in inverse centimetres. Increasing absorption attenuates that channel faster with distance. Example starting points in the demo are shown below. These are art settings. Coffee still uses the shallow water dynamics.

| Look | Absorption RGB | Scattering RGB |
| --- | --- | --- |
| Clear creek | 0.008, 0.0037, 0.0047 | 0.00028, 0.00082, 0.00072 |
| Tannins | 0.004, 0.013, 0.033 | 0.002, 0.001, 0.0006 |
| Coffee | 0.052, 0.13, 0.21 | 0.0038, 0.0018, 0.0008 |

### Colour from what the water carries

Set Water Constituents works out both coefficients from dissolved organics, suspended particles and minerals. In Blueprint use Make OpenWaterConstituents, in C++ call `SetWaterConstituents`, and over [MCP](Automation.md) use the tool with the same name. All values are Napierian and per metre. The last optics call wins, so a later Set Water Optics replaces the result.

| Water | Cdom440 | Particle550 | Sediment440 | Looking straight down |
| --- | --- | --- | --- | --- |
| Clear stream | 0.3 | 0.3 | 0 | Bed almost unchanged, faint green in pools |
| Forest stream | 1.5 | 0.5 | 0 | Amber shallows, olive below 1 m |
| Tannin river | 10 | 1 | 0 | Tea brown, dark below 0.5 m |
| Turbid river | 2 | 20 | 1.6 | Brown. The bed fades within a metre |

These are starting points within published ranges, not surveys of particular rivers. Streams have been measured from [0.78 to 26.6 per metre](https://pmc.ncbi.nlm.nih.gov/articles/PMC4021337) at 440 nm. As a rough guide for organic carbon, [a fit from the Kolyma basin](https://bg.copernicus.org/articles/13/2279/2016/bg-13-2279-2016.pdf) gives Cdom440 = 0.234 DOC + 0.359 with DOC in mg/L.

[The model](../Plugins/OpenWater/Source/OpenWater/Public/OpenWaterOptics.h) adds the pieces every 10 nm from 400 to 700 nm:

- Pure water absorption from [Pope and Fry (1997)](https://omlc.org/spectra/water/data/pope97.txt).
- Dissolved organics, falling exponentially by 0.017 per nm from 440 nm. That slope is a typical choice you can change.
- Minerals, with a similar but shallower fall.
- Backscatter only. Most light that hits a particle carries on forwards, so it stays in the beam. The default share turned back is [0.0183, from Petzold's measurements](https://www.oceanopticsbook.info/view/scattering/level-2/petzolds-measurements).

It then finds the three RGB coefficients that match the light left after PathMetres, by default 2 m for a 1 m deep bed and back. A plain average of the spectrum absorbs too much in deep water. Strongly stained water can leave the sRGB range before 2 m, so the match uses the longest path that stays inside it.

**At a low camera.** Unreal measures the path to the bed along the unbent view ray. Over a level bed 0.98 m down, a view 13° above the surface reads 5.3 m of water for light going down and back, where a refracted ray travels 2.4 m. The bed would look too dark and too strongly coloured. Set Water Constituents turns on **Refracted Path**, so [the water material](../Tools/RefractedPath.hlsl) scales the coefficients to the refracted length at each pixel. It assumes a level bed, so light reaching a steep bank or a rock in shallow water is absorbed a little less than it should be. Set Water Optics keeps the engine's path and existing levels do not change. The path tracer follows refracted rays without help.

**Limits.** The fit assumes a gray bed in daylight. The water shader scatters light once, so treat turbid and glacial water as a likeness. The [simplified mobile water](Portable.md#colour-over-the-bed) needs help from the bed material.

[The numerical test](../Tests/water.cpp) checks the published absorption, the reduced coefficients, a smooth change in colour from clear to tea-dark water and rejected inputs.

For an optional [underwater view](Underwater.md), the plugin registers a post-process material that samples the resident surface and history textures. A [portable camera](Underwater.md#crossing-on-a-cpu-grid) can instead upload the live CPU heights and currents in one texture. Both run after the water shading pass. The camera can cross a wave without requesting a GPU readback.

For an image on a mesh that should remain visible below the water, use a [submerged layer](Transmission.md). The marker test checks alpha, refraction and solid occlusion independently.

## Fitting the creek grid

Forest Creek runs along local X. At 384 columns each square cell is 6.25 cm across. The default 288 rows cover 18 m across the creek. A centered strip of 160 rows still covers 10 m, with the same wet channel, 24 m length and 1.75 m³/s source and drain. This removes **44% of the cells** (110,592 down to 61,440) without coarsening a single ripple. Leave enough dry bank for the biggest flood or wake you plan to simulate. Cutting through water moves a boundary and can change the flow. See [Blueprint and MCP setup](Automation.md#fit-a-grid-to-a-river) for imported terrain.

```powershell
./Tools/creek.ps1 Profile -Scene Creek -Widths 384 -SkipBuild
./Tools/creek.ps1 Profile -Scene Creek -Widths 384 -GridRows 160 -SkipBuild
```

The second command writes under `build/Creek/Rows160`. Profiles check both dimensions against the running domain. For this comparison we alternated four runs of each size in ABBA BAAB order. These are medians of the per-run median and p95 times in milliseconds, 240 frames per run starting at frame 100. Windows UE 5.9.0 build 61469031, game mode, D3D12 SM6, desktop GPU, native 1920 × 1080, camera 0, Lumen, Nanite scenery, first-order solver.

| Grid | Substep slots | GPU solver | Single Layer Water | GPU frame |
| --- | ---: | ---: | ---: | ---: |
| 384 × 288 | 8 | 0.03383 / 0.03645 | 0.30575 / 0.37190 | 4.214 / 5.344 |
| 384 × 160 | 8 | 0.02775 / 0.02945 | 0.30150 / 0.45940 | 4.242 / 5.466 |
| 1024 × 768, single stress run | 16 | 0.28740 / 0.34100 | 0.36240 / 0.55260 | 4.748 / 5.943 |

The smaller grid saved 18% of the median solver time. Whole-frame time was essentially unchanged and the surface p95 rose. All nine runs finished 12.166667 simulated seconds on schedule. At 2.4 s the two 384-wide GPU summaries differed by about 4 mL in 49,527 L. The independent `narrowChannel` test compares a 96 × 72 channel with its central 96 × 32 strip after 120 steps at 60 Hz. With 12.5 cm cells, an impulse and two discharge brushes, the bed, depths, momentum and volume ledger matched exactly in both first-order and limited modes.

For a memory estimate, a 1024 × 1024 resident domain uses 16 MiB of texels for the water field, 8 MiB for surface history and 4 MiB for entrained bubbles. [Projected sunlight](Caustics.md) adds a 2048 × 2048 target (32 MiB) and transient 32-bit accumulation bins (16 MiB). Budget separately for solver buffers, meshes, host state and allocator overhead. These texture and bin sizes alone cannot predict peak memory use on a target device.

### A smaller CPU channel

For a 24 m × 12 m creek with 37.5 cm cells, run these commands. The two paths use the CPU solver. The mobile preview runs in Windows on the same desktop hardware.

```powershell
./Tools/creek.ps1 Profile -Scene Creek -Widths 64 -GridRows 32 -Portable -SkipBuild
./Tools/creek.ps1 Profile -Scene Creek -Widths 64 -GridRows 32 -MobilePreview -SkipBuild
```

Both runs completed 12.166667 simulated seconds on schedule. At three seconds they reported 49,561.982581 L with a ledger error of 0.000856 L. These are single-run median and p95 times in milliseconds over the same 240-frame window as above. UE 5.9.0, desktop CPU and GPU, 1920 × 1080, camera 0. CPU refresh includes updating the visible surface.

| Windows renderer | CPU integration | CPU refresh | GPU frame |
| --- | ---: | ---: | ---: |
| D3D12 SM6 | 0.0498 / 0.0891 | 0.0952 / 0.1415 | 3.532 / 4.298 |
| D3D11 ES3.1 preview, deferred fallback, mobile HDR | 0.0467 / 0.0678 | 0.0455 / 0.0627 | 1.628 / 2.182 |

Use [the portable tests](Portable.md) to check distortion and silhouettes. Measure sustained frame times on a physical device before choosing a grid size for it.

## Local measurements

The Forest Creek test compares the solver at `d3ab0cc` to the fused reduction at `228be52`. The scene, solver timestep budget and visual features were unchanged. Win64 UE 5.9.0 Development editor in game mode, D3D12 SM6, desktop GPU, offscreen 1920 × 1080, camera 0, Lumen and Nanite. These measurements isolate the kernel change before adding the wave maker.

Run `./Tools/creek.ps1 Profile -SkipBuild` with Python 3 after building each version. Use `-Widths 192,512` for a subset. Each grid runs in a fresh process at 1/30 simulated second requested per frame. The CSV profiler supplies 240 samples from frame indices 100 through 339. We ran the entire matrix three times per version, in baseline then optimized order. The table reports the median of the three run medians and the median of the three nearest-rank p95 values. Times are in milliseconds. Slot counts include copy-only slots after completion. An asynchronous summary at frame 90 reported 2.667 simulated seconds on the 512-wide run. The summary lags by design and is not a per-frame measure of completed work.

| Grid | Slots | Solver before | Solver after | Solver reduction | Solver p95 after | Surface after | GPU frame before | GPU frame after | GPU frame p95 after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 64 × 48 | 3 | 0.01350 | 0.00930 | 31.1% | 0.00980 | 0.00430 | 3.683 | 3.864 | 4.972 |
| 128 × 96 | 4 | 0.01850 | 0.01090 | 41.1% | 0.01150 | 0.00460 | 3.691 | 3.721 | 4.949 |
| 192 × 144 | 5 | 0.02370 | 0.01420 | 40.1% | 0.01480 | 0.00510 | 3.742 | 3.668 | 4.984 |
| 256 × 192 | 6 | 0.03090 | 0.01840 | 40.5% | 0.01900 | 0.00590 | 3.722 | 3.693 | 5.013 |
| 512 × 384 | 11 | 0.09010 | 0.06990 | 22.4% | 0.07050 | 0.00840 | 3.790 | 3.782 | 5.088 |

OpenWaterSolver includes preparation, the CFL signal reductions and integration. OpenWaterSurface includes a history copy, foam advection, wetness and texture output. CPU submission, summary readbacks and water drawing are separate. At 192 × 144 the optimized run medians were 0.051 ms for SingleLayerWaterDepthPrepass, 0.084 ms for SingleLayerWater, 0.552 ms for scene-wide LumenReflections and 6.155 ms for FrameTime. Timers can overlap.

The fused kernel lowered median solver time by 22–41% on this machine. Whole-frame changes were mixed. At 64 × 48 the median GPU frame time rose by 0.181 ms despite a solver saving of 0.0042 ms. Lighting and drawing dominate this scene. These figures cannot establish an FPS advantage over other products or predict mobile and console results. See [comparison methodology](ReferenceReview.md).

## Finishing a step early

We measured the effect of skipping unnecessary buffer copies at 2560 × 1440. These are offscreen Win64 UE 5.9.0 Development game-mode runs on a high-end desktop GPU, D3D12 SM6, camera 0, clear water, Lumen and Nanite. Screen percentage was 100 with dynamic resolution disabled. Both scenes used their default lighting and waves. Each configuration has three independent runs of 240 measured frames. Each run requested 1/30 s per frame and sampled the solver at frame 365. Every sample reported 12.166667 s scheduled and completed.

Compare `4ab4181` with `a83df05`. All times are in milliseconds. The median and p95 columns use the median of each of those statistics across the three runs. The surface pass covers texture and foam updates. Draw calls and reflections are outside the solver and surface passes.

| Scene and cells | Solver before | Solver after | Solver p95 after | Surface before → after | GPU frame before → after | GPU frame p95 before → after |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Creek 192 × 144 | 0.01440 | 0.01430 | 0.01480 | 0.0051 → 0.0051 | 6.478 → 6.444 | 8.678 → 8.651 |
| Creek 512 × 384 | 0.07010 | 0.05840 | 0.05960 | 0.0082 → 0.0095 | 6.609 → 6.587 | 8.759 → 8.807 |
| Cove 384 × 288 | 0.04180 | 0.04260 | 0.04440 | 0.0078 → 0.0078 | 4.319 → 4.542 | 5.030 → 8.683 |
| Cove 512 × 384 | 0.08820 | 0.08765 | 0.08990 | 0.0082 → 0.0080 | 4.429 → 4.626 | 5.135 → 7.352 |

The largest gain was 16.7% in the dense creek solver. The smaller creek barely changed. The default beach solver cost 1.9% more. An alternative shader that checked the simulation clock on a zero signal took 0.01470, 0.05900, 0.04280 and 0.08845 ms respectively. We retained the first version for the dense creek improvement. Whole-frame timings showed substantial variation, especially on the beach. These measurements do not establish a whole-frame speedup.

## Interval totals in Fern Falls

The original meter summed the whole grid with one 128-thread group. The new meter uses up to 128 groups and one small final pass to combine them. Its temporary buffer holds at most 2 KiB. We tested [the old pass](https://github.com/OpenLevelKit/OpenWater/commit/b4dfacbd599a32b896c7b480737cac398ac8e6c4c29628e0ddf03d25b351a51b) and [the interval version](https://github.com/OpenLevelKit/OpenWater/commit/052bea1efeeb526f266ab41b8bda3fc0d79122eb8001c86f8a0c65739e113278) with the [Fern Falls profile command](Falls.md#reproduce-the-short-release). The same desktop GPU and native 1440p settings as above were used. All runs finished 12.166667 s of scheduled simulation. Slot counts come from the domain and include the higher impact speed at the waterfall.

Values are milliseconds, with three runs per grid and version. Solver and GPU frame medians use 240 samples per run. Meter medians and p95 use the 30 active frames within each run. The table reports the median across runs.

| Grid | Slots | Meter median | Meter p95 | Solver median | GPU frame median |
| --- | ---: | ---: | ---: | ---: | ---: |
| 288 × 216 | 10 | 0.07825 → 0.00920 | 0.0871 → 0.0162 | 0.03450 → 0.03460 | 4.334 → 4.345 |
| 512 × 384 | 16 | 0.23660 → 0.01050 | 0.4951 → 0.0201 | 0.09740 → 0.09800 | 4.584 → 4.444 |

On reporting frames the meter took 88.2% and 95.6% less GPU time respectively. The solver medians rose 0.3% and 0.6%. Whole-scene timing moved in opposite directions. The [long-flow regression](Numerics.md#interval-accounting) measures accuracy separately.

## Compare GPU profiles

Use `./Tools/creek.ps1 Profile -Scene Shore -Widths 384 -Height 1440 -Runs 3 -SkipBuild`. Save the resulting `build/Shore/1440p/profile-384.json` before rebuilding and repeating the command. Pass the two paths to `python Tools/profile.py --compare before.json after.json`. The output gives the percentage change in median and p95 time for each pass. A negative number means less time. The tool rejects mismatched configurations and nonpositive timings. Keep source revisions with your results and inspect individual runs in the per_run_milliseconds array. A short benchmark cannot establish what will happen on other GPUs.

## Nanite pines

The 192 × 144 Forest Creek scene initially reported a virtual shadow map marking queue overflow for non-Nanite meshes. We changed just the two pine meshes and their material usage flags in [the asset commit](https://github.com/OpenLevelKit/OpenWater/commit/84232589bee1fc7b0f25411aa17f423f5c280c4a7603bcb4d8d136337b3f5c6d). The trees use Nanite with Preserve Area to keep the canopy from thinning as triangles drop away. See [Epic’s foliage guidance](https://dev.epicgames.com/documentation/unreal-engine/working-with-naniteenabled-content) for the limitations of masked cards.

Using the same native 1440p camera, driver, solver and three-run method as above, GPU frame medians were 6.419, 6.513 and 6.444 ms before and 5.034, 5.030 and 5.063 ms with the Nanite pines. The warning disappeared. The median GPU frame time decreased by **21.9%**. The median of the GPU p95 values went from 8.651 to 6.193 ms. The Nanite visibility buffer itself took longer, from 0.282 to 0.537 ms at the median. These are measurements for this particular forest and hardware. The N key changes all three groups at once and cannot isolate the pine change.

## Repeated scenery

WaterLab groups fixed placements by mesh and material in [instanced static mesh components](https://dev.epicgames.com/documentation/en-us/unreal-engine/instanced-static-mesh-component-in-unreal-engine). Foliage, wet materials and the N key still work per group. The validation counts all placements on components whose scene proxy is actually using Nanite. The 696 scenery placements at Driftwood Inlet now use 19 components. With the same camera, a 320 × 180 area reduction of the two 1080p images gave a mean absolute channel difference of 0.0415 on a 0–255 scale.

Early runs in separate builds were mixed. For example, GPU time on the 384-wide inlet increased from 4.132 to 5.593 ms, while at width 512 it changed from 4.116 to 4.088 ms. To control for run order we repeated the 384-wide comparison with both placement modes in one temporary instrumented build. The eight fresh processes ran in order ABBA BAAB, with A for separate actors and B for grouped instances. Each used the same camera, 2560 × 1440 at 100%, 384 × 288 cells, clear water, Gentle waves, daylight, Lumen and Nanite. Win64 UE 5.9.0, D3D12 SM6, desktop GPU. Each playback run used 240 frames. All reached 12.166667 s by frame 365.

| Measurement in ms | Separate actors | Instances |
| --- | ---: | ---: |
| Placement and registration once | 28.363 | 1.444 |
| Game thread median | 1.7246 | 1.4466 |
| Frame time median | 6.4013 | 5.4836 |
| Frame time p95 | 7.3114 | 6.3384 |
| GPU median | 4.1427 | 4.0575 |
| GPU p95 | 4.9956 | 4.8142 |
| Solver median | 0.04360 | 0.04365 |

The one-time timer adds up the host's placement calls and final component registration, excluding asset loads and shader compilation. Playback values take the median of each statistic across four runs of each mode. Frame medians in run order were 9.953, 6.815, 5.323, 6.318, 5.478, 6.485, 6.255 and 5.489 ms. The first pair ran slower in both modes. We kept instancing for the lower setup cost and lower game-thread and frame medians here. Solver cost barely changed. The alternate actor path and setup timer were removed after this comparison.

## Image checks

The 0.3 camera 0 captures use 1920 × 1080 output on the same desktop GPU. The table gives mean absolute RGB differences from the Lumen render in levels out of 255. Every capture uses the same fixed simulation steps within its scene. The [image tests](../Tools/check_render.py) measure the water and land separately after downsampling to 320 × 180.

| Change | Forest Creek water | Forest Creek land | Tidepool Cove water | Tidepool Cove land |
| --- | ---: | ---: | ---: | ---: |
| Same settings, new process | 0.12 | 0.11 | 0.02 | 0.18 |
| Water reflections off | 34.81 | 0.15 | 59.41 | 0.03 |
| Nanite fallback meshes | 5.83 | 25.25 | 1.07 | 10.12 |

The fallback test includes the masked pine canopy, which changes both the visible foliage and the shadows it casts. These values help distinguish a visible setting change from run-to-run variation. They do not measure physical accuracy. The shore test also checks an area below the incoming crest. The wet bed used to glint through the water, creating repeated bright patches. The sand material now fades the exposed film's specular response between 4 and 105 mm of water depth. At the same pre-adjustment light angle the patch's bright fraction dropped from 27.3% to zero. The test allows up to 9% under the default lighting.

## Rebuild art assets

The source project contains the required uassets. To rebuild them, first back up any edited generated graphs. The following example expects UE_59_ROOT to contain Engine. It uses Blender 5.3 and UE editor Python. Fetching the [source scans](ThirdParty.md) needs an internet connection and access to Poly Haven. The import skips assets already present. The graph builder replaces expressions on its named materials. Unreal may log a missing Single Layer Water input while the graph is being assembled. Check the completed graph in a fresh process using Compare. That script rejects material compile failures.

```powershell
./Tools/lab.ps1 Build
python Tools/fetch_scene.py
blender -b -t 4 -P Tools/prepare_meshes.py
$editor = "$env:UE_59_ROOT/Engine/Binaries/Win64/UnrealEditor-Cmd.exe"
& $editor "$PWD/WaterLab.uproject" -unattended -RenderOffscreen "-ExecutePythonScript=$PWD/Tools/import_scene.py"
& $editor "$PWD/WaterLab.uproject" -unattended -RenderOffscreen -AllowCommandletRendering -run=pythonscript "-script=$PWD/Tools/build_materials.py"
./Tools/creek.ps1 Compare -SkipBuild
```
