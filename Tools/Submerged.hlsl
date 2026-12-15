// This pass runs after Single Layer Water. Compare against the depth
// just before water only on pixels that can belong to our water surface.
// Elsewhere retain ordinary occlusion, including in front of the water.
#if PIXELSHADER && FEATURE_LEVEL >= FEATURE_LEVEL_SM5
struct FProjection
{
    #include "WaterProjection.hlsl"
};
FProjection projection;
float2 uv=GetViewportUV(Parameters);
float3 I=-normalize(TransformWorldVectorToView(ToEye));
float invCos=rcp(max(.2,I.z));
float3 localEye=DFSubtractDemote(ResolvedView.WorldCameraOrigin,MakeDFVector3(Origin.xyz,OriginLow.xyz));
float3 samplePos=.01*(localEye-ToEye*(Surface*invCos));
uint width,height;
Field.GetDimensions(width,height);
float2 local=float2(dot(samplePos.xy,Axis.xy),dot(samplePos.xy,float2(-Axis.y,Axis.x)));
float2 coord=.5+local/(Pitch*float2(width,height));
float4 cell=Texture2DSampleLevel(Field,FieldSampler,saturate(coord),0);

// Each eye uses local viewport UVs. Clamp depth reads to that eye even
// if refraction pushes the source coordinate past the edge of the image.
struct FOpaqueDepth
{
    int x0;
    int2 extent;
    float Read(Texture2D image,float2 screenUV)
    {
        int2 p=clamp(int2(screenUV*extent),int2(0,0),extent-1);
        return image.Load(int3(x0+p.x,p.y,0)).x;
    }
};
uint fullWidth,fullHeight;
Before.GetDimensions(fullWidth,fullHeight);
FOpaqueDepth opaque;
opaque.x0=ResolvedView.StereoPassIndex==1 ? int(fullWidth/2) : 0;
int savedWidth=int(-Before.Load(int3(opaque.x0+2,0,0)).x);
opaque.extent=int2(clamp(savedWidth,1,int(fullWidth)-opaque.x0),fullHeight);
float stamp=Before.Load(int3(opaque.x0,0,0)).x;
float z0=opaque.Read(Before,uv);
bool crossed=!IsOrthoProjection() && savedWidth>=3 && stamp==-1-float(ResolvedView.FrameNumber&0xffffffu)
    && Before.Load(int3(opaque.x0+1,0,0)).x==-1-float(ResolvedView.GPUSceneViewId&0xffffffu)
    && Surface+0.1<Z && Surface+0.1<z0 && all(abs(coord-.5)<=.5)
    && cell.x>.0005 && abs(samplePos.z-cell.w-cell.x)<.16;

// Reconstruct the transmitted slope with the same GPU field, wave clock
// and wavelength cutoff as the surface. The reflection normal stored in
// the GBuffer contains short ripples that would break up a submerged edge.
struct FLayerSurface
{
    float3 WindAt(Texture2D Field,SamplerState FieldSampler,float2 Coord,float Pitch,float Clock,float WindHeight)
    {
        #include "WindWaves.hlsl"
    }
    float2 Sample(Texture2D Field,SamplerState FieldSampler,float2 Coord,float Pitch,float Clock,float3 Wind,
                  float2 pixelDx,float2 pixelDy)
    {
        #include "WaterSlopes.hlsl"
        #include "OpenWaterRipples.ush"
        return slope+transmitted;
    }
};

// Take derivatives before the divergent branch. Air pixels and opaque
// foregrounds use ordinary depth and skip the second slope evaluation.
float2 world=coord*float2(width,height)*Pitch;
float2 dx=ddx(world),dy=ddy(world);
float2 warped=.5+(UV-.5)*Scale;
float3 uvz=float3(warped-.5,1)*rcp(max(Z,.01));
float3 du=ddx(uvz),dv=ddy(uvz);
float3 transmittance=1;
float through=1;
bool visible=Z<=Surface+.1;
[branch] if (crossed)
{
    FLayerSurface surface;
    float3 wind=surface.WindAt(Field,FieldSampler,coord,Pitch,Clock,WindHeight);
    float2 bend=surface.Sample(Field,FieldSampler,coord,Pitch,Clock,wind,dx,dy);
    float2 slope=bend.x*Axis.xy+bend.y*float2(-Axis.y,Axis.x);
    // Only the three longer octaves feed bend. Take the remaining
    // fine detail from the existing reflection normal at this pixel.
    float2 high=-GNormal.xy/max(.1,GNormal.z);
    float3 normal=normalize(float3(-lerp(slope,high,.19),1));
    float3 up=TransformWorldVectorToView(float3(0,0,1));
    float3 N=TransformWorldVectorToView(normal);
    float2 lens=float2(abs(ResolvedView.ViewToClip[0][0]),-abs(ResolvedView.ViewToClip[1][1]));
    float column=TankEdges>0 ? projection.Column(cell.x,coord,float2(width,height),Pitch) : cell.x;
    float2 shift=.5*lens*projection.BendRay(I,up,N,Surface,column,Amount,lens,uv,.42,.095);
    shift*=saturate((z0-Surface)/30);

    // Interpolate (u/w, v/w, 1/w) through the bend. Both the image and
    // the occlusion test need the different depth of an oblique card.
    float2 span=shift*ResolvedView.ViewSizeAndInvSize.xy;
    uvz+=du*span.x+dv*span.y;
    float zTarget=rcp(max(1e-7,uvz.z));
    warped=.5+uvz.xy*zTarget;
    float z1=opaque.Read(Before,uv+shift);
    visible=zTarget<=z1+.1 && zTarget>=Surface;
    float distanceCm=max(0,zTarget-Surface)*invCos;
    transmittance=exp(-distanceCm*(Absorb.rgb+Scatter.rgb));
    through=1-.9*pow(1-saturate(dot(ToEye,normal)),5);
}
float3 inscatter=.16*Scatter.rgb/max(1e-6,Scatter.rgb+Absorb.rgb);
float4 layer=Texture2DSampleGrad(Mask,MaskSampler,saturate(warped),ddx(UV)*Scale,ddy(UV)*Scale);
float alpha=visible && all(abs(warped-.5)<=.5) ? through*Opacity*layer.a : 0;
return float4(lerp(inscatter,Tint.rgb*layer.rgb,transmittance),alpha);
#else
return float4(0,0,0,0);
#endif
