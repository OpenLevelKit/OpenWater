// Velocity, clock phase and droplet size are fixed per quad. The caller
// transforms the launch trajectory from the domain basis to world space.
float mist=step(.5,Seed.b);
float phase=frac(Seed.r*31.33+Seed.g*17.6);
float speed=9.81*Dims.y;
float kick=lerp(.095,.48,Seed.g*Seed.g);
float up=min(speed*kick,4.25)*lerp(1,.68,mist);
float life=max(.02,2*up/9.81);
float arrival=Age-Dims.y;
float elapsed=frac(arrival/life+phase)*life;
float born=arrival-elapsed;
float live=step(0,born)*step(born,Duration);
float turn=Seed.r*6.2831853;
float lateral=up*(.29+.54*frac(23.7*Seed.g+phase));
float2 drift=(float2(cos(turn),sin(turn))*lateral+float2(.14*speed,0))*elapsed;
// UV1 is the launch point in simulation space. Follow the local rise and
// include a small part of the current in the splash's initial velocity.
drift+=clamp(Pool.xy,-3,3)*(.24*elapsed);
float height=Pool.z+elapsed*(up-4.905*elapsed);
float radius=lerp(.0011+.0035*phase,.14+.27*phase,mist);
float fade=smoothstep(0,.14,elapsed/life)*(1-smoothstep(.55,1,elapsed/life));
float scale=saturate(Dims.x*1.4)*saturate(Dims.y/.5);
return float4(100*float3(drift,height),100*radius*scale*fade*live);
