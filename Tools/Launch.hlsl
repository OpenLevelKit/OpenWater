// Sample the completed clock and four hull supports in the vertex shader.
// Pose.xy is the scheduled centre in cm, Pose.zw the heading in the XY plane.
float2 t=Pose.zw, b=float2(-t.y,t.x);
float debt=min(0,Texture2DSampleLevel(History,HistorySampler,float2(.5,.5),0).a);
float travel=Track.z*(clamp(Track.x+debt,0,Track.y)-clamp(Track.x,0,Track.y));
float2 p=Pose.xy*.01+t*travel;
float2 span=float2(24,18);
float2 front=.5+(p+.79*t)/span;
float2 rear=.5+(p-.79*t)/span;
float2 side=.49*b/span;
float4 fr=Texture2DSampleLevel(Field,FieldSampler,front+side,0);
float4 fl=Texture2DSampleLevel(Field,FieldSampler,front-side,0);
float4 br=Texture2DSampleLevel(Field,FieldSampler,rear+side,0);
float4 bl=Texture2DSampleLevel(Field,FieldSampler,rear-side,0);
float4 z=float4(fr.x+fr.w,fl.x+fl.w,br.x+br.w,bl.x+bl.w);
float rise=dot(z,.25);
float pitch=dot(z,float4(1,1,-1,-1))/(4*.79);
float roll=dot(z,float4(1,-1,1,-1))/(4*.49);
float3 axis=normalize(float3(t,pitch));
float3 up=normalize(cross(axis,float3(b,roll)));
float3 right=cross(up,axis);
float3 local=P-float3(Pose.xy,0);
float3 tilted=axis*dot(local.xy,t)+right*dot(local.xy,b)+up*local.z;
return tilted-local+100*float3(t*travel,rise);
