// A thin opening sheet stretches along the jet trajectory and breaks
// into streaks and beads. Phase belongs to the site, not its draw index.
struct FBreakerPattern
{
    #include "ValueNoise.hlsl"
};
FBreakerPattern f;
float2 p=2*UV-1;
float r2=dot(p,p);
float t=saturate(Info.y*2.9);
float2 q=p*float2(4.3,3.1)+Info.x*143;
float coarse=f.Noise(q+float2(0,.47*t));
float thread=f.Noise(q*float2(3.1,1.63)+coarse);
float fine=f.Noise(5.8*q+31);
float footprint=max(length(ddx(p)),length(ddy(p)));
fine=lerp(fine,.5,smoothstep(.022,.14,footprint));
thread=lerp(thread,.5,smoothstep(.061,.23,footprint));
float along=abs(p.x+.28*(coarse-.5));
float body=1-smoothstep(.04,.87,along+.44*t);
float sheet=smoothstep(.41,.68,.47*coarse+.34*thread+.19*fine+.23*body-.11*t);
float beads=smoothstep(.65,.82,fine+.25*(thread-.5));
float mask=saturate(1-r2);
float fade=smoothstep(.003,.053,Info.y)*(1-.26*t);
float strands=1-smoothstep(.04,.22,abs(thread-.53+.16*(coarse-.5)));
float lacy=smoothstep(.24,.78,sheet+.43*strands);
return mask*fade*(.45*body*lacy+.84*beads+.11*strands);
