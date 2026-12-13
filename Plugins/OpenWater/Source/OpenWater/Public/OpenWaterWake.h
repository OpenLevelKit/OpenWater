#pragma once
#include "OpenWaterTypes.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace OpenWater
{
// A straight track for a moving pressure distribution. Endpoints use
// normalized domain coordinates. Length and beam are full dimensions.
struct WakeSource
{
    float u0, v0, u1, v1, seconds, length, beam, head;
};

struct Wake
{
    WakeSource source{};
    double start=0;
    float x=0, y=0, tx=0, ty=0, speed=0, signal=0;
    float ramp=0;

    double End() const { return start+source.seconds; }
    bool Pending(double now) const { return source.head>0 && now<End(); }
    float Progress(double now) const
    {
        return source.seconds>0 ? float(std::clamp((now-start)/source.seconds,0.,1.)) : 0;
    }

    bool Begin(WakeSource next,double now,int columns,int rows,float dx)
    {
        if (Pending(now) || columns<=0 || rows<=0 || !(dx>0) ||
            !(next.u0>=0 && next.u0<=1 && next.v0>=0 && next.v0<=1 &&
              next.u1>=0 && next.u1<=1 && next.v1>=0 && next.v1<=1 &&
              next.seconds>=.05f && next.seconds<=3600 && next.beam>=4*dx &&
              next.length>=next.beam && next.length<=std::max(columns,rows)*dx &&
              next.head>0 && next.head<=std::min(2.f,.5f*next.beam))) return false;
        const float ax=(next.u1-next.u0)*columns*dx,ay=(next.v1-next.v0)*rows*dx;
        const float distance=std::hypot(ax,ay);
        const float velocity=distance/next.seconds;
        if (!(distance>=dx && velocity<=20)) return false;
        source=next;
        start=now;
        x=next.u0*columns*dx;
        y=next.v0*rows*dx;
        tx=ax/distance;
        ty=ay/distance;
        speed=velocity;
        ramp=std::min(.25f*source.seconds,.5f*source.length/velocity);
        // Limit travel per step and resolve the fade even on a dry bed.
        signal=std::max({speed,std::sqrt(Gravity*source.head),32*.42f*dx/source.seconds});
        return true;
    }

    void Apply(std::vector<Cell>& cells,int width,int height,float dx,double now,float dt) const
    {
        const double a=std::max(0.,now-start), b=std::min(double(source.seconds),now-start+dt);
        if (b<=a) return;
        const float age=float(.5*(a+b)),distance=age*speed;
        const float strength=std::min(1.f,std::min(age,source.seconds-age)/ramp);
        const float impulse=6*Gravity*source.head*float(b-a)*strength*strength*(3-2*strength);
        const float cx=x+distance*tx,cy=y+distance*ty;
        const float r=.5f*source.length;
        const float ia=4/(source.length*source.length),ib=4/(source.beam*source.beam);
        // Differentiate the compact pressure head H (1-rho^2)^3 analytically.
        // Only horizontal momentum changes. Near a wall the support is clipped.
        for (int j=std::max(0,int((cy-r)/dx));j<height && j*dx<cy+r;++j)
        for (int i=std::max(0,int((cx-r)/dx));i<width && i*dx<cx+r;++i)
        {
            Cell& cell=cells[j*width+i];
            if (cell.h<=Dry) continue;
            const float px=(i+.5f)*dx-cx,py=(j+.5f)*dx-cy;
            const float along=tx*px+ty*py,across=tx*py-ty*px;
            const float weight=1-along*along*ia-across*across*ib;
            if (weight<=0) continue;
            const float force=cell.h*impulse*weight*weight;
            cell.qx+=force*(tx*along*ia-ty*across*ib);
            cell.qy+=force*(ty*along*ia+tx*across*ib);
        }
    }
};
}
