// Approximate light concentration from a warped surface. Fade on deep
// columns and distant pixels. This is an artistic transmission modulation.
uint width,height;
Field.GetDimensions(width,height);
float2 p=Coord*float2(width,height)*Pitch;
float footprint=max(length(ddx(p)),length(ddy(p)));
#include "CausticPattern.hlsl"
float strength=smoothstep(.03,.25,S.x)*(1-smoothstep(.65,1.6,S.x))*(1-smoothstep(.02,.12,footprint));
return Base * (1+strength*(light-.24)*.64);
