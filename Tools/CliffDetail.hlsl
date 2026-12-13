// Blend the three box projections in world space. The scanned atlas supplies
// large color changes. This overlay keeps the small details at one scale when
// a boulder is enlarged. Coordinates are in centimetres in the sample host.
float3 p=P/184.;
p+=.045*sin(3.7*p.zxy+.4*sin(8.6*p));
float3 w=Axis*Axis;
w*=w;
w/=max(.0001,w.x+w.y+w.z);
float3 x=Texture2DSample(Map,MapSampler,p.yz).rgb;
float3 y=Texture2DSample(Map,MapSampler,p.xz).rgb;
float3 z=Texture2DSample(Map,MapSampler,p.xy).rgb;
if (NormalMode>0)
{
    float2 dx=2*x.xy-1, dy=2*y.xy-1, dz=2*z.xy-1;
    return w.x*float3(0,dx)+w.y*float3(dy.x,0,dy.y)+w.z*float3(dz,0);
}
return w.x*x+w.y*y+w.z*z;
