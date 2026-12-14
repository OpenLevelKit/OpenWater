// One streamline per visible parcel. Project its tangent onto the view
// plane so that a foamy streak rotates as the crest falls.
float3 delta=Eye-Position;
float3 ray=delta*rsqrt(max(1.e-4,dot(delta,delta)));
float3 u=cross(ray,abs(ray.z)>.99 ? float3(0,1,0) : float3(0,0,1));
float3 flow=Velocity-ray*dot(ray,Velocity);
float2 p=2*UV-1;
float3 y=dot(flow,flow)>.001 ? normalize(flow) : u;
float3 x=cross(ray,y);
float age=State.w;
float spread=smoothstep(0,.22,age);
float radius=clamp(1.21*Pitch,.035,.108)*(.76+.5*Motion.w)*(.87+.5*spread);
float trail=radius+.026*length(flow);
float3 offset=x*p.x*radius+y*(p.y*trail-.36*(trail-radius));
return Position+(age>0 ? 100*offset : 0);
