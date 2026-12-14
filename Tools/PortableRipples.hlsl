float angle=Clock*(6.2831853/32);

// Four directions in each of three bands. Integer temporal harmonics
// close the 32 s visual loop. No simulation textures are required.
float2 fine=0;
[unroll] for(int i=0;i<3;++i)
{
    float k=8.2*exp2(i*4./3);
    float2 u=float2(cos(1.37*i+.57),sin(1.37*i+.57));
    float2 v=float2(-u.y,u.x);
    float2 freq=float2(.19,.155);
    float2 phase0=float2(dot(p,u),dot(p,v))*freq*k-angle*float2(11+i,17-i)+i*1.16;
    float2 bend=sin(phase0);
    [unroll] for(int j=0;j<4;++j)
    {
        float n=i*4+j;
        // Space crests 45 degrees apart within each band. Rotate
        // the next band and stagger wavelengths to avoid a lattice.
        float theta=.47+1.91*i+2.3561945*j+.101*sin(4.26*n);
        float2 dir=float2(cos(theta),sin(theta));
        float q=k*exp2((j+.19+.21*sin(4.32*n))/3);
        float2 axis=float2(cos(n*4.21),sin(n*4.21));
        float phase=dot(p,dir)*q+dot(bend,axis)*2.04+n*7.21;
        float harmonic=round(sqrt(9.81*q+.000073*q*q*q)*(32/6.2831853));
        float span=max(abs(dot(ax,dir)),abs(dot(ay,dir)));
        float fade=1-smoothstep(.65,3.3,q*max(.26*pixel,span));
        fine+=dir*(fade*cos(phase-angle*harmonic)*(.575+.115*i));
    }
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
