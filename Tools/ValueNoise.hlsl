// Four lattice corners in parallel. No texture asset, integer atomics
// or trigonometric hash. Return a continuous value in [0,1].
float Noise(float2 p)
{
    float2 b=floor(p),t=frac(p);
    t=t*t*(3-2*t);
    // Keep the corner addition before the scale. Reassociating (b+1)*k
    // into b*k+k changes rounding and can give one corner two hashes.
    precise float4 x=frac((b.x+float4(0,1,0,1))*.1031);
    precise float4 y=frac((b.y+float4(0,0,1,1))*.11369);
    float4 z=frac((x+y)*7.13);
    float4 h=x*(y+33.33)+y*(z+33.33)+z*(x+33.33);
    float4 n=frac((x+y+2*h)*(z+h));
    float2 rows=lerp(n.xz,n.yw,t.x);
    return lerp(rows.x,rows.y,t.y);
}
