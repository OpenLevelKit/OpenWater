// Trace from the near plane through the local water column to the first
// visible solid or the first upward surface crossing. Distances in metres.
#if FEATURE_LEVEL < FEATURE_LEVEL_SM5
    return Scene.rgb;
#else
struct FSurfaceWaves
{
    float3 Sample(Texture2D Field,SamplerState FieldSampler,float2 Coord,float Pitch,float Clock,float WindHeight)
    {
        #include "WindWaves.hlsl"
    }
};
FSurfaceWaves waves;
float2 uv=Point.xy;
float4 nearCell=Texture2DSampleLevel(Field,FieldSampler,uv,0);
float depthAtEye=nearCell.w+nearCell.x-Point.z;
// Wind displacement is bounded. Ordinary views over the water can stop
// before evaluating the wave spectrum or doing any surface traversal.
[branch] if (depthAtEye< -WindHeight-.004 || any(abs(uv-.5)>.5) || nearCell.x<.0005 || Point.z<nearCell.w)
    return Scene.rgb;
float3 Wind=waves.Sample(Field,FieldSampler,uv,Pitch,Clock,WindHeight);
#include "ViewTravel.hlsl"
// From inside the water a front-facing water pixel is the next wave,
// after the ray has already surfaced. Eight steps can miss the narrow
// air gap. Keep that pixel out of the bed and caustic path in deferred.
#if !FORWARD_SHADING && !SHADING_PATH_MOBILE
[branch] if (!exitSurface && distanceToScene<extent)
{
    float2 sceneUV=GetDefaultSceneTextureUV(Parameters,PPI_ShadingModelID);
    float model=SceneTextureLookup(Parameters,sceneUV,PPI_ShadingModelID,false).x;
    exitSurface=model==SHADINGMODELID_SINGLELAYERWATER;
}
#endif
if (exitSurface)
{
    // Surface normal from height differences. Add fine wave detail to the
    // view from below and fade the transmitted image beyond the critical angle.
    float4 west=Texture2DSampleLevel(Field,FieldSampler,sampleUV-float2(texel.x,0),0);
    float4 east=Texture2DSampleLevel(Field,FieldSampler,sampleUV+float2(texel.x,0),0);
    float4 south=Texture2DSampleLevel(Field,FieldSampler,sampleUV-float2(0,texel.y),0);
    float4 north=Texture2DSampleLevel(Field,FieldSampler,sampleUV+float2(0,texel.y),0);
    float2 slope=float2(east.x+east.w-west.x-west.w,north.x+north.w-south.x-south.w)/max(2*Pitch,.001);
    float2 p=Pitch*sampleUV/texel;
    slope=slope*rsqrt(1+dot(slope,slope))+waves.Sample(Field,FieldSampler,sampleUV,Pitch,Clock,WindHeight).xy;
    float4 cell=Texture2DSampleLevel(Field,FieldSampler,sampleUV,0);
    float2 flow=cell.yz;
    float waterDepth=cell.x;
    // Derivatives inside the hit branch are unreliable at the silhouette.
    // Use the projected cone of the ray to filter the same waves from below.
    float footprint=max(.0002,path*2*ResolvedView.ViewSizeAndInvSize.z/max(.16,abs(dir.z)));
    float2 pixelDx=float2(footprint,0),pixelDy=pixelDx.yx;
    #include "OpenWaterRipples.ush"
    slope+=ripple;
    #include "ViewWindow.hlsl"
    float foam=Texture2DSampleLevel(History,HistorySampler,sampleUV,0).r;
    source=lerp(source,float3(.31,.46,.43),saturate(foam*.85));
}
else
{
    // A submerged ray leaving a finite grid should see deep water. Without
    // this test a sky disc beyond the edge can shine through the seabed.
    float atEdge=smoothstep(extent-.35,extent,distanceToScene);
    float2 p=sampleUV*Pitch/texel;
    float footprint=max(length(ddx(p)),length(ddy(p)));
    float clarity=exp(-30*(Absorb.g+Scatter.g));
    float sunlight=clarity*(1-smoothstep(3,9,path))*(1-atEdge);
    float floorLight=1;
    [branch] if (Strength>0)
    {
        float4 hit=Texture2DSampleLevel(Projection,ProjectionSampler,sampleUV,0);
        float belowSurface=hit.g-Point.z-dir.z*path;
        float filter=1-smoothstep(.24*Pitch,Pitch,footprint);
        float covered=smoothstep(.01,.11,belowSurface);
        floorLight+=sunlight*Strength*filter*covered*hit.a*(hit.r-1);
    }
    else
    {
        #include "CausticPattern.hlsl"
        // For overhead light and small slopes, the refracted ray shifts by
        // (1 - 1/n) * depth * grad(height). Its area scale is the determinant
        // of I + (1 - 1/n) * depth * Hessian(height). Estimate this locally at
        // the receiver. Limit the gain at a focus and fade unresolved ripples.
        float4 cell=Texture2DSampleLevel(Field,FieldSampler,sampleUV,0);
        float submersion=clamp(cell.w+cell.x-Point.z-dir.z*path,0,2);
        float3 curvature=0;
        float2 d=float2(.8,.6);
        float k=8.4;
        [unroll] for (int w=0;w<7;++w)
        {
            float phase=k*dot(d,p)-sqrt(9.81*k)*Clock+w*9.53;
            float gain=(1-smoothstep(.35,1.8,k*footprint))*(1.12+.14*w);
            curvature+=float3(d.x*d.x,d.x*d.y,d.y*d.y)*(gain*sin(phase));
            d=mul(float2x2(-.738,-.675,.675,-.738),d);
            k*=1.33;
        }
        float3 J=float3(1,0,1)-.25*submersion*curvature;
        float focus=rcp(.24+abs(J.x*J.z-J.y*J.y));
        floorLight+=sunlight*((light-.16)*.49+(focus-.995)*.61);
    }
    source=lerp(source*floorLight,ambient,atEdge);
}
float3 color=transmittance*source+ambient*(1-transmittance);
return lerp(Scene.rgb,color,coverage);
#endif
