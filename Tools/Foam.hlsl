// Break up the transported coverage below the grid scale. Two independently
// advected phases cross-fade so the coordinates never stretch indefinitely.
uint width, height;
History.GetDimensions(width,height);
float density=Texture2DSampleLevel(History,HistorySampler,Coord,0).r;
float2 p=Coord*float2(width,height)*Pitch;
float footprint=max(length(ddx(p)),length(ddy(p)));
float phase=frac(Clock*.92);
float breakup=0;
[unroll] for(int i=0;i<2;i++)
{
    float t=frac(phase+float(i)*.5);
    float2 q=(p-S.yz*(t-.5)/.92)*18.0+float(i)*3.1;
    q+=.26*sin(q.yx*2.13+Clock*.61);
    float2 cell=floor(q);
    float3 h=frac(cell.xyx*float3(.1031,.1030,.0973));
    h+=dot(h,h.yzx+32.17);
    float seed=frac((h.x+h.y)*h.z);
    float2 uv=frac(q)-.5+.12*sin(31.7*seed+float2(0,1.7));
    float bubble=1-smoothstep(.12,.24,dot(uv,uv)+.13*seed);
    breakup+=(.35+.85*bubble+.23*seed)*(1-abs(t*2-1));
}
float coverage=smoothstep(.015,.76,density);
return saturate(coverage*lerp(breakup,.88,smoothstep(.01,.058,footprint)));
