#pragma once

#include "OpenWaterTypes.h"
#include <cmath>

namespace OpenWater
{
// Components in the upright domain frame. The origin is the grid centre.
// SI units throughout (m/s^2, rad/s, rad/s^2). Positive yaw turns X toward Y.
struct ContainerMotion
{
    float ax=0, ay=0, yawRate=0, yawAcceleration=0;

    bool Active() const
    {
        return ax!=0 || ay!=0 || yawRate!=0 || yawAcceleration!=0;
    }

    // Difference of the inertial potential (a.r - |w x r|^2/2)/g
    // across a face in the positive direction, in equivalent metres.
    float Rise(float acceleration,int face,int count,float pitch) const
    {
        const float r=(face-.5f*count)*pitch;
        return (acceleration-yawRate*yawRate*r)*(pitch/Gravity);
    }

    void Turn(Cell& c,float x,float y,float dt) const
    {
        // Implicit midpoint for Coriolis and Euler acceleration. A pure
        // Coriolis turn preserves speed even during a long step.
        const float z=yawRate*dt;
        const float push=c.h*yawAcceleration*dt;
        const float u=c.qx+z*c.qy+push*y;
        const float v=c.qy-z*c.qx-push*x;
        const float k=1.f/(1.f+z*z);
        c.qx=(u+z*v)*k;
        c.qy=(v-z*u)*k;
    }

    // Keep a cell-scale forcing time even before a dry/quiet patch develops
    // a measurable flow. Gravity-wave and current signals remain in force.
    float Signal(int width,int height,float pitch) const
    {
        const float radius=.5f*pitch*std::hypot(float(width),float(height));
        const float acceleration=std::hypot(ax,ay)+radius*(yawRate*yawRate+std::abs(yawAcceleration));
        return std::sqrt(acceleration*pitch);
    }
};
}
