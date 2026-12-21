// RainRate in mm/h drives sub-cell wavelets only. The solver accounts
// for real volume independently. Inactive pixels take no sample taps.
[branch] if (RainRate>0 && rainPixel<.075)
{
    struct FRainRings
    {
        float2 Ring(float2 q,float time,float intensity)
        {
            float2 tile=floor(q);
            float phase=frac(dot(tile,float2(.31883,.72347)));
            // 72 events in 32 seconds, including the portable clock wrap.
            float cycle=time*2.25+phase;
            float age=frac(cycle);
            float3 seed=frac(float3(tile,fmod(floor(cycle),72))*float3(.1031,.11369,.13787));
            seed+=dot(seed,seed.yzx+19.19);
            float3 rnd=frac((seed.xxy+seed.yzz)*seed.zyx);
            float2 offset=frac(q)-(.5+(rnd.xy-.5)*.34);
            float r=length(offset);
            float d=(r-.276*age)*24;
            float pulse=d*exp2(-d*d)-.47*(d+1.7)*exp2(-(d+1.7)*(d+1.7));
            float life=smoothstep(0,.09,age)*(1-smoothstep(.33,1,age));
            float strength=saturate((intensity-rnd.z)*8+.5);
            // Fade before the closest tile edge, including the trailing rim.
            return offset*(life*pulse*strength*(1-smoothstep(.27,.325,r))/max(.012,r));
        }
    };
    FRainRings drops;
    float density=sqrt(saturate(RainRate/48));
    float2 ring=drops.Ring(p*2.04,Clock,density);
    float2 axis=float2(.8,.6);
    float2 side=float2(-.6,.8);
    float2 skew=float2(dot(p,axis),dot(p,side));
    float2 fine=drops.Ring(2.87*skew+21.58,Clock+1.313,density);
    ring+=.81*(axis*fine.x+side*fine.y);
#if !SHADING_PATH_MOBILE
    float2 broad=drops.Ring(float2(-skew.y,skew.x)*1.31-7.8,Clock+2.54,density);
    ring+=.87*(axis*broad.y-side*broad.x);
#endif
    slope+=ring*((.24+.18*density)*saturate(density*6)*(1-smoothstep(.006,.075,rainPixel)));
}
