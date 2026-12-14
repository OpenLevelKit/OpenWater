#pragma once
#include "OpenWaterGrid.h"

namespace OpenWater
{
struct TracePoint { double x=0, y=0, z=0; };

// Clip in double precision before uploading to the GPU. XY in the clipped
// segment are vertex indices. Z remains in local metres.
struct SurfacePath
{
    TracePoint a,b;
    double first=0, last=-1;
    bool IntersectsGrid() const { return last>=first; }
    double Fraction(double t) const { return std::lerp(first,last,t); }
};

inline SurfacePath ClipSurfacePath(const Grid& g,TracePoint a,TracePoint b)
{
    if (g.width<2 || g.height<2 || !(g.dx>0) || !std::isfinite(g.dx) ||
        !std::isfinite(a.x+a.y+a.z+b.x+b.y+b.z) ||
        (a.x==b.x && a.y==b.y && a.z==b.z)) return {};
    double first=0,last=1;
    const auto clip=[&](double& p,double& q,int extent)
    {
        p=p/g.dx+extent*.5;
        q=q/g.dx+extent*.5;
        if (q==p) return p>=0 && p<=extent;
        const double u=-p/(q-p), v=(extent-p)/(q-p);
        first=std::max(first,std::min(u,v));
        last=std::min(last,std::max(u,v));
        return last>=first;
    };
    if (!clip(a.x,b.x,g.width-1) || !clip(a.y,b.y,g.height-1)) return {};
    const auto at=[&](double t)
    {
        return TracePoint{std::clamp(std::lerp(a.x,b.x,t),0.,g.width-1.),
            std::clamp(std::lerp(a.y,b.y,t),0.,g.height-1.),std::lerp(a.z,b.z,t)};
    };
    return {at(first),at(last),first,last};
}

struct SurfaceHit
{
    double fraction=-1; // along the original, uncut segment
    double height=0, slopeX=0, slopeY=0;
    double depth=0, vx=0, vy=0;
};

// Walk only the quads crossed in XY, in segment order. Each has two
// linear surfaces split along the same B-C diagonal as the water mesh.
// Test both faces before returning. A steep crest can be crossed twice.
inline SurfaceHit TraceSurface(const Grid& g,const SurfacePath& path)
{
    const auto inside=[&](TracePoint p)
    {
        return p.x>=0 && p.x<=g.width-1 && p.y>=0 && p.y<=g.height-1 && std::isfinite(p.z);
    };
    if (!path.IntersectsGrid() || !inside(path.a) || !inside(path.b) ||
        g.width<2 || g.height<2 || !(g.dx>0) || g.cells.size()!=size_t(g.width)*g.height) return {};
    const TracePoint p=path.a, d{path.b.x-p.x,path.b.y-p.y,path.b.z-p.z};
    int x=std::min(int(p.x),g.width-2), y=std::min(int(p.y),g.height-2);
    const int sx=d.x>0 ? 1 : -1, sy=d.y>0 ? 1 : -1;
    double enter=0;
    constexpr double eps=1.e-10;
    const auto elevation=[](Cell c) { return double(c.bed)+c.h; };
    const auto speed=[](Cell c,double q) { return c.h>Dry ? q/c.h : 0.; };
    while (x>=0 && x<g.width-1 && y>=0 && y<g.height-1)
    {
        const double tx=d.x ? (x+(sx>0)-p.x)/d.x : 2;
        const double ty=d.y ? (y+(sy>0)-p.y)/d.y : 2;
        const double leave=std::min({tx,ty,1.});
        const int i=y*g.width+x;
        const Cell b=g.cells[i+1], c=g.cells[i+g.width];
        SurfaceHit hit;
        double best=2;
        for (int face=0;face<2;++face)
        {
            // Work from corner A or D, along the two legs of the triangle.
            const Cell origin=g.cells[face ? i+g.width+1 : i];
            const Cell alongX=face ? c : b, alongY=face ? b : c;
            const double sign=face ? -1. : 1.;
            const double z=elevation(origin);
            const double gx=sign*(elevation(alongX)-z), gy=sign*(elevation(alongY)-z);
            const double ox=p.x-(x+face), oy=p.y-(y+face);
            const double separation=p.z-z-gx*ox-gy*oy;
            const double rate=d.z-gx*d.x-gy*d.y;
            // Coplanar segments have no unique crossing. A segment that
            // only touches the footprint at one point is still testable.
            const bool point=path.first==path.last;
            if (point ? std::abs(separation)>eps : std::abs(rate)<1.e-14) continue;
            const double t=point ? 0 : -separation/rate;
            if (t<enter-eps || t>leave+eps || t>=best) continue;
            const double u=sign*(ox+d.x*t), v=sign*(oy+d.y*t), w=1-u-v;
            if (std::min({u,v,w}) < -eps) continue;
            const double depth=w*origin.h+u*alongX.h+v*alongY.h;
            if (depth<=SurfaceDepth) continue;
            best=t;
            hit={path.Fraction(std::clamp(t,0.,1.)),z+sign*(gx*u+gy*v),gx/g.dx,gy/g.dx,depth,
                w*speed(origin,origin.qx)+u*speed(alongX,alongX.qx)+v*speed(alongY,alongY.qx),
                w*speed(origin,origin.qy)+u*speed(alongX,alongX.qy)+v*speed(alongY,alongY.qy)};
        }
        if (hit.fraction>=0) return hit;
        if (leave>=1) break;
        if (tx<=ty) x+=sx;
        if (ty<=tx) y+=sy;
        enter=leave;
    }
    return {};
}
}
