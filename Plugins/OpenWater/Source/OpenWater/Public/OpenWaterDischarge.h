#pragma once
#include "OpenWaterGrid.h"

namespace OpenWater
{
namespace Discharge
{
// Signed area between the origin and (x,y) inside the unit disk.
// Integrate min(y,sqrt(1-t*t)) in the first quadrant and reflect.
inline double Primitive(double x,double y)
{
    const double a=std::min(1.,std::abs(x)), b=std::min(1.,std::abs(y));
    const double flat=std::sqrt(1-b*b);
    double area=a*b;
    if (a>flat)
        area=.5*(b*flat+a*std::sqrt(1-a*a)+std::asin(a)-std::acos(b));
    return std::copysign(area,x*y);
}

struct Disk
{
    double x,y,r; // cell-edge coordinates
    double Coverage(int i,int j) const
    {
        const double dx=std::abs(i+.5-x),dy=std::abs(j+.5-y);
        const double a=std::max(0.,dx-.5),b=std::max(0.,dy-.5);
        if (a*a+b*b>=r*r) return 0;
        if ((dx+.5)*(dx+.5)+(dy+.5)*(dy+.5)<=r*r) return 1;
        const double l=(dx-.5)/r,h=(dx+.5)/r,d=(dy-.5)/r,t=(dy+.5)/r;
        return std::clamp(r*r*(Primitive(h,t)-Primitive(l,t)-Primitive(h,d)+Primitive(l,d)),0.,1.);
    }
};
}

// Overwrite intersecting cells with a signed *total* discharge in m^3/s.
// Clip to the domain before normalization. The per-cell limit is shared
// with depth brushes. Reject the entire edit before writing any rates.
inline bool PaintDischarge(Grid& g,float u,float v,float radiusMetres,double cubicMetresPerSecond)
{
    if (g.cells.empty() || g.rates.size()!=g.cells.size() || !(g.dx>0) ||
        !(u>=0 && u<=1 && v>=0 && v<=1 && radiusMetres>0) ||
        !std::isfinite(radiusMetres) || !std::isfinite(cubicMetresPerSecond)) return false;
    const Discharge::Disk disk{double(u)*g.width,double(v)*g.height,double(radiusMetres)/g.dx};
    const int l=int(std::max(0.,disk.x-disk.r)),r=int(std::ceil(std::min(double(g.width),disk.x+disk.r)));
    const int b=int(std::max(0.,disk.y-disk.r)),t=int(std::ceil(std::min(double(g.height),disk.y+disk.r)));
    double area=0,peak=0;
    for (int j=b;j<t;++j)
    for (int i=l;i<r;++i)
    {
        const double w=disk.Coverage(i,j);
        area+=w;
        peak=std::max(peak,w);
    }
    if (!(area>0)) return false;
    const double rate=cubicMetresPerSecond/(area*g.dx*g.dx);
    if (!(std::abs(rate)*peak<=2.)) return false;
    for (int j=b;j<t;++j)
    for (int i=l;i<r;++i)
    {
        const double w=disk.Coverage(i,j);
        if (w>0) g.rates[j*g.width+i]=float(w*rate);
    }
    return true;
}
}
