// Damp sand extends a few centimetres beyond a retreating film. Use
// the high-frequency grain and two broader variations to soften the mark.
struct FBeach
{
    #include "ValueNoise.hlsl"
};
FBeach beach;
uint width,height;
History.GetDimensions(width,height);
float2 texel=rcp(float2(width,height));
float2 extent=float2(24,18);
float2 p=P.xy*.01;
float2 drift=float2(beach.Noise(p*4.7),beach.Noise(p.yx*5.1+11.7))-.5;
float2 uv=(p+.16*drift+.037*N.xy)/extent+.5;
float2 scale=max(texel,.088/extent);
float2 d=scale*float2(.81,.46);
float2 e=scale*float2(-.46,.81);
float sum=Texture2DSampleLevel(History,HistorySampler,uv+d,0).g+
          Texture2DSampleLevel(History,HistorySampler,uv-d,0).g+
          Texture2DSampleLevel(History,HistorySampler,uv+e,0).g+
          Texture2DSampleLevel(History,HistorySampler,uv-e,0).g;
float center=Texture2DSampleLevel(History,HistorySampler,uv,0).g;
return smoothstep(.003,.96+.11*N.x,.2*(sum+center));
