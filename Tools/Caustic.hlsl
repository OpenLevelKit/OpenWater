// Approximate light concentration from a warped surface. Fade on deep
// columns and distant pixels. This is an artistic transmission modulation.
uint width,height;
Field.GetDimensions(width,height);
float2 p=Coord*float2(width,height)*Pitch;
float footprint=max(length(ddx(p)),length(ddy(p)));
float2 q=p*7.4+Clock*float2(-.43,.31);
q+=.8*sin(q.yx*1.3+Clock*.91)+.32*cos(q*2.5-Clock*.75);
float a=sin(q.x+cos(q.y*1.57+Clock))+.57*cos(1.37*q.y+Clock*.41);
float b=sin(q.y+cos(q.x*1.26-Clock))+.62*sin(1.8*q.x-Clock*.7);
float light=exp2(-54*min(a*a,b*b));
float strength=smoothstep(.03,.25,S.x)*(1-smoothstep(.65,1.6,S.x))*(1-smoothstep(.02,.12,footprint));
return Base * (1+strength*(light-.24)*.64);
