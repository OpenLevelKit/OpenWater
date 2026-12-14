// Material custom expression. Coordinates and waves are in local metres.
uint width, height;
Field.GetDimensions(width,height);
float2 texel=rcp(float2(width,height));
float4 s=Texture2DSampleLevel(Field,FieldSampler,Coord,0);
float4 a=Texture2DSampleLevel(Field,FieldSampler,Coord-float2(texel.x,0),0);
float4 b=Texture2DSampleLevel(Field,FieldSampler,Coord+float2(texel.x,0),0);
float4 c=Texture2DSampleLevel(Field,FieldSampler,Coord-float2(0,texel.y),0);
float4 d=Texture2DSampleLevel(Field,FieldSampler,Coord+float2(0,texel.y),0);
float2 slope=float2((b.x+b.w)-(a.x+a.w),(d.x+d.w)-(c.x+c.w))/(2*Pitch);
// Preserve changes in slope on steep fronts instead of clipping them to
// the same normal. Wind.xy is the derivative of the displaced short waves.
slope=slope*rsqrt(1+dot(slope,slope)) + Wind.xy;
float2 p=Coord/texel*Pitch;
float2 flow=s.yz;
float waterDepth=s.x;
float2 pixelDx=ddx(p),pixelDy=ddy(p);
#include "OpenWaterRipples.ush"
return float4(normalize(float3(-slope-ripple,1)),lostVariance);
