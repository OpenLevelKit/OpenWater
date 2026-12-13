# OpenWater development plan

The 0.3 development build includes a [GPU-resident solver](Numerics.md), asynchronous point samples, a [Single Layer Water renderer](Rendering.md), a playable creek, [Tidepool Cove](Shore.md) and native editor tools. Keep physics, appearance and gameplay sampling independently testable.

## Coverage today

| Target | Evidence | Next check |
| --- | --- | --- |
| Windows UE 5.9.0 | Win64 Development editor and cooked standalone creek. D3D12 SM6 and D3D11 SM5 simulation tests on desktop GPU. Five D3D12 grid profiles | Check an older GPU, longer play sessions and a Shipping build |
| Android and iOS | CPU grid is portable C++20. No device builds tested | Start with 32×24 at a capped update rate. Measure thermal throttling, memory and battery on physical devices. Compare baked flow maps |
| Xbox and PlayStation | No platform builds or certification results | Establish supported Unreal versions, platform SDK access and device-specific budgets with licensed developers. Treat PS4 as a separate feasibility question |
| Lumen and Nanite | Five fixed-camera renders, Lumen reflection and indirect lighting controls, render proxies verified for Nanite and fallback rocks and logs | Test older drivers, temporal stability, distance-field precision and mapped terrain collision |
| Other RHIs | Shader permutations gated at SM5 or above | Run parity on Vulkan and Metal. Check shader support and fallback selection on device |

## Next engineering milestones

1. **Establish budgets on more devices.** Run comparable CPU, diagnostic GPU and resident workloads on lower-cost hardware. Compare calibrated results across frame rates. Measure work backlog, CPU submission, memory, GPU timings and how long probes take to arrive. Test mobile at reduced grid sizes and disable expensive optical detail where necessary.
2. **Validate the renderer in motion.** Compare high-contrast reflections, rock contact, foam persistence and wetness across camera distances and frame rates. Check previous-frame displacement, anti-aliasing and specular shimmer. Evaluate adaptive near-camera meshes for larger domains.
3. **Connect rivers and coasts.** Add transmissive and prescribed-stage boundaries, conservative exchange between resolutions and spectral offshore waves. Test reflected energy, water balance, rock wakes and river discharge into a tidal basin. Review public research and the [Crest ocean project](https://github.com/wave-harmonic/crest) for comparisons. Reimplement from specifications and record provenance.
4. **Handle falling and pouring liquid.** Start with volume-accounted ballistic parcels between a lip and an impact patch. Add an oriented moving cup and a waterfall. Track stored + airborne + landed + drained volume throughout. Evaluate a local 3D particle/grid solver for splashing and overturning. Coffee currently uses different optical coefficients. Treat viscosity, carbonation and mixing as separate properties.
5. **Harden gameplay and automation.** Use the probe API for buoyancy. Add replayable input timelines, saved scenarios, undo-safe editing, accessible mobile controls and headless numerical baselines. Run a packaged-game matrix on licensed machines. Keep proprietary platform details out of public logs.

Each milestone should have a small reproducible scene, a numerical acceptance criterion, a visual comparison and measured platform costs.
