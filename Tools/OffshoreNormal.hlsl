// Share the inner surface and its slope at the first seaward vertex row.
float2 extent=float2(24,18);
float2 p=Coord*extent;
float2 pixelDx=ddx(p),pixelDy=ddy(p);
float2 texel=Pitch/extent;
float2 uv=float2(.5*texel.x,Coord.y);
float4 edge=Texture2DSampleLevel(Field,FieldSampler,uv,0);
float distanceOut=max(0,.5*Pitch-p.x);
float join=1-smoothstep(0,1.5,distanceOut);
float2 slope=S.xy+Wind.xy;
[branch] if(join>0)
{
    float4 r=Texture2DSampleLevel(Field,FieldSampler,uv+float2(texel.x,0),0);
    float4 b=Texture2DSampleLevel(Field,FieldSampler,uv-float2(0,texel.y),0);
    float4 t=Texture2DSampleLevel(Field,FieldSampler,uv+float2(0,texel.y),0);
    float2 grad=float2((r.x+r.w)-(edge.x+edge.w),(t.x+t.w)-(b.x+b.w))/(2*Pitch);
    slope+=grad*(join*rsqrt(1+dot(grad,grad)));
}
float2 flow=edge.yz*join;
float waterDepth=lerp(2,edge.x,join);
#include "OpenWaterRipples.ush"
return float4(normalize(float3(-slope-ripple,1)),lostVariance);
