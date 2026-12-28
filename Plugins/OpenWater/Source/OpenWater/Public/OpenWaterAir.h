#pragma once
#include "OpenWaterTypes.h"
#include <algorithm>
#include <cmath>

namespace OpenWater
{
// Entrained air for a depth-averaged surface, adapted from Wretborn, Flynn and
// Stomakhin, Guided Bubbles and Wet Foam for Realistic Whitewater Simulation,
// ACM TOG 41(4) 117, 2022, doi 10.1145/3528223.3530059. See Docs/Foam.md for
// the changes needed on a height field. SI units. Presentation only.
// OpenWater.usf repeats the resulting numbers.
namespace Air
{
inline constexpr float Density=1000, Viscosity=.001f, Tension=.072f, Pi=3.14159265f;
// Bubble radii follow r^-3 between these limits, their equation 34.
inline constexpr float MinRadius=.0005f, SplitRadius=.002f, MaxRadius=.005f;
// Size of the unresolved eddies. Fixed in metres so that refining the grid
// or changing the frame rate leaves the entrainment threshold alone.
inline constexpr float Eddy=.125f;
inline constexpr float Onset=1, Full=100, MaxFraction=.3f;
inline constexpr float Lifespan=1.75f; // seconds, middle of their 1.5 to 2
// Many bubbles burst or merge as they arrive. A chosen share joins the raft.
inline constexpr float RaftShare=.75f;
// Hulls, pours and run-up were tuned when foam lasted 1.154 s. Scale them to
// keep the same steady coverage.
inline constexpr float SourceScale=1.154f/Lifespan;

// Steady rise where their drag, equation 5, balances buoyancy.
inline float RiseSpeed(float radius)
{
    const float a=6*Viscosity, b=.5f*Density*radius;
    const float c=4.f/3*radius*radius*Density*Gravity;
    return (std::sqrt(a*a+4*b*c)-a)/(2*b);
}

// Volume per unit radius is constant for r^-3, so projected area goes as 1/r.
inline float FineShare()
{
    return std::log(SplitRadius/MinRadius)/std::log(MaxRadius/MinRadius);
}

// Air per square metre that packs one flat layer of these bubbles, in metres.
inline float LayerThickness()
{
    const float sauter=(MaxRadius-MinRadius)/std::log(MaxRadius/MinRadius);
    return Pi/(2*std::sqrt(3.f))*4/3*sauter;
}

// A central difference spans two cells, so a coarse grid averages away the
// eddies that fold air under. Velocity differences grow as the cube root of
// distance in the inertial range (Kolmogorov 1941), so gradients fall as its
// -2/3 power. Restore the rate across one eddy. Grids that resolve it keep
// their own gradients, and so does a sheet too thin to hold the eddy.
// Past half a metre the gradient belongs to the mean flow, not to a cascade.
inline float EddyGain(float dx)
{
    return std::cbrt(std::pow(std::clamp(2*dx/Eddy,1.f,8.f),2.f));
}
inline float EddyGain(float gain,float depth)
{
    return 1+(gain-1)*std::clamp(depth/Eddy,0.f,1.f);
}

// Reynolds stress over surface tension, equation 27. Churn in 1/s sets the
// rms velocity left inside one eddy. The surface crumples at that scale, so
// add 1/Eddy to the mean curvature that the grid can resolve, in 1/m.
inline float Aeration(float churn,float curvature)
{
    const float speed2=Eddy*Eddy*churn*churn/12;
    return 2*(1/Eddy+std::abs(curvature))*Eddy*Eddy*Density*speed2/(Pi*Tension);
}

// Equation 33 as packed layers of bubbles, held in the upper half of an eddy.
inline float TargetLoad(float aeration,float depth)
{
    const float fraction=MaxFraction*std::clamp((aeration-Onset)/(Full-Onset),0.f,1.f);
    return fraction*std::min(depth,.5f*Eddy)/LayerThickness();
}

// Part of the load in the top quarter eddy. It keeps turning over, so those
// bubbles already break the surface. Foam.hlsl draws the same share.
inline float ExposedShare(float depth)
{
    return .25f*Eddy/std::clamp(depth,.25f*Eddy,.5f*Eddy);
}

// Mean distance to the surface. Plunging bubbles stay within a few eddies.
inline float Travel(float depth) { return std::clamp(.5f*depth,.01f,2*Eddy); }
}
}
