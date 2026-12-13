// Six short directional gravity waves. A conservative amplitude bound and
// depth taper protect thin films. These waves decorate the solver field only.
if (WindHeight<=0) return 0;
uint width,height;
Field.GetDimensions(width,height);
float2 p=(Coord-.5)*float2(width,height)*Pitch;
float depth=Texture2DSampleLevel(Field,FieldSampler,Coord,0).x;
float fade=smoothstep(.06,.64,depth)*(1-smoothstep(1,12,-Coord.x*width*Pitch));
float a=.35*WindHeight*fade;
float k=1.64;
float3 wave=0;
[unroll] for (int i=0;i<6;++i)
{
    float theta=.88*sin(float(i)*4.15+.73);
    float2 dir=float2(cos(theta),sin(theta));
    float phase=k*dot(p,dir)-sqrt(9.81*k)*Clock+float(i)*8.315;
    float sn,cs;
    sincos(phase,sn,cs);
    float resolved=1-smoothstep(1.25,2.8,k*Pitch);
    wave+=a*resolved*float3(k*dir*cs,sn);
    k*=1.55;
    a*=.67;
}
return wave;
