// Reflected light from the bed and transmission through the surface.
// World and view space directions are shared by both render paths.
float3 normal=normalize(float3(-slope,1));
float mu=saturate(dot(normal,dir));
float window=smoothstep(.624,.695,mu);
// Project the reflected ray onto the visible bottom. Use attenuated
// in-scattering when the reflected point lies outside the viewport.
float3 normalWS=float3(normal.x*Axis.xy+normal.y*float2(-Axis.y,Axis.x),normal.z);
float3 bounce=reflect(ray,normalWS);
float h=waterDepth;
float lengthToBed=min(12.,h/max(.06,-bounce.z));
float nearDistance=ResolvedView.NearPlane*.01/max(.001,dot(ray,ResolvedView.ViewForward));
float3 receiver=ray*(path+nearDistance)+bounce*lengthToBed;
float3 cam=float3(dot(receiver,ResolvedView.ViewRight),-dot(receiver,ResolvedView.ViewUp),
    dot(receiver,ResolvedView.ViewForward));
float2 clipScale=float2(ResolvedView.ViewToClip[0][0],ResolvedView.ViewToClip[1][1]);
// A stereo eye can have an asymmetric frustum. Project into its
// local viewport without accumulating temporal jitter in the reflection.
float2 principal=ResolvedView.ViewToClipNoAA[2].xy*float2(1,-1);
float2 coord=.5+.5*(principal+clipScale*cam.xy/max(.001,cam.z));
float2 border=min(coord,1-coord);
float weight=smoothstep(0,.1,min(border.x,border.y))*saturate(-bounce.z*12);
#if defined(OPENWATER_PORTABLE_VIEW)
// At grazing incidence the reflected footprint straddles the same
// silhouette. Trust the receiver only once the rays have separated.
weight*=smoothstep(.025,.36,mu);
// Without the full wave spectrum, estimate spread from the
// projected pixel width already used to filter the small ripples.
float cone=.03+.055*smoothstep(.002,.025,pixel);
#else
// Use the same unresolved slope energy as the surface highlight.
// Reflection doubles a slope error. Bound the footprint near the horizon.
float cone=min(.1,4*sqrt(.000019+.28*lostVariance));
#endif
float radius=cone*lengthToBed;
float3 bottom=0;
[branch] if (weight>0 && window<1)
{
    // Two rotated rings sample a disc with distinct offsets on both
    // axes. Keep every lookup inside the current eye.
    float2 spanUV=clipScale*(.5*radius/max(.01,path+lengthToBed));
    const float2 taps[8]={
        float2(.10,.51),float2(-.51,.10),float2(.51,-.10),float2(-.10,-.51),
        float2(-.31,.79),float2(-.79,-.31),float2(.79,.31),float2(.31,-.79)};
    [unroll] for (int tap=0;tap<8;++tap)
    {
        float2 refUV=ViewportUVToSceneTextureUV(coord+spanUV*taps[tap],PPI_PostProcessInput0);
        refUV=ClampSceneTextureUV(refUV,PPI_PostProcessInput0);
#if SHADING_PATH_MOBILE
        float3 lit=MobileSceneTextureLookup(Parameters,PPI_PostProcessInput0,refUV).rgb;
#else
        float3 lit=SceneTextureLookup(Parameters,refUV,PPI_PostProcessInput0,true).rgb;
#endif
        // Limit sky and exposed rock leaks at each tap before averaging.
        bottom+=min(lit,.58);
    }
    bottom*=.125;
}
float3 secondary=exp(-100*extinction*lengthToBed);
float3 reflection=ambient*(.56+.68*mu);
reflection+=secondary*weight*(bottom-ambient);
// When the reflected ray misses the image, an optional tiled albedo
// can estimate the submerged receiver. Keep the live image in view.
[branch] if (BedTile>0 && weight<.999 && bounce.z<-.05 && window<1)
{
    float2 bdir=reflect(dir,normal).xy;
    float2 hitUV=sampleUV+bdir*texel*(lengthToBed/Pitch);
    float4 state=Texture2DSampleLevel(Field,FieldSampler,hitUV,0);
    float3 tr=exp(-100*extinction*state.x);
    float2 p=(hitUV-.5)*Pitch/texel;
    // The exit is divergent along the crest. Explicit cone widths
    // keep adjacent rays that miss the surface out of the mip choice.
    uint tileWidth,tileHeight;
    Grain.GetDimensions(tileWidth,tileHeight);
    float spanBed=.23*radius;
    float mip=log2(max(4.,spanBed*max(tileWidth,tileHeight)/BedTile));
    float3 bed=Texture2DSampleLevel(Grain,GrainSampler,p/BedTile,mip).rgb*BedGain;
    float gain;
#if !defined(OPENWATER_PORTABLE_VIEW)
    [branch] if (Strength>0)
    {
        float4 sun=Texture2DSampleLevel(Projection,ProjectionSampler,hitUV,0);
        gain=1+Strength*sun.a*(sun.r-1)*(1-smoothstep(.24*Pitch,Pitch,spanBed));
    }
    else
#endif
    {
        #include "OpenWaterCausticPattern.ush"
        // Broaden a Gaussian ridge and lower its peak to preserve area.
        // As the ridges overlap, fade to the mean brightness of the bed.
        float peak=rcp(1+2304*spanBed*spanBed);
        float light=sqrt(peak)*exp2(peak*log2Intensity);
        gain=1.02+.62*(light-.193)*(1-smoothstep(.031,.095,spanBed));
    }
    float2 seam=min(hitUV,1-hitUV)/texel;
    float visible=saturate(min(seam.x,seam.y)*.5)*smoothstep(.02,.15,state.x);
    float3 radiance=bed*tr*gain;
    reflection+=(1-weight)*visible*secondary*(radiance-ambient);
}
float2 viewport=GetViewportUV(Parameters);
float2 bend=float2(dot(normalWS,ResolvedView.ViewRight),-dot(normalWS,ResolvedView.ViewUp));
// Fade screen-space bending before a lookup would drag border pixels.
float2 limit=min(viewport,1-viewport);
float travel=smoothstep(0,.12,path);
float2 screen=viewport+.072*bend*travel*smoothstep(0,.12,min(limit.x,limit.y));
float2 colorUV=ViewportUVToSceneTextureUV(screen,PPI_PostProcessInput0);
colorUV=ClampSceneTextureUV(colorUV,PPI_PostProcessInput0);
#if SHADING_PATH_MOBILE
float3 through=MobileSceneTextureLookup(Parameters,PPI_PostProcessInput0,colorUV).rgb;
#else
float3 through=SceneTextureLookup(Parameters,colorUV,PPI_PostProcessInput0,true).rgb;
#endif
source=lerp(reflection,through,window);
