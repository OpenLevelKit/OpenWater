#pragma once
#include "OpenWaterGrid.h"

namespace OpenWater
{
// Visual concentration on the CPU surface. This never changes the solver,
// exported water state or volume ledger. Advance once per mesh upload.
class PortableFoam
{
    struct Velocity { float x,y; };
    std::vector<Velocity> flow;
    std::vector<float> values, next;
    double last = 0;

    static float Smooth(float lo, float hi, float x)
    {
        float t=std::clamp((x-lo)/(hi-lo),0.f,1.f);
        return t*t*(3-2*t);
    }

    float Sample(const Grid& g,float x,float y) const
    {
        x=std::clamp(x,0.f,float(g.width-1));
        y=std::clamp(y,0.f,float(g.height-1));
        const int col=int(x), row=int(y);
        const int i=row*g.width+col;
        const int r=col+1<g.width ? 1:0;
        const int b=row+1<g.height ? g.width:0;
        // Fractions and concentrations are bounded in [0,1].
        const auto Mix=[](float a,float b,float t){return a+(b-a)*t;};
        return Mix(Mix(values[i],values[i+r],x-col),Mix(values[i+b],values[i+b+r],x-col),y-row);
    }

    static Velocity Flow(const Cell& c)
    {
        const float inv=c.h>.001f ? 1.f/c.h : 0;
        return {c.qx*inv,c.qy*inv};
    }

    // Each term needs a change in current. Constant-speed sheets of
    // water stay clear until they swirl, converge or hit shallower water.
    float Emission(const Grid& g,int i,int x,Velocity v) const
    {
        const auto& cells=g.cells;
        const float depth=cells[i].h;
        const auto l=flow[x>0 ? i-1:i];
        const auto r=flow[x+1<g.width ? i+1:i];
        const auto b=flow[i>=g.width ? i-g.width:i];
        const auto t=flow[i+g.width<int(cells.size()) ? i+g.width:i];
        const float compression=(l.x-r.x+b.y-t.y)*(.5f/g.dx);
        const float rotation=std::abs((r.y-l.y)-(t.x-b.x))*(.5f/g.dx);
        const float churn=std::max(compression,0.f)+.18f*rotation;
        if (churn<=.18f) return 0;
        const float speed=std::sqrt(v.x*v.x+v.y*v.y);
        const float froude=speed/std::sqrt(Gravity*std::max(.006f,depth));
        const float crest=Smooth(.18f,2.2f,churn)*(.22f+.78f*Smooth(.25f,1.15f,froude));
        const float front=Smooth(1.1f,4.5f,compression)*Smooth(.38f,1.3f,froude);
        return (4.5f*crest+8*front)*Smooth(.16f,.9f,speed);
    }

public:
    float operator[](int i) const { return values[i]; }

    void Reset(const Grid& g)
    {
        values.assign(g.cells.size(),0.f);
        next.resize(values.size());
        flow.resize(values.size());
        last=g.time;
    }

    void Update(const Grid& g)
    {
        if (g.cells.size()!=values.size() || g.time<last) Reset(g);
        if (g.time==last) return;
        const float dt=float(g.time-last);
        const float decay=std::exp2(-1.25f*dt);
        const float back=dt/g.dx;
        const auto& pour=g.pour;
        const double contact=std::min(g.time,pour.LastImpact())-std::max(last,pour.FirstImpact());
        const float impact=contact>0 ? float(contact)*5*pour.signal*std::min(1.f,pour.depthRate) : 0;
        // Share each velocity among the five overlapping stencils.
        for (int i=0;i<int(flow.size());++i) flow[i]=Flow(g.cells[i]);
        for (int y=0;y<g.height;++y)
        for (int x=0;x<g.width;++x)
        {
            const int i=y*g.width+x;
            const auto& cell=g.cells[i];
            if (cell.h<=.001f) { next[i]=0; continue; }
            const auto v=flow[i];
            const float prior=Sample(g,x-back*v.x,y-back*v.y)*decay;
            float dose=dt*Emission(g,i,x,v);
            if (impact>0)
                dose+=impact*Pour::Overlap(y,pour.y0,pour.y1)*Pour::Overlap(x,pour.x0,pour.x1);
            const float amount=dose>0 ? 1-(1-prior)*std::exp2(-dose) : prior;
            next[i]=amount*Smooth(.001f,.008f,cell.h);
        }
        last=g.time;
        values.swap(next);
    }
};
}
