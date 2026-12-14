// Surface detail for a CPU grid. Flow and depth arrive with the mesh, so
// this expression needs no simulation textures or vertex texture fetch.
float2 p=(UV-.5)*Extent.xy;
float2 flow=(State.gb*255-128)/31.75;
float speed=length(flow);
float depth=State.r*.5;
float pixel=max(length(ddx(p)),length(ddy(p)));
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
        float fade=1-smoothstep(.65,3.3,q*pixel);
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
float2 wind=sin(float2(dot(p,float2(3.6,1.7)),dot(p,float2(4.9,-2.2)))+fine.yx*.32-angle*float2(31,37));
float2 slope=fine*(.021+.025*min(speed,1.6))+WindHeight*.72*wind;
float3 normal=normalize(float3(-slope*smoothstep(.004,.13,depth),1));
float foam=smoothstep(.46,1.55,speed)*smoothstep(-.55,1.18,fine.x+fine.y);
return float4(normal,foam*smoothstep(.003,.035,depth));
