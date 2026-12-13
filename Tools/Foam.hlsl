// Break up the transported foam below grid scale with a warped ridge field.
// Two flow phases blend before the local deformation stretches the pattern.
struct FSwashPattern
{
    // Four lattice corners in parallel. No texture asset, integer atomics
    // or trigonometric hash. Return a continuous value in [0,1].
    float Noise(float2 p)
    {
        float2 b=floor(p),t=frac(p);
        t=t*t*(3-2*t);
        float4 x=frac((b.x+float4(0,1,0,1))*.1031);
        float4 y=frac((b.y+float4(0,0,1,1))*.11369);
        float4 z=frac((x+y)*7.13);
        float4 h=x*(y+33.33)+y*(z+33.33)+z*(x+33.33);
        float4 n=frac((x+y+2*h)*(z+h));
        float2 rows=lerp(n.xz,n.yw,t.x);
        return lerp(rows.x,rows.y,t.y);
    }

    float Foam(float2 p, float amount, float footprint)
    {
        // Deliberately unrelated scales for broad gaps, lace and bubbles.
        float2 q=p+float2(Noise(p*2.8),Noise(p.yx*3.2+7.1))*.16;
        float broad=Noise(q*3.8);
        q=mul(float2x2(.8,.6,-.6,.8),q);
        float mid=Noise(q*12.3);
        float fine=Noise(q*34.7);
        float holes=Noise(q*95.6);
        float f=lerp(fine,.5,smoothstep(.014,.047,footprint));
        float bubbles=lerp(holes,.5,smoothstep(.003,.018,footprint));
        float field=.5*broad+.28*mid+.16*f+.06*bubbles;
        float ridge=1-smoothstep(.02,.125,abs(mid+.41*(f-.5)-.5));
        float lace=smoothstep(.495,.73,field+.245*(amount-.5)+.135*ridge);
        // Small gaps stay visible inside dense patches. Filter them with the pixel footprint.
        float gaps=smoothstep(.565,.87,bubbles+.33*(f-.5));
        float mixValue=saturate(.17*amount+lace*(.68+.22*f))*(1-.79*gaps);
        float averaged=.8*smoothstep(.07,1,amount);
        return lerp(mixValue,averaged,smoothstep(.04,.145,footprint));
    }
};
uint width,height;
History.GetDimensions(width,height);
float2 p=Coord*float2(width,height)*Pitch;
float footprint=max(length(ddx(p)),length(ddy(p)));
float density=Texture2DSampleLevel(History,HistorySampler,Coord,0).r;
float edge=smoothstep(.003,.015,S.x)*(1-smoothstep(.02,.064,S.x))*smoothstep(.12,.6,length(S.yz));
// As a film drains, first open holes in the raft, then let the damp bed show through.
float film=smoothstep(.002,.065,S.x);
float amount=max(smoothstep(.025,.94,density)*(.52+.48*film),.56*edge);
[branch] if (amount<.003) return 0;
FSwashPattern pattern;
float phase=frac(Clock*.89);
float foam=0;
// Limit shear below the solver's grid scale without changing transported density.
float2 drift=S.yz*rsqrt(1+dot(S.yz,S.yz)*.42);
[unroll] for(int i=0;i<2;++i)
{
    float t=frac(phase+float(i)*.5);
    float2 q=p+float2(.91,.27)*(S.x+S.w)-drift*(t-.5)/.89+float(i)*2.63;
    foam+=pattern.Foam(q,amount,footprint)*(1-abs(2*t-1));
}
return foam*smoothstep(.003,.21,amount)*smoothstep(.002,.024,S.x);
