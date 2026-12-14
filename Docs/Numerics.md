# Solver and regression contract

## What the grid solves

Each cell stores depth h, horizontal discharge q = h(u,v), and bed elevation z. Units are metres, seconds and cubic metres. The actor converts positions to Unreal centimetres and reports volumes in litres. Each step updates the two-dimensional Saint-Venant system under constant gravity 9.81 m/s². A column has one bed and one free surface. The grid cannot represent an overhang, trapped air or a vertical jet. A separate finite source can deliver water across an air gap.

At each face reconstruct both depths against the higher of the two beds. Keep the original wet velocity. Use zero velocity at depths up to 10⁻⁶ m. For each outward normal, calculate a local Lax–Friedrichs (Rusanov) flux using the larger of |normal velocity| + √(g h) on the two reconstructed sides. The pressure and bed source combine to give g(hᵣ² − hₗ²)/4 along that normal. The omitted constant cell pressure sums to zero across opposite faces. A stationary lake should remain stationary, including at a dry bank.

Use explicit Euler with a step of at most 0.42 × cell size divided by the maximum axis signal speed. The signal has a 0.001 m/s lower bound. Bound source withdrawals by available water. Painted inflow enters at zero momentum. Drains remove the same fraction of local momentum as depth. Divide the remaining momentum by 1 + drag × dt. Dry cells retain residual depth and carry zero momentum. The perimeter reflects normal velocity by default. The River preset uses painted interior strips for inflow and outflow. An optional [prescribed ocean level](Ocean.md) replaces the wall at −X with a quiescent exterior state. The signed boundary flux enters the same volume ledger as internal sources and drains.

A [moving frame](Motion.md) adds an inertial potential difference at each face without changing the stored bed. Angular acceleration and Coriolis act on relative discharge. The pressure update uses local height differences and preserves equilibrium on a sloping or stepped bed.

The mass residual is current volume + drained − initial − added. We compute it independently of the surface renderer. Breaking a wall lowers the bed without deleting a water column. The raised sink and low floor are adjacent columns, so the spill does not resolve the vertical trajectory through air.

The formulation draws on [Audusse et al., hydrostatic reconstruction](https://www.math.ntnu.no/conservation/2003/044.html) and the dry-bed analytical solution described by [Delestre et al., SWASHES](https://arxiv.org/abs/1110.0288). The numerical and shader code was written for this project.

## Limited surface reconstruction

If small waves die away too soon on a coarse grid, try **Set Surface Reconstruction** on the water actor. The new setting applies to subsequent CPU and GPU submissions. It keeps the field and clock intact. The actor remembers the preference on reset. In standalone C++ set `grid.reconstructSurface=true` after `Reset`. First order remains the plugin default.

The [CPU solver](../Plugins/OpenWater/Source/OpenWater/Public/OpenWaterGrid.h) and [compute shader](../Plugins/OpenWater/Shaders/OpenWater.usf) limit the free-surface slope independently along each axis. For a wet cell with depth h, take the two consecutive level changes from the previous cell through the current one to the next. Each change includes the bed difference and the inertial potential difference. Subtract nearby elevations before adding the small terms. Set the offset d to zero at a local extremum, an outer boundary or a dry neighbor. Otherwise use the common sign and the smaller of half the lesser absolute change and 0.12 h.

- The two faces start with depths h − d and h + d, so their mean is h. Use the original cell velocity. Apply the usual hydrostatic bed cut at each face.
- If the signed offset pointing toward a particular neighbor is δ, add g δ (2h + δ)/2 to the outward pressure term. This restores the local pressure difference that was zero on a piecewise constant cell. A stationary lake has zero offsets.
- For the maximum original signal speed S, the reconstructed speed is at most √1.12 S. Ignoring incoming flow, the sum of outward mass fluxes before multiplying by the step ratio is at most 2 h S (√1.12 + 0.12). The velocity contributions from opposite faces cancel except for the two offsets. Bed cuts can only reduce outgoing contributions. With the existing 0.42 step factor, the bound is below 0.99 h per substep. As before, the separate drain term cannot remove more water than remains.
- This method uses a minmod slope and hydrostatic pressure correction, following the general approach of [Audusse and Bristeau](https://doi.org/10.1016/j.jcp.2004.12.016). Velocity is constant inside each cell and time integration remains first order. The CPU caches two offsets per cell. A separate GPU shader permutation reads four additional axial neighbors with no extra dispatch or persistent buffer.

### Check wave retention

Run `./Tools/test.ps1` and `./Tools/lab.ps1 Test`. The [portable test](../Tests/water.cpp) excites a 6 m standing wave of amplitude 1 mm on a 96 × 72 grid with 25 cm cells, 1 m of water and zero drag. Sample at 30 points per period and project the height onto the initial cosine after four periods. The linear reference has period 6/√9.81 seconds. The velocity starts at zero.

| CPU method | Amplitude retained | RMS height error divided by amplitude | Dry-bed dam break at 256 cells, mean depth error |
| --- | ---: | ---: | ---: |
| First order | 13.85% | 0.3095 | 9.80 mm |
| Limited | 61.02% | 0.1258 | 7.75 mm |

The dam-break test also requires improvement with each doubling from 32 to 256 cells. Other cases include a dry ledge in a rotating tank, an open pulse, a rough wet/dry front with diagonal velocities and [exact checkpoint replay](Checkpoints.md). A higher-resolution solution is still needed for narrow gaps or breaking fronts.

[OpenWater.GPU.SurfaceReconstruction](../Plugins/OpenWater/Source/OpenWater/Private/OpenWaterTests.cpp) excites both axes. A second case drives a tide and waves across a sloping 65 × 48 bed 500 m above the local origin in an accelerating frame. It compares depth to the CPU reference and checks the open-edge ledger independently. Results below used Windows, UE 5.9.0 build 61469031 and desktop GPU.

| Backend | Retained amplitude | Standing wave mean absolute difference from CPU | Shore relative depth L1 | Relative volume error |
| --- | ---: | ---: | ---: | ---: |
| D3D12 SM6 | 61.014% | 0.0000984 mm | 1.28 × 10⁻⁷ | 5.55 × 10⁻¹⁰ |
| D3D11 SM5 | 61.015% | 0.000105 mm | 1.26 × 10⁻⁷ | 4.06 × 10⁻⁹ |
| Vulkan SM6 | 61.015% | 0.0000604 mm | 1.26 × 10⁻⁷ | 7.26 × 10⁻⁹ |

The original GPU code measured 13.85% and 0.328 mm against the new CPU reference. The test requires 55–100% retention and less than 0.01 mm difference. The displayed differences are measures of backend agreement. They do not describe physical accuracy.

## Total discharge across grid sizes

Choose `SetWaterDischarge` for a pump with a known total rate. It takes a normalized center, a radius in metres and a signed rate in litres per second. Positive values add water, negative values request withdrawal and zero clears the cells touched by that disk. A later stroke replaces all rates in intersected cells, including rates from other sources. It cannot remove water that is absent. For an outlet controlled by water level, see [connected grids](#connected-grids).

[The brush](../Plugins/OpenWater/Source/OpenWater/Public/OpenWaterDischarge.h) intersects each square with a disk in physical space. For boundary cells, reflect into the first quadrant of a unit disk and integrate the smaller of y and √(1 − x²) across x. Subtract the signed areas at four cell corners. Fully covered cells receive a weight of one. Tangent and disjoint cells keep their existing rates. Normalize over the part of the disk inside the grid.

For overlap fractions wᵢ, cell area A and signed Q in m³/s, the painted vertical rate in cell i is Qwᵢ / (A Σwⱼ). Check the maximum absolute rate against 2 m/s before writing any cells. A clipped disk near a corner may need a larger radius. Once painted, the existing CPU and GPU solvers consume the same rates. Edits to a resident field update its inputs without reading back all cells. Checkpoints already include the resulting rate grid.

The standalone tests cover widths 32, 65, 96, 288 and 512, a subcell jet, a clipped disk, an empty drain, atomic rejection and independent clearing. [Fern Falls](Falls.md) uses a fixed discharge at both the lip and outlet. Forest Creek and [Driftwood Inlet](Ocean.md) use it to hold upstream supply fixed as grid spacing changes. Creek asks for 1,750 L/s at both ends with a 1.2 m radius. The WaterLab log reports the sums over the actual positive and negative cell rates separately in m³/s.

The older `SetFlow` is still useful for a depth rate such as rainfall. Its brush uses a normalized radius and selects cell centers, so its total volume per second changes with grid spacing and location.

## Connected grids

An [outlet](Outlets.md#discharge-and-conservation) withdraws according to the head above a lip and deposits the measured volume on a second grid. Cell areas may differ. Include the receiver's outlet reserve in stored volume once. Compare combined volume before and after when the connection is the only source. This test catches a withdrawal and a deposit that agree in the ledgers even if rounding loses the incoming water in the cells.

## Finite pours

A [prescribed source](../Plugins/OpenWater/Source/OpenWater/Public/OpenWaterPour.h) releases a horizontal sheet along local +X at speed U with width W and flow Q. It runs for D seconds. The initial stored volume is QD. For a drop H to a fixed receiving plane the [drag-free trajectory](https://www.nasa.gov/aeronautics/aeronautics-stem/bga/ballistic-flight-equations/) has flight time T = √(2H/g), range UT and downward impact speed gT. The clock starts when the lip opens.

- Released volume at t is Q × clamp(t, 0, D). Landed volume is Q × clamp(t − T, 0, D).
- The balance outside the pool is stored = QD − released and airborne = released − landed. The simulation counts only the deposited depth in its inflow ledger. For one pour without other sources, pool volume + drained + stored + airborne should equal initial pool volume + QD.
- The receiving rectangle has width W and streamwise length max(2Δx, Q/(WU), 0.1H). This length is a spreading assumption. For each substep, deposit Q times its overlap with [T, T + D], weighted by the fraction of the rectangle covered by each cell. Reject a rectangle crossing the domain edge. Add U times the incoming depth to X discharge after drag. The pool dissipates vertical momentum. A visual foam source responds to the impact.
- The signal speed for a pending pour includes the impact speed √(U² + 2gH) so a dry pool can take small enough steps before the water arrives. GPU time windows use batch-relative seconds. The integration and history passes have a separate permutation for poured water. Ordinary water domains omit that calculation.

[Fern Falls](Falls.md) uses this same model to render and measure the release of a finite reservoir. The emitter stays fixed during release. The landing plane does not move with the water surface. There is no upstream grid withdrawal, moving lip, free-flight collision detection or three-dimensional mixing. The CPU tests cover a 182.35 mL pour and a 509.02 L waterfall at widths 32, 65 and 128. The first-contact test checks horizontal momentum and the centroid to within half a cell per axis. Storage, airborne water, landings and the actual receiving grid are checked separately.

The Win64 GPU test on UE 5.9.0 and desktop GPU starts at 7200.375 s. It allows just one step in the batch crossing first impact and verifies recovery on the next batch. For the narrow pour, the largest depth L1 error normalized by supply was 9.76 × 10⁻⁷ on D3D12 SM6 and 9.19 × 10⁻⁷ on D3D11 SM5. For the waterfall both were below 1.06 × 10⁻⁷. The largest relative balance error across both cases and backends was 1.08 × 10⁻⁷ or lower. A separate editor test checks foam before and after contact and verifies the 180 L delivery into a wet pool.

## Backend tradeoffs

[CPU reference](../Plugins/OpenWater/Source/OpenWater/Public/OpenWaterGrid.h) uses two cell arrays and a global stability bound, with an optional slope cache for [limited reconstruction](#limited-surface-reconstruction). First order is deliberately diffusive. Sharp fronts and the exact size of a narrow gap depend on resolution. The simulation uses single precision, with double precision totals. Avoid very large local elevations.

[GPU shader](../Plugins/OpenWater/Shaders/OpenWater.usf) runs through [Unreal RDG](../Plugins/OpenWater/Source/OpenWater/Private/OpenWaterGPU.cpp). Each batch clears one array of 32-bit signal speeds. Preparation reduces the initial state into slot zero. Each substep reads its slot, updates the field into the other buffer and reduces the new speeds for the next substep. RDG orders the UAV accesses between dispatches. Speeds are nonnegative, so integer maximum on their float bits preserves their ordering. Where wave operations are available each hardware wave issues at most one global maximum. Otherwise each group of 128 uses shared memory, including inactive lanes at the barriers. Volume never uses float atomics. A resident batch with N positive substep slots now schedules one clear, one preparation and N steps, down from one preparation and N clears, reductions and steps. Two modes use this kernel.

- **Diagnostic GPU** estimates the batch count from the last CPU field. It caps a batch at 32 substeps and accumulated time at 150 ms. Each batch uploads and returns 32 bytes per cell each way. The actor rebuilds the preview mesh on the CPU. Reset and edits discard outdated jobs.
- **GPU resident** uploads once. The per-cell clock stores simulated time relative to the scheduled end of a batch. Unfinished work carries over as a negative offset. Each positive request schedules a bounded number of passes, using 2.8 m/s for the sink group or 5.5 m/s for the other scenes as a workload estimate. The estimate increases to at least the impact speed while a pour is pending. Actual steps use the measured CFL bound. All cells share a timestep. Once the clock reaches its target, lane zero of the first group writes a completion marker into the next speed slot. Two reserved bit patterns above every finite positive float indicate copy or skip. With an odd number of passes left, a single copy puts the result in the final buffer. With an even number, the correct buffer already holds the result. Remaining dispatches propagate the marker and avoid loading or writing the grid. A zero wave speed still permits a source to fill an empty cell. A timed breach splits a step at 0.5 simulated seconds, even if scheduled time is already past the break. A paused field only advances when asked. The renderer, data movement and sparse probe API are detailed in [Rendering](Rendering.md).

All paths can lag real time. Use small requests, monitor the returned clock and avoid queuing time faster than the solver can consume it. User edits take effect on the next submission. They do not include a timestamp for replay.

The readback paths share one buffer constructor. Each simulation buffer can hold the last substep, so both carry `EBufferUsageFlags::SourceCopy`. The totals, point probe and segment trace buffers need the same flag. Initial data is owned by the render command until the graph executes. Ending play releases the domain's references to outstanding jobs. Render commands keep their own references until submission completes.

`./Tools/lab.ps1 Test` enables Unreal RHI validation. A Win64 D3D12 run on the desktop GPU originally reported 16 copy-source errors across five buffers even though Unreal exited with code zero. After adding the missing flags the same ten tests passed with no RHI errors. The [graphics log regression](../Tests/test_render_checks.ps1) checks backend selection, failure detection and the distinction between an allocator warning and an explicit leak record.

## Interval accounting

Each resident cell stores depth added and removed since its last successful meter dispatch. At a sampling point the GPU sums the current depth, added depth and removed depth, includes the clock offset, then resets the interval counters. Only one readback can be outstanding. An unavailable meter extends the current interval. The render thread accumulates completed intervals in double precision. A snapshot first collects any pending summary and combines it with the carried CPU totals and the unsampled increments. A second snapshot at the same instant must return exactly the same totals.

With breaking enabled, `Litres` also counts airborne water. Each flight transfers a fixed amount from the free surface, then returns that amount and its horizontal momentum at impact. These internal transfers leave `AddedLitres` and `RemovedLitres` unchanged. The flight step reads elapsed solver time from the start and end of a GPU batch. A short substep budget can delay an impact in wall time.

OpenWater.GPU.Ledger puts 80 L/s into a 65 × 48 pool while withdrawing the same nominal rate across 48 cells. It starts 28,800.375 s into the clock and runs for 150 simulated seconds in 1,200 batches. The test compares deposited volume to the delayed supply, drained volume to the integral of the outlet and pool volume to the mass balance. Each discrepancy is divided by the greater of initial volume and expected withdrawal, with a limit of 2 × 10⁻⁵. It checks periodic reports and full snapshots every 12.5 s. This is a submission stress test. Report counts vary with readback latency.

In a Win64 UE 5.9.0 run on the desktop GPU, the former lifetime float counters reached 8.35 × 10⁻⁵ peak relative error on D3D12 SM6. With interval accounting the worst snapshot and report errors were 4.24 × 10⁻⁶ or lower on SM6 and 1.79 × 10⁻⁶ or lower on D3D11 SM5. The [timing comparison](Rendering.md#interval-totals-in-fern-falls) isolates the reporting pass.

## Tests

**State recovery.** Use [checkpoint tests](Checkpoints.md#regression-checks) for exact same-build CPU replay, cross-backend continuity, source and flight timing, and a restart where the completed clock lags behind scheduled work.

`Tools/test.ps1` builds the same C++ grid without Unreal. It runs 32×24, 64×48 and 96×72 at 30 output samples/s. Each run asserts finite nonnegative state, elapsed time and relative volume error below 2 × 10⁻⁵. The thresholds below are for these fixed scenarios.

| Case | Acceptance check |
| --- | --- |
| Sink | No drain, combined depth and discharge drift below 10⁻⁵ |
| Drain | Over 20% removed by 4 s, no spill |
| Breach | No pre-break leak, wall opens at 0.5 s, over 10% on the far floor at 4 s |
| Beach | Shore volume beyond 72% of width peaks above 0.08 m³ and falls below 80% of peak by 8 s |
| River | Inflow, removal and positive downstream momentum beyond the rock |
| Lake | Uneven bed, dry bank, same rest tolerance as sink |
| Dam | Front transports over 5% of initial volume beyond 72% of width at 4 s |

An impulse test pushes a 0.5 m deep flat pool at 1.5 m/s peak speed with a 1.4 m radius. For normalized distance r in [0,1], the velocity increment is radial with magnitude (25√5/16) × speed × r × (1 − r²)². Only wet-cell discharges change. Check the starting volume exactly, net horizontal momentum on the symmetric pool, depression after 0.2 s, volume balance and a second impulse over dry ground. The GPU test compares the initial discharge and the evolving wave on a nonuniform bed.

**Periodic wave tank.** A distributed wave maker applies X acceleration in a strip along the negative X boundary. With u equal to distance into the strip divided by its width, the envelope is [4u(1 − u)]² inside and zero outside. Multiply by the peak acceleration and the cosine of the phase at the substep midpoint. Phase advances by 2π per period, with an optional phase lag across the span in Y. Add depth × acceleration × dt to wet-cell discharge after drag. The next CFL step uses the resulting velocity. With closed walls and no other forcing this is a wave tank with reflected waves and constant volume. The wave maker also works with a tidal boundary.

The reference test starts from rest on a 17% slope in a 24 × 18 m tank at 96 × 72. Drive a 4.5 m wide strip at 3.6 m/s² with a 4.4 s period. Over 20 seconds the 2 cm depth contour on the centreline must pass 18 m and return below 17.6 m at least three times. The local MSVC run reached 19.125 m with a peak relative volume error of 9.28 × 10⁻⁸. The depth threshold ignores residual films.

A separate frictionless dam test compares against Ritter's dry-bed solution at one second, before either signal reaches the walls. For ξ = (x − 8)/t and c = √g with a one-metre column, analytical depth in metres is clamp((2c − ξ)/(3c), 0, 1)². Mean absolute depth error must fall by more than 10% with each doubling and end under 2 cm.

| Width | Observed mean absolute depth error |
| --- | --- |
| 32 | 2.90 cm |
| 64 | 2.18 cm |
| 128 | 1.51 cm |
| 256 | 0.98 cm |

In the December 13, 2026 local MSVC run the worst relative volume residual was 2.13 × 10⁻⁷. The 64×48 drain removed 16.8 L of 36.17 L in 4 s. Volumes vary with the rasterized basin and drain.

`Tools/lab.ps1 Test` runs the engine tests. GPU parity compares 67×50 fields for seven cases over a single batch up to 0.14 s, including a partial final thread group and an already-open breach. It requires the sum of absolute differences in h, qx, qy and z in each cell below 10⁻⁴, matching duration within 10⁻⁶ seconds and the same mass tolerance. The cell sum mixes units and is a numerical diagnostic. On Windows D3D12 with a high-end desktop GPU the largest observed sum was 3.58 × 10⁻⁷ on SM6. This is short-run agreement. Long-duration drift, frame time and other hardware require separate measurements.

A dry 67 × 50 grid with a 0.1 m/s source in the final partial group tests one substep in batches of 1, 2, 3, 4, 15 and 16 slots. At 0.14 s the last cell must hold 0.014 m of water. Check the added volume against the CPU ledger and compare all cells. Both D3D12 SM6 and D3D11 SM5 gave zero maximum cell difference.

A second GPU test advances a 64×48 sink in twenty 0.1 s batches. It opens the wall at 0.5 s, checks the volume and clock each batch, then tests for a wet floor and a relative integrated absolute depth difference under 0.001. The local SM6 result was 4.32 × 10⁻⁷.

**Resident regression.** For each of seven presets at 67×50, submit 40 batches of 0.05 s with a 21-pass budget. Change a source to a drain in the lake and open the wall in the breach. Compare one final full-field snapshot against the CPU integration. The normalized integrated absolute depth error must be below 0.001, the duration error below 10⁻⁵ s and the relative volume and source ledger errors below 2 × 10⁻⁵. The largest normalized depth difference in the final local tests was 3.46 × 10⁻⁷ on D3D12 SM6 and 3.61 × 10⁻⁷ on D3D11 SM5. A separate actor test requests 0.8 s with a one-substep budget and requires a closed wall while the actual clock is below 0.5 s. It then restores the budget and checks that the wall opens and the floor wets.

**GPU swash.** Start the same tank at 7200.375 s with a 0.65 radian phase lag across Y. Schedule 200 batches of 0.1 s. Allow just one substep for the first batch and twelve thereafter. The next batch must recover the debt. Each fourth batch compares the full depth field, volume, clock and run-up with the CPU, using blocking snapshots only in the test. Both SM6 and SM5 completed three cycles. Peak normalized depth errors were 3.18 × 10⁻⁷ and 3.19 × 10⁻⁷. Peak relative volume errors were 3.29 × 10⁻⁸ and 1.09 × 10⁻⁸. The diagnostic lake case also drives an angled wave at a late start time.

**Moving pressure.** The [wake test](Wakes.md) follows a compact elliptical pressure field in SI units. The pressure gradient adds momentum during the part of each substep that intersects the prescribed trip. Time stepping accounts for the speed of the pressure field, gravity wave speed based on its maximum head and a minimum of 32 steps per full track. Compare the mirrored tracks in the portable suite and the axial and oblique paths in `OpenWater.GPU.Wake`.

**Trace regression.** Compare the first simulated surface crossing, height, gradients, depth, horizontal velocity and sample time on the [GPU and CPU](Queries.md). An independent exhaustive search checks the portable grid traversal.

**Probe regression.** Queue 6 and 64 points including duplicates and boundary cells in a dam break, intentionally limit work to two steps, advance again before reading, and compare the ordered depth, velocity, bed and original timestamp with the CPU at 10⁻⁵ tolerance.

## Reproduce an individual case

After building, run `./build/water.exe breach 64 120 build/breach.f32`. The arguments are case, width, number of 1/30 s intervals and optional dump path. Output is one JSON line. The raw dump contains frame zero followed by 120 frames without headers. Each frame uses row-major float32 quadruples (h, qx, qy, bed), native byte order. The reported CPU milliseconds include the solver only. Avoid large dump files on limited storage.
