// Millimetre-scale growth rings in the stationary timber deck.
// Planks run along world X. Phase varies by board and by saw depth.
struct FTimber
{
    float Hash(float2 v)
    {
        float3 q=frac(v.xyx*float3(.1031,.11369,.13787));
        q+=dot(q,q.yzx+19.19);
        return frac((q.x+q.y)*q.z);
    }
    float Noise(float2 v)
    {
        float2 g=floor(v);
        float2 k=frac(v);
        k=k*k*(3-2*k);
        return lerp(lerp(Hash(g),Hash(g+float2(1,0)),k.x),
                    lerp(Hash(g+float2(0,1)),Hash(g+1),k.x),k.y);
    }
};
FTimber tree;
float plank=floor(P.y/14+.5);
float2 p=float2(P.x+plank*41,P.y);
float bend=.9*tree.Noise(p*float2(.033,.091))+.26*tree.Noise(p*float2(.085,.31));
float t=p.y+bend+.19*P.z;
float2 curve=float2(t-14*plank-8*tree.Hash(float2(plank,7)),3+6*tree.Hash(float2(plank,5)));
float phase=13*length(curve)+.2*p.x+1.8*tree.Noise(p*.21);
float ring=pow(.5+.5*cos(phase),3)*(1-smoothstep(.9,3.1,fwidth(phase)));
float fibre=tree.Noise(float2(.13*p.x,6*t));
float grain=tree.Noise(float2(.075*p.x,1.25*t));
float moisture=tree.Noise(p*float2(.05,.16));
float warm=tree.Noise(float2(.031*p.x,.71*t));
float3 wood=Base.rgb*lerp(float3(.85,.79,.7),float3(1.13,1.11,1.05),warm);
wood*=.64+.47*grain+.32*fibre-.32*ring;
return float4(wood,clamp(.31+.28*moisture+.19*grain-.07*ring,.27,.75));
