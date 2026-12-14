// Six gravity waves with curved short crests. A conservative amplitude bound and
// depth taper protect thin films. These waves decorate the solver field only.
if (WindHeight<=0) return 0;
uint width,height;
Field.GetDimensions(width,height);
float2 p=(Coord-.5)*float2(width,height)*Pitch;
float depth=Texture2DSampleLevel(Field,FieldSampler,Coord,0).x;
float fade=smoothstep(.06,.64,depth)*(1-smoothstep(1,12,-Coord.x*width*Pitch));
#include "OpenWaterWind.ush"
return wave;
