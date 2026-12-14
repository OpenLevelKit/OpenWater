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
float angle=Clock*(6.2831853/32);

// Three directions in each of four bands. Integer temporal harmonics
// close the 32 s visual loop. No simulation textures are required.
float2 fine=0;
float k=8.2;
[unroll] for(int i=0;i<4;++i)
{
    float2 bend=sin(float2(dot(p,float2(.17,.089)),dot(p,float2(-.13,.15)))*k
                     -angle*float2(11+i,17-i)+i*1.16);
    [unroll] for(int j=0;j<3;++j)
    {
        float n=i*3+j;
        float theta=.83+2.4*n+.33*sin(3.7*n);
        float2 dir=float2(cos(theta),sin(theta));
        float q=k*(1+.31*j);
        float harmonic=round(sqrt(9.81*q+.000073*q*q*q)*(32/6.2831853));
        float span=max(abs(dot(ax,dir)),abs(dot(ay,dir)));
        float fade=1-smoothstep(.65,3.3,q*max(.26*pixel,span));
        float phase=dot(p,dir)*q+dot(bend.yx,dir)*1.94+n*7.21-angle*harmonic;
        fine+=dir*(fade*cos(phase)*(.57+.078*i));
    }
    k*=2;
}

// Reset the displaced coordinates when their contribution reaches zero.
float t=frac(Clock*.75);
float2 offset=p-flow*((t-.5)/.75);
float2 phase=float2(dot(offset,float2(27,15)),dot(offset,float2(-28,37)));
float2 drift=sin(phase+fine*1.6-angle*float2(8,12));
drift*=(1-abs(t*2-1))*saturate(speed)*(1-smoothstep(.015,.075,pixel));
fine+=.82*drift;
// Longer wind waves use staggered headings and frequencies. A pair
// of straight unfiltered waves makes a checkerboard on the open water.
float2 wind=0;
[branch] if (WindHeight>0)
{
    float2 u=float2(.57,.82);
    float2 v=float2(-u.y,u.x);
    float2 phase0=float2(dot(p,u),dot(p,v))*float2(1.22,1.65)-angle*float2(8,-10);
    float2 curl=sin(phase0);
    float2 slope0=cos(phase0)*float2(1.22,1.65);
    [unroll] for (int n=0;n<8;++n)
    {
        float heading=.58+n*1.963495+.129*sin(n*4.31);
        float2 d=float2(cos(heading),sin(heading));
        float2 bend=2.04*float2(cos(4.39*n+.39),sin(4.39*n+.39));
        float q=4.08*exp2(n*.197);
        float rate=round(sqrt(9.81*q)*(32/6.2831853));
        float phase=q*dot(p,d)+dot(curl,bend)+n*9.37-rate*angle;
        float2 turn=slope0*bend/q;
        d+=turn.x*u+turn.y*v;
        float span=max(abs(dot(ax,d)),abs(dot(ay,d)));
        float weight=1-smoothstep(.62,2.9,q*max(.3*pixel,span));
        wind+=d*(.35*weight*cos(phase));
    }
}
float2 slope=fine*(.021+.025*min(speed,1.6));
#if SHADING_PATH_MOBILE
// Reduce the weight of the broad crests near the horizon, where
// small angular changes can switch the reflected sky to dark ground.
float distant=smoothstep(.017,.14,pixel);
slope*=1+.61*distant;
wind*=1-.19*distant;
#endif
slope+=WindHeight*wind;
slope*=(1-smoothstep(135,284,range))*(1-smoothstep(1.9,4.2,pixel));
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
float shallow=1-smoothstep(.06,.26,depth);
float cover=foam*smoothstep(.017,.28,amount);
cover+=shallow*cover*(1-cover);
return float4(normal,cover*smoothstep(.002,.021,depth));
