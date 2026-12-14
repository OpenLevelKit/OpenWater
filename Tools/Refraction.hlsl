// Single Layer Water evaluates this offset against the opaque scene.
// Bend holds the filtered local slope and water depth in metres.
#if PIXELSHADER
if (IsOrthoProjection()) return float2(0,0);
const float3 I=-normalize(TransformWorldVectorToView(ToEye));
const float3 up=normalize(TransformTangentVectorToView(Parameters,float3(0,0,1)));
const float3 N=normalize(TransformTangentVectorToView(Parameters,float3(-Bend.xy,1)));
const float depth=100*max(Bend.z,0);
const float2 straight=I.xy/max(.2,I.z);

// Project two Snell rays to a horizontal bed. Keep some of the flat
// surface shift and more of the changing displacement around it.
const float3 flat=refract(I,up,1/1.333);
const float3 wave=refract(I,N,1/1.333);
const float z=max(2,Z);
float2 base=(flat.xy-straight*flat.z)*depth/max(2,z*max(.3,-dot(flat,up))+depth*flat.z);
float2 bent=(wave.xy-straight*wave.z)*depth/max(2,z*max(.3,-dot(wave,up))+depth*wave.z);
float2 variation=bent-base;
variation*=rsqrt(1+dot(variation,variation)/(.095*.095));
float2 angle=(.42*base+1.64*variation)*(saturate(Amount)/.069);

// Compress each component smoothly as its sample approaches a screen edge.
// Capping by the distance in the actual direction preserves inward motion.
const float2 uv=GetViewportUV(Parameters);
const float2 lens=float2(abs(ResolvedView.ViewToClip[0][0]),-abs(ResolvedView.ViewToClip[1][1]));
const float2 shift=.5*lens*angle;
const float2 remaining=lerp(uv,1-uv,step(0,shift));
const float2 limit=max(.0001,.375*remaining);
angle*=rsqrt(1+shift*shift/(limit*limit));

// UE 5.9's 2D offset applies its own projection and pixel scale. Convert
// from view angles so identical camera framing survives resolution changes.
const float scale=.00023*4;
return .5*angle*smoothstep(.005,.11,Bend.z)/(scale*max(1,Size));
#else
return float2(0,0);
#endif
