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

This is an unlit replacement material. It cannot carry over an arbitrary glass shader, sort intersecting transparent surfaces, trace off-screen geometry or reconstruct a silhouette outside the source triangles. The first-order projection is most accurate on planar cards. Strong curvature, large UV seams, multiple overlapping domains or surfaces near the frame edge can expose errors. A surface-height test can misidentify another water surface in the same column. Use a deferred, perspective, single-player game view with a resident field. Portable, mobile, stereo, split screen, scene captures and path tracing are outside this test.

## Reproduction and cost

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
