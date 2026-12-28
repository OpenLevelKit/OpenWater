#pragma once
#include "OpenWaterAir.h"
#include "OpenWaterGrid.h"

namespace OpenWater
{
// Visual bubbles and foam on the CPU surface. Turbulence and impacts load the
// water with bubbles. They drift, rise and pack into foam, which then bursts.
// This never changes the solver, exported water state or volume ledger.
// Advance once per mesh upload.
class PortableFoam
{
    struct Velocity { float x,y; };
    // Foam is a covered fraction. Coarse and fine bubbles are loads in layers
    // of packed bubbles, so a load of one can cover the surface once.
    struct Whitewater { float foam,coarse,fine; };
    std::vector<Velocity> flow;
    std::vector<Whitewater> values, next;
    float riseSpeed[2]={}, fineShare=0, eddyGain=1;
    double last = 0;

    static float Smooth(float lo, float hi, float x)
    {
        float t=std::clamp((x-lo)/(hi-lo),0.f,1.f);
        return t*t*(3-2*t);
    }

    Whitewater Sample(const Grid& g,float x,float y) const
    {
        x=std::clamp(x,0.f,float(g.width-1));
        y=std::clamp(y,0.f,float(g.height-1));
        const int col=int(x), row=int(y);
        const int i=row*g.width+col;
        const int r=col+1<g.width ? 1:0;
        const int b=row+1<g.height ? g.width:0;
        const float u=x-col, v=y-row;
        const auto Mix=[](const Whitewater& a,const Whitewater& b,float t) -> Whitewater
        {
            return {a.foam+(b.foam-a.foam)*t,a.coarse+(b.coarse-a.coarse)*t,a.fine+(b.fine-a.fine)*t};
        };
        return Mix(Mix(values[i],values[i+r],u),Mix(values[i+b],values[i+b+r],u),v);
    }

    static Velocity Flow(const Cell& c)
    {
        const float inv=c.h>.001f ? 1.f/c.h : 0;
        return {c.qx*inv,c.qy*inv};
    }

    struct Source { float target,rate,shore; };

    // A uniform sheet stays clear until the current swirls, converges
    // or runs into decreasing depth on the way up the beach.
    Source Emission(const Grid& g,int i,int x,Velocity v) const
    {
        const float speed2=v.x*v.x+v.y*v.y;
        if (speed2<=.16f*.16f) return {};
        const auto& cells=g.cells;
        const float depth=cells[i].h;
        const int left=x>0 ? i-1:i, right=x+1<g.width ? i+1:i;
        const int bottom=i>=g.width ? i-g.width:i, top=i+g.width<int(cells.size()) ? i+g.width:i;
        const auto l=flow[left], r=flow[right], b=flow[bottom], t=flow[top];
        const float halfInvDx=.5f/g.dx;
        const float compression=(l.x-r.x+b.y-t.y)*halfInvDx;
        const float rotation=std::abs((r.y-l.y)-(t.x-b.x))*halfInvDx;
        const float churn=Air::EddyGain(eddyGain,depth)*(std::max(compression,0.f)+.18f*rotation);
        // Rate at which the current meets shallower water in m/s.
        const float rise=depth<.28f ?
            ((cells[left].h-cells[right].h)*v.x+(cells[bottom].h-cells[top].h)*v.y)*halfInvDx : 0;
        // Skip the curvature of calm cells. Below this churn even a crease
        // of 500 1/m, 10 cm high on a 1 cm grid, stays under the threshold.
        const bool stirred=churn>.1f;
        if (!stirred && rise<=.01f) return {};
        const float speed=std::sqrt(speed2);
        const float gate=Smooth(.16f,.9f,speed);
        Source source{};
        if (stirred)
        {
            // Skip the bed step beside a dry cell.
            float curvature=0;
            if (std::min({cells[left].h,cells[right].h,cells[bottom].h,cells[top].h})>.004f)
            {
                const auto Level=[&cells](int j){return cells[j].h+cells[j].bed;};
                curvature=.5f*(Level(left)+Level(right)+Level(bottom)+Level(top)-4*Level(i))/(g.dx*g.dx);
            }
            source.target=gate*Air::TargetLoad(Air::Aeration(churn,curvature),depth);
            source.rate=churn; // one eddy turnover to fill the residual
        }
        if (rise>.01f)
        {
            const float froude=speed/std::sqrt(Gravity*std::max(.006f,depth));
            source.shore=3.7f*Air::SourceScale*gate*Smooth(.01f,.09f,rise)*Smooth(.3f,1.15f,froude)*(1-Smooth(.06f,.28f,depth));
        }
        return source;
    }

    // An impact in deep water carries some of its bubbles down. The rest
    // stay in the splash. Thin water has no room to hold them.
    static float Plunge(float depth) { return .5f*Smooth(.02f,.3f,depth); }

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
    float operator[](int i) const { return values[i].foam; }
    // Layers of bubbles still under water.
    float Submerged(int i) const { return values[i].coarse+values[i].fine; }
    // Covered fraction to draw, with the bubbles that break the surface.
    float Cover(int i,float depth) const
    {
        const float load=Submerged(i);
        return load>0 ? 1-(1-values[i].foam)*std::exp(-load*Air::ExposedShare(depth)) : values[i].foam;
    }

    void Reset(const Grid& g)
    {
        values.assign(g.cells.size(),{});
        next.resize(values.size());
        flow.resize(values.size());
        riseSpeed[0]=Air::RiseSpeed(.5f*(Air::SplitRadius+Air::MaxRadius));
        riseSpeed[1]=Air::RiseSpeed(.5f*(Air::MinRadius+Air::SplitRadius));
        fineShare=Air::FineShare();
        eddyGain=Air::EddyGain(g.dx);
        last=g.time;
    }

    void Update(const Grid& g)
    {
        if (g.cells.size()!=values.size() || g.time<last) Reset(g);
        if (g.time==last) return;
        const float dt=float(g.time-last);
        const float decay=std::exp(-dt/Air::Lifespan);
        const float back=dt/g.dx;
        const float age=float(g.time-g.wake.start);
        const bool wake=g.wake.source.head>0 && age>0 && last<g.wake.End()+2.;
        const auto& pour=g.pour;
        const double contact=std::min(g.time,pour.LastImpact())-std::max(last,pour.FirstImpact());
        const float impact=contact>0 ? float(contact)*5*Air::SourceScale*pour.signal*std::min(1.f,pour.depthRate) : 0;
        // Share each velocity among the five overlapping stencils.
        for (int i=0;i<int(flow.size());++i) flow[i]=Flow(g.cells[i]);
        for (int y=0;y<g.height;++y)
        for (int x=0;x<g.width;++x)
        {
            const int i=y*g.width+x;
            const auto& cell=g.cells[i];
            if (cell.h<=.001f) { next[i]={}; continue; }
            auto v=flow[i];
            const auto source=Emission(g,i,x,v);
            float dose=0, spread=0;
            if (wake)
                dose+=Air::SourceScale*WakeDose(g.wake,age,dt,(x+.5f)*g.dx,(y+.5f)*g.dx,cell.h,v,spread);
            auto water=Sample(g,x-back*v.x,y-back*v.y);
            if (spread>0)
            {
                const float thin=std::exp(-dt*spread);
                water={water.foam*thin,water.coarse*thin,water.fine*thin};
            }
            if (impact>0)
                dose+=impact*Pour::Overlap(y,pour.y0,pour.y1)*Pour::Overlap(x,pour.x0,pour.x1);
            float added=0, carried=water.foam*decay;
            if (dose>0)
            {
                // Doses count halvings of the clear area, so they fill one layer
                // at most. More would hide below and keep the raft closed.
                const float sunk=dose*Plunge(cell.h);
                added=std::max(0.f,1-water.coarse-water.fine)*(1-std::exp(-.693147f*sunk));
                dose-=sunk;
            }
            if (source.target>0)
            {
                // The eddies that draw air down also pull the raft under. Those
                // bubbles rejoin the load and come up again.
                const float turned=1-std::exp(-dt*source.rate);
                added+=std::max(0.f,source.target-water.coarse-water.fine)*turned+carried*turned;
                carried-=carried*turned;
            }
            // Bubbles enter throughout the step. Let half of them rise with the
            // rest and hold the other half back, which centres the source.
            const float newFine=.5f*added*fineShare, newCoarse=.5f*added-newFine;
            water.coarse+=newCoarse;
            water.fine+=newFine;
            float surfaced=0;
            if (water.coarse+water.fine>0)
            {
                // Solve the rise and burst chain exactly over the step, so
                // that bubbles arriving early in a long frame can also burst.
                // The slowest rise rate stays above the bursting rate.
                const auto Arrive=[decay](float load,float rate,float left)
                {
                    return load*rate*(decay-left)/(rate-1/Air::Lifespan);
                };
                const float inv=1/Air::Travel(cell.h);
                const float r0=inv*riseSpeed[0], r1=inv*riseSpeed[1];
                const float e0=std::exp(-dt*r0), e1=std::exp(-dt*r1);
                surfaced=Air::RaftShare*(Arrive(water.coarse,r0,e0)+Arrive(water.fine,r1,e1));
                water.coarse=water.coarse*e0+newCoarse;
                water.fine=water.fine*e1+newFine;
                if (water.coarse+water.fine<1.e-5f) water.coarse=water.fine=0;
            }
            dose+=dt*source.shore;
            // Bubbles arriving under an existing raft find no free surface.
            const float amount=dose>0 || surfaced>0 ?
                1-(1-carried)*std::exp(-.693147f*dose-surfaced) : carried;
            const float film=Smooth(.001f,.008f,cell.h);
            next[i]={amount*film,water.coarse*film,water.fine*film};
        }
        last=g.time;
        values.swap(next);
    }
};
}
