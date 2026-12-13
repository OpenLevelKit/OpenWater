# OpenWater development

OpenWater targets Unreal Engine 5.9. OpenWater is MIT-licensed for free personal and commercial use. Donations and studio sponsorship are optional. Read [MIT and sponsorship terms](Docs/Licensing.md) before making claims about distribution or commercial use.

- Keep independent implementation provenance. Use public papers, published behavior and the installed Unreal APIs. Do not inspect or import packaged games, Halo assets, third-party plugin internals or proprietary Blueprints for implementation guidance.
- Runtime code lives in `Plugins/OpenWater`. Experimental MCP dependencies belong in `Plugins/OpenWaterAgents` only. WaterLab is the sample host.
- Run `./Tools/test.ps1` for portable numerical changes and `./Tools/lab.ps1 Test` for engine changes on an SM5+ Windows GPU. Run `./Tools/lab.ps1 MCP -SkipBuild` after editor tool changes. For renderer changes use `./Tools/creek.ps1 Compare -SkipBuild` and `./Tools/creek.ps1 Profile -SkipBuild` on a D3D12 SM6 GPU. For falling water use `./Tools/creek.ps1 Delivery -SkipBuild` and [Fern Falls](Docs/Falls.md). For coastal changes include `./Tools/creek.ps1 Swash -SkipBuild` and the [Tidepool Cove checks](Docs/Shore.md). See [agent skill](.agents/skills/openwater/SKILL.md).
- Prefer small, focused commits. Share validation and configuration across the runtime, tools and host. Keep the independent CPU reference simple enough to audit. For GPU changes, compare like workloads using the [visual and performance targets](Docs/ReferenceReview.md).
- Preserve SI units, wet/dry behavior and the volume ledger. Keep CPU and shader tests independent. Include a failing scenario for every numerical bug you fix.
- Document observed results with the platform, backend, scene and resolution. Separate measurements from targets. Keep engine binaries, generated settings, reports, credentials and private SDK files out of version control.
- Contributions from people and AI assistants are welcome. Prepare a focused patch with attribution and tests. Only publish or open a pull request when authorized.
