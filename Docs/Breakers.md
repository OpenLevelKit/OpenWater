# Breaking waves

A steep wave can throw water ahead of the crest, briefly leaving air between that water and the surface below. OpenWater tracks small groups of droplets in flight. You can turn on this exchange on a CPU or a resident GPU. Both the resident and portable surfaces draw the spray. The feature is opt-in.

![Water thrown past the reef and across two wave fronts in Tidepool Cove](tidepool-breakers.jpg)

## Try it

Run these from the project root with the UE 5.9 Windows toolchain. The first command builds the sample. Use the second command to compare identical camera positions at 7.03 simulated seconds.

```powershell
./Tools/creek.ps1 Play -Scene Shore -Camera 1 -Breakers
./Tools/creek.ps1 Breakers -SkipBuild
./Tools/creek.ps1 Reel -Scene Shore -Breakers -SkipBuild
```

Open `build/Shore/Breakers/Check/index.html`. Switch to **Spray hidden** to isolate just the airborne material. Both views contain the same water at the same clock. **Wave maker off** keeps the same beach and wind with the physical driver at rest. The 16-second reel is in `build/Shore/Breakers/OpenWaterShore.mp4`.

For the CPU renderer run the same comparison with either command below. The [portable water](Portable.md) check uses the same positions, volume accounting and image regions. At a grid spacing of 25 cm each parcel carries 0.3662 L. The number of parcels and trajectories differ from those on a 6.25 cm grid.

```powershell
./Tools/creek.ps1 Breakers -MobilePreview -SkipBuild
./Tools/creek.ps1 Breakers -Portable -SkipBuild
```

Open `build/Shore/MobilePreview/Breakers/Check/index.html` or `build/Shore/Portable/Breakers/Check/index.html` and compare the two crests against **Spray hidden**.

Use `-Breakers` with Shore or Inlet in Play, Capture, Reel or Profile. `-HideBreakers` keeps the physics active without allocating a display texture. Omit both switches to run the original height field. The showcase settings belong to WaterLab.

## Control and measurement

In Blueprint call **Set Breaking Waves** on the domain. The agent equivalent is `SetBreakingWaves` with `id`, `enabled` and optional `drawSpray`. Set `enabled` to true and `drawSpray` to false to hide the jets. Disabling launches allows any water in flight to land. A reset clears flight data and keeps the preferences. A CPU or GPU handoff carries both reservoirs.

Read `bBreakingWaves`, `bBreakerSprayActive`, `FlyingParcels` and `BreakerLitres` in **Get Water Stats**. These use the completed sample clock. The live GPU meter is asynchronous. An explicit sync waits for an exact snapshot. See the [MCP lake experiment](Automation.md) for a repeatable example.

**Litres already includes airborne breaker water.** A parcel's launch and landing are internal transfers. Neither records an external source or drain. The independent [pour supply](Falls.md) enters the grid ledger only on delivery. Probes, traces and buoyancy use the grid surface.

## What the simulation represents

The design draws on two public results. [Thürey and colleagues](https://cgl.ethz.ch/Downloads/Publications/Papers/2007/Thue07b/Thue07b.pdf) use local wave shape and movement to identify breaking regions. [Chentanez and Müller](https://matthias-research.github.io/pages/publications/hfFluid.pdf) describe exchanging mass and momentum between a height field and particles. The criteria, sampling pattern, numerical limits and renderer here are OpenWater's own approximations.

1. The [CPU reference](../Plugins/OpenWater/Source/OpenWater/Public/OpenWaterBreakers.h) selects one fixed site per complete 2 × 2 block. The site must have at least 8 cm of water and four wet neighbours. Launch requires surface slope at least 0.36, compression at least 1.2 per second and an advancing downhill flow. A stationary slope, diverging front or dry cliff cannot launch.
2. The height field gives up depth and horizontal discharge. Depth is rounded to increments of 1/131072 m, capped at 768 increments per launch. At the cove's 6.25 cm spacing this moves about 19.5 mL per parcel. The same signed horizontal momentum returns at impact. The launch angle is an empirical estimate. The model does not conserve total mechanical energy.
3. The flight follows gravity in domain coordinates. Collision samples the bed at half-cell intervals and tests the moving free surface at the completed batch time. An exit is credited to the nearest boundary cell, even with an open ocean edge. A flight is recaptured after at most 0.9 simulated seconds. Use small regular updates for fast fronts. Grouping many steps into one call can change the launch count or miss a brief water contact.
4. The [GPU flight pass](../Plugins/OpenWater/Shaders/OpenWaterBreakers.usf) evaluates all sites against the same field. Signed integer atomics collect simultaneous transfers. A second pass applies the sums. Solver time debt carries across batches. The ordinary 16-byte meter becomes 32 bytes while tracking flight, with no per-frame grid readback.
5. A compact texture stores local position, age, velocity and a stable site seed. Its two texels per record drive a lit, translucent [material](../Tools/BreakerMotion.hlsl). The display holds up to 8,192 visible records. Clipping excess draw records leaves the simulation intact. Slot order changes, so look for a positive age rather than treating a draw index as an identity.

This captures detached whitewater, including flight above a lower surface. The grid still has one wet height per cell. It does not resolve a connected overturning sheet, an air pocket, trapped pressure, droplets colliding with each other or arbitrary scene geometry above the sampled bed. Thin obstacles need enough bed resolution.

## Regression checks

For vertical streaks below a crest, [compare the two materials](../Tools/compare.html#face) and [measure foam on the moving wave](Ripples.md#foam-on-a-steep-wave). These checks use the live grid under the spray.

- `./Tools/test.ps1` tests rest, diverging flow, signed momentum, recapture, gravity and interception by a raised bed at 30, 60 and 120 Hz.
- `OpenWater.GPU.Breakers` tests a simulation already behind schedule, a pause, a snapshot, reupload and 42 simultaneous landings in one cell. The reference compares every launch site and its stored momentum.
- `OpenWater.GPU.BreakerDraw` reads the two-texel records after hiding and restoring the display and matches each position and velocity to a simulated parcel. It checks retirement and restart.
- `./Tools/lab.ps1 MCP -SkipBuild` hands an active resident lake to the CPU. In the reference run 31 parcels carried 2.838 L and returned to the lake within one second.
- [The image check](../Tools/check_breakers.py) tests both breaking crests, the unchanged sky and sand, the paired volumes and the quiet cove. The reference shot had 535 parcels carrying 10.44 L. The hidden and visible ledgers agreed. The quiet case launched none.

## Portable display

The CPU packs the same pairs of local position, age, velocity and seed into a transient RGBA32F texture with point sampling. This requires a renderer with float vertex texture sampling. The existing translucent material orients the streaks towards the camera. There is no GPU simulation or readback on this path. The Blueprint `BreakField` render target belongs to the resident path. Use `bBreakerSprayActive` to check the renderer in either mode.

At 96 × 72 the texture reserves 14 rows of 128 records, 56 KiB in total. We initialize the full texture once and then send only the rows containing live or recently landed parcels. Both a single parcel and the reference crest use one 4 KiB update. A calm interval needs no upload after the last row clears. `OpenWater.Simulation.PortableBreakerFrame` checks positions at high bed levels, record compaction, the draw limit and clearing. `OpenWater.GPU.BreakerDraw` also checks switching backends during flight, hiding and showing paused water, and the final landing after turning off launches.

In UE 5.9.0 build 61469031 on Windows, desktop GPU, 1920 × 1080, frame 211, both portable modes measured 18 parcels and 6.591797 L airborne, unchanged when hidden. Total water was 296,400.173021 L with a −0.004313 L residual. The quiet run launched none. On D3D11 ES3.1 preview the mean absolute RGB changes in the near and far regions measured 5.21 and 3.14 levels on the 8-bit scale. On D3D12 SM6 with CPU water they measured 5.65 and 3.74. A Windows preview does not establish device compatibility.

Three interleaved launches per setting measured 240 frames after 100 warm-up frames in the same ES3.1 preview. The median of the three run medians for `CPUBreakerUpload` was 0.0048 ms and the median of their p95s was 0.0075 ms. This interval includes packing and submitting the texture on the game thread. It excludes the render thread and GPU. With spray visible and hidden respectively the full GPU medians were 1.385 and 1.391 ms. Individual run medians ranged from 1.233 to 1.933 ms, so these timings cannot establish a difference in whole-frame cost. Repeat with `./Tools/creek.ps1 Profile -Scene Shore -Camera 1 -MobilePreview -Breakers -SkipBuild` and change `-Breakers` to `-HideBreakers` for the control.

## GPU cost

WaterLab on Windows, UE 5.9.0, D3D12 SM6, desktop GPU, 1920 × 1080, Shore camera 1, 384 × 288 grid, rolling waves, Lumen and Nanite scenery. Three runs of 240 measured frames per mode, rotating the order. Each entry is the median of the three runs' median GPU timings in milliseconds.

| Mode | Solver | Flight and transfer | Translucency | Translucent lighting |
| --- | ---: | ---: | ---: | ---: |
| Visible | 0.0431 | 0.0104 | 0.0238 | 0.0304 |
| Hidden | 0.0432 | 0.0078 | 0.0016 | 0.00695 |
| Disabled | 0.0435 | — | 0.0016 | 0.0071 |

The last two timers cover the whole scene. Total GPU frame medians ranged from 3.44 to 8.40 ms, with substantial variation in Lumen reflections. These runs support a cost estimate for the isolated compute pass. A reliable whole-frame comparison needs a quieter machine. No comparison with another product or another GPU is implied.

```powershell
./Tools/creek.ps1 Profile -Scene Shore -Camera 1 -Widths 384 -Runs 3 -Breakers -SkipBuild
./Tools/creek.ps1 Profile -Scene Shore -Camera 1 -Widths 384 -Runs 3 -HideBreakers -SkipBuild
./Tools/creek.ps1 Profile -Scene Shore -Camera 1 -Widths 384 -Runs 3 -SkipBuild
```
