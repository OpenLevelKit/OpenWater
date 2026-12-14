#pragma once
#include "OpenWaterTypes.h"
#include <algorithm>
#include <cmath>

namespace OpenWater
{
// A finite sheet issued horizontally along local +X. The lip centre is
// normalized to the grid. All other inputs are metres, seconds and m^3/s.
struct PourSource
{
    float u, v, drop, speed, width, flow, seconds;
};

struct PourVolumes
{
    double stored, airborne, landed;
};

struct Pour
{
    PourSource source{};
    double start=0, flight=0;
    // The impact rectangle uses continuous cell-edge coordinates. Partial
    // cells receive their exact share even for a jet narrower than a cell.
    float x0=0, y0=0, x1=0, y1=0;
    float depthRate=0, signal=0;

    static float Overlap(int cell,float lo,float hi)
    {
        return std::max(0.f,std::min(float(cell+1),hi)-std::max(float(cell),lo));
    }

    double FirstImpact() const { return start+flight; }
    double LastImpact() const { return FirstImpact()+source.seconds; }
    bool Pending(double now) const { return source.flow>0 && now<LastImpact(); }

    PourVolumes Volumes(double now) const
    {
        const double duration=source.seconds;
        const double released=std::clamp(now-start,0.,duration)*source.flow;
        const double landed=std::clamp(now-FirstImpact(),0.,duration)*source.flow;
        return {duration*source.flow-released,released-landed,landed};
    }

    bool Begin(PourSource next, double now, int columns, int rows, float dx)
    {
        if (Pending(now) || columns<=0 || rows<=0 || !(dx>0) ||
            !(next.u>=0 && next.u<=1 && next.v>=0 && next.v<=1 &&
              next.drop>=.01f && next.drop<=50 && next.speed>=.05f && next.speed<=10 &&
              next.width>=.005f && next.width<=rows*dx && next.flow>=1.e-6f && next.flow<=10 &&
              next.seconds>=.001f && next.seconds<=3600)) return false;

        const double travel=std::sqrt(2.*next.drop/Gravity);
        const float thickness=next.flow/(next.speed*next.width);
        if (thickness>next.drop) return false;
        const float centerX=next.u*columns+float(next.speed*travel/dx);
        const float centerY=next.v*rows;
        // Regularize only the streamwise footprint of the depth-averaged impact.
        const float halfX=.5f*std::max({2*dx,thickness,.1f*next.drop})/dx;
        const float halfY=.5f*next.width/dx;
        const float left=centerX-halfX, right=centerX+halfX;
        const float bottom=centerY-halfY, top=centerY+halfY;
        if (!(left>=0 && right<=columns && bottom>=0 && top<=rows &&
              right>left && top>bottom)) return false;

        source=next;
        start=now;
        flight=travel;
        x0=left; y0=bottom; x1=right; y1=top;
        depthRate=next.flow/((right-left)*(top-bottom)*dx*dx);
        // Cap the first step in an otherwise dry pool before a wave speed exists.
        signal=std::sqrt(next.speed*next.speed+2*Gravity*next.drop);
        return true;
    }
};
}
