# Run your first water scene

Launch Tidepool Cove in the WaterLab sample project, make a wave, and inspect how lighting changes the water. The full [source checkout](/source/) contains WaterLab. The drop-in runtime ZIP contains only the plugin.

![Tidepool Cove with incoming waves and wet sand](tidepool-cove.jpg)

## Start WaterLab

On Windows, install Unreal Engine 5.9, MSVC with the Windows SDK and PowerShell. Use a Direct3D 12 GPU with Shader Model 6. Close any open WaterLab session before rebuilding.

Open PowerShell at the checkout root, next to `WaterLab.uproject`. The first run builds the required target and may take several minutes.

```powershell
./Tools/creek.ps1 Play -Scene Shore
```

If the installation cannot be found, set `UE_59_ROOT` to the folder containing `Engine`. You can also double-click **Play Tidepool Cove.cmd** to use an existing staged game when available.

## Make a wave

Click a wet spot or press **P**. Follow the advancing wave up the sand. Press **Space** to pause, then press it again to resume.

| Key | What to look for |
| --- | --- |
| M | Change the wave maker and watch the next wave form. |
| T | Switch between daylight and sunset. |
| L | Compare Lumen, screen space reflections and reflections off. |
| N | Switch the surrounding rocks, wood and pines between Nanite and fallback meshes. |
| U | Enter the waterline view. Press C to cycle cameras. |
| O | Cycle clear water, tannin-stained water and coffee optics. |

Nanite applies to the scene geometry. The water uses its own displaced surface. See [lighting and rendering](/docs/rendering/) for details.

## Try another scene

Close the current scene before starting another. Run one command at a time.

```powershell
./Tools/creek.ps1 Play -Scene Inlet
```

Watch the river enter the sea in [Driftwood Inlet](/docs/rivers/). For a waterfall, try [Fern Falls](/docs/waterfalls/).

```powershell
./Tools/creek.ps1 Play -Scene Falls
```

## Bring water into a game

Use the [installation guide](/docs/installation/) for your own C++ project. For editor automation, connect [OpenWater Agents](/docs/agent-setup/) and choose a [ready-to-copy prompt](/prompts/).
