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

// The copy is deliberately unavailable for stereo, split screen and
// offscreen captures. Reject stale copies and unrelated opaque geometry.
float stamp=Before.Load(int3(0,0,0)).x;
float z0=Texture2DSampleLevel(Before,BeforeSampler,uv,0).x;
bool crossed=!IsOrthoProjection() && stamp==-1-float(View.FrameNumber&0xffffffu)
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
    float4 Sample(Texture2D Field,SamplerState FieldSampler,float2 Coord,float Pitch,float Clock,
                  float3 Wind,float Grazing,out float3 WaterBend)
    {
        #include "WaterNormal.hlsl"
    }
};
FLayerSurface surface;
float3 wind=surface.WindAt(Field,FieldSampler,coord,Pitch,Clock,WindHeight);
float3 bend;
surface.Sample(Field,FieldSampler,coord,Pitch,Clock,wind,0,bend);
float2 slope=bend.x*Axis.xy+bend.y*float2(-Axis.y,Axis.x);
float3 normal=normalize(float3(-slope,1));
float3 up=TransformWorldVectorToView(float3(0,0,1));
float3 N=TransformWorldVectorToView(normal);
float2 lens=float2(abs(ResolvedView.ViewToClip[0][0]),-abs(ResolvedView.ViewToClip[1][1]));
float2 shift=.5*lens*projection.BendRay(I,up,N,Surface,cell.x,Amount,lens,uv);
shift*=crossed ? saturate((z0-Surface)/30) : 0;

// Differential interpolation in (u/w, v/w, 1/w) extends the triangle
// through the bend, including oblique cards and the occlusion test.
float2 span=shift*View.ViewSizeAndInvSize.xy;
float3 uvz=float3((UV-.5)*Scale,1)*rcp(max(Z,.01));
uvz+=ddx(uvz)*span.x+ddy(uvz)*span.y;
float zTarget=rcp(max(1e-7,uvz.z));
float2 warped=.5+uvz.xy*zTarget;
float z1=Texture2DSampleLevel(Before,BeforeSampler,uv+shift,0).x;
bool visible=crossed ? (zTarget<=z1+.1 && zTarget>=Surface) : Z<=Surface+.1;
float distanceCm=crossed ? max(0,zTarget-Surface)*invCos : 0;
float3 transmittance=exp(-distanceCm*(Absorb.rgb+Scatter.rgb));
float3 inscatter=.16*Scatter.rgb/max(1e-6,Scatter.rgb+Absorb.rgb);
float through=crossed ? 1-.9*pow(1-saturate(dot(ToEye,normal)),5) : 1;
float4 layer=Texture2DSampleGrad(Mask,MaskSampler,saturate(warped),ddx(UV)*Scale,ddy(UV)*Scale);
float alpha=visible && all(abs(warped-.5)<=.5) ? through*Opacity*layer.a : 0;
return float4(lerp(inscatter,Tint.rgb*layer.rgb,transmittance),alpha);
#else
return float4(0,0,0,0);
#endif
