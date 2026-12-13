# Contributing to OpenWater

A useful change starts with a case someone else can reproduce. Include the preset or terrain, width, elapsed simulation time, CPU or GPU backend, expected behavior and observed behavior. For a spill, include volume inside the domain, volume removed and depth at a named point. For rendering, match camera, resolution and simulation time.

## Independent implementation

Use published mathematics, public behavior descriptions and Unreal's supported APIs. Record sources and permissions in your patch. Do not copy third-party code, shaders, asset graphs, screenshots or sample content into the implementation. Keep proprietary game installations and unpacked content outside the research and build process. No commercial plugin is necessary.

The initial reference survey used the public [Fluid Flux overview](https://imaginaryblend.com/2021/09/26/fluid-flux/), [Fab listing](https://www.fab.com/listings/196c70cd-1283-4249-bf6b-c3019d1cbe11?lang=en) and [Epic discussion](https://forums.unrealengine.com/t/imaginaryblend-fluid-flux/2420009) for use cases. The solver references and independent tests are documented in [Numerics](Docs/Numerics.md). No Halo or Fluid Flux implementation assets were examined.

## Review checklist

- Add a failing test for a numerical defect, then make it pass. Keep the CPU reference and GPU behavior in agreement. Do not loosen a tolerance to hide drift.
- Run the portable suite for simulation changes. Run Unreal automation on a real RHI for shader, actor or editor work. For protocol changes, run the live MCP test.
- Profile comparable builds with warm shaders. Report simulation, render, transfer and frame costs separately. Name the device, resolution, substeps and sample count.
- Keep editor dependencies out of game targets. Never upload installed engine code, console SDK material or customer content. Review [license status](Docs/Licensing.md) before redistribution.
- Submit a focused change with test results and remaining gaps. AI-assisted contributions follow the same standards. Use the [pull request template](.github/pull_request_template.md) when a remote is available and publication is authorized.
