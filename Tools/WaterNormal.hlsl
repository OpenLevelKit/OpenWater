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
float speed=length(flow);
float footprint=max(length(ddx(p)),length(ddy(p)));
#include "OpenWaterRipples.ush"
slope+=ripple*(.48+min(speed,1.6))*smoothstep(.002,.14,s.x);
return normalize(float3(-slope,1));
