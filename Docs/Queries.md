# Where does a line meet moving water?

Use a water trace for a cursor, a paddle tip moving between frames or a camera looking up through a wave. It finds the first wet surface crossing along a world-space segment. Use [point probes](Automation.md#gpu-state-and-probes) to measure depth at a known grid location. Use [buoyancy](Buoyancy.md) to float a rigid body.

## Blueprint and C++

1. Choose a domain. Use an upright actor at unit scale. Yaw and translation are supported.
2. Build one to 64 **Open Water Segment** values. Give each a start and end in world centimetres. Call **Request Water Traces**. Save the positive ticket. Zero means the domain is busy, uninitialized, at an unsupported pose or the batch contains an invalid segment.
3. Call **Poll Water Traces** with the same ticket. The CPU result is available immediately. With a resident GPU field, poll once per game tick until ready. Never spin on the game thread. A reset, resident handoff or **Cancel Water Traces** invalidates the ticket.
4. **Ready** consumes the result. Read **Seconds** for the completed solver time. The hits correspond to the input order and the world pose at submission. A miss has `bHit=false` and `Fraction=-1`. **Unavailable** means there is no usable batch for that ticket.

A domain holds one pending trace batch, one independent point batch and a separate buoyancy batch. Batch requests from multiple clients in a central system if needed. The diagnostic solver can have a step in flight. A CPU trace sees its latest completed field. A resident trace reads the GPU state directly even when the CPU copy is stale.

| Output on a hit | Meaning |
| --- | --- |
| Fraction | From 0 at the original start to 1 at the original end, including portions outside the domain |
| PositionCm | World position in centimetres |
| SurfaceUV | Local grid coordinates in [0,1]. Suitable for **Add Water Impulse** |
| Normal | Upward unit normal of the intersected triangle in world space |
| DepthMetres | Interpolated column height above the local bed |
| VelocityMetresPerSecond | Depth-averaged horizontal flow in world axes. Container motion is excluded |

## Unreal MCP

With [OpenWaterAgents](Automation.md), create a paused `lake` at the origin. Pass the following arguments to `TraceWater`, replacing the ID with the one returned by `CreateWater`. These two lines cross the centre of the domain and a point far outside it.

```json
{
  "id": "YOUR_DOMAIN_ID",
  "segments": [
    {"startCm": {"x": 0, "y": 0, "z": 200}, "endCm": {"x": 0, "y": 0, "z": -50}},
    {"startCm": {"x": 2500, "y": 0, "z": 200}, "endCm": {"x": 2500, "y": 0, "z": -50}}
  ]
}
```

Read the error field before using the result. If `ready` is false and the ticket is positive, use the same tool with `{"id":"YOUR_DOMAIN_ID","segments":[],"ticket":1}` and substitute the actual ticket. Expect a hit and a miss. Use `ControlWater` with `cancel_trace` to discard an outstanding batch. A trace can be older than the current frame. Compare `seconds` with the time you need for the interaction.

## What is intersected?

The [CPU reference](../Plugins/OpenWater/Source/OpenWater/Public/OpenWaterTrace.h) clips XY in double precision to the outermost sample centres. Each segment walks only the quads it crosses, testing both triangles along the same diagonal as the mesh. A vertical segment needs one quad. The first wet hit wins, in either direction. A coplanar segment has no unique crossing. Each vertex represents bed elevation plus water depth. Interpolated depths at or below 0.15 mm count as dry. At shared edges the normal can belong to either face.

The [compute shader](../Plugins/OpenWater/Shaders/OpenWaterTrace.usf) dispatches one lane per segment. The readback contains a 16-byte clock record plus 32 bytes per segment, or 2,064 bytes for 64 segments. No grid snapshot or blocking wait is required. The shader uses float precision after clipping. At grazing angles or very close to a dry edge, a small height difference can change a hit. Keep the vertical coordinates near the local water level.

A trace intersects the solver surface at one instant. Short visual wind waves, shading normals, refraction, foam, offshore extension, spray and falling sheets are outside this query. A dry vertex on the CPU display mesh is slightly recessed to hide it. The trace uses the physical bed there. Use a separate Unreal collision trace and compare fractions if a solid object should block selection. A water trace does not register Chaos collision geometry.

## Regression tests

- `./Tools/test.ps1` checks endpoints, dry triangles, long and short paths, first-hit order through a crest and 3,600 seeded segments against an exhaustive triangle search using independent cross products.
- `./Tools/lab.ps1 Test` runs `OpenWater.GPU.Traces` with a moving dam and a 512-wide sloping surface. The GPU advances again before collection. The result must retain the earlier clock. `OpenWater.Editor.Traces` exercises actor transforms, ticket ownership, cancellation and backend changes.
- `./Tools/lab.ps1 MCP -SkipBuild` compares a trace with a simultaneous resident probe through the editor bridge. The domain moves after submission.

On Windows with UE 5.9.0 build 61469031 and a high-end desktop GPU, the three trace batches returned 1/1, 58/64 and 63/64 hits under D3D12 SM6, D3D11 SM5 and Vulkan SM6. Across those tests the largest height difference from the CPU reference was 0.00001666 m. The largest difference in segment fraction was 0.00000588. These figures compare numerical implementations on the test inputs. Mesh resolution, the shallow-water model and the age of a sample also affect how closely a contact matches a real object.

## Make a splash without waiting for a hit report

Call **Add Water Impulse Along Segment** with one segment, radius in metres and signed peak speed in m/s. Positive speed pushes outward and negative speed draws inward. Radius runs from one cell to the domain width. Speed must be nonzero with magnitude at most 4 m/s. A valid miss is a no-op. The return value indicates acceptance. Request a separate trace if the caller needs hit data.

On a resident field a compute pass finds the first crossing. The impulse pass reads the result on the GPU and changes discharge before the next simulation step. This avoids waiting for a host readback, leaves the public trace slot free and preserves mass. A CPU domain uses the same segment semantics. The agent equivalent is `ImpulseWaterAlongSegment` with `id`, `segment`, `radiusMetres` and `speedMetresPerSecond`. Use the singular `segment` with the same start and end fields as above.

## Try it in WaterLab

Click the simulated water in any showcase. The [sample cursor](../Source/WaterLab/WaterLabShowcase.cpp) deprojects the clicked pixel and checks the first crossing over 100 m, in either direction. It applies a radial velocity impulse at the hit UV. The offshore extension, boat and scenery do not take part in this test.

```powershell
./Tools/creek.ps1 Pick -SkipBuild
```

The regression casts down toward a wave and up from beneath it at 10.9 seconds of water time. Open `build/Shore/Dive/Pick/index.html` to compare both views with matching controls. The [check](../Tools/check_pick.py) requires a wet crossing, an error under 0.1 pixel when projecting back to the camera, visible motion around the selected pixel and a surface at least 1 cm from its initial level in one of the two views. At 1080p on the Windows test system and UE 5.9.0 D3D12 build, the two hits were 16.36 cm and 16.84 cm above the initial level. The optional measurement took four frames to return. The interactive splash runs independently of that measurement.
