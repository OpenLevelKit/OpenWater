// Surface slopes for both sides of the offshore join. Keep the long
// waves and the current in transmission, plus some finer distortions.
#include "OpenWaterRipples.ush"
WaterBend=float3(slope+lerp(transmitted,ripple,.19),waterDepth);

// At grazing angles a small normal change can switch the reflected
// sample between the bank and the sky. Reduce the angular range of the
// real-time lookup and broaden its highlight. This leaves displacement,
// refracted rays and the path-traced normal untouched.
float2 reflection=slope*(1-.61*Grazing)+ripple*(1-.42*Grazing);
lostVariance+=.003*Grazing;
return float4(normalize(float3(-reflection,1)),lostVariance);
