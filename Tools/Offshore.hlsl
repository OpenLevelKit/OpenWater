// The first vertex row coincides with the last simulated column. Outside
// this column visual waves continue seaward, without changing tank volume.
// The caller supplies the pixel footprint or zero for vertex displacement.
float2 p=(Coord-.5)*float2(24,18);
float distanceOut=max(0,.5*Pitch-Coord.x*24);
float4 edge=Texture2DSampleLevel(Field,FieldSampler,float2(0,Coord.y),0);
float blend=smoothstep(0,5.5,distanceOut);
float2 slope=0;
float height=0;
// Directional swell. Stratify each wavenumber band so a pair of long
// crests cannot dominate the entire view. Shorter waves fan farther
// from the onshore direction. The shared capillary spectrum follows.
float k=.36;
float steepness=.053;
[unroll] for(int i=0;i<4;++i)
{
    [unroll] for(int j=0;j<6;++j)
    {
        float n=6*i+j;
        float q=k*exp2((j+.5+.33*sin(n*3.57+1.6))/6);
        float theta=(.62+.18*i)*(2*frac(n*.618034+.185)-1)+.12*sin(7.18*n);
        float2 dir=float2(cos(theta),sin(theta));
        float2 across=float2(-dir.y,dir.x);
        float omega=sqrt(9.81*q);
        float bend,swing;
        sincos(.215*q*dot(p,across)+omega*.12*Clock+n*2.91,bend,swing);
        float phase=q*dot(p,dir)-omega*Clock+1.32*bend+n*17.53;
        float s,c;
        sincos(phase,s,c);
        // A weak second harmonic sharpens the crests. Differentiate both
        // it and the curvature term to keep the highlights on the swell.
        float scale=steepness*(1+.21*sin(4.47*n));
        float mesh=1-smoothstep(.82,2.6,q*(Pitch+.048*distanceOut));
        height+=scale/q*(s+.11*(2*s*s-1))*mesh;
        float resolved=1-smoothstep(.76,3.15,q*Footprint);
        slope+=scale*c*(1+.44*s)*(dir+.2838*swing*across)*resolved;
    }
    k*=2;
    steepness*=.89;
}
float z=edge.x+edge.w;
float t=saturate(distanceOut/5.5);
slope*=blend;
slope.x-=(height-z)*6*t*(1-t)/5.5;
return float3(slope,lerp(z,height,blend));
