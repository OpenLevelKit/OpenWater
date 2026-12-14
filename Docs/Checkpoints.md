# Save and resume moving water

Capture the water just before a sink breaks, a boat crosses a gauge or a wave reaches a wall. Reload that instant to try a second control input or to move the same physical event between CPU and GPU.

## Blueprint

1. After Begin Play call **Capture Water Checkpoint** on the source domain. Keep the returned byte array only on success. Copy it into a byte array on your own SaveGame object. See [Unreal's SaveGame guide](https://dev.epicgames.com/documentation/en-us/unreal-engine/saving-and-loading-your-game-in-unreal-engine) for asynchronous slot I/O.
2. Spawn or select an upright, unit-scale receiver. Set its world pose, materials, running flag and backend. These belong to the receiving scene. Wait until after construction and Begin Play to restore the water.
3. Pass the saved bytes to **Restore Water Checkpoint**. Check the return value and **Get Water Stats**. On failure, check the file and format before retrying. Invalid bytes leave the domain and any pending probes intact.
4. To compare two runs, pause, apply the same inputs and step by the same intervals. Compare completed **Seconds**, even when the requested intervals match. On GPU use **Sync Water Snapshot** at the point of comparison. For everyday gameplay queries use [probes or traces](Queries.md).

A resident capture blocks for the full GPU readback. Asynchronous disk writes do not remove that stall. Use checkpoints at deliberate save points. On the diagnostic compute path, pause and retry next tick if a batch is pending. The first poll may queue a readback, including on a paused actor. Keep your previous good save until capture succeeds.

## Unreal MCP

The optional editor toolset stores a local project file. It returns compact domain reports through the [native Unreal server](Automation.md#unreal-mcp). Use the actual ID from `ListWater`. Given a paused lake with a wake at half progress, the following calls capture it, advance it, then return it to the saved instant.

| Tool | Arguments |
| --- | --- |
| `SaveWaterCheckpoint` | `{"id":"OpenWaterDomain_0","slot":"wake-half"}` |
| `ControlWater` | `{"id":"OpenWaterDomain_0","action":"gpu_step","seconds":0.05}` |
| `ListWaterCheckpoints` | `{}` |
| `LoadWaterCheckpoint` | `{"id":"OpenWaterDomain_0","slot":"wake-half"}` |

Use 1–48 characters from `a-z`, `0-9`, `_` and `-`. Names resolve to `Saved/OpenWater/Checkpoints/ow-<slot>.owcp`. A new save refuses an existing slot unless you explicitly pass `"replace":true`. The listing returns names. Load checks size before allocating the byte array, then validates the contents. To try another backend, load into a different paused domain. The receiver's grid, dimensions, physical controls and terrain will be replaced. Save its previous state first if you need to undo a test. Saving the level only retains construction settings.

## What resumes

- Depth, horizontal discharge, bed, signed flow brushes, cell spacing, drag, preset, breach state, completed time and the volume ledger.
- [Limited surface reconstruction](Numerics.md#limited-surface-reconstruction), stored as flag 32 with no extra bytes. Older packets default to first order. Readers that predate this flag reject a packet that sets it.
- Tide, wave maker, local frame acceleration, pressure track and finite pour. Start times preserve active or scheduled events. The solver rebuilds the footprint and flight time from source parameters.
- A receiver's [outlet reserve](Outlets.md#discharge-and-conservation) for transfers smaller than one depth increment. Checkpoint both domains and save future valve commands separately.
- Individual [airborne parcels](Breakers.md), even if new launches are switched off. The separate sheet uses its saved receiving plane. A later **Reset Water** starts the restored preset or imported bed at its initial level.

Pending probes, traces, delayed buoyancy samples and unsolved frame time are discarded on success. The surface rebuilds, including selected ray-tracing geometry where supported. Foam, shoreline wetness, renderer history, outside actors and Chaos motion are separate. Save the boat, container transforms and any host-controlled future inputs in the game. Keep using local metres after moving the receiver.

## File and cost

The [portable C++20 codec](../Plugins/OpenWater/Source/OpenWater/Public/OpenWaterCheckpoint.h) exposes `OpenWater::Checkpoint::Encode` and `Decode`. Version 1 uses little-endian words, a magic value `OWCP` and a CRC-32. Decode into scratch storage precedes any live change. The checksum catches accidental damage. Load trusted data only. A host should authenticate external data before it reaches the plugin. This format does not implement network transport or guarantee bitwise agreement between devices.

Fixed data and checksum take 192 bytes. Each cell adds 20 bytes. When airborne slots exist, add 16 bytes per slot at floor(width/2) × floor(height/2). A positive outlet reserve sets flag 16 and adds four bytes. If the height differs from floor(3 × width / 4), flag 64 adds a four-byte unsigned row count immediately after the flags. Older readers reject that flag. Both dimensions and the exact payload size are checked before allocation. The largest 1,024 × 1,024 packet with slots and a reserve takes 25,166,024 bytes. The default shape keeps the earlier layout. No mesh, texture or Unreal object is serialized.

A Windows MSVC comparison against `ef4840a` produced byte-identical packets for all eight scenarios at widths 32, 65, 96, 192 and 512. The [reference tests](../Tests/water.cpp) also resume 96 × 24, 65 × 65 and 33 × 95 fields, reject out-of-range rows and verify that a failed load leaves the previous field intact.

| River grid with slots | Bytes | Median encode | Median decode |
| --- | ---: | ---: | ---: |
| 64 × 48 | 73,920 | 0.068 ms | 0.102 ms |
| 192 × 144 | 663,744 | 0.556 ms | 0.781 ms |
| 384 × 288 | 2,654,400 | 2.198 ms | 2.871 ms |
| 512 × 384 | 4,718,784 | 3.936 ms | 5.174 ms |

These are 11 CPU trials per size on a Windows workstation, optimized MSVC build. Each trial encodes a river after 0.05 seconds, decodes into a reusable destination and checks that re-encoding matches. The timings exclude the final check, Blueprint array copy, GPU synchronization, rendering and file I/O.

## Dedicated server

Run `./Tools/lab.ps1 Server` to test a spill in a Win64 UE 5.9.0 editor process running as a dedicated server with NullRHI. It binds to loopback and asks the OS for a port. The CPU grid answers gameplay queries even when a level requests the resident GPU surface. The actor skips building render sections and rejects requests to enable a portable renderer.

[OpenWater.Server.Breach](../Source/WaterLab/WaterLabServerTests.cpp) saves a 64 × 48 sink after 12 steps of 1/32 s, then advances both the original and a restored actor for 52 more steps. A probe and a segment trace check that the floor starts dry and becomes wet on a rotated domain. At 2 s the floor held 3.72 cm of water, the total was 36.1712 L and the final checkpoint bytes matched. Both actors had zero mesh sections. See `build/server.log` for the readings.

`OpenWater.Server.Channel` advances two 64 × 24 rivers for one simulated hour at 32 Hz. Both start with 25,600 L, receive and discharge 30 L/s and get a radial impulse every 90 seconds. One actor runs continuously. At the beginning of every five-minute interval the second actor switches to a different grid, then restores the first actor's checkpoint. The test compares both serialized states at the end of each interval. It checks the clock, water balance and sample freshness every second.

In the Win64 Development editor server on UE 5.9.0 build 61469031, all **12 checkpoint pairs matched byte for byte** after 115,200 updates per actor. Each packet was 30,916 bytes. The source delivered 107,999.9996 L and the drain took 107,999.9994 L. Peak volume error at the one-second samples was 0.171 L (about 6.7 parts per million of the initial volume). The inlet ended 1.12 cm above the outlet. Both actors and the checkpoint checks took 8.78 seconds together, excluding engine startup.

This is accelerated simulation within one process. A networked game still needs to transport its inputs or checkpoints, correct client drift and test multiple clients. A packaged server target and long wall-clock sessions need their own tests.

## Regression checks

```powershell
./Tools/test.ps1
./build/water.exe --bench-checkpoints
./Tools/lab.ps1 Test
./Tools/lab.ps1 Test -SM5 -SkipBuild
./Tools/lab.ps1 Test -Vulkan -SkipBuild
./Tools/lab.ps1 MCP -SkipBuild
```

[Portable tests](../Tests/water.cpp) compare ten same-build CPU continuations byte for byte over 80 more steps. They cover seven presets, a second beach with limited reconstruction and two custom states with mixed forcing. Malformed input tests include packets with a recomputed checksum.

[OpenWater.Editor.Checkpoints](../Plugins/OpenWaterAgents/Source/OpenWaterAgents/Private/OpenWaterCheckpointTest.cpp) restores a 65 × 48 case at more than two hours of solver time. Of 23 airborne parcels, 12 were still flying after 5 ms of simulated time on all three backends. In Windows UE 5.9.0 build 61469031 with a high-end desktop GPU, the maximum per-cell sum of absolute depth and discharge differences from the CPU was 2.53 × 10⁻⁷ on D3D12 SM6, 2.38 × 10⁻⁷ on D3D11 SM5 and 1.49 × 10⁻⁷ on Vulkan SM6. This is a numerical comparison of components in their native units. The test also checks the ledger, lifecycle of a probe, paused asynchronous capture and a restore with simulation time outstanding. With hardware ray tracing enabled, [OpenWater.Editor.RaySurface](../Plugins/OpenWaterAgents/Source/OpenWaterAgents/Private/OpenWaterRayMeshTest.cpp) checks that the receiver releases the previous geometry and rebuilds the bed, surface, falling sheet, spray and wake at the saved time.

[The MCP test](../Tools/mcp_smoke.py) exercises a resident wake, explicit replacement, size and corruption checks, slot name validation and loading on portable water. It uses a disposable, unique slot in the project.
