// X runs across the lip. Y is elapsed flight time as a fraction of total
// flight. Following emission time stretches the pattern under gravity.
struct FSheetPattern
{
    #include "ValueNoise.hlsl"
};
FSheetPattern n;
float released=Age-Coord.y*Dims.y;
float width=max(.27,Dims.x);
float x=Coord.x*width;
float progress=Coord.y;
float2 p=float2(x,released);
float broad=n.Noise(p*float2(3.8,1.7));
float fold=n.Noise(p*float2(9.7,3.5)+3.7);
float curl=n.Noise(p*float2(17.6,10.3)-7.5);
p.x+=.083*(broad-.5)+.041*(fold-.5)+.026*(curl-.5)+.04*progress*sin(5.1*x+released*1.2);
p.x+=.013*(n.Noise(p*float2(45.9,27.7))-.5);
float lanes=n.Noise(p*float2(31,7.5));
float streaks=n.Noise(p*float2(84,14.5)+19);
float bubbles=n.Noise(p*float2(215,37));
float dx=max(abs(ddx(p.x)),abs(ddy(p.x)));
bubbles=lerp(bubbles,.5,smoothstep(.001,.007,dx));
streaks=lerp(streaks,.5,smoothstep(.005,.017,dx));
float stripes=dot(float4(fold,lanes,streaks,bubbles),float4(.24,.35,.27,.14));
float veins=.17*(fold-.5)+.23*(broad-.5)+.18*(curl-.5);
float aeration=smoothstep(.37,.93,stripes+.125*progress+veins);
float volume=saturate(.15+smoothstep(.012,.085,Dims.z));
float edge=abs(Coord.x-.5)*2;
float lace=lerp(.12,.34,progress)+.43*smoothstep(.61,1,edge);
lace+=.15*smoothstep(.2,.91,progress)*(.46-curl);
float mask=step(0,released)*step(released,Duration)*step(lerp(.05,lace,volume),stripes+.11*(broad-.5)+.065*(curl-.5));
float above=.5*9.81*Dims.y*Dims.y*(1-progress*progress)-Pool.z;
mask*=step(-.012,above);
aeration=lerp(max(aeration,.83),aeration,smoothstep(.025,.23,above));
float slopeX=(lanes-streaks)*.94+(fold-.5)*.7;
float slopeY=(bubbles-.5)*.32+(broad-.5)*.27;
return float4(volume*aeration,mask,slopeX,slopeY);
