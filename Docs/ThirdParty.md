# WaterLab asset credits

The WaterLab demonstration uses [Poly Haven CC0 assets](https://polyhaven.com/license). They are separate from the MIT-licensed simulation. No external scans are needed by the runtime plugin.

- [Rock Moss Set 01](https://polyhaven.com/a/rock_moss_set_01)
- [Rock Moss Set 02](https://polyhaven.com/a/rock_moss_set_02)
- [Mossy Rock](https://polyhaven.com/a/mossy_rock) adds fine surface detail to the gorge in Fern Falls.
- [Rock Face 02](https://polyhaven.com/a/rock_face_02) was imported for look development and is unused in the final scene.
- [Pine Sapling Small](https://polyhaven.com/a/pine_sapling_small)
- [Dead Tree Trunk 02](https://polyhaven.com/a/dead_tree_trunk_02)
- [Fern 02](https://polyhaven.com/a/fern_02)
- [River Small Rocks](https://polyhaven.com/a/river_small_rocks)
- [Coast Sand 01](https://polyhaven.com/a/coast_sand_01) supplies the beach color, normal and roughness maps.
- [Secluded Beach](https://polyhaven.com/a/secluded_beach) supplies the daytime shore skylight.
- [Qwantani Sunset (Pure Sky)](https://polyhaven.com/a/qwantani_sunset_puresky) supplies the sunset sky and ambient light.
- [Monbachtal Riverbank](https://polyhaven.com/a/monbachtal_riverbank)

[Fetch script](../Tools/fetch_scene.py) downloads original files to the local build directory and verifies them against Poly Haven’s metadata. WaterLab imports the geometry, texture maps and environment and supplies its own materials, scene composition and lighting.
