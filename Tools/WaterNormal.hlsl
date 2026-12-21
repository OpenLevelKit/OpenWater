#include "WaterSlopes.hlsl"
FoamSlope2=dot(slope,slope);
float2 pixelDx=ddx(p),pixelDy=ddy(p);
float rainPixel=max(length(pixelDx),length(pixelDy));
#include "RainRings.hlsl"
#include "WaterInterface.hlsl"
