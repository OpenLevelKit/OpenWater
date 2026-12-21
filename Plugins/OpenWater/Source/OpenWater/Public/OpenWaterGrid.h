#pragma once
#include "OpenWaterBreakers.h"
#include "OpenWaterMotion.h"
#include "OpenWaterPour.h"
#include "OpenWaterTypes.h"
#include "OpenWaterWake.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace OpenWater
{
inline double CyclePhase(double seconds,float period)
{
    return 6.283185307179586 * std::fmod(seconds,double(period)) / period;
}

// Optional sea on the negative X face. The reference level is local Z in
// metres and amplitude is half the full tidal range. Other edges stay closed.
struct OceanEdge
{
    bool open=false;
    float mean=0, amplitude=0, period=12;

    float Level(double seconds) const
    {
        return mean+amplitude*float(std::sin(CyclePhase(seconds,period)));
    }
};

// A smooth, periodically forced strip at the negative X boundary.
// Acceleration changes momentum only. Phase delay is across the whole Y span.
struct WaveMaker
{
    float acceleration = 0, period = 3, band = 1, delay = 0;

    double Phase(double seconds) const
    {
        return CyclePhase(seconds,period);
    }
};

class Grid
{
    std::vector<Cell> scratch;
    struct Flux { float mass, x, y; };

    // Signed offset from a cell centre to its positive face. The opposite
    // face uses the negative offset. Limit free-surface gradients at local
    // extrema and dry fronts, and keep the existing 0.42 CFL bound.
    struct Slope { float x,y; };
    std::vector<Slope> slopes;

    float FaceOffset(int i,int stride,float leftRise,float rightRise) const
    {
        const auto& a=cells[i-stride];
        const auto& c=cells[i];
        const auto& b=cells[i+stride];
        if (a.h<=Dry || c.h<=Dry || b.h<=Dry) return 0;
        const float l=(c.h-a.h)+((c.bed-a.bed)+leftRise);
        const float r=(b.h-c.h)+((b.bed-c.bed)+rightRise);
        if (l*r<=0) return 0;
        const float delta=.5f*std::min(std::abs(l),std::abs(r));
        return std::copysign(std::min(.12f*c.h,delta),l);
    }

    void Reconstruct(bool moving)
    {
        slopes.resize(cells.size());
        for (int y=0;y<height;++y)
        for (int x=0;x<width;++x)
        {
            const int i=y*width+x;
            const auto rise=[&](float a,int face,int n){return moving ? motion.Rise(a,face,n,dx) : 0.f;};
            slopes[i]={
                x>0 && x+1<width ? FaceOffset(i,1,rise(motion.ax,x,width),rise(motion.ax,x+1,width)) : 0,
                y>0 && y+1<height ? FaceOffset(i,width,rise(motion.ay,y,height),rise(motion.ay,y+1,height)) : 0
            };
        }
    }

    // Hydrostatic reconstruction truncates both columns at the higher bed.
    static Flux Face(Cell a, Cell b, float nx, float ny, float rise, float da, float db)
    {
        const float jump = (b.bed-a.bed)+rise;
        const float ha = std::max(0.f, a.h+da - std::max(0.f, jump));
        const float hb = std::max(0.f, b.h+db - std::max(0.f, -jump));
        if (ha == 0 && hb == 0) return {};
        const float ia = a.h > Dry ? 1.f / a.h : 0.f;
        const float ib = b.h > Dry ? 1.f / b.h : 0.f;
        const float ua = (a.qx * nx + a.qy * ny) * ia;
        const float ub = (b.qx * nx + b.qy * ny) * ib;
        const float speed = std::max(std::abs(ua) + std::sqrt(Gravity * ha),
                                     std::abs(ub) + std::sqrt(Gravity * hb));
        const float fa = 0.5f * ha * (ua + speed);
        const float fb = 0.5f * hb * (ub - speed);
        // Bed source combined with pressure. Local constant pressure cancels
        // over opposite faces. Restore the change in local pressure when
        // the depth on this side is a.h+da instead of the cell average.
        const float pressure = 0.25f * Gravity * (hb*hb-ha*ha+2*da*(2*a.h+da));
        return {fa + fb, fa * (a.qx * ia) + fb * (b.qx * ib) + nx * pressure,
                         fa * (a.qy * ia) + fb * (b.qy * ib) + ny * pressure};
    }

    Cell Neighbor(int x, int y, Cell self) const
    {
        if (x < 0 || x >= width) self.qx = -self.qx;
        else if (y < 0 || y >= height) self.qy = -self.qy;
        else return cells[y * width + x];
        return self;
    }

public:
    static constexpr int MinWidth=16, MaxExtent=1024;
    static constexpr int DefaultHeight(int columns) { return columns*3/4; }
    static constexpr int MinHeight=MinWidth*3/4;

    int width = 0, height = 0;
    float dx = 0, drag = 0.9f;
    double time = 0, initial = 0, added = 0, removed = 0;
    float outletReserve = 0; // Incoming volume below one float increment, in cell depths.
    bool broken = false, reconstructSurface = false;
    Scene scene = Scene::Sink;
    WaveMaker waves;
    ContainerMotion motion;
    OceanEdge ocean;
    Pour pour;
    Wake wake;
    BreakingWaves breakers;
    std::vector<Cell> cells;
    std::vector<float> rates; // m/s

    double Volume() const
    {
        double sum = breakers.AirDepth()+double(outletReserve);
        for (const Cell& c : cells) sum += c.h;
        return sum * dx * dx;
    }

    // Cells are square. Zero rows preserves the footprint of existing scenes.
    void Reset(Scene preset, int resolution = 64, int rows = 0)
    {
        scene = preset;
        waves = {};
        motion = {};
        ocean = {};
        pour = {};
        wake = {};
        breakers = {};
        width = std::clamp(resolution, MinWidth, MaxExtent);
        height = rows==0 ? DefaultHeight(width) : std::clamp(rows, MinHeight, MaxExtent);
        const bool sink = preset <= Scene::Breach;
        dx = (sink ? 1.6f : 16.f) / width;
        drag = sink ? 1.4f : 0.25f;
        time = added = removed = 0;
        outletReserve = 0;
        broken = reconstructSurface = false;
        cells.assign(width * height, {});
        scratch.resize(cells.size());
        rates.assign(cells.size(), 0);
        for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
        {
            const int i = y * width + x;
            Cell& c = cells[i];
            const float u = (x + 0.5f) / width, v = (y + 0.5f) / height;
            const float r = std::max(std::abs(u - 0.36f), std::abs(v - 0.5f));
            if (sink)
            {
                if (r < 0.2f)
                {
                    c.bed = 0.08f + 0.1f * r;
                    c.h = 0.205f - c.bed;
                }
                else if (r < 0.25f) c.bed = 0.25f;
                if (preset == Scene::Drain && r < 0.055f) rates[i] = -0.16f;
            }
            else if (preset == Scene::River)
            {
                const float cross = std::abs(v - 0.5f - 0.08f * std::sin(7.f * u));
                c.bed = std::max(0.f, 0.9f - u) + std::max(0.f, cross - 0.13f)
                    * std::clamp(30.f * (0.8f - u), 0.f, 5.f);
                if (std::hypot(u - 0.4f, v - 0.5f) < 0.053f) c.bed += 0.82f;
                c.h = std::max(0.f, std::max(0.32f, 1.13f - u) - c.bed);
                if (u < 0.07f && cross < 0.1f) rates[i] = 0.38f;
                if (u > 0.95f) rates[i] = -0.06f;
            }
            else if (preset == Scene::Dam) c.h = u < 0.5f ? 1.f : 0;
            else if (preset != Scene::Custom)
            {
                c.bed = std::max(0.f, (u - 0.27f) * 2.f);
                if (preset == Scene::Lake) c.bed += 0.12f * std::sin(12.f * v);
                c.h = std::max(0.f, 0.88f - c.bed);
                if (preset == Scene::Beach)
                {
                    const float s = (u - 0.31f) / 0.075f;
                    const float pulse = 0.48f * std::exp(-s*s);
                    c.h += pulse;
                    c.qx = pulse * 3.f;
                }
            }
        }
        initial = Volume();
    }

    bool BreakWall()
    {
        if (broken || scene > Scene::Breach || cells.empty()) return false;
        for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
        {
            Cell& c = cells[y * width + x];
            if (x >= width / 2 && std::abs((y + 0.5f) / height - 0.5f) < 0.075f && c.bed == 0.25f)
                c.bed = 0;
        }
        broken = true;
        return true;
    }

    bool StartPour(PourSource source)
    {
        return pour.Begin(source,time,width,height,dx);
    }

    bool SetContainerMotion(ContainerMotion next)
    {
        if (cells.empty() || !std::isfinite(next.Signal(width,height,dx))) return false;
        motion=next;
        return true;
    }

    bool SetOcean(OceanEdge next)
    {
        if (!next.open) { ocean={}; return true; }
        if (cells.empty() || !(std::abs(next.mean)<=10000 && next.amplitude>=0 &&
            next.amplitude<=100 && next.period>=.5f && next.period<=86400)) return false;
        ocean=next;
        return true;
    }

    float OceanSignal() const
    {
        if (!ocean.open) return 0;
        float depth=0;
        for (int y=0;y<height;++y)
            depth=std::max(depth,ocean.mean-cells[y*width].bed+ocean.amplitude);
        // Also resolve a tide that starts with both sides of the edge dry.
        const float forcing=ocean.amplitude>0 ? 64*.42f*dx/ocean.period : 0;
        return std::max(std::sqrt(Gravity*depth),forcing);
    }

    bool SetWaveMaker(WaveMaker next)
    {
        if (cells.empty()) return false;
        if (next.acceleration==0) { waves={}; return true; }
        if (!(next.acceleration>0 && next.acceleration<=8 && next.period>=0.5f && next.period<=30 &&
              std::abs(next.delay)<=6.283186f && next.band>=2*dx && next.band<=0.5f*width*dx)) return false;
        waves=next;
        return true;
    }

    bool CanRain(float mm) const { return !cells.empty() && mm>=0 && mm<=100; }

    // Uniform vertical rain carries no horizontal momentum. Count the
    // actual storage change, including rounding on deep cells.
    bool AddRainfall(float mm)
    {
        if (!CanRain(mm)) return false;
        const float depth=mm/1000;
        double sum=0;
        for (Cell& c : cells)
        {
            const float before=c.h;
            c.h+=depth;
            sum+=double(c.h)-before;
        }
        added+=sum*dx*dx;
        return true;
    }

    bool CanImpulse(float u, float v, float radius, float speed) const
    {
        return !cells.empty() && u>=0 && u<=1 && v>=0 && v<=1 &&
               radius>=dx && radius<=dx*width && std::abs(speed)<=4 && speed!=0;
    }

    // Smooth radial velocity increment. The profile r(1-r^2)^2 peaks at
    // r=1/sqrt(5), so multiply by 25*sqrt(5)/16 to normalize its peak.
    bool Impulse(float u, float v, float radius, float speed)
    {
        if (!CanImpulse(u,v,radius,speed)) return false;
        for (int i=0;i<int(cells.size());++i)
        {
            Cell& c=cells[i];
            if (c.h<=Dry) continue;
            const float x=((i%width+.5f)-u*width)*dx/radius;
            const float y=((i/width+.5f)-v*height)*dx/radius;
            const float w=1-(x*x+y*y);
            if (w<=0) continue;
            const float momentum=3.4938562f*c.h*speed*w*w;
            c.qx+=x*momentum;
            c.qy+=y*momentum;
        }
        return true;
    }

    float StableStep() const
    {
        float speed = std::max(OceanSignal(),pour.Pending(time) ? pour.signal : 0.001f);
        if (motion.Active()) speed=std::max(speed,motion.Signal(width,height,dx));
        if (wake.Pending(time)) speed=std::max(speed,wake.signal);
        for (const Cell& c : cells)
        {
            const float v = c.h > Dry ? std::max(std::abs(c.qx), std::abs(c.qy)) / c.h : 0;
            speed = std::max(speed, v + std::sqrt(Gravity * c.h));
        }
        return 0.42f * dx / speed;
    }

    // Caller must respect StableStep. The open edge uses the same conservative
    // numerical flux as interior cells, with a quiescent exterior column.
    void Step(float dt)
    {
        const bool moving=motion.Active();
        if (reconstructSurface)
        {
            Reconstruct(moving);
            Integrate<true>(dt,moving);
        }
        else Integrate<false>(dt,moving);
        if (waves.acceleration>0)
        {
            const double phase=waves.Phase(time+0.5*dt);
            for (int y=0;y<height;++y)
            {
                const float v=(y+0.5f)/height;
                const float dv=dt*waves.acceleration*float(std::cos(phase-waves.delay*(v-0.5f)));
                for (int x=0;x<width && (x+0.5f)*dx<waves.band;++x)
                {
                    Cell& c=scratch[y*width+x];
                    const float u=(x+0.5f)*dx/waves.band;
                    const float w=4*u*(1-u);
                    if (c.h>Dry) c.qx+=c.h*dv*w*w;
                }
            }
        }
        if (wake.Pending(time)) wake.Apply(scratch,width,height,dx,time,dt);
        if (pour.Pending(time))
        {
            const double begin=std::max(time,pour.FirstImpact());
            const double end=std::min(time+dt,pour.LastImpact());
            if (end>begin) Deposit(float(end-begin));
        }
        cells.swap(scratch);
        time += dt;
    }

    int Advance(double seconds, int budget = 128)
    {
        const double start = time, end = time + seconds;
        int steps = 0;
        while (!cells.empty() && time + 1.e-8 < end && steps < budget)
        {
            if (scene == Scene::Breach && !broken && time >= 0.5 - 1.e-8) BreakWall();
            const double target = scene == Scene::Breach && !broken ? std::min(end, 0.5) : end;
            Step(std::min(StableStep(), float(target - time)));
            ++steps;
        }
        breakers.Advance(cells,width,height,dx,float(time-start));
        return steps;
    }

private:
    template<bool Limited>
    void Integrate(float dt,bool moving)
    {
        const float lambda = dt / dx;
        const float stage=ocean.open ? ocean.Level(time+.5*dt) : 0;
        for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
        {
            const int i = y * width + x;
            const Cell a = cells[i];
            const Slope d=Limited ? slopes[i] : Slope{};
            const bool coast=ocean.open && !x;
            const Cell left=coast ? Cell{std::max(0.f,stage-a.bed),0,0,a.bed} : Neighbor(x-1,y,a);
            // Equal and opposite potential jumps on the two sides of an
            // interior face. Mirrors and exterior sea have no extra rise.
            const Flux l = Face(a,left,-1,0,moving && x ? -motion.Rise(motion.ax,x,width,dx) : 0,
                                -d.x,Limited && x ? slopes[i-1].x : 0);
            if (coast)
            {
                const double out=double(l.mass)*dt*dx;
                if (out>0) removed+=out;
                else added-=out;
            }
            const Flux r = Face(a,Neighbor(x+1,y,a),1,0,moving && x+1<width ? motion.Rise(motion.ax,x+1,width,dx) : 0,
                                d.x,Limited && x+1<width ? -slopes[i+1].x : 0);
            const Flux b = Face(a,Neighbor(x,y-1,a),0,-1,moving && y ? -motion.Rise(motion.ay,y,height,dx) : 0,
                                -d.y,Limited && y ? slopes[i-width].y : 0);
            const Flux t = Face(a,Neighbor(x,y+1,a),0,1,moving && y+1<height ? motion.Rise(motion.ay,y+1,height,dx) : 0,
                                d.y,Limited && y+1<height ? -slopes[i+width].y : 0);
            const float h = std::max(0.f, a.h - lambda * ((l.mass+r.mass)+(b.mass+t.mass)));
            const float change = std::max(-h, rates[i] * dt);
            const double volume = double(change) * dx * dx;
            if (volume > 0) added += volume;
            else removed -= volume;
            const float depth = h + change;
            float scale = depth > Dry ? 1.f / (1.f + drag * dt) : 0;
            if (change < 0) scale *= depth / h;
            scratch[i] = {depth, (a.qx - lambda * ((l.x+r.x)+(b.x+t.x))) * scale,
                          (a.qy - lambda * ((l.y+r.y)+(b.y+t.y))) * scale, a.bed};
            if (moving && depth>Dry)
                motion.Turn(scratch[i],(x+.5f-.5f*width)*dx,(y+.5f-.5f*height)*dx,dt);
        }
    }

    // Integrate the overlap of a space-time rectangle. Only horizontal
    // momentum survives mixing with the receiving water.
    void Deposit(float seconds)
    {
        for (int y=int(pour.y0); y<pour.y1; ++y)
        {
            const float dy=Pour::Overlap(y,pour.y0,pour.y1);
            for (int x=int(pour.x0); x<pour.x1; ++x)
            {
                const float span=Pour::Overlap(x,pour.x0,pour.x1);
                const float depth=pour.depthRate*seconds*dy*span;
                Cell& c=scratch[y*width+x];
                c.h+=depth;
                c.qx+=depth*pour.source.speed;
                added+=double(depth)*dx*dx;
            }
        }
    }
};
}
