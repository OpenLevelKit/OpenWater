#pragma once
#include "OpenWaterTypes.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace OpenWater
{
// One launch site in each 2x2 block. A parcel keeps its take-off point
// implicitly. A positive age means airborne. Zero is an empty slot.
// Horizontal momentum is stored in integer units shared with GPU scatter.
struct WaveParcel { float mx=0, my=0, level=0, age=0; };
static_assert(sizeof(WaveParcel)==4*sizeof(float));

struct BreakingWaves
{
    static constexpr float Quantum=1.f/131072;
    static constexpr float MaxFlight=.9f;
    bool emitting=false;
    int units=0;
    std::vector<WaveParcel> slots;

    void Enable(int width,int height,float dx,bool enabled)
    {
        emitting=enabled;
        if (emitting && slots.empty())
        {
            units=std::clamp(int(std::floor(dx*.08f/Quantum+.5f)),1,768);
            slots.resize((width/2)*(height/2));
        }
    }

    int Count() const
    {
        int n=0;
        for (const auto& p : slots) n+=p.age>0;
        return n;
    }

    double AirDepth() const { return double(Count())*units*Quantum; }

    static int Site(int slot,int width)
    {
        const uint32_t bits=uint32_t(slot)*2654435761u;
        const int x=2*(slot%(width/2))+int((bits>>28)&1u);
        const int y=2*(slot/(width/2))+int((bits>>15)&1u);
        return y*width+x;
    }

    static float Rise(float speed)
    {
        return std::clamp(.46f*speed,.5f,2.5f);
    }

    // Split off a small part of a steep, advancing and compressing wet
    // front. The layer supplies the whole horizontal momentum of the jet.
    WaveParcel Launch(Cell c,Cell l,Cell r,Cell b,Cell t,float dx) const
    {
        if (c.h<.08f || std::min({l.h,r.h,b.h,t.h})<=.004f) return {};
        const float inv=.5f/dx;
        const float gx=((l.h-r.h)+(l.bed-r.bed))*inv;
        const float gy=((b.h-t.h)+(b.bed-t.bed))*inv;
        const float slope2=gx*gx+gy*gy;
        if (slope2<.36f*.36f) return {};
        const float compression=((l.qx/l.h-r.qx/r.h)+(b.qy/b.h-t.qy/t.h))*inv;
        if (compression<1.2f) return {};
        const float nx=gx/std::sqrt(slope2), ny=gy/std::sqrt(slope2);
        const float u=c.qx/c.h, v=c.qy/c.h;
        const float wave=std::sqrt(Gravity*c.h);
        if (u*nx+v*ny<std::max(.45f,.34f*wave)) return {};
        const float vx=u+.8f*wave*nx, vy=v+.8f*wave*ny;
        const float scale=units*std::min(1.f,5.75f/std::sqrt(vx*vx+vy*vy));
        return {std::floor(vx*scale+.5f),std::floor(vy*scale+.5f),c.bed+c.h,1.e-6f};
    }

    // Follow the airborne arc in local metres. Catch a parcel at the wet
    // surface or bed. Keep boundary exits and overlong flights in the ledger.
    int Landing(WaveParcel& p,int site,const std::vector<Cell>& cells,int width,int height,float dx,float dt) const
    {
        const float vx=p.mx/units, vy=p.my/units;
        const float speed=std::sqrt(vx*vx+vy*vy);
        const float end=std::min(MaxFlight,p.age+dt);
        // Follow the static bed in half-cell increments. The post-step water
        // level is valid only at the end of this batch. Applying it earlier
        // would catch a rising parcel in the future crest behind it.
        const int samples=std::clamp(int(std::ceil((end-p.age)*2*speed/dx)),1,1024);
        for (int n=1;n<=samples;++n)
        {
            const float age=n==samples ? end : p.age+(end-p.age)*float(n)/samples;
            const int x=int(std::floor(site%width+.5f+vx*age/dx));
            const int y=int(std::floor(site/width+.5f+vy*age/dx));
            const int i=std::clamp(x,0,width-1)+std::clamp(y,0,height-1)*width;
            const float z=p.level+age*(Rise(speed)-.5f*Gravity*age);
            if (x<0 || x>=width || y<0 || y>=height || age>=MaxFlight ||
                z<=cells[i].bed || (n==samples && z<=cells[i].bed+cells[i].h))
                return i;
        }
        p.age=end;
        return -1;
    }

    void Advance(std::vector<Cell>& cells,int width,int height,float dx,float dt)
    {
        if (slots.empty() || !(dt>0)) return;
        // Observe the same unmodified field for all events in a batch.
        changes.clear();
        for (int j=0;j<int(slots.size());++j)
        {
            WaveParcel& p=slots[j];
            const int i=Site(j,width);
            if (p.age>0)
            {
                const int k=Landing(p,i,cells,width,height,dx,dt);
                if (k<0) continue;
                changes.push_back({k,units,p.mx,p.my});
                p={};
            }
            else if (emitting && i>=width && i<(height-1)*width && i%width && i%width!=width-1)
            {
                p=Launch(cells[i],cells[i-1],cells[i+1],cells[i-width],cells[i+width],dx);
                if (p.age>0) changes.push_back({i,-units,-p.mx,-p.my});
            }
        }
        for (const auto& change : changes)
        {
            Cell& c=cells[change.index];
            c.h+=change.depth*Quantum;
            c.qx+=change.mx*Quantum;
            c.qy+=change.my*Quantum;
        }
    }

private:
    struct Transfer { int index, depth; float mx,my; };
    std::vector<Transfer> changes;
};
}
