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
[loop] for (int i=1;i<=8;++i)
{
    float s=i/8.;
    // Resolve short exits through a crest even when the next visible
    // solid is far away. Never take the first 37 cm in a single step.
    float t=end*s*s*lerp(1,s,saturate(end/5));
    float4 h=Texture2DSampleLevel(Field,FieldSampler,uv+stepUV*t,0);
    float localWave=Wind.z+dot(Wind.xy,dir.xy)*min(t,.15);
    float depth=h.x+h.w+localWave*(1-smoothstep(.02,.8,t))-(Point.z+dir.z*t);
    if (depth<0)
    {
        path=lerp(last,t,saturate(head/max(.000001,head-depth)));
        exitSurface=h.x>.005;
        break;
    }
    last=t;
    head=depth;
}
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
float3 extinction=max(Absorb.rgb+Scatter.rgb,1.e-7);
float3 transmittance=exp(-100*extinction*path);
// The source illumination is an art control approximation. A near ray
// receives less skylight than a direct look through the interface.
float3 ambient=float3(.39,.30,.295)*Scatter.rgb/extinction;
ambient*=.84+.31*dir.z;
float3 source=Scene.rgb;
float2 sampleUV=uv+stepUV*path;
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
    float3 normal=normalize(float3(-slope,1));
    float mu=saturate(dot(normal,dir));
    float window=smoothstep(.624,.695,mu);
    float foam=Texture2DSampleLevel(History,HistorySampler,sampleUV,0).r;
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
    float2 coord=.5+.5*clipScale*cam.xy/max(.001,cam.z);
    float2 border=min(coord,1-coord);
    float weight=smoothstep(0,.1,min(border.x,border.y))*saturate(-bounce.z*12);
    float2 refUV=ViewportUVToSceneTextureUV(clamp(coord,.001,.999),PPI_PostProcessInput0);
    float3 bottom=SceneTextureLookup(Parameters,refUV,PPI_PostProcessInput0,true).rgb;
    float3 secondary=exp(-100*extinction*lengthToBed);
    // Limit leaks from sky or exposed rock when the true ray is occluded.
    float3 reflection=ambient*(.56+.68*mu);
    reflection+=secondary*weight*(min(bottom,.58)-ambient);
    // When the reflected ray misses the image, an optional tiled albedo
    // can estimate the submerged receiver. Keep the live image in view.
    [branch] if (BedTile>0 && weight<.999 && bounce.z<-.05)
    {
        float2 bdir=reflect(dir,normal).xy;
        float2 hitUV=sampleUV+bdir*texel*(lengthToBed/Pitch);
        float4 state=Texture2DSampleLevel(Field,FieldSampler,hitUV,0);
        float3 tr=exp(-100*extinction*state.x);
        float2 p=(hitUV-.5)*Pitch/texel;
        float2 coordBed=p/BedTile;
        float3 bed=Texture2DSampleLevel(Grain,GrainSampler,coordBed,2).rgb*BedGain;
        #include "CausticPattern.hlsl"
        float gain=1+.62*(light-.16);
        [branch] if (Strength>0)
        {
            float4 sun=Texture2DSampleLevel(Projection,ProjectionSampler,hitUV,0);
            gain=1+Strength*sun.a*(sun.r-1);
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
    float3 through=SceneTextureLookup(Parameters,colorUV,PPI_PostProcessInput0,true).rgb;
    source=lerp(reflection,through,window);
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
