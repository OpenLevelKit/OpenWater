// Approximate the viewed bed point below a flat interface. Projected power
// is independent of the camera. Only this lookup moves with the view.
uint width,height;
Field.GetDimensions(width,height);
float2 p=Coord*float2(width,height)*Pitch;
float footprint=max(length(ddx(p)),length(ddy(p)));
[branch] if (Strength>0)
{
    float2 extent=float2(width,height)*Pitch;
    float2 local=float2(dot(ToEye.xy,Axis.xy),dot(ToEye.xy,float2(-Axis.y,Axis.x)));
    float3 through=refract(-float3(local,max(0,ToEye.z)),float3(0,0,1),1./1.333);
    float2 stepUV=through.xy/(max(.1,-through.z)*extent);
    float2 uv=Coord+S.x*stepUV;
    float bed=Texture2DSampleLevel(Projection,ProjectionSampler,uv,0).b;
    uv=Coord+max(0,S.x+S.w-bed)*stepUV;
    float4 hit=Texture2DSampleLevel(Projection,ProjectionSampler,uv,0);
    float2 pos=uv*extent;
    float widthM=max(length(ddx(pos)),length(ddy(pos)));
    float filter=1-smoothstep(.24*Pitch,Pitch,widthM);
    float weight=Strength*hit.a*filter*smoothstep(.015,.15,S.x);
    return Base*(1+weight*(hit.r-1));
}
// Low-cost artistic transmission pattern, also used before activation.
#include "OpenWaterCausticPattern.ush"
float strength=smoothstep(.03,.25,S.x)*(1-smoothstep(.65,1.6,S.x))*(1-smoothstep(.02,.12,footprint));
return Base * (1+strength*(exp2(log2Intensity)-.24)*.64);
