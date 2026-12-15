#include "WaterSlopes.hlsl"
FoamSlope2=dot(slope,slope);
float2 pixelDx=ddx(p),pixelDy=ddy(p);
#include "WaterInterface.hlsl"
