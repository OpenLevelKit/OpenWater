# Moving water in an upright container

In **Sliding Basin**, a 1 m enamel tank moves 68 cm along two rails. Its drive accelerates smoothly, brakes and waits. The free surface keeps moving. Watch the red zero marks while the carriage reverses. Change the liquid to coffee to see the same motion through different optics.

![The tank sits on steel rails in a forest clearing. The scale and wet edge are visible behind the inspection glass.](sliding-basin.jpg)

[Watch the eight-second preview](basin-motion.webp) · [Open the film gallery](gallery.html#tank)

## Run the experiment

On Windows with UE 5.9, double-click **Play Sliding Basin.cmd** or run these from the project root. Use the first command to build after a source change.

```powershell
./Tools/creek.ps1 Play -Tank -Camera 1
./Tools/creek.ps1 Play -NoSlosh -Camera 1 -SkipBuild
./Tools/creek.ps1 Capture -Tank -Camera 1 -Frame 222 -Optics 2 -SkipBuild
./Tools/creek.ps1 Slosh -SkipBuild
./Tools/creek.ps1 Reel -Tank -SkipBuild
```

**C** cycles the wide, side, overhead and oblique cameras. **P** or a click on the free surface adds a pulse. **O** cycles clear water, tannins and coffee. **Space** pauses. The control follows exactly the same route with the acceleration terms set to zero. The background creek runs on its own grid.

Open `build/Creek/Tank/Check/index.html` for seven matched frames and `tank.json` for measurements. The 480-frame reel is `build/Creek/Tank/OpenWaterTank.mp4`. These checks use FFmpeg. After `./Tools/standalone.ps1`, run `python Tools/check_tank.py --packaged` to read the glass in the cooked game. It must stop and reverse through the five-second boundary, then reach the 7.4 s braking pose. A primitive root may report no movement for a nonzero displacement smaller than its transform tolerance. OpenWater accepts that result only when the requested pose matches.

## Drive your own domain

1. Use an upright, unit-scale Open Water Domain. Load the initial bed and water in metres. Pause automatic ticking for explicit steps.
2. Set **Water Pose** with a position in **world centimetres** and a yaw in **degrees**. For initial placement and cuts, the default teleports the domain. During animation set **Continuous** to keep motion vectors on the surface and attached objects. They matter even when the tracking camera matches the tank speed.
3. Call **Set Container Motion** before each step with the centre acceleration in **local m/s²**, yaw rate in **rad/s** and yaw acceleration in **rad/s²**. Positive yaw turns local X toward Y. Use the midpoint of each time interval. Rotate the horizontal world acceleration into local space before passing it. A constant velocity requires zero acceleration.
4. Use **Advance Water** on CPU or **Set Resident Surface** once followed by **Advance Resident**. The sample uses 32 substep slots for the 1 cm cells. Compare scheduled and completed time if motion changes quickly. A queued step may still have outstanding work. Use probes for gameplay or a synchronized snapshot for an exact check.
5. Zero all forcing to let the water settle. The motion inputs persist between steps and clear on reset. Placement carries the water and local sources. It never estimates physical acceleration from two poses. The host supplies the movement and its derivatives separately.

The [sample drive](../Source/WaterLab/WaterLabStroke.h) combines a quintic displacement with its analytic second derivative. [WaterLabTank.cpp](../Source/WaterLab/WaterLabTank.cpp) applies the pose at the end of the step. The separate **Set Water Sides** switch draws the exterior of the field on the resident path. The sample adds its own inspection pane and scale.

Through [Unreal MCP](Automation.md), call `MoveWaterDomain` with `worldCm`, `yawDegrees` and optional `continuous`. Call `SetContainerMotion` with the domain `id` and any of `accelerationX`, `accelerationY`, `yawRateRadians`, `yawAccelerationRadians`. Omitted components become zero. Supply only the id to release. `SetWaterSides` takes `id` and `enabled`. Inspect `stats.bWaterSidesActive` after starting the resident renderer.

## What the solver computes

Depth and discharge stay in local coordinates. For a horizontal origin acceleration **a**, yaw rate ω, yaw acceleration α and position **r** = (x,y) in metres about the grid centre, add a potential to the hydrostatic reconstruction.

```text
φ = (a · r − ω² (x² + y²) / 2) / g
Δφ across a positive X face = (a.x − ω² x_face) Δx / g
Δφ across a positive Y face = (a.y − ω² y_face) Δx / g
```

A stationary liquid in that frame has constant bed + depth + φ wherever it is wet. The solver forms local differences across each face so a 500 m height offset cannot erase a small acceleration term. A separate implicit midpoint rotation adds Coriolis and Euler acceleration to relative velocity **u**. In the absence of other terms the Coriolis turn preserves speed. The step limit also accounts for the applied acceleration before measurable currents develop. An unforced grid uses the ordinary shader permutation.

See [Audusse et al. on hydrostatic reconstruction](https://doi.org/10.1137/S1064827503431090), the [University of Manchester notes on moving frames](https://personal.maths.manchester.ac.uk/jm/wiki/uploads/Mechanics/5RotatingFrames.pdf#page=7), the [portable equations](../Plugins/OpenWater/Source/OpenWater/Public/OpenWaterMotion.h) and [numerical tests](Numerics.md). The implementations are independent of proprietary water plugins.

## Reading the window

Try [Sliding Basin in a browser](Web.md) or run `./Tools/creek.ps1 Play -Tank -Portable`. The portable renderer sends four strips of half-precision depth and bed data to the side material. The 100 × 75 tank updates 346 perimeter texels per upload. It needs support for an RGBA16F texture. Use `-MobilePreview` for the Windows ES3.1 renderer.

On a resident GPU surface, a fixed perimeter strip reads the exact same field texels and wind displacement as the top vertices. The lower row follows the bed. Dry cells are masked. The single strip costs one additional mesh section and scales with perimeter. It needs no CPU grid copy per frame. At exposed sides the water and [submerged image](Transmission.md) shorten the refraction ray smoothly as it approaches the wall. This avoids sampling exterior scenery behind the glass. The small dark band at the wet edge is a shading approximation. There is no capillary force.

The standard water model still has one free surface per cell. Use explicit bed cells around a basin to catch overflow. An exposed grid edge has a reflecting boundary unless configured otherwise. Its visible face cannot transfer water over the edge. The grid assumes upright Z, a horizontal acceleration and yaw. Pitch, roll, moving terrain, vessel recoil and pressurised ceilings remain outside this model. Coffee changes scattering and absorption only.

## Measurements

In the Windows UE 5.9.0 build 61469031 test, `OpenWater.GPU.Motion` compared tilt, rotation, a partly dry elevated bed and an accelerating fill on D3D12 SM6, D3D11 SM5 and Vulkan. The largest depth change from the elevated equilibrium was 5.96 × 10⁻⁸ m. The forced case reached a maximum local depth change of 12.26 cm with relative volume error below 4 × 10⁻⁸. The [portable spill test](Numerics.md) uses a wider domain with a catch tray.

The [side camera check](../Tools/check_tank.py) reads the glass 27.5 cm either side of the middle. In one braking frame a reflected streak was darker than the wet edge 56 pixels below it. A single four-pixel strip gave a false reading of 7.84 cm. The reader now follows candidate lines across nine neighboring four-pixel strips. It tries slopes up to 45° in both directions and checks the central contrast and the median along the line. An isolated reflection cannot pass by itself.

Only after finding the line does the reader convert the pixel row to a height and compare it with the independently sampled grid. On the same braking frame it measured 5.08 cm against 5.15 cm. The maximum difference across eight readings was 1.37 pixels at 1920 × 1080 with D3D12 SM6 on the desktop GPU. The limit remains four pixels. This checks agreement between display and solver. A physical tank would be needed to validate against measured water motion.

| Phase | Left level, image / GPU (cm) | Right level, image / GPU (cm) |
| --- | ---: | ---: |
| Level | 0.00 / 0.00 | −0.05 / 0.00 |
| Push | −5.71 / −5.67 | 5.61 / 5.67 |
| Brake | 5.08 / 5.15 | −4.02 / −3.97 |
| Rebound | −2.90 / −2.87 | 6.68 / 6.72 |

Reproduce the GPU profile with `./Tools/creek.ps1 Profile -Tank -Widths 192 -Runs 3 -SkipBuild`. Each launch warms up for 100 frames and measures 240 more. These are medians of the three run statistics. The view includes a 192 × 144 creek and a 100 × 75 tank, window and moving carriage. Windows D3D12 SM6, same UE build, desktop GPU, camera 0, native 1920 × 1080 input, TSR history 200%.

| GPU pass across the scene | Median (ms) | p95 (ms) |
| --- | ---: | ---: |
| OpenWater solver | 0.0748 | 0.0774 |
| OpenWater surface | 0.0092 | 0.0098 |
| OpenWater caustics | 0.0118 | 0.0147 |
| Single Layer Water | 0.2047 | 0.2596 |
| Translucency | 0.0204 | 0.0225 |
| Whole frame | 3.8502 | 4.7906 |

Translation leaves the sun direction in the tank frame unchanged. In a separate pair of three-run tests before fitting the glass, skipping the redundant projection on translation changed the caustics pass from 0.0237 / 0.0267 to 0.0118 / 0.0148 ms. A yaw change still refreshes it. Whole-frame p95 varied from 4.70 to 4.84 ms in that test. Remeasure on the target GPU.
