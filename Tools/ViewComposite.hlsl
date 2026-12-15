// A clipped downward view can show unshaded sand through the blend.
// Finish blending half a filter width early for rays that reach the bed.
// Keep a centered transition for a short path, the horizon or open sky.
float bedWeight=exitSurface ? 0 : smoothstep(0,.12,path)*saturate(-dir.z*12)
    *saturate((extent-distanceToScene)/.35);
float coverage=smoothstep(-aa,aa*(1-1.5*bedWeight),below);
float3 color=transmittance*source+ambient*(1-transmittance);
return lerp(Scene.rgb,color,coverage);
