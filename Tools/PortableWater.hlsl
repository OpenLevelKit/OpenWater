// Surface detail for a CPU grid. Flow and depth arrive with the mesh, so
// this expression needs no simulation textures or vertex texture fetch.
float2 p=(UV-.5)*Extent.xy;
float2 flow=(State.gb*255-128)/31.75;
float speed=length(flow);
float depth=State.r*.5;
float pixel=max(length(ddx(p)),length(ddy(p)));
float angle=Clock*(6.2831853/32);

// Rotate each octave, vary its phase across the surface and fade detail
// at distance. Snap capillary-gravity dispersion to a seamless 32 s loop.
float2 bend=sin(float2(dot(p,float2(2.42,1.15)),dot(p,float2(-1.65,3.12)))-angle*float2(11,17));
float2 dir=normalize(float2(.37,.91));
float2 fine=0;
float k=9.2;
[unroll] for(int i=0;i<6;++i)
{
    float harmonic=round(sqrt(9.81*k+.000073*k*k*k)*(32/6.2831853));
    float fade=1-smoothstep(.65,3.6,k*pixel);
    float phase=dot(p,dir)*k+dot(bend.yx,dir)*2.3+float(i)*7.21-angle*harmonic;
    fine+=dir*(fade*cos(phase)*(.72+.10*i));
    dir=mul(float2x2(-.738,-.675,.675,-.738),dir);
    k*=1.79;
}

// A crest drifts with the local current for a fraction of a second.
// Reset its coordinates only when its contribution reaches zero.
float t=frac(Clock*.75);
float2 offset=p-flow*((t-.5)/.75);
float2 drift=sin(offset.yx*float2(32,45)+fine*1.6-angle*float2(8,12));
drift*=(1-abs(t*2-1))*saturate(speed)*(1-smoothstep(.015,.075,pixel));
fine+=.82*drift;
float2 wind=sin(p*float2(3.7,5.3)+bend.yx*.52-angle*float2(31,37));
float2 slope=fine*(.021+.031*min(speed,1.6))+WindHeight*.72*wind;
float3 normal=normalize(float3(-slope*smoothstep(.004,.13,depth),1));
float foam=smoothstep(.46,1.55,speed)*smoothstep(-.55,1.18,fine.x+fine.y);
return float4(normal,foam*smoothstep(.003,.035,depth));
