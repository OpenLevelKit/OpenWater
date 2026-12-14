// Shared by the water surface and by opt-in submerged layers. All vectors
// are in view space. SurfaceZ is clip W in cm. Depth is water depth in m.
// Lens maps view slopes to screen coordinates. UV is viewport relative.
// Near an exposed tank wall, the opaque sample behind a full-depth
// projection can come from outside the water. Shorten only this ray,
// approaching zero offset continuously at the shared edge vertices.
float Column(float Depth,float2 Coord,float2 Cells,float Pitch)
{
    float2 edges=(min(Coord,1-Coord)*Cells-.5)*Pitch;
    float wall=max(0,min(edges.x,edges.y));
    float reach=1.35*Depth;
    return Depth*wall*rsqrt(max(1.e-8,wall*wall+reach*reach));
}

float2 BendRay(float3 I,float3 Up,float3 N,float SurfaceZ,float Depth,float Amount,
               float2 Lens,float2 UV,float FlatShift,float RippleLimit)
{
    const float depthCm=100*max(Depth,0);
    const float2 straight=I.xy/max(.2,I.z);

    // Project two Snell rays to a horizontal bed. Only passes sampling
    // opaque color can also apply the shift due to the flat interface.
    const float3 flat=refract(I,Up,1/1.333);
    const float3 wave=refract(I,N,1/1.333);
    const float z=max(2,SurfaceZ);
    float2 base=(flat.xy-straight*flat.z)*depthCm/max(2,z*max(.3,-dot(flat,Up))+depthCm*flat.z);
    float2 bent=(wave.xy-straight*wave.z)*depthCm/max(2,z*max(.3,-dot(wave,Up))+depthCm*wave.z);
    float2 variation=bent-base;
    variation*=rsqrt(1+dot(variation,variation)/(RippleLimit*RippleLimit));

    // At grazing incidence the projected bed can skip a nearer rock.
    // For thin, distant water, transfer the flat offset's weight to the
    // ripple deflection. Keep the full offset at depth or looking down.
    const float cosine=saturate(-dot(I,Up));
    const float relativeDepth=depthCm/z;
    const float weight=smoothstep(.04,.16,cosine*cosine+2*relativeDepth*relativeDepth);
    const float2 bedOffset=FlatShift*weight*base;
    const float rippleWeight=1.64+FlatShift*(1-weight);
    float2 angle=(bedOffset+rippleWeight*variation)*(saturate(Amount)/.069);

    // Limit each component in the actual direction of travel. Keep the
    // established look of the cove at its original 8/11 render fraction.
    const float2 shift=.5*Lens*angle;
    const float2 remaining=lerp(UV,1-UV,step(0,shift));
    const float2 limit=max(.0001,.375*remaining);
    angle*=rsqrt(1+shift*shift/(limit*limit));
    return 1.375*angle*smoothstep(.005,.11,Depth);
}
