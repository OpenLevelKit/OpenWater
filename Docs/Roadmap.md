# OpenWater development plan

The 0.3 development build includes a [GPU-resident solver](Numerics.md), asynchronous point samples and [segment traces](Queries.md), a [Single Layer Water renderer](Rendering.md), a playable creek, [Fern Falls](Falls.md), [Tidepool Cove](Shore.md), [Driftwood Inlet](Ocean.md), [underwater views](Underwater.md), [moving pressure wakes](Wakes.md), [a sliding tank](Motion.md) and native editor tools. Keep physics, appearance and gameplay sampling independently testable.

See the [capability checklist](Limitations.md) for geometry, queries, platform constraints and the evidence needed to close each gap.

## Coverage today

| Target | Evidence | Next check |
| --- | --- | --- |
| Windows UE 5.9.0 | Win64 Development editor and ten cooked views covering the GPU and CPU creek, moving tank, paired basins, waterfall, inlet, launch, daylight cove, sunset and underwater. [Two sequences](Ripples.md#check-the-windows-build) check 120 frames in the staged game. Isolated plugin built for Win64 Editor, Game Development and Shipping. D3D12 SM6, D3D11 SM5 and Vulkan SM6 simulation tests on a desktop GPU | Check an older GPU, longer play sessions and Shipping gameplay |
| Android and iOS | Portable CPU solver and [creek, waterfall, beach, inlet and launch in the Windows ES3.1 preview](Portable.md). No device builds tested | Start with 32×24 at a capped update rate. Measure thermal throttling, memory and battery on physical devices. Compare baked flow maps |
| Xbox and PlayStation | No platform builds or certification results | Establish supported Unreal versions, platform SDK access and device-specific budgets with licensed developers. Treat PS4 as a separate feasibility question |
| Lumen and Nanite | Fixed-camera tests for the creek, waterfall, inlet, launch and beach. Lumen reflection and indirect lighting controls. Nanite and fallback proxies checked for rocks, timber and pines | Test older drivers, temporal stability, distance-field precision and mapped terrain collision |
| [Hardware tracing](RayTracing.md) | Opt-in D3D12 hardware Lumen and path-traced stills with resident displacement, matched flat, moving and fixed-scene controls | Check other DXR drivers, packaged projects and ray culling at distance |
| Other RHIs | Shader permutations gated at SM5 or above | Investigate [Windows graphics diagnostics](Rendering.md#windows-graphics-backends), run Metal parity and validate shader support and fallback selection on device |

## Windows mobile preview

`./Tools/lab.ps1 Capture -MobilePreview -GPU -SkipBuild` requests GPU diagnostics in a Windows D3D11 ES3.1 preview world. The renderer check requires ES3.1 in the engine log. The simulation check requires the CPU path, a 32 × 24 grid, time progress, positive volume and relative volume error below 0.00002. Capture waits for shader compilation and samples the view between the HUD bars to reject a blank scene. To exercise each diagnostic case after a build, run the following in PowerShell.

```powershell
0..6 | ForEach-Object { ./Tools/lab.ps1 Capture -MobilePreview -GPU -SkipBuild -Scene $_ }
```

All seven cases rendered and passed on Windows with UE 5.9.0 and a high-end desktop GPU. At 1.433333 s the 32 × 24 sink breach held 36.186876 L with 0.00000020 L of ledger error. The river held 23033.903050 L with −0.00177417 L of error. The Windows ES3.1 preview covers renderer compatibility and fallback selection only.

The plugin's `CanUseGPU` checks the current world and hardware. Pass true to require the resident surface, material and supported texture formats. WaterLab uses a small grid on new domains when compute is unavailable. Existing actors keep their chosen resolution. The diagnostic preview uses a simple unlit material and CPU vertex colors. Forest Creek also has a [64 × 48 CPU surface](Portable.md) with Single Layer Water, current and wind detail. Three coastal scenes use a 96 × 72 grid with a joined horizon, transported foam and wet sand. Fern Falls uses the same dimensions to receive a fixed discharge from a finite airborne sheet. The [desktop mobile preview](https://dev.epicgames.com/documentation/en-us/unreal-engine/unreal-engine-creating-mobile-games) cannot measure phone GPU time, memory, battery or thermal constraints.

## Next engineering milestones

1. **Establish budgets on more devices.** Run comparable CPU, diagnostic GPU and resident workloads on lower-cost hardware. Compare calibrated results across frame rates. Measure work backlog, CPU submission, memory, GPU timings and how long probes take to arrive. Test mobile at reduced grid sizes and disable expensive optical detail where necessary.
2. **Validate the renderer in motion.** Compare high-contrast reflections, rock contact, foam persistence and wetness across camera distances and frame rates. Check previous-frame displacement, anti-aliasing and specular shimmer. Evaluate adaptive near-camera meshes for larger domains.
3. **Connect larger rivers and coasts.** Build on the prescribed-stage boundary and [three-tide regression](Ocean.md). Measure reflection at oblique angles. Add conservative exchange between resolutions and spectral offshore waves. Test transfers across domain seams and rock wakes. Review public research and the [Crest ocean project](https://github.com/wave-harmonic/crest) for comparisons. Reimplement from specifications and record provenance.
4. **Extend falling and pouring liquid.** The waterfall and small pour use a fixed lip, ballistic flight and a volume ledger. Add an oriented moving cup, an upstream withdrawal and collision along the trajectory. Evaluate a local 3D particle/grid solver for splashing and overturning. Coffee currently uses different optical coefficients. Treat viscosity, carbonation and mixing as separate properties.
5. **Harden gameplay and automation.** Measure [buoyancy](Buoyancy.md) at different readback delays and test conservation for two-way interaction. Add replayable input timelines, saved scenarios, undo-safe editing, accessible mobile controls and headless numerical baselines. Run a packaged-game matrix on licensed machines. Keep proprietary platform details out of public logs.

Each milestone should have a small reproducible scene, a numerical acceptance criterion, a visual comparison and measured platform costs.
