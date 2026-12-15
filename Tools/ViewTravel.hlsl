// Find the first surface crossing along the segment in the grid.
const float marchRange=24.;
float end=min(path,marchRange);
float last=0,head=max(0.,below);
bool exitSurface=false;
#if defined(OPENWATER_PORTABLE_VIEW)
    #include "PortableCrossing.hlsl"
    const int steps=6;
#else
    const int steps=8;
#endif
// Spacing depends on distance from the eye. A change from rock to
// sky at the far end of the ray must not move the wave in front.
// The doubling strides sum to marchRange. Once a sample is above
// water, halve the interval around the crossing up to four times.
const int refinements=4;
float stride=marchRange/((1<<steps)-1);
bool bracketed=false;
float tail=0;
int limit=steps;
[loop] for (int i=0;i<limit && last<end;++i)
{
    float t=bracketed ? (last+end)*.5 : min(end,last+stride);
    stride*=2;
    float2 coord=uv+stepUV*t;
    float4 h=Texture2DSampleLevel(Field,FieldSampler,coord,0);
    float z=Point.z+dir.z*t;
#if defined(OPENWATER_PORTABLE_VIEW)
    float surface=h.w;
#else
    float surface=h.x+h.w;
    // Only evaluate the six displaced waves when they can change the sign.
    [branch] if (abs(surface-z)<WindHeight)
        surface+=waves.Sample(Field,FieldSampler,coord,Pitch,Clock,WindHeight).z;
#endif
    float depth=surface-z;
    if (waterFront && !bracketed && t>=end && depth>=0 && path<=marchRange)
    {
        // Bisect from the near plane to the visible front face.
        // Its normal belongs to the next wave.
        bracketed=true;
        last=0;
        head=max(0.,below);
        limit=i+1+refinements;
        continue;
    }
    if (depth<0)
    {
        if (!bracketed) limit=i+1+refinements;
        bracketed=true;
        end=t;
        tail=depth;
        exitSurface=h.x>.005;
    }
    else
    {
        last=t;
        head=depth;
    }
    if (bracketed && end-last<.32*Pitch) break;
}
if (tail<0) path=lerp(last,end,saturate(head/max(.000001,head-tail)));
exitSurface=exitSurface || waterFront;
float3 extinction=max(Absorb.rgb+Scatter.rgb,1.e-7);
float3 transmittance=exp(-100*extinction*path);
// The source illumination is an art control approximation. A near ray
// receives less skylight than a direct look through the interface.
float3 ambient=float3(.39,.30,.295)*Scatter.rgb/extinction;
ambient*=.84+.31*dir.z;
float3 source=Scene.rgb;
float2 sampleUV=uv+stepUV*path;
