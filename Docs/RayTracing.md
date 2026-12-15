# Hardware Lumen and path-traced water

Use **Hardware Lumen** for moving scenes on a compatible D3D12 SM6 GPU. Use the **path tracer** for stills when you want to study the shape of a refracted rock, light through a crest or a reflection beyond the edge of the screen. Both read the evolving field on the GPU. Standard WaterLab runs keep their original renderer and mesh.

Epic lists [Single Layer Water in the path tracer](https://dev.epicgames.com/documentation/en-us/unreal-engine/path-tracer-in-unreal-engine) as experimental. This workflow targets the installed Windows UE 5.9 editor and a DXR GPU. It leaves the project's engine settings unchanged.

For a matched comparison, the standard WaterLab run starts with project ray tracing disabled. The preference `r.Lumen.HardwareRayTracing` can still read 1 in this run. [Capture checks](../Tools/render_checks.ps1) require the renderer startup log to confirm the actual state. The hardware view must also report hardware Lumen and a displaced ray mesh. The path-traced control must report the switch to path tracing and its final sample count.

## Try it

Run from the repository root. The first command builds WaterLab. Click **Detail** in the comparison to examine the crest on the beach or the submerged rock at the waterline.

```powershell
./Tools/creek.ps1 Play -Scene Shore -RayTracing
./Tools/creek.ps1 Capture -Scene Shore -Frame 343 -RayTracing -SkipBuild
./Tools/creek.ps1 Capture -Scene Shore -Frame 343 -PathSamples 96 -SkipBuild
./Tools/creek.ps1 Capture -Scene Shore -Frame 343 -PathSamples 96 -RawPath -SkipBuild
./Tools/creek.ps1 Capture -Scene Shore -Frame 343 -Underwater -PathSamples 96 -SkipBuild
python Tools/validate.py --suite rays --skip-build
Start-Process ./build/Shore/RayTracing/index.html
```

`-RayTracing` applies to Play, Capture, Profile and Reel. The launch enables skin-cache shaders and ray tracing. Hardware Lumen remains a real-time lighting system. Its Single Layer Water refraction is still screen-space. Changing Lumen's tracing backend alone leaves that refraction model intact.

`-PathSamples` accepts 1–4096 samples per pixel for Capture. It enables ray tracing, freezes the WaterLab camera, launch, floating body and water after the requested simulation step, and switches the view to path tracing. The capture uses five bounces and denoising. The daylight coast uses a reference atmosphere. The creek, falls and sunset keep their forest or evening environment lighting. The camera can see those cubemaps, so the sky light processes them at 1024 pixels per face for offline stills. The view above the waterfall faces the forest canopy. Hardware Lumen is off during this warm-up. The waterline shot omits the real-time underwater overlay to avoid applying transmission twice. The output folder includes `NoView` in this case. Use enough samples for your shot.

## Match a frame from a film

Use `-FilmFrame` with Capture to select one of the 480 frames in a full film. Frame numbers start at zero. Choose the same scene and options as the film. The still replays the simulation, follows the camera through cuts and uses the same changes in light. Each run simulates through the selected step. Use `-Frame` instead when the number refers to a simulation step at a fixed camera.

```powershell
./Tools/creek.ps1 Capture -Underwater -FilmFrame 0 -SkipBuild
./Tools/creek.ps1 Capture -Underwater -FilmFrame 0 -RayTracing -SkipBuild
./Tools/creek.ps1 Capture -Underwater -FilmFrame 0 -PathSamples 96 -SkipBuild
./Tools/creek.ps1 Capture -Scene Shore -Breakers -FilmFrame 248 -PathSamples 96 -SkipBuild
```

The launcher converts each film index into a simulation step. After a 150-step warm-up on Shore and Inlet, each of the four shots starts with 30 settling steps and records 120 frames. Other scenes start straight into the first shot's settling steps. WaterLab checks the inverse mapping and logs the index, step, camera and light. In the dive, film frame 0 is step 181. The first cut takes the film from step 300 to 331. The sunset breaker at film frame 248 is step 489. On the way to that shot the path tracer must switch the existing skylight to the 1024-pixel cube used for a direct sunset launch.

Open `build/Shore/RayTracing/index.html#opening` after the rays suite. Choose **Detail** to inspect the near rock. Use `#crest` for the breaker. The `breaker_foam` results measure [streaks on the face of the wave](Ripples.md#foam-on-a-steep-wave) in all three renderers at film frame 248. For an earlier and revised shader at frame 250, select **Both path traced** in the [foam comparison](../Tools/compare.html#face).

The `opening` report checks the vertical [rock edge](Ripples.md#the-straight-edge-below-the-near-rock), exposed face, sand and contrast for all three renderers at the same pose. The path tracer sees a brighter, greener bed. Its image comes from refracted rays, so the tests measure the silhouette separately from color.

The `film_replay` check compares each hardware Lumen still with the corresponding hardware Lumen film and the very next frame. On 320 × 180 area averages, mean absolute RGB differences must stay within one level across the image and two around the water. Each error must also be less than half the distance to the following frame. At 1080p on a high-end desktop GPU with UE 5.9.0, the first run measured 0.091 levels in the water by the rock and 4.829 against the next frame. At the breaker those errors were 0.043 and 15.554. Independent runs vary with lighting history.

## What the rays hit

The GPU writes height and currents into the same textures the water material already reads. A procedural mesh can appear displaced in rasterization and still present a flat sheet to a ray. OpenWater builds a transient conventional static mesh with full-precision UVs, marks its movable component for world position offset in ray tracing before registration and binds the existing dynamic material. The offshore mesh uses the same technique. The ray geometry follows the field and the short wind waves without copying the grid to the CPU. Nanite remains available on the surrounding terrain props and trees.

The bed, falling sheets, spray and sample launch use the same buffer builder. Static parts skip ray displacement. Moving parts preserve the two UV sets, seed colors and tangent basis used by their materials. The procedural root keeps the sections for switching back and suppresses its draw proxy. This prevents duplicate draws and avoids the procedural index buffer state errors seen in UE 5.9 with D3D12 validation. The component tag `OpenWater.Surface` identifies the water grids separately from the bed and effects.

Use [ControlWater](Automation.md) with `resident`, followed by `ray_mesh`. Check `stats.bRayTracingSurface`. Use `procedural` to switch back. Blueprint exposes **Set Ray Tracing Surface**. A missing resident field, unavailable hardware or disabled static mesh WPO returns false. The mesh is created once per activation. Activate during setup, away from time-critical gameplay.

The path-traced shader increases scattering with the square of the local foam amount. `PathFoamScatter` defaults to 0.045 per centimetre. A 5 mm transition reduces the mirror-like step at the outer edge of a film of water. These are appearance approximations. They do not move mass, resolve bubbles in 3D or replace a simulation of an overturning wave.

## How to verify it

The optional `rays` suite runs native engine and MCP tests, renders 30 images at 1920 × 1080 from nine views and builds a [comparison](../Tools/check_rays.py) with the measured changes in `build/Shore/RayTracing/comparison.json`. It also measures [120 moving frames with hardware Lumen](Ripples.md#compare-the-same-motion-across-renderers) as the camera passes the near rock and the sun catches the breaking waves. Another [120 frames of Forest Creek](Ripples.md#the-stone-in-forest-creek) check the outline of a stone through water. The final 120 frames track [sunlight under a moving boat](Ripples.md#resident-gpu-water). At frame 135, `creek_stone` in the comparison report covers hardware and standard Lumen. The path-traced image is a visual reference for that shot.

- The beach view compares standard Lumen, hardware Lumen, path tracing and three controls. `-RawPath` skips denoising. `-FlatControl` disables ray displacement on both tagged grids after the wave has advanced. It preserves the materials, field and auxiliary geometry. Frame 247 changes wave phase. The bank and sky should stay fixed in both controls.
- The waterline view shows how the three renderers treat the submerged rock. The sky lights and reflection paths differ. Compare geometry and motion separately from tone.
- Sunset, Driftwood Inlet, Forest Creek, Fern Falls and the Survey Launch buoy each compare all three modes. Look through the water at lit gravel, into the shade beneath the shelf, and along the foam trailing the wake. The suite checks the water color and, for the forest and sunset, contrast and exposure.
- Check the actual path sample count in the renderer, the frozen solver schedule and both ray meshes. The offline capture forces synchronous shader and ray pipeline compilation. A cold shader test rendered the default checkerboard despite reaching 96 samples. The suite checks the water color in every frame, including the controls.
- A failure to trace the offshore waves, a dry crest or a bright discontinuity across the wet sand fails the image test. The tests are specific to this clear-water shot.

On UE 5.9.0-61469031, Windows, desktop GPU, D3D12 SM6, the frame 343 beach crest changed by about 24 levels out of 255 against the flat control and 38 against the earlier wave. Offshore changes were about 25 and 15. The fixed bank changed by less than one level. Comparing the denoised image with the raw samples, all five test regions stayed within one level on average. The wet-sand edge test fell from 21 to about 5.5 levels. The wave measurements use differences in area-averaged RGB. The sand edge uses native-resolution luminance. They test sensitivity to the correct changes.

At frame 135 of Forest Creek, replacing the forest skylight with the reference atmosphere darkened the gravel below the water to 65 of 255 on average. The forest preset gave 125. The green channel standard deviation was about 26 in both views.

A separate development control compared the ray mesh with a mesh constructed from the GPU snapshot and matching wind displacement. At 960 × 540 and 48 samples, after a 2.5 px Gaussian filter the mean absolute crest error was 1.53 levels at frame 343 and 0.49 at frame 247. The flat control differed by 21.0 at frame 343. This diagnostic used an earlier material. The automated suite requires no frozen CPU mesh.

## Cost and limits

On the machine above, a 384 × 288 Tidepool Cove launch spent 8.9 ms constructing the field and bed and 3.8 ms constructing the offshore surface. Offshore bed setup is outside that timer. In a comparison with the bed unchanged, the two surface meshes took 6.4 and 4.2 ms using the direct builder and 254 and 184 ms using mesh descriptions. The direct builder writes one indexed LOD with the existing tangents and UVs. At frame 343, 96 samples, the two path-traced images matched pixel for pixel. Hardware Lumen differed by 0.23 levels per channel on average across the frame. Those timings are game-thread setup costs only. Ray geometry also costs memory and GPU time as the surface changes. Profile on the target machine.

```powershell
./Tools/creek.ps1 Profile -Scene Shore -RayTracing -Widths 384 -Runs 3 -SkipBuild
```

The log checks the active mode. Each JSON records the ray surface and hardware Lumen flags. Keep the renderer, resolution, camera and quality settings fixed for regression comparisons. The path tracer waits for the renderer and reads sample counts on the render thread. This synchronization occurs only during still capture.

Hardware Lumen stills and `-RawPath` stills run with D3D12 RHI validation. In this engine build, enabling validation on denoised stills also reported texture state errors inside the path tracer's spatial denoising pass. The errors occurred with both the default NNE and the optional OIDN backend. The suite checks denoised output against a validated 96-sample raw still. It does not validate the denoiser's internal resource transitions.

Test your project's ray culling distances, geometry budgets, fallback meshes, sky, transparent objects, moving particles and underwater camera separately. The controls here do not qualify every combination of translucency or off-screen geometry, nor other platforms, packaged DXR games or movie rendering.
