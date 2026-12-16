This is a development build for **Unreal Engine 5.9.0 on 64-bit Windows**. OpenWater is free under MIT for hobby and commercial projects.

| Choose a download | How to use it |
| --- | --- |
| **OpenWater · Win64-Editor.zip** | Close Unreal Editor. Extract the `OpenWater` folder into your project's `Plugins` directory. Enable OpenWater and restart. This is the runtime plugin for the matching 5.9.0 editor. Rebuild from source for a different engine build or a packaged game. |
| **WaterLab · Win64-Shipping.zip** | Try the standalone demo without installing the editor. Extract the entire ZIP, read `WaterLab-Terms.txt` and run `WaterLab.exe` for the lab. For Forest Creek, open PowerShell in the extracted WaterLab folder and run `.\WaterLab.exe -WaterShowcase`. The showcases target DirectX 12 and Shader Model 6. |
| **OpenWater · plugin.zip** | Build just the runtime plugin from source. |
| **OpenWater · source.zip** | Build the full project with both plugins, WaterLab, tests and documentation. OpenWater Agents is experimental and available as source only. |

**Before opening a ZIP**, compare its SHA-256 with the corresponding line in `SHA256.txt` from this release. In PowerShell, run `Get-FileHash -Algorithm SHA256 .\*.zip` in your download folder. These project binaries are unsigned. The checksum list covers the four named OpenWater and WaterLab ZIPs. GitHub generates its own source archives separately.

[Installation guide](https://openlevelkit.dev/docs/installation/) · [Showcases](https://openlevelkit.dev/showcase/) · [Unreal Engine terms](https://www.unrealengine.com/eula/unreal)
