// Shade in release coordinates. A short burst at the lip stretches
// into a long streak lower down as the water accelerates under gravity.
struct FSheetNoise
{
    #include "ValueNoise.hlsl"
};
FSheetNoise n;
// Dims is lip width, flight time, initial thickness and horizontal speed.
float v=Coord.y;
float t=v*Dims.y;
float released=Age-t;
float speed=max(.05,Dims.w);
// Conservation of flux in a vertical slice of the accelerating sheet.
float surfaceDepth=Dims.z*speed/length(float2(speed,9.81*t));
float full=smoothstep(.004,.11,surfaceDepth);
float volume=saturate(.12+smoothstep(.01,.083,Dims.z));
float2 p=float2(Coord.x*max(Dims.x,.28),released);
float across=n.Noise(p*float2(4.12,1.73)+6.55);
float fold=n.Noise(p*float2(9.8,5.17)+float2(5.4,-3.7));
float curl=n.Noise(p*float2(21.5,16.3));
float breakup=smoothstep(.04,.95,v);
float2 wander=float2(.087*(across-.5)+.048*(fold-.5)+.027*(curl-.5),
                     .082*(fold-.5)+.044*(across-.5)+.024*(curl-.5));
// Curl turns fine filaments on a shorter time scale than the main jets.
p+=1.24*wander*(.27+.91*breakup);
float eddies=n.Noise(p*float2(24.1,32.3)+float2(11.8,13.3));
p.x+=.037*(eddies-.5)*breakup;
float lane=n.Noise(p*float2(31,9.7)+float2(18.9,-4.1));
float strand=n.Noise(p*float2(73,16.9)+1.3);
float2 grains=float2(67,93)*p;
float froth=n.Noise(grains+float2(5.8,-3.7));
float detail=n.Noise(grains*float2(1.96,2.26)+21.5);
float footprint=max(fwidth(grains.x),fwidth(grains.y));
detail=lerp(detail,.5,smoothstep(.14,.68,footprint));
froth=lerp(froth,.5,smoothstep(.4,1.25,footprint));

float jets=dot(float4(across,fold,lane,strand),float4(.19,.22,.35,.24));
float bubbles=.27*eddies+.18*curl+.31*froth+.24*detail;
float density=lerp(jets,bubbles,.07+.33*breakup);
float side=2*abs(Coord.x-.5);
float edge=smoothstep(.48+.21*fold,.98,side);
float holes=.065+.365*breakup*(1-.14*full);
holes+=.53*edge+.19*breakup*(.5-curl)+.12*(.5-froth);
float above=.5*9.81*Dims.y*Dims.y*(1-v*v)-Pool.z;
// Fill the gaps where neighboring jets meet the turbulent pool. On
// mobile the bed behind a hole is visible through the receiving wave.
float dense=smoothstep(.03,.19,Dims.z);
float belt=(1-smoothstep(.018,.235,above))*dense;
holes-=.24*(1-edge)*belt;
float mask=step(0,released)*step(released,Duration);
float reach=.012+dense*.145*(.62+.37*fold+.54*curl+.29*eddies);
mask*=step(-reach,above);

float white=1.38*(jets-.5)+2.1*((bubbles-.5)*.43+(froth-.5)*.16+(detail-.5)*.11);
float air=volume*smoothstep(.18,.97,.273+white+.245*breakup+.21*(eddies-.5));
air=lerp(max(air,.84*volume),air,smoothstep(.035,.25,above));
float churning=.38+.44*froth+.35*(eddies-.5)+.16*(detail-.5);
air=lerp(air,churning*lerp(.21,1,smoothstep(-reach,.024,above)),belt);
float2 normal=float2(.76*(lane-strand)+.64*(fold-.5)+.57*(froth-.5),
                      .67*(eddies-.5)+.35*(across-.5)+.56*(detail-.5));
// Accelerating jets entrain fine pockets of air. Their long axis
// follows release time. Resolve a shorter scale close to the pool.
float2 band=float2(Coord.x*Dims.x+.009*(fold-.5)+.006*(curl-.5),released);
float2 q=band*float2(173,397);
float blur=max(fwidth(q.x),fwidth(q.y));
[branch] if (blur<1.2 && breakup>.01)
{
    // Different bases keep the two scales from sharing a row or column.
    float2 coarse=mul(float2x2(.8,.6,-.6,.8),q);
    float2 small=mul(float2x2(.923,-.385,.385,.923),q*float2(1.86,2.43));
    float fine=n.Noise(coarse+float2(.74*lane,.48*eddies));
    float grain=n.Noise(small+float2(1.13*fine,.67*fine));
    grain=lerp(grain,.5,smoothstep(.19,.61,blur));
    // The churning pool hides separate filaments as they meet the receiver.
    float mixing=.061*(fold-.5)+.052*(eddies-.5);
    float clarity=.69+.31*smoothstep(-.045,.112,above+mixing);
    float strength=volume*breakup*clarity*(1-smoothstep(.45,1.2,blur));
    float light=.30*eddies+.25*strand+.22*fold+.23*curl;
    float whiteness=.375+1.02*(fine-.5)+.97*(grain-.5)+1.59*(light-.5);
    air=lerp(air,whiteness,strength*.625);
    // Preserve individual filaments along the ragged edges of thick jets.
    float fringe=smoothstep(.46,.91,side);
    float filament=.61*(fine-.5)+.39*(grain-.5);
    density+=strength*lerp(.096,.57,fringe)*filament;
    holes+=strength*fringe*(.08+.13*belt);
    normal+=strength*float2(.67*(grain-fine),.58*(fine-.5)+.43*(lane-.5));
}
mask*=step(lerp(.04,holes,volume),density);
// Keep the submerged sheet from reflecting the sky in straight streaks.
float submerged=(1-smoothstep(-.052,.026,above))*dense;
air=lerp(air,.38+.22*froth,submerged*.62);
normal*=1-.70*submerged;
// Return coverage and the contact strip in one channel. A negative
// value is a hole. Near impact broaden sharp, submerged reflections.
return float4(saturate(air),mask>0 ? belt : -1,.91*normal);
