#pragma once

#include "OpenWaterGrid.h"
#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <span>
#include <utility>

// A physical checkpoint is independent of Unreal objects, RHI buffer layout,
// display history and world pose. Words are little endian, distances in metres.
namespace OpenWater::Checkpoint
{
struct Levels
{
    float still=0, receiver=0; // Reset level for imported beds and the pour's rendering datum.
};

namespace Detail
{
constexpr uint32_t Magic=0x5043574f; // OWCP
constexpr uint32_t Version=1;
constexpr uint32_t Broken=1, Open=2, Flying=4, Emitting=8, Reserve=16, Reconstructed=32;
constexpr uint32_t ExplicitRows=64;
constexpr uint32_t KnownFlags=Broken|Open|Flying|Emitting|Reserve|Reconstructed|ExplicitRows;
constexpr size_t FixedBytes=192;

constexpr size_t PacketSize(size_t width,size_t height,bool slots,bool reserve=false)
{
    const bool rows=height!=size_t(Grid::DefaultHeight(int(width)));
    return FixedBytes+20*width*height+(slots ? 16*(width/2)*(height/2) : 0)+(reserve ? 4 : 0)+(rows ? 4 : 0);
}

// Slice eight adjacent bytes at once. No alignment or host byte-order assumption.
inline uint32_t Checksum(std::span<const uint8_t> data)
{
    static constexpr auto table=[] {
        std::array<std::array<uint32_t,256>,8> lut{};
        for (uint32_t i=0;i<256;++i)
        {
            uint32_t c=i;
            for (auto& row:lut)
            {
                for (int k=0;k<8;++k) c=(c>>1)^((c&1) ? 0xedb88320u : 0u);
                row[i]=c;
            }
        }
        return lut;
    }();
    uint32_t sum=~0u;
    while (data.size()>=8)
    {
        sum=table[7][uint8_t(sum)^data[0]]^table[6][uint8_t(sum>>8)^data[1]]^
            table[5][uint8_t(sum>>16)^data[2]]^table[4][(sum>>24)^data[3]]^
            table[3][data[4]]^table[2][data[5]]^table[1][data[6]]^table[0][data[7]];
        data=data.subspan(8);
    }
    for (uint8_t b:data) sum=(sum>>8)^table[0][(sum^b)&255];
    return ~sum;
}

struct Writer
{
    std::span<uint8_t> bytes;
    bool valid=true;
    template<class T> void Put(T value)
    {
        if (bytes.size()<sizeof(T)) { valid=false; return; }
        auto bits=std::bit_cast<std::array<uint8_t,sizeof(T)>>(value);
        if constexpr (std::endian::native==std::endian::big) std::reverse(bits.begin(),bits.end());
        std::memcpy(bytes.data(),bits.data(),sizeof(T));
        bytes=bytes.subspan(sizeof(T));
    }
    template<class... T> void operator()(T... values) { (Put(values),...); }
};

struct Reader
{
    std::span<const uint8_t> bytes;
    bool valid=true;
    template<class T> void Get(T& value)
    {
        if (bytes.size()<sizeof(T)) { valid=false; return; }
        std::array<uint8_t,sizeof(T)> bits;
        std::memcpy(bits.data(),bytes.data(),sizeof(T));
        bytes=bytes.subspan(sizeof(T));
        if constexpr (std::endian::native==std::endian::big) std::reverse(bits.begin(),bits.end());
        value=std::bit_cast<T>(bits);
    }
    template<class... T> void operator()(T&... values) { (Get(values),...); }
};

// Only store independent inputs. Rebuild the footprint, flight time and
// pressure track through the same checked constructors used for a new source.
template<class IO,class G,class L>
bool Settings(IO& io,G& g,L& levels)
{
    auto words=[&](auto&... values)
    {
        io(values...);
        if (!(std::isfinite(values) && ...)) io.valid=false;
    };
    words(g.dx,g.drag,g.time,g.initial,g.added,g.removed,levels.still,levels.receiver);
    words(g.ocean.mean,g.ocean.amplitude,g.ocean.period);
    words(g.waves.acceleration,g.waves.period,g.waves.band,g.waves.delay);
    words(g.motion.ax,g.motion.ay,g.motion.yawRate,g.motion.yawAcceleration);
    auto& p=g.pour.source;
    words(g.pour.start,p.u,p.v,p.drop,p.speed,p.width,p.flow,p.seconds);
    auto& w=g.wake.source;
    words(g.wake.start,w.u0,w.v0,w.u1,w.v1,w.seconds,w.length,w.beam,w.head);
    return io.valid && g.dx>=.001f && g.dx<=10 && g.drag>=0 &&
        g.time>=0 && g.initial>=0 && g.added>=0 && g.removed>=0 && g.pour.start>=0 && g.wake.start>=0 &&
        std::abs(levels.still)<=10000 && std::abs(levels.receiver)<=10000;
}

template<class IO,class G>
void Field(IO& io,G& g)
{
    for (size_t i=0;i<g.cells.size();++i)
    {
        auto& c=g.cells[i];
        io(c.h,c.qx,c.qy,c.bed,g.rates[i]);
    }
    for (auto& p:g.breakers.slots) io(p.mx,p.my,p.level,p.age);
}

inline bool ValidField(const Grid& g)
{
    if (!(g.outletReserve>=0 && g.outletReserve<=.125f)) return false;
    for (size_t i=0;i<g.cells.size();++i)
    {
        const Cell& c=g.cells[i];
        const float bound=1.e5f*std::max(Dry,c.h);
        if (!(c.h>=0 && c.h<=1.e6f && std::abs(c.bed)<=10000 && std::abs(g.rates[i])<=2 &&
              std::abs(c.qx)<=bound && std::abs(c.qy)<=bound)) return false;
    }
    for (const auto& p:g.breakers.slots)
    {
        const int maxMomentum=6*g.breakers.units+1;
        if (!(p.age>=0 && p.age<=BreakingWaves::MaxFlight && std::isfinite(p.level) &&
              std::abs(p.mx)<=maxMomentum && std::abs(p.my)<=maxMomentum &&
              std::trunc(p.mx)==p.mx && std::trunc(p.my)==p.my)) return false;
    }
    return true;
}
} // namespace Detail

constexpr size_t MaximumBytes(size_t maxExtent=Grid::MaxExtent)
{
    const size_t side=std::min(maxExtent,size_t(Grid::MaxExtent));
    return Detail::PacketSize(side,side,true,true);
}

inline std::vector<uint8_t> Encode(const Grid& g,Levels levels={})
{
    using namespace Detail;
    const bool flight=!g.breakers.slots.empty();
    if (g.width<Grid::MinWidth || g.width>Grid::MaxExtent || g.height<Grid::MinHeight || g.height>Grid::MaxExtent ||
        g.cells.size()!=size_t(g.width*g.height) || g.rates.size()!=g.cells.size() ||
        (flight && g.breakers.slots.size()!=size_t((g.width/2)*(g.height/2))) ||
        (!flight && g.breakers.emitting) || !ValidField(g)) return {};
    const bool held=g.outletReserve>0;
    std::vector<uint8_t> data(PacketSize(g.width,g.height,flight,held));
    Writer out{data};
    uint32_t flags=(g.broken ? Broken:0u)|(g.ocean.open ? Open:0u)|
                   (flight ? Flying:0u)|(g.breakers.emitting ? Emitting:0u)|(held ? Reserve:0u)|
                   (g.reconstructSurface ? Reconstructed:0u)|
                   (g.height!=Grid::DefaultHeight(g.width) ? ExplicitRows:0u);
    out(Magic,Version,uint32_t(g.width),uint32_t(g.scene),flags);
    if (flags&ExplicitRows) out(uint32_t(g.height));
    if (!Settings(out,g,levels)) return {};
    Field(out,g);
    if (held) out(g.outletReserve);
    if (!out.valid || out.bytes.size()!=4) return {};
    out(Checksum(std::span<const uint8_t>(data).first(data.size()-4)));
    return data;
}

// Validate the whole packet into temporary storage before replacing the caller's
// field. The checksum detects broken transfers. Treat the source as trusted.
inline bool Decode(std::span<const uint8_t> bytes,Grid& destination,Levels& levels,int maxExtent=Grid::MaxExtent)
{
    using namespace Detail;
    if (bytes.size()<FixedBytes || bytes.size()>MaximumBytes()) return false;
    uint32_t crc=0;
    Reader{bytes.last(4)}(crc);
    Reader in{bytes.first(bytes.size()-4)};
    uint32_t magic=0,version=0,width=0,scene=0,flags=0;
    in(magic,version,width,scene,flags);
    if (magic!=Magic || version!=Version || width<Grid::MinWidth || width>Grid::MaxExtent || int(width)>maxExtent ||
        scene>uint32_t(Scene::Custom) || (flags&~KnownFlags) || ((flags&Emitting) && !(flags&Flying))) return false;
    // The representation is canonical. Ordinary 4:3 packets stay byte-for-byte
    // compatible, and an older reader rejects the unknown flag on other shapes.
    const uint32_t defaultRows=Grid::DefaultHeight(int(width));
    uint32_t height=defaultRows;
    if (flags&ExplicitRows)
    {
        in(height);
        if (height<Grid::MinHeight || height>Grid::MaxExtent || height==defaultRows || int(height)>maxExtent)
            return false;
    }
    // Check dimensions before allocating any arrays, including the scratch grid.
    if (bytes.size()!=PacketSize(width,height,(flags&Flying)!=0,(flags&Reserve)!=0) ||
        crc!=Checksum(bytes.first(bytes.size()-4))) return false;
    Grid g;
    // Allocate an empty bed. The packet already contains the evolved terrain.
    g.Reset(Scene::Custom,int(width),int(height));
    g.scene=Scene(scene);
    Levels info;
    if (!Settings(in,g,info)) return false;
    g.broken=(flags&Broken)!=0;
    g.ocean.open=(flags&Open)!=0;
    g.reconstructSurface=(flags&Reconstructed)!=0;
    if (!g.SetOcean(g.ocean) || !g.SetWaveMaker(g.waves) || !g.SetContainerMotion(g.motion)) return false;
    const auto pour=g.pour;
    const auto wake=g.wake;
    g.pour={};
    g.wake={};
    if (pour.source.flow!=0 && !g.pour.Begin(pour.source,pour.start,g.width,g.height,g.dx)) return false;
    if (wake.source.head!=0 && !g.wake.Begin(wake.source,wake.start,g.width,g.height,g.dx)) return false;
    if (flags&Flying)
    {
        g.breakers.Enable(g.width,g.height,g.dx,true);
        g.breakers.emitting=(flags&Emitting)!=0;
    }
    Field(in,g);
    if (flags&Reserve) in(g.outletReserve);
    if (!in.valid || !in.bytes.empty() || !ValidField(g)) return false;
    destination=std::move(g);
    levels=info;
    return true;
}
}
