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

    // A uniform sheet stays clear until the current swirls, converges
    // or runs into decreasing depth on the way up the beach.
    float Emission(const Grid& g,int i,int x,Velocity v) const
    {
        const float speed2=v.x*v.x+v.y*v.y;
        if (speed2<=.16f*.16f) return 0;
        const auto& cells=g.cells;
        const float depth=cells[i].h;
        const int left=x>0 ? i-1:i, right=x+1<g.width ? i+1:i;
        const int bottom=i>=g.width ? i-g.width:i, top=i+g.width<int(cells.size()) ? i+g.width:i;
        const auto l=flow[left], r=flow[right], b=flow[bottom], t=flow[top];
        const float halfInvDx=.5f/g.dx;
        const float compression=(l.x-r.x+b.y-t.y)*halfInvDx;
        const float rotation=std::abs((r.y-l.y)-(t.x-b.x))*halfInvDx;
        const float churn=std::max(compression,0.f)+.18f*rotation;
        // Rate at which the current meets shallower water in m/s.
        const float rise=depth<.28f ?
            ((cells[left].h-cells[right].h)*v.x+(cells[bottom].h-cells[top].h)*v.y)*halfInvDx : 0;
        if (churn<=.18f && rise<=.01f) return 0;
        const float speed=std::sqrt(speed2);
        const float froude=speed/std::sqrt(Gravity*std::max(.006f,depth));
        const float crest=Smooth(.18f,2.2f,churn)*(.22f+.78f*Smooth(.25f,1.15f,froude));
        const float front=Smooth(1.1f,4.5f,compression)*Smooth(.38f,1.3f,froude);
        const float shore=rise>.01f ?
            Smooth(.01f,.09f,rise)*Smooth(.3f,1.15f,froude)*(1-Smooth(.06f,.28f,depth)) : 0;
        return (3.7f*shore+4.5f*crest+8*front)*Smooth(.16f,.9f,speed);
    }

    // Bubbles separate behind the hull at a fraction of the local
    // wave speed. Intersect the footprint with the completed time step
    // so even an occasional long frame leaves a continuous trail.
    static float WakeDose(const Wake& w,float age,float dt,float x,float y,float h,
                          Velocity& drift,float& spread)
    {
        const float along=(x-w.x)*w.tx+(y-w.y)*w.ty;
        const float offset=(y-w.y)*w.tx-(x-w.x)*w.ty;
        const float radius=.5f*w.source.beam, half=.5f*w.source.length;
        const float since=age-.5f*dt-along/w.speed;
        if (since< -1.4f*half/w.speed-dt || since>2+dt) return 0;
        const float side=std::min(.4f*w.speed,.55f*std::sqrt(Gravity*h));
        const float width=1.8f*radius+side*std::clamp(since,0.f,2.f);
        if (std::abs(offset)>width) return 0;
        const float u=drift.x*w.tx+drift.y*w.ty;
        const float v=drift.y*w.tx-drift.x*w.ty;
        const float wave=Smooth(.28f,.82f,(w.speed-u)/std::sqrt(Gravity*w.source.length));
        const float drive=wave*std::min(1.f,2*w.source.head/radius);
        const float b=std::abs(offset)/radius;
        const float driftRate=side*drive*Smooth(-.18f,.06f,since)*(1-Smooth(.15f,2,since))*
            (1-Smooth(.67f*width,width,std::abs(offset)));
        const float edge=std::clamp((b-.32f)/.58f,0.f,1.f);
        const float lateral=std::copysign(driftRate*edge*edge*(3-2*edge),offset);
        drift.x-=w.ty*lateral;
        drift.y+=w.tx*lateral;
        spread=.34f*driftRate*6*edge*(1-edge)/(.58f*radius);

        const float begin=std::max({0.f,age-dt,(along-1.4f*half)/w.speed});
        const float end=std::min({w.source.seconds,age,(along+1.4f*half)/w.speed});
        if (b>1.8f || begin>=end) return 0;
        const float mid=.5f*(begin+end);
        const float a=(along-w.speed*mid)/half;
        const float strength=Smooth(0,w.ramp,std::min(mid,w.source.seconds-mid));
        const float motion=Smooth(.012f,.11f,std::abs(v));
        const float beam=b+.56f*Smooth(.24f,1.27f,a);
        const float shoulder=Smooth(.31f,.83f,beam)*(1-Smooth(.91f,1.65f,beam))*(1-Smooth(.32f,1.35f,std::abs(a)));
        const float stern=(1-Smooth(.08f,.64f,b))*(1-Smooth(.08f,.52f,std::abs(a+.87f)));
        const float source=shoulder*(.24f+1.15f*motion)+stern*(.52f+.84f*motion);
        return 4.2f*w.speed/radius*drive*strength*source*(end-begin);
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
        const float age=float(g.time-g.wake.start);
        const bool wake=g.wake.source.head>0 && age>0 && last<g.wake.End()+2.;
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
            auto v=flow[i];
            float dose=dt*Emission(g,i,x,v);
            float spread=0;
            if (wake)
                dose+=WakeDose(g.wake,age,dt,(x+.5f)*g.dx,(y+.5f)*g.dx,cell.h,v,spread);
            const float prior=Sample(g,x-back*v.x,y-back*v.y)*decay;
            const float carried=spread>0 ? prior*std::exp(-dt*spread) : prior;
            if (impact>0)
                dose+=impact*Pour::Overlap(y,pour.y0,pour.y1)*Pour::Overlap(x,pour.x0,pour.x1);
            const float amount=dose>0 ? 1-(1-carried)*std::exp2(-dose) : carried;
            next[i]=amount*Smooth(.001f,.008f,cell.h);
        }
        last=g.time;
        values.swap(next);
    }
};
}
