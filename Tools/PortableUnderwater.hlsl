// Restrict the effect to the footprint of the portable surface.
#define OPENWATER_PORTABLE_VIEW 1
float2 uv=Point.xy;
uint gridWidth,gridHeight;
Field.GetDimensions(gridWidth,gridHeight);
float2 size=float2(gridWidth,gridHeight);
float2 grid=uv*size-.5;
[branch] if (any(grid<0) || any(grid>size-1)) return Scene.rgb;
// Match the diagonal and winding used by both portable surface renderers.
// Use this for the camera and to identify a front face at scene depth.
struct FPortableSurface
{
    float4 Sample(Texture2D Data,SamplerState DataSampler,float2 grid,float2 size)
    {
        float2 base=min(floor(grid),size-2);
        float2 f=grid-base;
        float2 corner=f.x+f.y>1 ? float2(1,1) : float2(0,0);
        float2 weight=abs(f-corner);
        float4 a=Texture2DSampleLevel(Data,DataSampler,(base+corner+.5)/size,0);
        float4 b=Texture2DSampleLevel(Data,DataSampler,(base+float2(1-corner.x,corner.y)+.5)/size,0);
        float4 c=Texture2DSampleLevel(Data,DataSampler,(base+float2(corner.x,1-corner.y)+.5)/size,0);
        return a+(b-a)*weight.x+(c-a)*weight.y;
    }
};
FPortableSurface mesh;
float4 nearCell=mesh.Sample(Field,FieldSampler,grid,size);
float depthAtEye=nearCell.w-Point.z;
float3 Wind=0;
[branch] if (depthAtEye<-.004 || nearCell.x<.0005 || depthAtEye>nearCell.x) return Scene.rgb;

#include "ViewSegment.hlsl"
const bool waterFront=false; // This path identifies the front face at scene depth below.
#include "ViewTravel.hlsl"
// A front face of a later wave can write scene depth right at the
// silhouette. The upward crossing then lies within a pixel of that face.
// Test the actual triangle instead of treating its color as dry terrain.
[branch] if (!exitSurface && path==distanceToScene && path<marchRange)
{
    float2 endGrid=sampleUV*size-.5;
    float4 lastCell=mesh.Sample(Field,FieldSampler,clamp(endGrid,0,size-1),size);
    float gap=lastCell.w-(Point.z+dir.z*path);
    float tolerance=max(.00035,2*(path+.1)*ResolvedView.ViewSizeAndInvSize.z);
    exitSurface=lastCell.x>.005 && abs(gap)<tolerance;
}
if (exitSurface)
{
    float4 west=Texture2DSampleLevel(Field,FieldSampler,sampleUV-float2(texel.x,0),0);
    float4 east=Texture2DSampleLevel(Field,FieldSampler,sampleUV+float2(texel.x,0),0);
    float4 south=Texture2DSampleLevel(Field,FieldSampler,sampleUV-float2(0,texel.y),0);
    float4 north=Texture2DSampleLevel(Field,FieldSampler,sampleUV+float2(0,texel.y),0);
    float2 swell=float2(east.w-west.w,north.w-south.w)/max(2*Pitch,.001);
    float4 cell=Texture2DSampleLevel(Field,FieldSampler,sampleUV,0);
    float2 flow=cell.yz;
    float waterDepth=cell.x;
    // Trace a cone from the eye in place of derivatives across the waterline.
    float alignment=abs(dot(dir,normalize(float3(-swell,1))));
    float pixel=max(.0002,path*2*ResolvedView.ViewSizeAndInvSize.z/max(.012,alignment));
    float2 ax=float2(pixel,0),ay=ax.yx;
    float2 p=Pitch*(sampleUV-.5)/texel;
    float range=max(abs(p.x),abs(p.y));
    float speed=length(flow);
    #include "PortableRipples.hlsl"
    slope=swell*rsqrt(1+dot(swell,swell))+slope*smoothstep(.004,.13,waterDepth);
    #include "ViewWindow.hlsl"
}
else
{
    // The mobile bed material already applies caustic light in the shallows.
    source=lerp(source,ambient,smoothstep(extent-.35,extent,distanceToScene));
}
#include "ViewComposite.hlsl"
#undef OPENWATER_PORTABLE_VIEW
