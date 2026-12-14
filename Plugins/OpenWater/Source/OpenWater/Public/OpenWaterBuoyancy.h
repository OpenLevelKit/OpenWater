#pragma once
#include "OpenWaterTypes.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace OpenWater
{
// SI units. Integrate the horizontal cross section pi (r^2 - z^2)
// between the bed and the surface, with z relative to the sphere centre.
// Use the midpoint form to avoid subtracting two almost-full cap volumes.
inline double ImmersedVolume(double radius,double centreAboveBed,double depth)
{
    if (!(radius>0 && depth>Dry) || !std::isfinite(radius) ||
        !std::isfinite(centreAboveBed) || !std::isfinite(depth)) return 0;
    const double lo=std::max(-radius,-centreAboveBed);
    const double hi=std::min(radius,depth-centreAboveBed);
    if (lo>=hi) return 0;
    const double span=hi-lo, mid=std::abs((hi+lo)*.5);
    return std::numbers::pi*span*((radius-mid)*(radius+mid)-span*span/12);
}

struct FloatLoad
{
    double volume=0;    // m^3 of the support inside the water column
    double lift=0;      // newtons along world up
    double drag=0;      // kg/s times (current - point velocity) in m/s
};

inline FloatLoad SphereLoad(double radius,double centreAboveBed,double depth,
    double density,double gravity,double dragRate,double massShare,double seconds)
{
    if (!(density>0 && gravity>=0 && dragRate>=0 && massShare>0 && seconds>0) ||
        !std::isfinite(density+gravity+dragRate+massShare+seconds)) return {};
    const double volume=ImmersedVolume(radius,centreAboveBed,depth);
    const double displacedMass=density*volume;
    // Cap explicit linear drag so one translation step cannot pass the
    // target velocity even if every support is submerged during a hitch.
    return {volume,displacedMass*gravity,std::min(displacedMass*dragRate,massShare/seconds)};
}
}
