#pragma once

namespace OpenWater
{
// SI units. q = depth times velocity. Also the GPU buffer layout.
struct Cell { float h = 0, qx = 0, qy = 0, bed = 0; };
static_assert(sizeof(Cell) == 4 * sizeof(float));
enum class Scene { Sink, Drain, Breach, Beach, River, Lake, Dam, Custom };
inline constexpr const char* Names[] = {"sink","drain","breach","beach","river","lake","dam","custom"};
inline constexpr float Dry = 1.e-6f;
// Thin films below the surface cutoff still participate in the solver.
inline constexpr float SurfaceDepth = .00015f;
inline constexpr float Gravity = 9.81f;
}
