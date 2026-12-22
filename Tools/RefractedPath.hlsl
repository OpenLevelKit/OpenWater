// Single Layer Water measures its path to the bed along the unbent view ray.
// At a low camera that is several times longer than the refracted ray in real
// water. Scale both coefficients by real / measured path. For a level bed the
// depth cancels, leaving only the angle. Light from above counts once in each.
if (Enabled<.5 || ToEye.z<=0) return 1;
const float c=max(ToEye.z,.02);
// The engine subtracts scene depths, which run along the camera axis.
const float axis=max(.2,dot(ToEye,-ResolvedView.ViewForward));
const float refracted=rsqrt(1-(1-c*c)/(1.333*1.333));
return (1+refracted)/(1+axis/c);
