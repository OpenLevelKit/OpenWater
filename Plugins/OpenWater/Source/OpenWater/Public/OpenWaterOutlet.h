#pragma once
#include "OpenWaterGrid.h"

namespace OpenWater
{
// One open, one-way drain. Positions are normalized independently on each
// grid. The inlet elevation is local to the source. The exit is vertical.
struct Outlet
{
    float u=.5f, v=.5f, exitU=.5f, exitV=.5f;
    float sill=0, diameter=.04f, coefficient=.61f;
};

namespace Drain
{
// The opening and its receiving patch fit in a single GPU workgroup.
// Normalize the two circular footprints separately, including clipped edges.
struct Mouth
{
    static constexpr int Span=16;
    int left=0, top=0, centre=0;
    float x=0,y=0,invRadius2=0,scale=0;

    template<class Visit>
    void Each(const Grid& g,Visit visit) const
    {
        for (int j=std::max(0,top);j<std::min(top+Span,g.height);++j)
        for (int i=std::max(0,left);i<std::min(left+Span,g.width);++i)
        {
            const float a=(i+.5f)-x, b=(j+.5f)-y;
            const float w=1-(a*a+b*b)*invRadius2;
            if (w>0) visit(i+j*g.width,w*w);
        }
    }

    void Set(const Grid& g,float u,float v,float diameter)
    {
        x=u*g.width;
        y=v*g.height;
        left=int(x+.5f)-Span/2;
        top=int(y+.5f)-Span/2;
        centre=std::min(g.width-1,int(x))+std::min(g.height-1,int(y))*g.width;
        const float radius=std::max(1.f,.5f*diameter/g.dx);
        invRadius2=1/(radius*radius);
        float sum=0;
        Each(g,[&](int,float weight){ sum+=weight; });
        scale=1/sum;
    }
};

struct Batch
{
    Mouth from,to;
    float sill=0, ratio=1;

    bool Prepare(const Grid& a,const Grid& b,Outlet p,float seconds,bool allowClosed=false)
    {
        if (&a==&b || a.cells.empty() || b.cells.empty() ||
            !(p.u>=0 && p.u<=1 && p.v>=0 && p.v<=1 &&
              p.exitU>=0 && p.exitU<=1 && p.exitV>=0 && p.exitV<=1 &&
              std::abs(p.sill)<=10000 && p.diameter>0 &&
              p.diameter<=Mouth::Span*std::min(a.dx,b.dx) &&
              (p.coefficient>0 || (allowClosed && p.coefficient==0)) &&
              p.coefficient<=1 && seconds>0 && seconds<=1)) return false;
        from.Set(a,p.u,p.v,p.diameter);
        to.Set(b,p.exitU,p.exitV,p.diameter);
        sill=p.sill;
        const float aperture=.7853981633974483f*p.diameter*p.diameter;
        from.scale*=.5f*seconds*p.coefficient*aperture*std::sqrt(2*Gravity)/(a.dx*a.dx);
        ratio=(a.dx*a.dx)/(b.dx*b.dx);
        return true;
    }
};

// Round down so the unrepresented part remains liquid in the receiver.
// A vertical discharge adds depth without injecting horizontal momentum.
inline float Deposit(Cell& c,float depth)
{
    const float h=c.h;
    c.h=h+depth;
    if (c.h-h>depth) c.h=std::nextafter(c.h,h);
    return c.h-h;
}
}

// Apply just the drain over the given interval. The host steps the two grids
// separately. Neither a dry opening nor an empty source creates a flow.
inline bool DrainInto(Grid& a,Grid& b,Outlet p,float seconds)
{
    Drain::Batch batch;
    if (!batch.Prepare(a,b,p,seconds)) return false;
    double depth=0;
    batch.from.Each(a,[&](int i,float w)
    {
        Cell& c=a.cells[i];
        // Integrate dH/dt = -k sqrt(H) exactly for this column. Subtract
        // elevations before adding depth so a high local datum keeps small heads.
        const float floor=std::max(0.f,batch.sill-c.bed);
        const float head=c.h-floor;
        if (head<=0) return;
        const float root=std::sqrt(head), d=w*batch.from.scale;
        const float next=d>=root ? floor : std::max(floor,c.h-d*(2*root-d));
        const float keep=next>Dry ? next/c.h : 0;
        c.qx*=keep;
        c.qy*=keep;
        depth+=c.h-next;
        c.h=next;
    });
    if (depth==0) return true;
    const double volume=depth*a.dx*a.dx;
    a.removed+=volume;
    b.added+=volume;
    // Quantize the outer cells first. Give their combined remainder to the
    // centre so we carry at most one cell's rounding error into the next call.
    const double incoming=volume/(double(b.dx)*b.dx);
    double remaining=incoming+b.outletReserve;
    batch.to.Each(b,[&](int i,float w)
    {
        if (i!=batch.to.centre)
            remaining-=Drain::Deposit(b.cells[i],float(incoming)*batch.to.scale*w);
    });
    const float centre=float(std::max(0.,remaining));
    b.outletReserve=centre-Drain::Deposit(b.cells[batch.to.centre],centre);
    return true;
}
}
