# Transfer water between two domains

Use **Drain Water To** when a drain connects two surfaces that can overlap in plan view. Each basin has its own bed, level, cell spacing and clock. Both ends can stay on the GPU. A single domain still holds one surface per cell.

## Try the valve

Open **Play Coupled Basins.cmd** or run the showcase from a Windows checkout with UE 5.9.

```powershell
./Tools/creek.ps1 Play -Outlet
./Tools/creek.ps1 Play -ValveClosed -Camera 1 -SkipBuild
```

Select Coupled Basins in the [browser demo](Web.md) or run `./Tools/creek.ps1 Play -Outlet -Portable`. The portable example interleaves a CPU transfer and a step on each grid. Both clocks keep advancing with the valve closed so the waves can settle. The [side windows](Motion.md#reading-the-window) use perimeter uploads.

The top tank starts with 126.66 L. The lower one starts with 58.91 L. The red handwheel turns after three seconds. The raised drain leaves 5.7 cm of water in the top tank once the flow settles. The two red zero marks on the sight glasses are 76 cm apart. Each tick is a centimetre.

| Key | Result |
| --- | --- |
| V | Close or reopen the valve. Add `-ValveClosed` to start with automatic opening disabled. |
| R | Return both levels and the timer to the start. Keep the valve control setting. |
| C | Cycle the bench, both scales, the grate and the receiver. |
| P or click the top pool | Send a pulse through the upper tank. |
| O | Cycle clear water, tannins and coffee in both tanks. |
| Space | Pause both solvers. |

## Blueprint and MCP

Start with two distinct paused actors in the same world. Call **Drain Water To** on the upper one. Give it the receiver, one normalized position on each grid and the interval in seconds. The lower pool can have a different resolution and orientation. The host chooses the allowed flow direction. The placement of the actors does not route water by itself.

| Input | Units and range |
| --- | --- |
| `inletUV`, `exitUV` | Independent local coordinates from 0 to 1. Edges clip the circular footprint and the remaining weights are normalized. |
| `seconds` | More than zero, at most one second. Use short intervals to resolve the change in head. |
| `sillMetres` | Elevation of the lip along the sender's local Z in metres. The bed also limits withdrawal. |
| `diameterMetres` | Positive diameter, at most 16 times the smaller cell size. Default 0.04 m. |
| `dischargeCoefficient` | Greater than zero through one. The default is 0.61. Set to zero to close the valve when stepping the pair. |
| `advanceSlices` | Zero for transfer only. From 1 to 16 to interleave equal transfers and solver intervals on two resident fields. |

**Transfer only.** Leave `advanceSlices` at zero on two CPU grids or two resident grids. Supply your own clock. To let the surface move, advance each domain after the transfer. If several drains share one pool, apply the connections in a fixed order, then advance each pool once. The order matters when drains compete for the same cells. Check for unfinished solver time.

**Step the pair.** Call **Set Resident Surface** on both actors, then pass a positive slice count. A call advances both by the requested interval in total. Keep ordinary ticking paused to avoid advancing twice. The showcase uses four slices in 1/30 s. Every slice runs the outlet and both fluid solvers. Only the last one updates the two visual histories and caustics. The extra slices still cost GPU time. Watch completed versus scheduled time and leave headroom in `MaxResidentSteps` on each actor.

For a small agent test, use [Unreal MCP](Automation.md#unreal-mcp) to create a 64-cell-wide sink at z = 450 cm and a 67-cell-wide dam at z = 50 cm. Use `ControlWater` with action `resident` on both. Supply their actual IDs to `DrainWaterTo`.

```json
{
  "id": "<sink id>",
  "receiverId": "<dam id>",
  "inletUV": {"x": 0.36, "y": 0.5},
  "exitUV": {"x": 0.75, "y": 0.5},
  "seconds": 0.02,
  "sillMetres": 0.1,
  "diameterMetres": 0.06,
  "dischargeCoefficient": 0.61,
  "advanceSlices": 4
}
```

A successful call accepts the request even when the inlet is dry. The agent receives the sender's report. To verify a run, use **Sync Water Snapshot** or `ControlWater` with `sync` on each actor at the measurement point. This blocks. Compare the changes in `removedLitres` and `addedLitres` with other sources disabled. Check the clocks as well. A stale CPU sample can describe the previous step. The [live MCP test](../Tools/mcp_smoke.py) also checks a closed valve, rejects incompatible actors and switches both tanks to the portable CPU path.

Connections are calls. They have no permanent state of their own. For a save, pause both actors, [checkpoint](Checkpoints.md) each and save the host's valve position, controls and timing alongside the water.

## Discharge and conservation

The [C++ implementation](../Plugins/OpenWater/Source/OpenWater/Public/OpenWaterOutlet.h) and the [compute shader](../Plugins/OpenWater/Shaders/OpenWaterOutlet.usf) use the free-discharge relation Q = C A √(2 g H). See the [EPA SWMM manual, section 3.2.9](https://19january2021snapshot.epa.gov/sites/static/files/2019-02/documents/epaswmm5_1_manual_master_8-2-15.pdf#page=56). A is the area of the circular opening. C is a tunable coefficient. The [Bureau of Reclamation report on orifices](https://www.usbr.gov/tsc/techreferences/hydraulics_lab/pubs/REC/REC-OCE-70-38.pdf#page=15) gives context for 0.61. A particular grate, pipe or valve needs its own calibration.

Each column contributes according to the local head H above the higher of bed and lip. For a fixed opening, its share of the discharge is proportional to √H. Subtract a constant from √H over the interval and stop at zero. This exactly integrates withdrawal from an isolated column. Lateral flow between columns still needs the [fluid solver](Numerics.md). A smooth circular weight spreads each end over a radius of at least one cell. Departure preserves horizontal velocity where water remains. Vertical arrival adds depth at zero horizontal momentum.

One 16 × 16 workgroup reduces the withdrawn depths and converts them by the ratio of the cell areas. The receiving grid can be much coarser. Water added to a full cell in tiny increments can disappear into floating point rounding. Distribute the outer cells first, direct the balance to the centre and carry the remaining fraction into the next nonzero delivery. That reserve belongs to the receiver and counts once in its volume. Read `outletReserveLitres` to inspect it. On the GPU the receiver allocates a 16-byte record when needed. Regular transfers never read a field back to the CPU.

The inlet acts as a free outlet into a separate system. The copper pipe in WaterLab identifies the two patches. Its dimensions, the vertical separation of the tanks and the submersion of the exit do not affect the computed head. There is no pressure solve, suction, travel delay, reverse flow, solid displacement by the fittings or automatically detected overflow. Use a [finite pour](Falls.md) for a prescribed supply crossing an air gap. Use a measured boundary or a different model when downstream pressure controls the flow.

## Checks

```powershell
./Tools/test.ps1
./Tools/lab.ps1 Test
./Tools/creek.ps1 Drain -SkipBuild
./Tools/creek.ps1 Reel -Outlet -SkipBuild
```

**Analytical drain.** With lateral transport off, four equal columns at a 5,000 m local bed empty 23.4375 L above a raised lip in 3.60709 s. [The CPU tests](../Tests/water.cpp) also check a 0.8 mm aperture sending 4.068 mL from a 1 cm mesh to a 25 cm mesh. The coarse receiver previously gained zero. The test requires water to reach the actual cells as well as appear in the ledger.

**Dry floor.** `OpenWater.GPU.Outlet` checks a 64-cell-wide sink over a 65-cell-wide dry floor with the exit in a corner. In the 1.5 s test D3D12 SM6, D3D11 SM5 and Vulkan SM6 each delivered 3.548 L. Relative depth L1 against the CPU was below 0.000001. Closing the valve advances both clocks with no further transfer.

**Sight glasses.** Open `build/Creek/Outlet/Check/index.html` for four camera angles. The [image test](../Tools/check_outlet.py) searches two fixed bands for the contact line independently of the reported heights. The front lens has a 48° horizontal field of view. The first cell centres are 267 cm away. The limit is four pixels at 1920 × 1080. A separate check compares the position of the white mark on the handwheel with the valve setting.

| Elapsed time | Valve | Transferred | Upper level | Lower level |
| --- | --- | ---: | ---: | ---: |
| 3.0 s | Shut | 0 L | 0 cm | −9.20 cm |
| 5.4 s | Open | 12.13 L | −1.64 cm | −7.54 cm |
| 8.6 s | Open | 31.24 L | −4.23 cm | −4.98 cm |
| 16 s | Open | 63.67 L | −8.64 cm | −0.56 cm |
| 16 s | Kept shut | 0 L | 0 cm | −9.20 cm |

In a UE 5.9 D3D12 run, the maximum discrepancy across these ten readings was 1.21 pixels. Taking a whole frame's discharge in one step folded the image above the strainer and showed a second rim in film frame 232. With one, two, three, four, six, eight and sixteen transfers per 1/30 s, the first edge appeared at image rows 427, 446, 457, 461, 464, 465 and 467. Four retained a continuous rim within six pixels of the finest run. The film test checks both its position and the absence of a bright gap.

## GPU cost

```powershell
./Tools/creek.ps1 Profile -Outlet -Camera 1 -Widths 192 -Runs 3 -SkipBuild
./Tools/creek.ps1 Profile -ValveClosed -Camera 1 -Widths 192 -Runs 3 -SkipBuild
```

These timings include a 192 × 144 creek and two 100 × 75 tanks with 1 cm cells. The open case runs four transfer groups per frame. The closed case skips those groups and still steps the water in both tanks. The pass timings for the solver, surfaces and Single Layer Water include the background creek. Both tanks project sunlight. A pilot that recomputed caustics at every slice took 0.0931 ms for that pass.

| GPU pass | Closed median / p95, ms | Open median / p95, ms |
| --- | ---: | ---: |
| Outlet | Skipped | 0.0180 / 0.0192 |
| Solver | 0.1510 / 0.1549 | 0.1557 / 0.1589 |
| Field and history | 0.0135 / 0.0141 | 0.0135 / 0.0141 |
| Projected light | 0.0232 / 0.0282 | 0.0232 / 0.0280 |
| Single Layer Water | 0.1501 / 0.1675 | 0.1488 / 0.1779 |
| Whole GPU frame | 4.0374 / 5.1304 | 4.0650 / 5.4982 |

Medians of the three run medians and p95 values, with 240 measured frames per run after 100 warm-up frames. UE 5.9.0 build 61469031, Windows D3D12 SM6, desktop GPU, native 1920 × 1080 input. The synchronized snapshot is outside the measurement window. The complete GPU frame includes unrelated passes. Use the outlet row for the cost of the transfer dispatches.
