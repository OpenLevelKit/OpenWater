**Play [WaterLab in your browser](https://openlevelkit.dev/play/)** or download the same Unreal Engine 5.9 Shipping build for local hosting. The demo is free. OpenWater’s original code is MIT licensed for personal and commercial use.

This prerelease includes ten showcase views and seven simulation presets. Use a current 64-bit desktop browser with WebGPU, WebAssembly memory64 and compatible hardware. The first launch can download about 170 MB. The forward and deferred renderers both use portable water with a CPU simulation. Desktop Lumen, Nanite and the native GPU solver are outside this build.

1. Compare the ZIP’s SHA-256 to the adjacent checksum file. On Windows, run `Get-FileHash -Algorithm SHA256 .\WaterLab-0.3.0-wasm.1-Shipping.zip`.
2. Extract the ZIP and read `WaterLab-Terms.txt` before playing. Keep the runtime and its notices together. The compiled Unreal runtime is subject to [Epic's terms](https://www.unrealengine.com/eula/unreal).
3. For local play, serve the `Wasm` directory over loopback using the [browser guide](https://github.com/OpenLevelKit/OpenWater/blob/v0.3.0-wasm.1/Docs/Web.md). Opening the HTML file directly does not work.

[Windows builds](https://github.com/OpenLevelKit/OpenWater/releases/tag/v0.3.0-dev) · [Source and setup](https://openlevelkit.dev/source/)
