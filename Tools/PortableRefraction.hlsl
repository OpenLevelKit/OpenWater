// A fixed screen offset would let a distant ripple draw in a rock
// several metres away. Keep the near response and taper with clip W.
float reach=Parameters.ScreenPosition.w/200.; // Clip W in cm for a perspective view.
float slopeFade=rsqrt(1+100*dot(N.xy,N.xy)+reach*reach);
return 1+saturate(Amount)*smoothstep(.016,.28,Depth)*slopeFade*(1920*View.ViewResolutionFraction/max(Size.x,1));
