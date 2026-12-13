// The near plane can straddle a wave. A single camera wet flag would
// incorrectly cover the whole screen on the first submerged pixel.
float3 ray=-ToEye.xyz;
float range=ResolvedView.NearPlane/max(.001,dot(ray,ResolvedView.ViewForward));
float3 q=(Eye-Origin.xyz+range*ray)*.01;
uint width,height;
Field.GetDimensions(width,height);
float2 local=float2(dot(q.xy,Axis.xy),dot(q.xy,float2(-Axis.y,Axis.x)));
return float3(.5+local/(Pitch*float2(width,height)),q.z);
