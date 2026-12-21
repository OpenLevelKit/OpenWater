// Surface detail for a CPU grid. Flow and depth arrive with the mesh, so
// this expression needs no simulation textures or vertex texture fetch.
float2 p=(UV-.5)*Extent.xy;
float2 flow=(State.gb*255-128)/31.75;
float speed=length(flow);
float depth=State.r*.5;
float2 ax=ddx(p),ay=ddy(p);
float pixel=max(length(ax),length(ay));
float range=max(abs(p.x),abs(p.y));
// The optical sea reaches well beyond the region with resolved waves.
[branch] if(range>284 || pixel>4.2) return float4(0,0,1,0);
#include "PortableRipples.hlsl"
float rainPixel=pixel;
#include "RainRings.hlsl"
float3 normal=normalize(float3(-slope*smoothstep(.004,.13,depth),1));

// Alpha below 127/255 covers the wet edge. Above that point it
// carries the concentration advected by the CPU, in 128 increments.
float amount=saturate((Memory*255-127)/128);
[branch] if (amount<.015 || depth<=.002) return float4(normal,0);

struct FBubbles
{
    #include "ValueNoise.hlsl"

    float Lace(float2 q,float amount,float pixel)
    {
        float broad=Noise(q*3.76);
        float2 r=mul(float2x2(.8,.6,-.6,.8),q)+.23*broad;
        float band=Noise(r*13.64);
        float grain=lerp(Noise(q*48.72),.5,smoothstep(.006,.037,pixel));
        float ridge=1-smoothstep(.026,.15,abs(band+.4*(grain-.5)-.5));
        float bubbles=.52*broad+.32*band+.16*grain;
        float f=smoothstep(.41,.71,bubbles+.26*(amount-.55)+.16*ridge);
        float gaps=smoothstep(.58,.92,grain+.29*(band-.5));
        // Advect the small gaps with the larger folds, then filter at distance.
        float weight=1-smoothstep(.0016,.009,pixel);
        [branch] if (weight>0)
        {
            float2 s=mul(float2x2(.28,-.96,.96,.28),r)+.013*float2(band,grain);
            float air=Noise(s*175.8)-.5;
            f=saturate(f+weight*(.72*air+.17*(grain-.5)));
            gaps=max(gaps,weight*smoothstep(.16,.48,air+.24*(band-.5)));
        }
        return (.12*amount+.86*f)*(1-.82*gaps);
    }
};
FBubbles bubbles;
float foam=0;
float2 current=flow*rsqrt(1+.42*dot(flow,flow));
[unroll] for (int j=0;j<2;++j)
{
    float age=frac(Clock*.875+.5*j);
    float2 q=p-current*((age-.5)/.875)+j*2.79;
    foam+=bubbles.Lace(q,amount,pixel)*(1-abs(2*age-1));
}
foam=lerp(foam,.73*amount,smoothstep(.04,.14,pixel));
// A thin film can still carry a raft of bubbles. Estimate coverage
// of a second overlapping layer where the bottom approaches the surface.
float overlap=1-smoothstep(.06,.26,depth);
#if SHADING_PATH_MOBILE
// At mobile resolution a pixel can span several millimetres of foam.
// Preserve the area of overlapping bubbles as the gaps shrink below a pixel.
overlap=max(overlap,smoothstep(.006,.021,pixel));
#endif
float cover=foam*smoothstep(.017,.28,amount);
cover+=overlap*cover*(1-cover);
return float4(normal,cover*smoothstep(.002,.021,depth));
