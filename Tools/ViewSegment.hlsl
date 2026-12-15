// Travel from the eye through the water. The CPU mesh has no wind
// displacement, so its caller supplies a zero height and gradient.
float below=depthAtEye+Wind.z;
// At a crossing the near plane spans only a few centimetres. Feather
// the contact and start refracting only as the path in water lengthens.
float aa=max(.0025,fwidth(below));
[branch] if (below<=-aa)
    return Scene.rgb;

uint width,height;
Field.GetDimensions(width,height);
float2 texel=rcp(float2(width,height));
float3 ray=-ToEye.xyz;
float3 dir=float3(dot(ray.xy,Axis.xy),dot(ray.xy,float2(-Axis.y,Axis.x)),ray.z);
float2 stepUV=dir.xy*texel/Pitch;
float2 edge=lerp(uv,1-uv,step(0,stepUV))/max(abs(stepUV),.00001);
float distanceToScene=max(0.,(ZBuffer.x-ResolvedView.NearPlane)*.01/max(.001,dot(ray,ResolvedView.ViewForward)));
float extent=min(edge.x,edge.y);
float path=min(distanceToScene,extent);
