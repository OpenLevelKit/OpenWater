// Travel from the eye through the water. The CPU mesh has no wind
// displacement, so its caller supplies a zero height and gradient.
float below=depthAtEye+Wind.z;
// At a crossing the near plane spans only a few centimetres. Feather
// the contact and start refracting only as the path in water lengthens.
float aa=max(.0025,fwidth(below));
float coverage=smoothstep(-aa,aa,below);
[branch] if (coverage==0)
    return Scene.rgb;

uint width,height;
Field.GetDimensions(width,height);
float2 texel=rcp(float2(width,height));
float3 ray=-ToEye.xyz;
float3 dir=float3(dot(ray.xy,Axis.xy),dot(ray.xy,float2(-Axis.y,Axis.x)),ray.z);
float2 stepUV=dir.xy*texel/Pitch;
float2 edge=lerp(uv,1-uv,step(0,stepUV))/max(abs(stepUV),.00001);
float distanceToScene=max(0.,(ZBuffer.x-ResolvedView.NearPlane)*.01/max(.001,dot(ray,ResolvedView.ViewForward)));
float extent=min(edge.x,edge.y);
float path=min(distanceToScene,extent);
float end=min(path,24.);
float last=0,head=max(0.,below);
bool exitSurface=false;
#if defined(OPENWATER_PORTABLE_VIEW)
    #include "PortableCrossing.hlsl"
float start=last;
[loop] for (int i=1;i<=6 && last<end;++i)
#else
[loop] for (int i=1;i<=8;++i)
#endif
{
#if defined(OPENWATER_PORTABLE_VIEW)
    float s=i/6.;
    float t=lerp(start,end,s*s);
#else
    float s=i/8.;
    // Resolve short exits through a crest even when the next visible
    // solid is far away. Never take the first 37 cm in a single step.
    float t=end*s*s*lerp(1,s,saturate(end/5));
#endif
    float4 h=Texture2DSampleLevel(Field,FieldSampler,uv+stepUV*t,0);
#if defined(OPENWATER_PORTABLE_VIEW)
    float surface=h.w;
#else
    float localWave=Wind.z+dot(Wind.xy,dir.xy)*min(t,.15);
    float surface=h.x+h.w+localWave*(1-smoothstep(.02,.8,t));
#endif
    float depth=surface-(Point.z+dir.z*t);
    if (depth<0)
    {
        path=lerp(last,t,saturate(head/max(.000001,head-depth)));
        exitSurface=h.x>.005;
        break;
    }
    last=t;
    head=depth;
}
float3 extinction=max(Absorb.rgb+Scatter.rgb,1.e-7);
float3 transmittance=exp(-100*extinction*path);
// The source illumination is an art control approximation. A near ray
// receives less skylight than a direct look through the interface.
float3 ambient=float3(.39,.30,.295)*Scatter.rgb/extinction;
ambient*=.84+.31*dir.z;
float3 source=Scene.rgb;
float2 sampleUV=uv+stepUV*path;
