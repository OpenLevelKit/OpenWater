# Driftwood Inlet

![River rapids flowing into the tidal basin among Nanite rocks at Driftwood Inlet](driftwood-inlet.jpg)

[Watch the inlet from four camera paths](driftwood-motion.webp) · 8 seconds

A 24 × 18 m channel drops between rocks, splits around a bar and opens onto a tidal basin. Look upstream from camera 3 to see the two flows meet. The simulation uses a single grid. The distant horizon extends the view beyond its seaward edge.

```powershell
./Tools/creek.ps1 Play -Scene Inlet
./Tools/creek.ps1 Play -Scene Inlet -Camera 3 -Sunset -SkipBuild
./Tools/creek.ps1 Play -Scene Inlet -Camera 2 -Waves Off -SkipBuild
```

**M** cycles the wave maker. Even with it off, the tide and upstream supply continue. **W** toggles the small wind waves. **C** cycles cameras and **T** changes the sky. **U** puts the camera at the [waterline](Underwater.md). The rest of the [shore controls](Shore.md) apply.

## Building a river mouth

1. Use a domain with a wet opening at local −X. Lower or raise the bed to change where the ocean can reach. All other edges reflect flow.
2. In Blueprint call **Set Ocean Edge** with Open enabled. The mean level is a local Z coordinate in metres. An amplitude of 0 selects a fixed reservoir. An amplitude of 0.16 m and period of 18 s give a 32 cm tidal range in this accelerated demonstration.
3. Call [Set Water Discharge](Numerics.md#total-discharge-across-grid-sizes) near +X to supply the river. Driftwood Inlet uses u = 0.95, a 0.77 m radius and 2,882.031 L/s. The total matches the original 384 × 288 grid at 6.25 cm spacing. A uniform depth rate over whole cells had supplied only 2,809.375 L/s at 96 × 72.
4. Optionally call **Set Wave Maker** to add a shorter period forcing along −X. It changes momentum only. For the same control through MCP see [agent operations](Automation.md).

The exterior level at time t is mean + amplitude × sin(2πt / period). At each substep midpoint the solver uses the adjacent bed elevation, nonnegative exterior depth and zero exterior momentum. The same face flux used within the domain moves water across the boundary in either direction. The timestep accounts for the largest high-tide wave speed and resolves a varying tide at least 64 times per period, even at a dry edge.

Water arriving from the ocean or a source counts towards added volume. Water leaving for the ocean or through a drain counts towards removed volume. The inlet has one positive source and no drains, so subtracting the integrated supply from total added gives the ocean inflow. Removed minus ocean inflow is net export. The values for the general case include all sources and sinks.

Closing the edge restores a wall without resetting the pool. Rebuilding the grid clears the setting. A prescribed reservoir can reflect oblique, steep or nonlinear waves. It does not transport state to a separate ocean mesh, represent tides at geographic scale or prevent all reflections.

## Reproducing the measurements

```powershell
./Tools/test.ps1
./Tools/lab.ps1 Test
./Tools/creek.ps1 Exchange -SkipBuild
./Tools/creek.ps1 Exchange -MobilePreview -SkipBuild
./Tools/creek.ps1 Exchange -Portable -SkipBuild
./Tools/creek.ps1 Compare -Scene Inlet -SkipBuild
./Tools/creek.ps1 Effects -Scene Inlet -SkipBuild
python Tools/check_render.py --scene Inlet
./Tools/creek.ps1 Profile -Scene Inlet -Widths 384,512 -Height 1440 -Runs 3 -SkipBuild
```

**Open pulse.** Send a 2 cm Gaussian pulse towards the opening over 1 m of still water. The initial velocity −2(√(gh) − √g) follows the [shallow water Riemann invariants](https://www.clawpack.org/riemann_book/html/Shallow_water.html). After 4 s, compare √Σ[g(h − 1)² + qₓ²] with an otherwise identical closed tank. In the [portable tests](../Tests/water.cpp), open / closed residual norms were 0.00242, 0.00114 and 0.00077 at widths 48, 96 and 160. The residuals describe this small pulse at normal incidence. Steeper waves and different angles require separate tests.

**River mouth.** A separate 64 × 48 flat basin receives 9.6 m³ over 32 s. Net exports were 8.08185 m³ on CPU, 8.08184 m³ on D3D12 SM6 and 8.08183 m³ on D3D11 SM5. The rest remains in the basin. `OpenWater.GPU.Ocean` also checks the pulse, a tide with a finite pour and a dry coast starting more than twelve hours into the simulation clock.

**Three tides.** The [exchange regression](../Tools/check_inlet.py) advances the actual WaterLab scene at 30 steps per simulated second for 54 s. It synchronizes one snapshot each second, integrates cell discharge across the channel at local X = +6 m and −6 m, and captures six images near opposite tide stages. Those cross-section estimates independently check flow direction. Use the boundary flux ledger for volume. Profiling skips these blocking snapshots.

With the same river supply and Gentle waves, both grid sizes showed a reversal at the seaward section during each of the last two cycles. The river supplied 103.753 m³ over these 36 seconds. The excess net export came from storage. The regression rejects a supply error of 0.01 L/s or more.

| UE 5.9.0 build 61469031, Windows, desktop GPU, 1920 × 1080 | Mean upstream section flow (m³/s) | Net export (m³) | Peak relative volume error |
| --- | ---: | ---: | ---: |
| D3D12 SM6 resident, 384 × 288 | 2.978 | 109.970 | 7.01 × 10⁻⁷ |
| D3D12 SM6 CPU, 96 × 72 | 3.117 | 109.564 | 5.72 × 10⁻⁸ |
| D3D11 ES3.1 CPU preview, 96 × 72 | 3.117 | 109.564 | 5.72 × 10⁻⁸ |

The upstream section estimate depends on the sampled bed and local velocity. Inspect the recorded ledger under `build/Inlet/exchange.json` or the corresponding `MobilePreview` and `Portable` subdirectories. Each has an `Exchange` folder with the six frames. The profile records the supply, initial volume, tidal settings and actual simulation clock alongside timings.
