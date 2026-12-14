// The first vertex row coincides with the last simulated column. Outside
// this column visual waves continue seaward, without changing tank volume.
// The caller supplies the pixel footprint or zero for vertex displacement.
float2 p=(Coord-.5)*float2(24,18);
float distanceOut=max(0,.5*Pitch-Coord.x*24);
float4 edge=Texture2DSampleLevel(Field,FieldSampler,float2(0,Coord.y),0);
float blend=smoothstep(0,5.5,distanceOut);
float2 slope=0;
float height=0;
// Leave capillary detail to the shared surface spectrum.
float k=.46;
float amplitude=.18;
[unroll] for (int i=0;i<8;++i)
{
    float theta=.95*sin(float(i)*4.337+.15);
    float2 dir=float2(cos(theta),sin(theta));
    float phase=k*dot(p,dir)-sqrt(9.81*k)*Clock+float(i)*14.751;
    phase+=.65*sin(.29*k*dot(p,float2(dir.y,-dir.x))+.12*Clock+float(i));
    float s,c;
    sincos(phase,s,c);
    // Band-limit displacement to the geometric spacing of the outer rows.
    height+=amplitude*s*(1-smoothstep(.85,2.8,k*(Pitch+.048*distanceOut)));
    slope+=amplitude*k*c*dir*(1-smoothstep(.63,3.6,k*Footprint));
    amplitude*=.601;
    k*=1.55;
}
float z=edge.x+edge.w;
float t=saturate(distanceOut/5.5);
slope*=blend;
slope.x-=(height-z)*6*t*(1-t)/5.5;
return float3(slope,lerp(z,height,blend));
