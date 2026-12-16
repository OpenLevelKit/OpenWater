# Install OpenWater

OpenWater is a free, MIT-licensed runtime plugin for Unreal Engine 5.9. Use the runtime by itself for water simulation. Add [OpenWater Agents](/docs/agent-setup/) if you also want editor control through MCP.

## Before you start

Use a UE 5.9 **C++ project** with a working editor build. On Windows, install MSVC with the Windows SDK. The WaterLab scenes use a Direct3D 12 GPU with Shader Model 6. For other hardware, start with [CPU water](/docs/portable/) and review the [tested limits](/docs/limitations/).

You need a copy of the [OpenWater source](/source/). If you have the runtime plugin ZIP, extract it first. To try the included WaterLab project without installing anything into your own game, go straight to the [quickstart](/docs/quickstart/).

## Copy the runtime plugin

Close your project in Unreal Editor. Copy `Plugins/OpenWater` from the checkout into your project's `Plugins` folder. Leave out `Binaries` and `Intermediate`. For the ZIP, copy the extracted `OpenWater` folder. Keep the included license.

You should have exactly one descriptor at this path relative to your game project.

```text
Plugins/OpenWater/OpenWater.uplugin
```

If you already have an OpenWater directory, review your changes before replacing it. Avoid nesting a second `OpenWater` folder inside the first.

## Enable and build

1. Enable **OpenWater** in **Edit → Plugins**, or append the following entry to the existing `Plugins` array in your `.uproject` file. Keep the other entries.
2. Regenerate your project's IDE files if necessary.
3. Build your project's **Development Editor** target for Win64. Reopen the project.

```json
{ "Name": "OpenWater", "Enabled": true }
```

## Add your first water domain

1. Place **Open Water Domain** in a test level. Keep it upright with unit scale.
2. Choose the **Lake** preset and set the resolution width to **64**.
3. Enable **Use GPU** and **Resident Surface** on supported hardware for the displaced Single Layer Water material.
4. Press **Play**. Use a Blueprint **Add Water Impulse** at a wet point to create a ripple without adding water.

See [water domains](/docs/automation/) for terrain sampling, Blueprint node names and measurements. The WaterLab cameras, keyboard shortcuts and scenery belong to the sample project.

## If the plugin does not load

Check the descriptor location, engine version and first compiler error. OpenWater depends on Procedural Mesh Component. Keep the editor-only companion out of packaged targets. If the water appears as a colored diagnostic surface, check the two GPU options and review the [rendering guide](/docs/rendering/).
