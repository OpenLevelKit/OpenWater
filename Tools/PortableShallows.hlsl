// Bed optics in WaterLab. The forward fallback cannot distort the scene
// color behind water. Instead offset the grain where the bed is wet.
// Return detail UV offsets, light gain and the submerged response.
float2 uv=P.xy/float2(2400,1800)+.5;
float4 cell=Texture2DSampleLevel(Field,FieldSampler,saturate(uv),0);
float depth=Stone ? cell.r+cell.a-P.z*.01 : cell.r;
bool inside=all(abs(uv-.5)<.5);
float submerged=Stone ? (inside ? smoothstep(-.04,.065,depth)*smoothstep(0,.015,cell.r) : 0)
                      : smoothstep(.004,.105,depth);
float4 light=float4(0,0,1,submerged);
#if SHADING_PATH_MOBILE
float3 Sun=Solar.xyz;
float Clock=Solar.a;
float2 metres=.01*P.xy;
float footprint=max(length(ddx(metres)),length(ddy(metres)));
float filter=(1-smoothstep(.024,.11,footprint))*(1-smoothstep(1.32,2.36,depth));
[branch] if(Clock>=0 && depth>.012 && filter>.002 && inside && cell.r>.003)
{
    // Small-angle Snell approximation. For a slope g and depth d the
    // ray shifts by (1 - 1/1.333)*d*g. Its local area change depends on
    // the three independent entries of the height Hessian.
    float3 ray=refract(Sun,float3(0,0,1),1/1.333);
    float2 p=metres-depth*ray.xy/max(.1,-ray.z);
    float loopPhase=Clock*(6.2831853/32.);
    float2 wind=mul(float2x2(.73,.683,-.683,.73),p);
    float2 lift=sin(wind.yx*float2(3.63,3.13)+loopPhase*float2(7,-11));
    float2 shortWaves=sin(p*float2(9.32,7.72)+lift*.97+loopPhase*float2(-13,17));
    p+=.148*lift+.061*shortWaves.yx;
    float2 slope=0;
    float3 curvature=0;
    [unroll] for(int i=0;i<6;++i)
    {
        float heading=.42+1.963495*i+.12*sin(3.57*i);
        float2 axis=float2(cos(heading),sin(heading));
        float k=15.4*exp2(i*.245);
        float rate=round(sqrt(9.81*k)*(32/6.2831853));
        float phase=dot(axis,p)*k+7.19*i-loopPhase*rate;
        float s,c;
        sincos(phase,s,c);
        float energy=(2.69/k)*(1-smoothstep(.58,2.8,footprint*k));
        slope+=axis*(energy*c);
        curvature-=axis.xxy*axis.xyy*(energy*s*k);
    }
    float reach=.25*min(1.24,depth);
    float3 h=reach*curvature;
    float area=(1+h.x)*(1+h.z)-h.y*h.y;
    float gain=rsqrt(area*area+.034);
    float weight=filter*smoothstep(.012,.18,depth);
    light.xy=weight*.55*reach*slope/1.54;
    light.z+=(-Sun.z)*weight*.49*(gain-1.38);
}
#endif
return light;
