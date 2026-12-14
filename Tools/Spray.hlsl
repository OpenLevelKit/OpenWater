// Velocity, clock phase and droplet size are fixed per quad. The caller
// transforms the launch trajectory from the domain basis to world space.
float mist=step(.5,Seed.b);
float phase=frac(Seed.r*31.33+Seed.g*17.6);
// Droplets which detach at the lip share the emission clock with the
// sheet. Offset from the landing line back to the moving parcel.
if (Impact<.5)
{
    float fraction=frac(Age/Dims.y+phase);
    float t=fraction*Dims.y;
    float launch=Age-t;
    float live=step(0,launch)*step(launch,Duration);
    float range=min(1,Dims.x);
    float2 velocity=range*min(1,Dims.w*.65)*float2(.18+.32*Seed.g,.7*(Seed.r-.5));
    float3 p=float3(velocity*t,4.905*(Dims.y*Dims.y-t*t));
    p.x+=Dims.w*(t-Dims.y);
    float fade=smoothstep(.14,.63,fraction)*smoothstep(0,.16,p.z-Pool.z);
    float size=lerp(.0014+.0042*phase,.03+.065*phase,mist);
    float radius=size*range*fade*live;
    // Give small drops a short streak along their ballistic velocity.
    // UV.y increases toward the top of the camera-facing quad.
    p-=(UV.y*2-1)*.34*radius*(1-mist)*float3(velocity+float2(Dims.w,0),-9.81*t);
    return float4(100*p,100*radius);
}

float speed=9.81*Dims.y;
float kick=lerp(.095,.48,Seed.g*Seed.g);
// Divert a share of the slowest splash droplets into loose, aerated
// clumps at contact. These ride lower than the fast, individual drops.
float clump=(1-mist)*(1-smoothstep(.17,.34,Seed.g))*smoothstep(.002,.045,Dims.z);
float up=min(speed*kick,4.25)*lerp(1,.68,mist);
up+=min(1.65,.18*speed)*phase*phase*clump;
float life=max(.02,2*up/9.81);
float arrival=Age-Dims.y;
float elapsed=frac(arrival/life+phase)*life;
float born=arrival-elapsed;
float live=step(0,born)*step(born,Duration);
float turn=Seed.r*6.2831853;
float lateral=up*(.29+.54*frac(23.7*Seed.g+phase));
float2 velocity=float2(cos(turn),sin(turn))*lateral+float2(.14*speed,0);
// UV1 is the launch point in simulation space. Follow the local rise and
// include a small part of the current in the splash's initial velocity.
velocity+=clamp(Pool.xy,-3,3)*.24;
float height=Pool.z+elapsed*(up-4.905*elapsed);
float radius=lerp(.0011+.0035*phase,.091+.177*phase,mist);
radius+=clump*(.005+.015*phase*phase);
float fade=smoothstep(0,.14,elapsed/life)*(1-smoothstep(.55,1,elapsed/life));
float scale=saturate(Dims.x*1.4)*saturate(Dims.y/.5);
radius*=scale*fade*live;
float3 p=float3(velocity*elapsed,height);
// Align a short streak with each returning splash. Project the velocity
// onto the rising and falling branches smoothly through the apex.
float vertical=up-9.81*elapsed;
float3 travel=float3(velocity,vertical);
travel*=min(1.,4.25/max(.01,length(travel)));
p+=(UV.y*2-1)*.53*radius*(1-mist)*travel*clamp(vertical,-1,1);
return float4(100*p,100*radius);
