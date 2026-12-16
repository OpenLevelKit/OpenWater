# Play WaterLab in a browser

[Choose a scene](https://openlevelkit.dev/play/) to run a free Unreal Engine 5.9 demo on your own device. WaterLab runs as WebAssembly and draws with WebGPU. There is no sign-in, editor install or remote GPU session. [OpenWater is MIT licensed](Licensing.md). The demo also contains Unreal Engine, so read the [WaterLab terms](https://play.openlevelkit.dev/v0.3.0-wasm.1/WaterLab-Terms.txt) before launching it.

## First launch

Use a current desktop browser with hardware acceleration, WebGPU and BC texture compression. Chrome on Windows is the reference browser. Budget about 170 MB for a first visit on a Brotli-capable connection. The game only downloads after you choose to play. Browser storage policy, available memory and the renderer affect subsequent visits.

Leave the renderer on **Auto** to let Unreal choose. Try **Forward** if the deferred path is unavailable. Deferred requires at least five color attachments and 40 bytes per sample. A browser can support WebGPU and still lack the required adapter features. Check the compatibility message before trying a different device or the [Windows build](https://openlevelkit.dev/source/).

This prerelease runs the [portable CPU solver](Portable.md) and the mobile forward or deferred renderer. The native desktop GPU simulation, Lumen, Nanite and the experimental editor MCP toolset are separate paths. A browser pass on Windows does not certify phones, tablets or consoles.

## Choose an experiment

Use **Controls** in the top right for buttons or use the keyboard. **Space** pauses and resumes. Select **All scenes** to return to the picker.

| Scene | URL value | Try this |
| --- | --- | --- |
| Tidepool Cove | `cove` | Press T to change the light. Watch the shallow water over the sand. |
| Driftwood Inlet | `inlet` | Press C to follow the river into the sea. |
| Forest Creek | `creek` | Press P to send a ripple through the rocks. |
| Fern Falls | `falls` | Compare the pool from two cameras with C. |
| Survey Launch | `launch` | Watch the wake pass the stern. |
| Floating buoy | `buoy` | Look for the delay between a wave and the buoy’s response. |
| Breaking waves | `breakers` | Follow the crest into the shallows. |
| Underwater | `dive` | Press U to cross the waterline. |
| Sliding Basin | `tank` | Compare the red marks on the tank as it stops. |
| Coupled Basins | `outlet` | Wait three seconds for the valve. V closes or opens it. R refills both basins. |
| Sink, drain and breach | `sink`, `drain`, `breach` | Press B to break the sink or R to reset. |
| Beach, river, lake and dam | `beach`, `river`, `lake`, `dam` | Use 4 through 7 to compare the four grids. |

In the showcases O changes the water tint. In the seven lab presets C toggles coffee, F adds water and 1 through 7 switch experiments. Color changes the optical model only.

A [link to the valve](https://play.openlevelkit.dev/v0.3.0-wasm.1/?scene=outlet&tab=browser) loads the game directly. Substitute a listed `scene` or add `&tier=forward` or `&tier=deferred`. Unknown scene names select Tidepool Cove. The Shipping shell chooses from fixed flags and disables command lines in URLs. Use `tab=browser` for browser keyboard navigation.

## Run the downloaded build

Download the Shipping ZIP and checksum list from the [Wasm prerelease](https://github.com/OpenLevelKit/OpenWater/releases/tag/v0.3.0-wasm.1). Compare the ZIP hash before extracting it. With the Wasm platform installed in UE 5.9, run the following commands in PowerShell. Set `UE_59_ROOT` to the installation directory containing `Engine`.

```powershell
Get-FileHash -Algorithm SHA256 ./WaterLab-0.3.0-wasm.1-Shipping.zip
# After checking the hash, extract the ZIP into a new folder.
Expand-Archive ./WaterLab-0.3.0-wasm.1-Shipping.zip -DestinationPath ./browser-demo
Get-Content ./browser-demo/WaterLab-Terms.txt
python "$env:UE_59_ROOT/Engine/Platforms/Wasm/Build/Tools/web/serve.py" --root ./browser-demo/Wasm --bind 127.0.0.1 --port 8080 --immutable
```

Open `http://127.0.0.1:8080/?scene=cove&tab=browser`. Stop the server with Ctrl+C. Opening the HTML file directly cannot provide the required isolation, service worker and range responses.

## Build and verify

Use the full repository on Windows, UE 5.9 with Wasm enabled, a matching Emscripten SDK, MSVC, Python and installed stable Chrome with WebGPU. The reference SDK is 6.0.10. Set `WASM_EMSDK_ROOT` to the activated SDK root and `UE_59_ROOT` to the engine root. Configure [release privacy checks](Release.md) before building.

```powershell
python -m venv .venv
$py = "./.venv/Scripts/python.exe"
& $py -m pip install brotli playwright
python Tools/validate.py --suite portable
./Tools/wasm.ps1 -Python $py -OutputFolder ./build/release-wasm
& $py Tools/package_wasm.py verify --engine $env:UE_59_ROOT --folder ./build/release-wasm
```

Use a new release folder. Keep the independent checksum record under `build`. The script builds a clean project copy, cooks a control and a Shipping version, and compares every retained IoStore chunk except the changed container header. The Wasm-only rules skip ten calibration, editor, import and unused rendering assets. Texture detail and mesh inputs stay intact. A temporary workspace holds the two cooks. Keep the separate build logs and symbols private.

Verification checks the file inventory, stripped Wasm sections, command line, compressed copies, cooked packages and actual browser behavior. Only the reviewed Shipping ZIP and SHA-256 file belong in a draft. The [Wasm publication workflow](https://github.com/OpenLevelKit/OpenWater/actions/workflows/wasm-release.yml) rechecks the release tag, draft, filenames and downloaded hashes against the independent checksum file. Use a dry run before any authorized publication.

## Test a host

Serve each release under its own HTTPS folder. Set `Cross-Origin-Opener-Policy: same-origin` and `Cross-Origin-Embedder-Policy: require-corp` on the page and worker scripts. Serve WebAssembly as `application/wasm`. Keep range responses uncompressed and return HTTP 206 with the matching Content-Range. Only send a Brotli sidecar for a full request that accepts it. Keep symbols, staging logs and private configuration outside the public folder.

```powershell
$url = "https://play.openlevelkit.dev/v0.3.0-wasm.1/"
& $py Tools/check_wasm.py --url $url --engine $env:UE_59_ROOT --host-only
& $py Tools/check_wasm.py --url $url
```

Run these commands from the current OpenWater checkout. The first uses Unreal’s Web Doctor with container hashing and identifies the HTTP client as OpenWater to avoid a [browser integrity error](https://developers.cloudflare.com/support/troubleshooting/http-status-codes/cloudflare-1xxx-errors/error-1010/) on Cloudflare. It requires the Wasm platform, and it leaves the engine installation unchanged.

The browser check opens all 17 choices in each renderer at 1280 × 720. It checks isolation, a first frame, the actual renderer, scene identity, finite water measurements and a moving clock. It also exercises controls, drain flow, breaking and resetting the sink, crossing the waterline and conservation through the valve. Add `--scene sink outlet --tier forward` for a focused run. Use `--browser msedge` with an installed Edge browser.

The test enables a fixed `check=1` switch for local console samples. Normal play does not need the switch. Report the release, browser family, tier and failing step when filing an issue. Keep raw browser logs and device information private.
