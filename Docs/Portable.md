# Forest Creek on the CPU

OpenWater is free under the [MIT license](Licensing.md), including for commercial use. The portable surface renders the same depth and flow data on a small CPU grid. It needs a graphics device for drawing but no compute shader for the simulation. The Windows preview below uses the mobile renderer.

![Forest Creek rendered in the Windows ES3.1 preview with the CPU driving the stream](portable-creek.jpg)

## Try it in WaterLab

Run these commands from the repository root on a Windows UE 5.9 development machine. Close WaterLab between runs.

```powershell
./Tools/lab.ps1 Build
./Tools/creek.ps1 Play -Portable -SkipBuild
./Tools/creek.ps1 Play -MobilePreview -SkipBuild
```

Press P or click the water to disturb it. C changes the camera and O cycles clear water, tannins and coffee. W adds wind detail. The Windows D3D12 path keeps desktop lighting. The Windows D3D11 ES3.1 path uses the mobile renderer and a separate clear-stream optical preset. Both paths use conventional geometry for the trees, logs and rocks. A change of backend affects lighting and materials as well as simulation resolution.

## Use in a project

1. Add an Open Water Domain. Start with a width of 32 or 64. Select a built-in bed or load your own.
2. Call **Set Portable Surface** with Enabled set to true. Check the return value and **Is Portable Surface Active**. Clear any custom surface override first. The call switches off GPU simulation. If a resident field was active, the handoff waits once for a full snapshot. Avoid switching on every tick.
3. Use Set Water Optics or Set Wind Waves, add sources or impulses, then advance the domain. For ordinary play enable Running. For scripted playback pause it and check the actual time returned by Advance Water.
4. On a supported desktop GPU call Set Resident Surface with Enabled set to true to upload the state and resume the resident solver. The portable preference remains available when leaving resident mode. To return to the unlit diagnostic material on a CPU domain, call Set Portable Surface with Enabled set to false.

When a domain requests GPU residency but the world lacks the required feature level or texture formats, OpenWater can use the lightweight surface if the material is available and no custom surface is assigned. This does not rescale a user's grid. Large domains cost more to advance and upload on a CPU. Check Can Use GPU, Is Portable Surface Active and the simulation clock separately.

Through [Unreal MCP](Automation.md) call ControlWater with action `portable`. Verify `portableActive`, `stats.bGPUActive` and `stats.bResident`. Use `step` to advance a paused CPU domain. Use `resident` to resume on a compatible GPU or `diagnostic` to inspect the simple mesh.

## What the material reads

The [domain](../Plugins/OpenWater/Source/OpenWater/Private/OpenWaterDomain.cpp) updates one mesh section during an ordinary CPU step. The water vertices follow bed height plus depth. Vertex colors carry four normalized bytes. Red stores depth up to 0.5 m, green and blue store the two velocity components up to approximately ±4 m/s and alpha hides dry fragments. Quantization only affects shading. Samples, flow and volume calculations use the full simulation state.

The [ripple expression](../Tools/PortableWater.hlsl) uses three directions in each of four dispersive wave bands, fades unresolved detail and drifts smaller ripples with the current. It repeats on a 32 s visual clock. The expression needs no texture samples. Single Layer Water and other parts of the scene still have rendering costs. Wind changes normals on this path. Foam follows local speed. The resident path adds field history, vertex displacement from the GPU, [projected sunlight](Caustics.md) and [underwater optics](Underwater.md).

## Reproduce the checks

```powershell
python Tools/validate.py --suite mobile --skip-build
./Tools/creek.ps1 Compare -SkipBuild
```

The mobile suite runs seven diagnostic captures and four creek controls on each of the two CPU rendering paths. The comparison page in `build/Creek/compare.html` offers both CPU renders when their Clear.png files exist. Use [the image checker](../Tools/check_portable.py) on matching 1920 × 1080 views. It checks contrast, the position of a pulse and the relative colors and brightness of the liquids. It is a regression test for this scene.

On Windows UE 5.9.0 with a high-end desktop GPU, the two CPU paths agreed at 3.000000 s on a 64 × 48 grid over 24 × 18 m. The Windows ES3.1 image at frame 135 recorded 4.500000 s, 49,967.932604 L and a ledger residual of −0.00479768 L. The editor test `OpenWater.Editor.Portable` also checks queued GPU work during a mode switch, a CPU drain step and preservation of every cell on returning to the GPU.

[Unreal's mobile rendering paths](https://dev.epicgames.com/documentation/unreal-engine/rendering-features-reference) vary by platform and renderer. Windows ES3.1 emulation does not measure battery use, sustained frame time, hardware bandwidth or a phone's memory consumption. The full forest uses desktop-quality scans. Budget the environment independently when preparing a device build. Android, iOS and console builds remain untested.
