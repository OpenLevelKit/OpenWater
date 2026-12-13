// Displace the ballistic mesh along its local normal. A parcel keeps the
// same launch variation all the way down, independent of playback rate.
float released=Age-Coord.y*Dims.y;
float x=Coord.x*max(Dims.x,.27);
float drift=sin(8.6*x+1.1*released+.4*sin(13*x+released*3.2));
float fold=sin(18*x-3.8*released+.45*drift);
float ridge=sin(39*x+4.8*released+.86*fold);
float scale=min(Dims.x*.18,.23);
float offset=scale*(.65*drift+.39*fold+.2*ridge)*Coord.y;
float sides=sin(11.3*x+1.43*released+.87*fold);
float scatter=scale*(.4*sides+.19*ridge+.82*(Coord.x-.5))*Coord.y*Coord.y;
return 100*float3(scatter,0,offset);
