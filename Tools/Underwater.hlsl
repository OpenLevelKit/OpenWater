// Trace from the near plane through the local water column to the first
// visible solid or the first upward surface crossing. Distances in metres.
#if FEATURE_LEVEL < FEATURE_LEVEL_SM5
    return Scene.rgb;
#else
float2 uv=Point.xy;
float4 nearCell=Texture2DSampleLevel(Field,FieldSampler,uv,0);
float below=nearCell.w+nearCell.x+Wind.z-Point.z;
float aa=max(.00035,fwidth(below));
float coverage=smoothstep(-aa,aa,below);
[branch] if (coverage==0 || any(abs(uv-.5)>.5) || nearCell.x<.0005 || Point.z<nearCell.w)
    return Scene.rgb;

uint width,height;
Field.GetDimensions(width,height);
float2 texel=rcp(float2(width,height));
float3 ray=-ToEye.xyz;
float3 dir=float3(dot(ray.xy,Axis.xy),dot(ray.xy,float2(-Axis.y,Axis.x)),ray.z);
float2 stepUV=dir.xy*texel/Pitch;
float2 edge=lerp(uv,1-uv,step(0,stepUV))/max(abs(stepUV),.00001);
float distanceToScene=max(0.,(ZBuffer.x-ResolvedView.NearPlane)*.01/max(.001,dot(ray,ResolvedView.ViewForward)));
float path=min(distanceToScene,min(edge.x,edge.y));
float end=min(path,24.);
float last=0,head=max(0.,below);
bool exitSurface=false;
[loop] for (int i=1;i<=8;++i)
{
    float s=i/8.;
    float t=end*s*s;
    float4 h=Texture2DSampleLevel(Field,FieldSampler,uv+stepUV*t,0);
    float depth=h.x+h.w+Wind.z*saturate(1-t)-(Point.z+dir.z*t);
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
float3 ambient=float3(.28,.23,.215)*Scatter.rgb/extinction;
ambient*=.84+.28*dir.z;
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
    slope+=Wind.xy*saturate(1-path)+.052*sin(p*14.6+p.yx*3.2+Clock*float2(4,-6))+
        .034*cos(p*36.1-p.yx*9.8+Clock*float2(-7,10));
    float3 normal=normalize(float3(-slope,1));
    float mu=saturate(dot(normal,dir));
    float window=smoothstep(.624,.695,mu);
    float foam=Texture2DSampleLevel(History,HistorySampler,sampleUV,0).r;
    // Project the reflected ray onto the visible bottom. Use attenuated
    // in-scattering when the reflected point lies outside the viewport.
    float3 normalWS=float3(normal.x*Axis.xy+normal.y*float2(-Axis.y,Axis.x),normal.z);
    float3 bounce=reflect(ray,normalWS);
    float h=Texture2DSampleLevel(Field,FieldSampler,sampleUV,0).x;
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
    float2 viewport=GetViewportUV(Parameters);
    float2 bend=float2(dot(normalWS,ResolvedView.ViewRight),-dot(normalWS,ResolvedView.ViewUp));
    float2 screen=clamp(viewport+.17*bend,.001,.999);
    float2 colorUV=ViewportUVToSceneTextureUV(screen,PPI_PostProcessInput0);
    float3 through=SceneTextureLookup(Parameters,colorUV,PPI_PostProcessInput0,true).rgb;
    source=lerp(reflection,through,window);
    source=lerp(source,float3(.31,.46,.43),saturate(foam*.85));
}
float3 color=transmittance*source+ambient*(1-transmittance);
return lerp(Scene.rgb,color,coverage);
#endif
