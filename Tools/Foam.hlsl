// Break up the transported foam below grid scale with a warped ridge field.
// Two flow phases blend before the local deformation stretches the pattern.
struct FSwashPattern
{
    #include "ValueNoise.hlsl"

    float Foam(float2 p, float amount, float footprint)
    {
        // Deliberately unrelated scales for broad gaps, lace and bubbles.
        float2 q=p+float2(Noise(p*2.8),Noise(p.yx*3.2+7.1))*.16;
        float broad=Noise(q*3.8);
        q=mul(float2x2(.8,.6,-.6,.8),q);
        float mid=Noise(q*12.3);
        float fine=Noise(q*34.7);
        // Distort the fine structure independently of the larger folds.
        float2 r=mul(float2x2(.28,-.96,.96,.28),q)+.024*float2(mid,broad);
        float f=lerp(fine,.5,smoothstep(.014,.047,footprint));
        float bubbles=.5;
        [branch] if (footprint<.018)
            bubbles=lerp(Noise(r*95.6),.5,smoothstep(.003,.018,footprint));
        float field=.5*broad+.28*mid+.16*f+.06*bubbles;
        float ridge=1-smoothstep(.02,.125,abs(mid+.41*(f-.5)-.5));
        float lace=smoothstep(.495,.73,field+.245*(amount-.5)+.135*ridge);
        // Small gaps stay visible inside dense patches. Filter them with the pixel footprint.
        float gaps=smoothstep(.565,.87,bubbles+.33*(f-.5));
        float close=1-smoothstep(.0018,.0085,footprint);
        [branch] if (close>0)
        {
            float2 u=r+.008*float2(f,bubbles);
            float small=Noise(u*238.7);
            float froth=.625*(small-.5)+.336*(bubbles-.5);
            lace=saturate(lace+close*(.69*froth+.095*(ridge-.42)));
            gaps=max(gaps,close*smoothstep(.105,.47,froth+.19*(f-.5)));
        }
        float mixValue=saturate(.15*amount+lace*(.68+.23*f))*(1-.8*gaps);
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
const float rate=.89; // cycles per second
float phase=frac(Clock*rate);
float foam=0;
// Limit drift without changing transport in the simulation.
float2 drift=S.yz*rsqrt(1+dot(S.yz,S.yz)*.42);

// Projecting along a fixed direction can collapse a steep face to
// a line. Fade out that offset using the slope already computed for
// refraction, before fine ripples. Bound the shift even when the local water level is high.
float steep=smoothstep(.03,.2,Slope2);
const float heightLimit=.35; // metres
float level=S.x+S.w;
float2 offset=float2(.91,.27)*level*rsqrt(1+level*level/(heightLimit*heightLimit));

[unroll] for(int i=0;i<2;++i)
{
    float t=frac(phase+float(i)*.5);
    // On a steep face, only trace upstream. Match the local drift at
    // peak weight and ease out towards either end to limit stretching.
    float age=(t-.5)/rate;
    const float halfSpan=.16; // seconds
    float upstream=halfSpan+age*rsqrt(1+age*age/(halfSpan*halfSpan));
    float2 q=p+offset*(1-steep)-drift*lerp(age,upstream,steep)+float(i)*2.63;
    foam+=pattern.Foam(q,amount,footprint)*(1-abs(2*t-1));
}
return foam*smoothstep(.003,.21,amount)*smoothstep(.002,.024,S.x);
