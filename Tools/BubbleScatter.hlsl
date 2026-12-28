// Scatter light from bubbles below the surface. A load of one packed layer has
// a projected area of 0.907 and geometric optics doubles it. Bubbles throw most
// light forward (g near 0.85). Single Layer Water models one scattering event,
// so match the light sent straight back with the water's own phase, g = 0.24.
// For Henyey-Greenstein that is the ratio of (1-g)/(1+g)^2, or 0.0887.
// Spread the resulting optical depth over the column, per centimetre. Path
// turns the engine's straight view through that column into the refracted one.
struct FBubbleClouds
{
    #include "ValueNoise.hlsl"
};
float2 air=max(0,Texture2DSampleLevel(Air,AirSampler,Coord,0).rg);
// Foam.hlsl draws the share that breaks the surface.
float load=(air.x+air.y)*(1-.03125/clamp(Cell.x,.03125,.0625));
// A smooth wave squeezes the flow as it steepens, which the source cannot tell
// from turbulence. Keep that face clear. The broken water behind it stays pale.
load*=1-smoothstep(.03,.2,Slope2);
uint width,height;
Air.GetDimensions(width,height);
float2 p=Coord*float2(width,height)*Pitch;
float footprint=max(length(ddx(p)),length(ddy(p)));
[branch] if (load<.002) return S;
const float depthPerLayer=2*.9069*.0887;
// Turbulence gathers bubbles into clouds about 27 and 8 cm across. Carry them
// with the current in two overlapping phases, like the foam above them.
FBubbleClouds clouds;
float2 drift=Cell.yz*rsqrt(1+.42*dot(Cell.yz,Cell.yz));
float cloud=0,power=0;
[unroll] for (int i=0;i<2;++i)
{
    const float rate=.47;
    float t=frac(Clock*rate+.5*i);
    float2 q=p-drift*((t-.5)/rate)+i*3.37;
    float broad=clouds.Noise(q*3.7);
    float2 r=mul(float2x2(.8,.6,-.6,.8),q)+.12*broad;
    float w=1-abs(2*t-1);
    cloud+=(.55*broad+.45*clouds.Noise(r*13.1)-.5)*w;
    power+=w*w;
}
// A log-normal spread keeps thin water between dense clouds. Blending two
// phases evens out the noise, so divide by its spread. Otherwise every cloud
// pulses once a second. The factor restores the mean over a uniform patch.
// Far away the clouds are smaller than a pixel, so use the mean.
load*=lerp(.856*exp(3.68*cloud*rsqrt(power)),1,smoothstep(.038,.12,footprint));
return S+max(0,Gain)*Path*depthPerLayer*load/(100*max(.02,Cell.x));
