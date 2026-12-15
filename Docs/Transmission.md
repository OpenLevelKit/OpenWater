# Seeing a translucent mesh through water

Use a submerged layer for an RGBA image on a mesh, such as a marker, a translucent leaf or a small bubble card. An ordinary transparent material can disappear behind the surface because Unreal draws [Single Layer Water before regular translucency](https://dev.epicgames.com/documentation/unreal-engine/single-layer-water-shading-model-in-unreal-engine).

## Try it in WaterLab

```powershell
./Tools/lab.ps1 Build
./Tools/creek.ps1 Transmission -SkipBuild
./Tools/creek.ps1 Play -LayerMode Layer -Waves Off -SkipBuild
```

Open `build/Shore/Off/Transmission/index.html` for the comparison. The large red disc is 58 cm below the resting surface. The small disc is above the water. Look for the solid bar cutting across the large disc, then switch the right-hand view to the opaque reference. The outlines should bend together. Lowering opacity should reveal more of the bed. With ordinary translucency, the large disc disappears. The second view moves the water, bar, discs and camera together by millions of centimetres and rotates them 71°. The surrounding landscape stays put.

## Use it in a project

1. Use a conventional mesh with UV0 and a separate material slot. For the clearest silhouette, put the shape in the alpha channel of a non-virtual sRGB Texture2D. Use straight alpha, with color extending into transparent edges.
2. Give the geometry some room for refraction. To show a 1 m image on a 1.8 m card, set UVScale to 1.8. An unpadded silhouette can be clipped by the original mesh. The projection can only draw where the rasterizer finds the mesh.
3. Call **Set Submerged Mesh** on the water domain. Supply the mesh component, zero-based slot, linear tint, optional texture and UVScale in [1, 8]. Tint alpha in [0, 1] controls opacity. A null texture uses white. Configure a resident GPU field. **Has Submerged Mesh** distinguishes registration from an active material by its ActiveOnly input.
4. **Remove Submerged Mesh** restores the previous override or the mesh default. A gameplay material assigned after registration takes precedence. Releasing a resident surface restores the original material and retains the binding for the next activation. Each slot should belong to one domain.

```cpp
if (Water->SetResidentSurface(true))
{
    const FLinearColor Tint(1.f, .018f, .05f, .68f);
    Water->SetSubmergedMesh(Card, 0, Tint, DiscTexture, 1.8f);
}
```

### Unreal MCP

Call `SetWaterTranslucency` with `id`, the full `actorPath`, `enabled=true` and a slot. Omit `componentName` for a mesh root. The optional fields are `texturePath` (a Texture2D object path), `imageScale`, `red`, `green`, `blue` and `opacity`. Use `InspectWater` and check `submergedMeshes`. The editor stores the assignment without replacing the scene material. In game, a resident domain can activate it. Send `enabled=false` with the same actor, component and slot to unregister it.

## What the renderer does

The first active domain acquires a world depth texture. A scene view extension copies opaque depth after the deferred base pass, before water. This is a GPU-local R32F texture at the initial viewport size capped at 1920 × 1080, or 7.91 MiB. Dynamic resolution uses normalized viewport coordinates. The last domain releases the texture and the pass. There is no per-frame depth readback.

The translucent material applies its own depth test. It checks whether the visible surface lies in the wet part of the domain using split world coordinates. It estimates the refracted UV from the same [Snell projection](Ripples.md) as the water. It recomputes the longer waves from the water field and the shared wave clock. It takes the shortest ripples from the reflection normal. Interpolating UV divided by depth and reciprocal depth across a triangle lets the image and the occlusion test follow that shift. The shader estimates extinction with the domain's absorption and scattering coefficients. In air it uses ordinary scene depth.

This is an unlit replacement material. It cannot carry over an arbitrary glass shader, sort intersecting transparent surfaces, trace off-screen geometry or reconstruct a silhouette outside the source triangles. The first-order projection is most accurate on planar cards. Strong curvature, large UV seams, multiple overlapping domains or surfaces near the frame edge can expose errors. A surface-height test can misidentify another water surface in the same column. Use a resident field and a deferred perspective game view. Portable, mobile, split screen, scene captures and path tracing are outside this test.

## Two-eye comparison

![In both eyes the red marker is visible behind the stone bar and the exposed strip of sand no longer crosses the wave](stereo.webp)

Run the optional stereo suite on the Windows D3D12 SM6 editor host. The first launch with instancing can compile another set of shaders. The command-line override lasts for the current launch.

```powershell
python Tools/validate.py --suite stereo
./Tools/creek.ps1 Play -Stereo Instanced -LayerMode Layer -Waves Off -SkipBuild
./Tools/creek.ps1 Play -Stereo Separate -Underwater -EyeCM 0 -Waves Off -SkipBuild
```

Open `build/Shore/Stereo/index.html`. Use the slider on each eye. Compare the central marker to the opaque reference and to the view with only the small disc in air. Then switch to the waterline and the dive. The camera is 45 cm below mean water level in the dive. [The check](../Tools/check_stereo.py) reads the render log and PNG for each capture, verifies the actual instancing setting on the depth pass and saves the eye measurements to `check.json`.

For one scene view the copy covers the texture. For a left and right perspective pair, the plugin dispatches twice into disjoint horizontal regions of the same texture. Each pass uses its own view rectangle, frame stamp, scene-view ID and width. The material clamps both depth lookups within the current eye, including at the edge of the image. The [surface projection](../Tools/Refraction.hlsl) uses each lens's two focal lengths. The [reflection under the wave](../Tools/ViewWindow.hlsl) also accounts for an off-center lens.

Both eyes previously lost the submerged marker while the ordinary opaque disc remained visible. With the depth copy enabled for stereo, the bar still occluded the disc and the marker in air stayed visible. These are the intersections over union of the projected and opaque outlines at 1920 × 1080 output, 960 × 1080 per eye. The area average over the whole image is 320 × 180 for the shape check.

| UE 5.9 stereo emulator | Input | Left | Right |
| --- | ---: | ---: | ---: |
| Separate | 100% | 98.77% | 98.31% |
| Separate | 50% | 97.67% | 97.87% |
| Instanced | 100% | 98.77% | 98.12% |
| Instanced | 50% | 97.67% | 97.87% |

The [waterline check](Underwater.md#stereo-waterline) also compares both eyes at native resolution. This covers the two-view emulator in a desktop deferred game view. Physical headsets, lens distortion, motion reprojection, mobile multiview, MSAA, texture arrays and split-screen players remain unverified. See [Epic's XR performance settings](https://dev.epicgames.com/documentation/en-us/unreal-engine/xr-performance-features-in-unreal-engine) for the engine switch. Identify the target device and measure it before budgeting frame time.

## Reproduction and cost

### Single camera

```powershell
./Tools/creek.ps1 Profile -LayerMode Standard -Waves Off -Widths 384 -Runs 3 -SkipBuild
./Tools/creek.ps1 Profile -LayerMode Layer -Waves Off -Widths 384 -Runs 3 -SkipBuild
```

Measured in the WaterLab Shore fixture on Windows, Unreal 5.9.0 Development editor, D3D12 SM6, desktop GPU, Lumen and Nanite. Profiles used 1920 × 1080 native input, a 384 × 288 field and the wave maker off. Each mode ran three times with 240 samples per run. Numbers are medians of the three run medians and p95s in milliseconds. The unmodified control renders only the smaller disc above water. GPU frame times include the rest of the cove.

| Pass | Ordinary median | Layer median | Ordinary p95 | Layer p95 |
| --- | ---: | ---: | ---: | ---: |
| Solver | 0.0374 | 0.0374 | 0.0385 | 0.0384 |
| Depth copy | off | 0.0130 | off | 0.0196 |
| Scene translucency | 0.0189 | 0.0729 | 0.0206 | 0.0752 |
| GPU frame | 3.502 | 3.559 | 3.818 | 4.074 |

At frame 343, [the image check](../Tools/check_transmission.py) compares the red footprint at 320 × 180 from area averages of each 1080p capture. The intersection over union of the visible portions of the submerged and opaque discs was 99.00% at the origin and 98.85% in the rotated scene. The bar stayed in front. A separate pair of runs with fixed 50% and 100% input got 98.94% agreement with the corresponding opaque references. Comparing the two translucent outlines to each other gave 99.34%.

Run `python Tools/validate.py --suite appearance` for the resolution pairs as well. These checks cover the shape and occlusion of one registration fixture. Color, illumination and order among multiple overlapping layers can differ from an opaque render.

### Stereo timings

To measure the cost of showing the submerged disc in both eyes, run the pair below with `-Stereo Instanced`, with `-Stereo Separate` and without `-Stereo` for one view. The **Standard** control draws the same two meshes with ordinary translucency. Only the small disc is visible in air. **Layer** also shows the refracted disc behind the stone bar.

```powershell
./Tools/creek.ps1 Profile -Scene Shore -Stereo Instanced -Waves Off -Widths 384 -LayerMode Standard -SkipBuild
./Tools/creek.ps1 Profile -Scene Shore -Stereo Instanced -Waves Off -Widths 384 -LayerMode Layer -SkipBuild
```

We measured WaterLab at `fa0c508` on Windows UE 5.9.0 build 61469031, desktop GPU, D3D12 SM6, software Lumen, Nanite scenery and virtual shadows. The 384 × 288 resident field used the first-order solver. The camera used 100% input, TSR history at 200% and a fixed 1920 × 1080 output. Stereo divides that output between the eyes. These are desktop emulator results.

For each camera, we ran the pair four times and reversed the order on the second and fourth repetitions. We rotated the first view mode on each repetition. Each launch skipped 100 frames and measured 240. Each cell gives the median of four run medians and the median of the four p95s, in milliseconds.

| Views | Material | Depth copy | Scene translucency | GPU frame |
| --- | --- | ---: | ---: | ---: |
| Mono | Standard | off | 0.0213 / 0.0231 | 3.5329 / 4.1293 |
| Mono | Layer | 0.0130 / 0.0204 | 0.0771 / 0.0791 | 3.6080 / 4.1617 |
| Separate | Standard | off | 0.0425 / 0.0452 | 4.5199 / 5.4566 |
| Separate | Layer | 0.0379 / 0.0594 | 0.0705 / 0.0737 | 4.5522 / 5.4378 |
| Instanced | Standard | off | 0.0231 / 0.0253 | 4.1771 / 5.0367 |
| Instanced | Layer | 0.0165 / 0.0194 | 0.0468 / 0.0489 | 4.1980 / 5.0133 |

We also ran the [waterline comparison](Underwater.md#stereo-waterline) in each view mode. Solver medians across all twelve configurations were 0.03740–0.03775 ms. All 48 launches completed the scheduled water time. The translucency and post-processing timers include other scene work. Whole-frame differences also include run-to-run variation.
