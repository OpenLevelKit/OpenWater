// A clear inspection pane. XY are coordinates on the glass in cm, with
// the origin at the middle of the still waterline. The pane moves with
// the basin, while the sky reflection stays in world space.
struct FGlass
{
    #include "ValueNoise.hlsl"
    float box(float2 p,float2 extent,float aa)
    {
        float2 d=abs(p)-extent;
        return 1-smoothstep(-aa,aa,max(d.x,d.y));
    }
    float number(float2 p,bool five,float aa)
    {
        float outer=box(float2(p.x,abs(p.y)-.49),float2(.32,.071),aa);
        float vertical=box(float2((five ? p.x*sign(p.y) : abs(p.x))-(five ? -.25 : .25),p.y),float2(.07,.48),aa);
        return max(max(outer,vertical),five ? box(p,float2(.31,.07),aa) : 0);
    }
};
FGlass pane;
float aa=max(.018,.57*max(fwidth(P.x),fwidth(P.y)));
float2 local=float2(34.1-abs(P.x),P.y);
float heightCm=round(P.y);
bool major=fmod(abs(heightCm),5)<.1;
float tick=pane.box(float2(local.x,P.y-heightCm),float2(major ? 2.12 : 1.04,major ? .102 : .057),aa);
float value=round(P.y*.2)*5;
float2 q=float2(local.x-(abs(value)<9 ? 3.21 : 3.62),P.y-value);
q.x*=P.x<0 ? 1 : -1;
float label=pane.number(q,abs(value)==5 || value==15,aa);
if (abs(value)>9)
{
    label=max(label,pane.box(q+float2(.66,0),float2(.071,.55),aa));
}
if (value<0)
    label=max(label,pane.box(q+float2(value< -9 ? 1.17 : .78,0),float2(.24,.07),aa));
float ink=max(tick,label);
float3 pigment=abs(P.y)<.7 ? float3(.61,.042,.013) : float3(.015,.024,.031);

// A few pinhead beads and the trace of a wipe, strongest at the gasket.
float border=min(local.x,14.12-abs(P.y-1.8));
float edge=exp(-max(0,border)*2.3);
float film=pane.Noise(float2(.21,1.09)*P);
float dirt=.75*edge+.08*film;
float2 site=floor(P/1.63);
float seed=pane.Noise(site+7.23);
float2 drop=frac(P/1.63)-.3-.4*float2(pane.Noise(site+1.54),pane.Noise(site-2.49));
float2 bead=drop*float2(1,.84)/max(.024,.118*seed);
float wet=(1-smoothstep(.92-aa,.98+aa,length(bead)))*step(.854,seed);
float3 normal=normalize(float3(1,-wet*bead.x*.54,wet*bead.y*.54));
float3 ray=reflect(-V,normal);
float3 env=TextureCubeSampleLevel(Env,EnvSampler,ray,1.24+2.3*dirt).rgb;
float facing=saturate(dot(V,normal));
float fresnel=.044+.94*pow(1-facing,5);
float a=saturate(fresnel+.148*edge+.116*wet+.007*film);
float3 color=min(env,4)*float3(.92,1,1.04)+.12*dirt;
float coverage=ink+(1-ink)*a;
return float4(lerp(color,pigment,ink/max(coverage,.001)),coverage);
