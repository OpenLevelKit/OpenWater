// Follow a slice of the lip in material time. Give each slice a small
// launch velocity variation in the horizontal plane. Gravity and the
// actual release and impact times stay identical on all slices.
float t=Coord.y*Dims.y;
float born=Age-t;
float x=Coord.x*max(.25,Dims.x);
float speed=max(.05,Dims.w);
float slow=sin(6.8*x+.56*born+.72*sin(5.3*x+born*2.34));
float billow=sin(13.3*x+6.55*born+1.32*slow);
float chop=sin(26.4*x-16.5*born+.82*billow);
float vary=.084*slow+.042*billow+.016*chop;
float advance=min(speed*t,.94*Dims.x)*.95*vary;
float spread=(Coord.x-.5)*.095+.017*sin(7.8*x+2.53*born)+.009*sin(14.4*x-8.25*born+.62*slow);
float sideways=min(.85*Dims.x,speed*t)*.95*spread;
float2 basis=normalize(float2(speed,9.81*t));
// Small variations in lip height taper away before contact.
float lip=min(.045,min(Dims.z*.22,Dims.y*Dims.y*.2))*(1-Coord.y);
float crest=lip*(.63*slow+.8*billow+.55*chop+.29*sin(47.3*x+17*born+chop));
float2 delta=basis*advance+float2(-basis.y,basis.x)*crest;
return 100*float3(sideways,delta);
