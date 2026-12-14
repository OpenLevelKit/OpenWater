// A single seed belongs to all four vertices. Keep every pattern
// attached to the same parcel, independent of the view and solver step.
float2 p=UV*2-1;
float2 pick=frac(Seed.rg*float2(47.23,13.93)+Seed.gr*float2(12.91,31.74));
float r=saturate(1-dot(p,p));
float3 tint=float3(.63,.84,1);
[branch] if (Seed.b>.5)
{
    // Offset the dense core to keep the leading and trailing edges distinct.
    float center=dot(p,pick-.5);
    float density=r*r*(1+1.14*center)*lerp(.64,1.,Impact);
    return float4(tint*(.28+.25*pick.y+.13*r),.089*density);
}
// A bright meniscus with a cooler, translucent core. Thin some drops
// to a glint. Blend back to the average when a whole drop fits a pixel.
float footprint=max(fwidth(p.x),fwidth(p.y));
float side=2*pick.x-1;
float2 q=float2(1.72*p.x+.21*side*(p.y*p.y-.42),p.y);
float w=1-dot(q,q);
float body=smoothstep(-.12,.76,w)*r;
float bead=saturate(1-length((q-float2(.34*side,.28))*float2(1.67,2.9)));
float edge=saturate(1-5*abs(w-.38))*r;
float opacity=body*.37+.46*bead+.26*edge;
opacity=lerp(opacity,.31*r,smoothstep(.17,1.1,footprint));
float intensity=lerp(.58,1.18,pick.y*pick.y)+.51*bead+.31*edge;
return float4(tint*intensity,opacity*(.67+.61*pick.x));
