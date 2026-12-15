// Each portable triangle is planar. A ray can only change from one plane
// to the next at an X boundary, a Y boundary, or the anti-diagonal x+y=k.
// Visit those edges directly near the camera so a narrow pocket of air
// does not let the next crest into the view from below.
float3 rate=float3(dir.xy,dir.x+dir.y)/Pitch;
float3 spacing=rcp(max(abs(rate),1.e-7));
float3 crossing=spacing*(1-frac(sign(rate)*float3(grid,grid.x+grid.y)));
[loop] for(int i=0;i<32;++i)
{
    float t=min(crossing.z,min(crossing.x,crossing.y));
    float2 coord=uv+stepUV*t;
    float4 h;
    [branch] if (crossing.z<min(crossing.x,crossing.y))
    {
        // Hardware filtering follows the grid at a horizontal or
        // vertical edge. An oblique edge uses just its two endpoints.
        float2 q=coord*size-.5;
        float2 base=float2(floor(q.x),round(q.x+q.y)-floor(q.x)-1);
        float4 a=Texture2DSampleLevel(Field,FieldSampler,(base+float2(.5,1.5))*texel,0);
        float4 b=Texture2DSampleLevel(Field,FieldSampler,(base+float2(1.5,.5))*texel,0);
        h=lerp(a,b,frac(q.x));
    }
    else h=Texture2DSampleLevel(Field,FieldSampler,coord,0);
    float depth=h.w-(Point.z+dir.z*t);
    if (depth<0)
    {
        float hit=lerp(last,t,saturate(head/max(.000001,head-depth)));
        if (hit<=end)
        {
            path=hit;
            exitSurface=h.x>.005;
        }
        last=end;
        break;
    }
    last=t;
    if (t>=end) break;
    head=depth;
    // Keep exact edge tests for upward rays looking through a crest.
    // After six edges a descending ray more than two cell widths
    // below the surface can hand off to the coarser search.
    if (i>=5 && depth>2*Pitch && dir.z<0) break;
    crossing+=step(crossing,t+.000001)*spacing;
}
