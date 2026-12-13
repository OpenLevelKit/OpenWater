// Material custom expression. Coordinates and waves are in local metres.
uint width, height;
Field.GetDimensions(width,height);
float2 texel=rcp(float2(width,height));
float4 s=Texture2DSampleLevel(Field,FieldSampler,Coord,0);
float4 a=Texture2DSampleLevel(Field,FieldSampler,Coord-float2(texel.x,0),0);
float4 b=Texture2DSampleLevel(Field,FieldSampler,Coord+float2(texel.x,0),0);
float4 c=Texture2DSampleLevel(Field,FieldSampler,Coord-float2(0,texel.y),0);
float4 d=Texture2DSampleLevel(Field,FieldSampler,Coord+float2(0,texel.y),0);
float2 slope=float2((b.x+b.w)-(a.x+a.w),(d.x+d.w)-(c.x+c.w))/(2*Pitch);
// Preserve changes in slope on steep fronts instead of clipping them to
// the same normal. Wind.xy is the derivative of the displaced short waves.
slope=slope*rsqrt(1+dot(slope,slope)) + Wind.xy;
float2 p=Coord/texel*Pitch;
float2 flow=s.yz;
float speed=length(flow);
float footprint=max(length(ddx(p)),length(ddy(p)));
float2 ripple=0;
float k=9.2;
float2 dir=normalize(float2(.37,.91));
float warp=.9*sin(dot(p,float2(1.6,3.4))-.68*Clock);
[unroll] for(int i=0;i<12;i++)
{
    float omega=sqrt(9.81*k+0.000073*k*k*k);
    float fade=1-smoothstep(.65,3.6,k*footprint);
    float phase=dot(p,dir)*k-Clock*omega+warp+float(i)*11.97;
    ripple+=dir*(fade*cos(phase)*(.018+.002*i));
    dir=mul(float2x2(-.738,-.675,.675,-.738),dir);
    k*=1.455;
}
// Advect fine ripples with both velocity components. Cross-fade the
// coordinates before their gradients have time to distort the surface.
[unroll] for(int j=0;j<2;j++)
{
    float t=frac(Clock*.9+float(j)*.5);
    float2 warped=p-flow*(t-.5)/.9;
    float2 phase=warped*float2(18,31)+sin(warped.yx*7+Clock)+float(j)*1.7;
    float2 bend=.72*sin(phase*.65+phase.yx+Clock);
    ripple+=.049*float2(sin(phase.x+bend.x-Clock*1.2),cos(phase.y+bend.y+Clock*.9))*saturate(speed)*(1-abs(t*2-1));
}
slope+=ripple*(.48+min(speed,1.6))*smoothstep(.002,.14,s.x);
return normalize(float3(-slope,1));
