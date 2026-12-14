# Visual targets for OpenWater

We watched public demonstrations as viewers. These observations describe what appears in a frame. The examples do not establish how the publisher implemented a feature. The project contains original simulation and material code. No competitor media, Blueprints or game files are required to build or test OpenWater.

## What to look for

| Public example | Observation | Test for OpenWater |
| --- | --- | --- |
| [Cliff rapids](https://imaginaryblend.com/wp-content/uploads/2022/04/river3.jpg) | White wakes follow the edges of rocks. Long streaks of clearer water separate the wakes. | Follow foam downstream past a rock. Confirm it arrives later than the pulse, thins over time and does not appear on dry terrain. |
| [Beach still](https://imaginaryblend.com/wp-content/uploads/2022/04/Screen_007.jpg) and [coast sequence, 0–11 s](https://imaginaryblend.com/wp-content/uploads/2023/05/2023-05-25-19-34-38.mp4) | A patchy band of white water travels shoreward. A thin line remains where the water meets the sand. Shallows and distant water have different colors. | Track the last wet cell through several cycles. Check advancing and retreating fronts, persistence of wet sand and conservation of volume. Compare the same view in motion. |
| [Breaking wave, 1.5–7 s](https://imaginaryblend.com/wp-content/uploads/2023/05/2023-05-25-16-39-15.mp4) | A lip curls over a pocket of air and collapses. | A single height field can steepen and run up a slope. An overhang requires additional geometry or another solver. Test the transferred water volume and impact location separately. |
| [Board and obstructions, 0–4 s](https://imaginaryblend.com/wp-content/uploads/2024/11/2024-11-18-12-04-27.mp4) and [surface intersection](https://imaginaryblend.com/wp-content/uploads/2023/05/2023-06-06-11-39-21.mp4) | Sheets of foam separate around moving shapes. Light patterns move below the surface. | Compare the [survey launch](Wakes.md) against its pressure-free control and measure the trail behind the stern. Rigid body contact, dynamic obstacles and transmitted light around the hull need separate tests. |
| [Waterline crossing, 0–12 s](https://imaginaryblend.com/wp-content/uploads/2023/05/2023-03-15-16-21-35.mp4) | The camera crosses the surface. The distant scene loses contrast underwater. | Test a slow camera crossing with a target at fixed depth. Watch for a one-frame gap between the surface mask and underwater extinction. |
| [Coast adjustment](https://imaginaryblend.com/wp-content/uploads/2023/05/2023-05-25-20-49-09.mp4) | The shore can be inspected from above as the waterline changes. | Give agents a repeatable camera and numeric probes along a transect. Confirm playback, manual stepping and reset agree. |

The [shore probes](Shore.md), [inlet exchange](Ocean.md), [underwater controls](Underwater.md) and [finite waterfall](Falls.md) now exercise different parts of these targets. Each has a repeatable camera or measurement. The inlet can export a river's supply and take in the tide. [Breaking crests](Breakers.md) can shed airborne water. Resolving a continuous curling lip still requires additional geometry. The underwater test checks a split view and rendered transitions, with screen-space limits on reflection and refraction.

See Imaginary Blend's [gallery](https://imaginaryblend.com/2021/09/26/fluid-flux/), [2.0 demonstrations](https://imaginaryblend.com/2023/05/25/fluid-flux-2-0-release-notes/) and [3.0 demonstrations](https://imaginaryblend.com/2024/11/21/fluid-flux-3-0-release-notes/) for context. This list defines evaluation targets. See [current coverage](Roadmap.md) for implemented features.

## How to compare performance

The [vendor table](https://imaginaryblend.com/2021/09/26/fluid-flux/) reports 320–380 FPS for River and 260–310 FPS for Island on an RTX 3080 at 2560 × 1440. Those are whole-scene figures. OpenWater's [local profiles](Rendering.md) use a different machine, renderer configuration and workload, including when both render at 2560 × 1440. Comparing the two would give an unreliable ranking.

1. For internal comparisons record the commit, driver, GPU, Unreal version and build, RHI, camera, output and internal resolution, simulation extent, grid, requested and completed simulation time, lighting and reflection modes.
2. Compare the same deterministic workload at the same image quality. Warm the shader cache. Capture multiple runs and publish per-pass medians, p95s, whole-frame times and any simulation backlog. Separate logging, readbacks and presentation from integration costs. Never use offline movie playback rate as an FPS result.
3. Before comparing with another product, run authorized builds on the same physical machine with matching inputs, settings and feature coverage. Show both motion and stills, record any mismatch and include the cost of equivalent effects. A missing effect or a simulation that falls behind invalidates a speed claim.
