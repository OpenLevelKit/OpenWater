# Rainfall and impact rings

Build the current source for these controls. They arrived after the 0.3.0-dev Windows prerelease. The existing WaterLab browser release also predates them.

Connect a weather model to OpenWater in two independent steps. The water plugin runs on its own. [OpenClouds](https://github.com/OpenLevelKit/OpenClouds) is one possible source of rain rates.

## Choose what rain changes

| Call on an Open Water Domain | Units | Effect |
| --- | --- | --- |
| `SetRainRipples(rate)` | 0 to 500 mm/h | Change the optical normal of resident and portable water. Zero turns the rings off. |
| `AddRainfall(depth)` | 0 to 100 mm per call | Deposit a uniform vertical layer once over the whole grid. |

A depth of 1 mm over 1 m² is one litre. For a rectangular grid multiply depth in millimetres by width, rows and cell size in metres squared. All cells receive rain, including dry ones. Rain adds no horizontal momentum. Existing momentum and source, drain and boundary settings survive. Elapsed simulation time stays fixed until the next step.

Use only rings on a decorative sea or a reservoir whose level is maintained elsewhere. Apply both effects to exposed pools. Model the exposed area explicitly when a roof covers part of a domain. A camera entering a building should not stop rain over an outdoor lake. A single uniform batch cannot resolve arbitrary roof masks, gutters, runoff from outside the grid or infiltration.

## Connect a rain gauge

A 60 Hz frame at 36 mm/h adds about 0.17 micrometres. A direct float addition to four metres of water can lose the entire increment. Keep a persistent [RainGauge](../Plugins/OpenWater/Source/OpenWater/Public/OpenWaterRain.h) per exposed grid. It collects fractions in double precision and releases binary steps of about 0.003815 mm.

```cpp
#include "OpenWaterDomain.h"
#include "OpenWaterRain.h"

// Gauge is owned by the weather driver and persists between ticks.
bool ApplyRain(AOpenWaterDomain& Water, OpenWater::RainGauge& Gauge,
               double MillimetresPerHour, double ElapsedSeconds)
{
    if (!Water.SetRainRipples(float(MillimetresPerHour))) return false;
    return Gauge.Advance(MillimetresPerHour, ElapsedSeconds,
        [&Water](float DepthMm){ return Water.AddRainfall(DepthMm); });
}
```

Use elapsed hydrological seconds, independently of any accelerated sky playback. Stop advancing the gauge when the domain pauses. `Advance` accepts at most 600 seconds at a time and at most 500 mm/h. A refused deposit leaves the gauge unchanged. Retry that interval after outstanding work finishes. Save the gauge remainder with the weather clock. The domain checkpoint includes deposited water and its ledger.

For Blueprint use **Set Rain Ripples** for the current rate. Accumulate `rate × elapsedSeconds / 3600` in a double. Call **Add Rainfall** in batches, for example each time 0.01 mm has collected. Subtract only the depth accepted. The ledger counts the change actually stored at each cell's precision.

## Rendering and simulation

Each optical impact grows and fades on a procedural ring. Independent orientations, staggered lifetimes and a distance filter break up repetition. The normal changes in the surface shader, without placing a particle, issuing a query or injecting a velocity impulse per drop. Optical rings follow the surface clock. The mobile shader uses two bands and desktop uses three. The visible intensity saturates at 48 mm/h, while the gauge continues to use the supplied rate.

On the resident path a batch uses the existing prepare pass, invalidates old surface queries and marks point samples stale. No snapshot is required per tick. Request a snapshot when you need the current [volume ledger](Automation.md#gpu-state-and-probes). A CPU-only domain works without materials.

## Agent example

In a disposable editor, create a paused domain and record its area, added litres and scheduled time. Use the [OpenWater toolset](Automation.md#unreal-mcp) to call `SetRainRipples` with `millimetresPerHour=36`. Check that the volume is unchanged. Then call `AddRainfall` with `millimetres=1` exactly once. Use `ControlWater` with action `sync` on a resident domain. Compare the increase in added litres with the area in square metres, allowing for float rounding. Scheduled time should be unchanged. Confirm the result before retrying any write.

## Check the result

Run `./Tools/test.ps1`, `./Tools/lab.ps1 Test` and `./Tools/lab.ps1 MCP -SkipBuild`. The portable test covers 60 seconds of rain, a dry cell, a deep cell and a refused deposit. `OpenWater.GPU.Rainfall` compares CPU and resident storage on a 65 × 37 field and checks checkpoint restore.

For matched 1080p controls with Python and Pillow installed, run from the repository root.

```powershell
foreach ($rate in 0,36) {
    ./Tools/creek.ps1 Capture -SkipBuild -Rain $rate
    ./Tools/creek.ps1 Capture -SkipBuild -Rain $rate -Portable
    ./Tools/creek.ps1 Capture -SkipBuild -Rain $rate -MobilePreview
    ./Tools/creek.ps1 Capture -SkipBuild -Rain $rate -MobilePreview -MobileDistortion
}
python Tools/check_rain.py
```

The capture switch sets optical intensity only. Inspect the near water in Forest Creek, then compare the water crop with the dry upper part of the image. The mobile preview is a Windows rendering check.

A local UE 5.9 Windows D3D12 SM6 run used Forest Creek camera 0 with Lumen at 1920 × 1080, a 256 × 192 grid and 240 samples beginning at frame 100. Each row is one run of `./Tools/creek.ps1 Profile -SkipBuild -Widths 256` with the indicated `-Rain` value.

| mm/h | Solver median | Single Layer Water median | GPU median | GPU p95 | Frame median | Frame p95 |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 0 | 0.021 ms | 0.297 ms | 4.230 ms | 5.371 ms | 4.535 ms | 5.628 ms |
| 36 | 0.021 ms | 0.306 ms | 4.310 ms | 5.533 ms | 4.528 ms | 5.855 ms |

Treat these numbers as a reproduction example. Run-to-run variance can exceed the difference. Sky rendering and physical rainfall batches are outside this optical comparison.
