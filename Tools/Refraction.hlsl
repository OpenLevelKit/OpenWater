// Single Layer Water and the optional mobile pass share the same optics.
#if PIXELSHADER
if (IsOrthoProjection()) return float2(0,0);
struct FProjection
{
    #include "WaterProjection.hlsl"
};
FProjection projection;
const float3 I=-normalize(TransformWorldVectorToView(ToEye));
const float3 up=normalize(TransformTangentVectorToView(Parameters,float3(0,0,1)));
#if defined(OPENWATER_COMPOSITED)
// The simplified renderer has already combined the wet bed, highlights
// and reflections. Move only the ripples and limit the near-field stretch.
const float3 N=normalize(TransformTangentVectorToView(Parameters,Bend));
const float column=Depth;
const float flatShift=0, rippleLimit=.012, scale=.00023;
#else
const float3 N=normalize(TransformTangentVectorToView(Parameters,float3(-Bend.xy,1)));
const float flatShift=.42, rippleLimit=.095, scale=.00023*4;
float column=Bend.z;
[branch] if (TankEdges>0)
{
    uint width,height;
    Field.GetDimensions(width,height);
    column=projection.Column(column,Coord,float2(width,height),Pitch);
}
#endif
const float2 lens=float2(abs(ResolvedView.ViewToClip[0][0]),-abs(ResolvedView.ViewToClip[1][1]));
float2 angle=projection.BendRay(I,up,N,Z,column,Amount,lens,GetViewportUV(Parameters),flatShift,rippleLimit);

// UE 5.9 scales both axes by output width and horizontal focal length.
// An eye's vertical focal length can differ from the value implied by
// its viewport shape. Use the actual lens for the projected bend.
angle.y*=-lens.y/max(.0001,lens.x);
return .5*View.ViewResolutionFraction*angle/(scale*max(1,Size.x));
#else
return float2(0,0);
#endif
