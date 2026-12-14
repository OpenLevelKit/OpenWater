# Which water problems can OpenWater solve?

Use a domain for one free surface above a bed. This works well for a river, a flooded room or a pool. When a problem requires two surfaces above the same point, stop and decide how water should pass between them before choosing a solver.

This checklist takes its questions from the Limitations section of [Imaginary Blend's public product description](https://imaginaryblend.com/2021/09/26/fluid-flux/) and our [visual reference review](ReferenceReview.md). It describes OpenWater. Version-specific claims about another product need testing against that version.

## Physics and gameplay

| Question | Current behavior | How to check or extend it |
| --- | --- | --- |
| Can I tune one part without breaking the rest? | A source changes the mass balance and can affect the entire domain. A pressure impulse changes momentum. | Start with a paused [sink](Automation.md), vary one input, step a known interval and compare the ledger and probes. |
| Can I run under a bridge or inside a cave? | A single grid stores one floor and one free surface per cell. A [layered terrain bake](Automation.md#bridges-caves-and-moving-domains) selects a local height interval and can ignore specific overhead actors. | Use a clear starting point below the ceiling, exclude a separate bridge actor or import surveyed heights. Separate pools can have individual domains. There is no automatic transfer between them or pressure against a ceiling. |
| Can I move or rotate the simulation? | The field is actor-local and uses metres. Use unit scale, upright Z and yaw. [Set Water Pose](Automation.md#bridges-caves-and-moving-domains) carries the state, including a resident field and active local sources. | Moving through the landscape requires new bed data. Acceleration of the container does not currently induce slosh. |
| Can I simulate a breaking wave or waterfall? | The solver supports steep bores, shoaling, run-up and retreat. [Fern Falls](Falls.md) accounts for drops in flight and water entering a pool. | A single-valued surface cannot turn over. A curling lip needs tracked free-flight mass, momentum and a splash landing test. An opaque foam streak alone would not meet that requirement. |
| What do I get for gameplay queries? | CPU samples read current state. Resident fields provide ticketed [GPU samples](Automation.md) with their solver time. [Buoyancy](Buoyancy.md) runs an independent batch and rejects stale readings. The CPU mirror can be stale. | Use explicit synchronization when a full snapshot is essential. Never silently substitute stale water for a fresh hit. |
| Is simulation deterministic or networked? | Fixed inputs, controlled steps and [CPU/GPU tolerance tests](Numerics.md) are available. There is no guarantee of identical bits across hardware. | A host can run the CPU solver without graphics. For authoritative gameplay, compute critical levels on the server. Snapshot replication, resynchronization and dedicated-server soak tests remain open. |
| What are the size and precision limits? | One runtime grid has width 32–512 and height floor(3 × width / 4). Collision baking stops at width 256. Imported spacing is 0.01–10 m. Bed and level inputs accept ±10,000 local metres. | A resident test holds 50 cm above a bed 500.25 m up. Input range alone says little about accuracy. Keep a local vertical origin and choose several cells across important gaps. Measure peak memory, solver time and drift at the target scale. |
| Can I stream a whole world? | [Driftwood Inlet](Ocean.md) exchanges water at a prescribed stage. The offshore mesh extends the view beyond the physical grid. | The [camera regression](Underwater.md#water-at-distant-world-coordinates) moves the scene 125 km vertically and checks the waterline. Separate simulations still need conservative coupling at seams, streaming and persistence. |

## Rendering and automation

| Question | Current behavior | Check |
| --- | --- | --- |
| Will it work with Lumen and Nanite? | WaterLab uses Lumen and checks Nanite proxies for surrounding objects. In the installed UE 5.9 build, Single Layer Water needs conventional surface geometry. | [Compare and Effects](Rendering.md) cover reflections, GI, fallback geometry and optics. Test your own project settings before enabling a new platform. |
| What can I see through the surface? | Single Layer Water can refract the opaque scene behind the surface. The underwater pass samples scene color and depth. | Check your translucency pass order. We do not guarantee submerged translucent objects, correct off-screen reflection, or path-traced water. Use opaque submerged proxies where appropriate. |
| Does the underwater view meet the surface? | The active [waterline view](Underwater.md) uses the live field and wind displacement. | Check both directions across the surface and shallow edges. Overlapping volumes, arbitrary baked meshes and instanced stereo need independent tests. |
| Do I need a repainting editor viewport? | The [agent tools](Automation.md) can pause, edit, advance and inspect the solver explicitly over Unreal MCP. | Compare the reported completed time. A viewport must redraw to display the new frame. |
| Can I use it on phones or consoles? | A [portable CPU mesh](Portable.md) avoids resident compute and uses a smaller material. The simulation stores full-width float state. | The Windows ES3.1 preview is a compatibility check. Test physical devices for optical differences, precision, thermal limits and sustained frame times. Xbox, PlayStation including PS4, mobile hardware and VR are unverified. |

For a new target, record the engine build, platform, RHI, resolution, camera, grid size, water time, renderer settings and median and p95 timings. Compare the same workload. A public demonstration is useful for judging motion but cannot establish a speed ranking on different hardware.
