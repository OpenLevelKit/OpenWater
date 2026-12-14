#pragma once

#include <algorithm>
#include <cmath>

// Shared drive and tank dimensions for the cinematic rig and portable spill test.
namespace WaterLab::Slide
{
constexpr int Width=100, Height=Width*3/4;
constexpr float Pitch=.01f, Fill=.172f, Rim=.19f;
constexpr double Travel=.68, Interval=5.;
constexpr double HalfX=37.5, HalfY=25, Radius=12.5;

// Fixed pair of basins. Place both ends of the downpipe under the same
// point on the grating. The drain stands above the enamel floor.
namespace Pipe
{
constexpr double LiftCm=76, X=-27, Y=6;
constexpr float StartLevel=-.092f, Sill=-.115f, Diameter=.10f;
constexpr float OpenAfter=3.f, TurnSeconds=1.2f;
constexpr double U=.5+X/Width, V=.5+Y/Height;
}

// Rounded rectangle in centimetres at the centres of 1 cm cells.
inline double Distance(int X,int Y,int W=Width,int H=Height)
{
    return std::hypot(std::max(0.,std::abs(X+.5-.5*W)-HalfX),
                      std::max(0.,std::abs(Y+.5-.5*H)-HalfY));
}

// Each stroke starts and ends at rest, with zero acceleration at both
// ends. A full cycle gives the water time to slosh after the carriage stops.
struct FStroke
{
    double Position;
    float Acceleration;
    explicit FStroke(double Seconds,double Duration=1.8)
    {
        const double Phase=std::fmod(Seconds,2*Interval);
        const double Sign=Phase<Interval ? 1. : -1.;
        const double T=std::clamp((std::fmod(Phase,Interval)-1.)/Duration,0.,1.);
        Position=Sign*Travel*(T*T*T*(10+T*(6*T-15))-.5);
        Acceleration=float(Sign*Travel*60*T*(1-T)*(1-2*T)/(Duration*Duration));
    }
};
}
