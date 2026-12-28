#include "OpenWaterGrid.h"
#include "OpenWaterRain.h"
#include "OpenWaterFoam.h"
#include "OpenWaterDischarge.h"
#include "OpenWaterOutlet.h"
#include "OpenWaterCheckpoint.h"
#include "OpenWaterBuoyancy.h"
#include "OpenWaterTrace.h"
#include "OpenWaterOptics.h"
#include <limits>
#include "../Source/WaterLab/WaterLabStroke.h"
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <fstream>

using namespace OpenWater;
static void check(bool pass, const char* message)
{
    if (!pass) { std::fprintf(stderr, "FAILED %s\n", message); std::exit(1); }
}

static void optics()
{
    const auto near=[](const std::array<double,3>& a,double r,double g,double b,double tolerance)
    {
        return std::abs(a[0]-r)<tolerance && std::abs(a[1]-g)<tolerance && std::abs(a[2]-b)<tolerance;
    };
    double sum[3]{};
    for (const auto& b : Spectrum::Bands)
    {
        for (int c=0;c<3;++c) sum[c]+=b.rgb[c];
        if (b.nm==450) check(std::abs(b.water/.00922-1)<.01,"Pope and Fry at 450 nm");
        if (b.nm==550) check(std::abs(b.water/.0565-1)<.01,"Pope and Fry at 550 nm");
        if (b.nm==650) check(std::abs(b.water/.340-1)<.01,"Pope and Fry at 650 nm");
    }
    check(near({sum[0],sum[1],sum[2]},1,1,1,5e-5),"daylight stays white without water");
    Optics o;
    check(ReduceOptics({0,.017,0},o) && near(o.absorption,.310,.048,.001,.002),"pure water is blue");
    // A plain mean of the spectrum gives .266 green and 1.39 blue.
    check(ReduceOptics(ForestStream,o) && near(o.absorption,.2822,.3130,1.4479,.002) &&
        near(o.scattering,.0169,.0202,.0263,.001),"forest stream coefficients");
    Optics clear,twice;
    auto w=ForestStream;
    w.particle550*=2;
    check(ReduceOptics(ClearStream,clear) && ReduceOptics(w,twice),"stream inputs");
    check(o.absorption[2]-clear.absorption[2]>3*(o.absorption[1]-clear.absorption[1]),"organics absorb blue most");
    check(twice.scattering[1]>1.8*o.scattering[1] && twice.scattering[2]<2.5*twice.scattering[0],"particles scatter evenly");
    // Halving the matched path in jumps lowered blue six times in this sweep.
    std::array<double,3> last{};
    for (int i=0;i<=1000;++i)
    {
        w=ForestStream;
        w.cdom440=.05*i;
        check(ReduceOptics(w,o),"organic sweep");
        for (int c=1;c<3;++c) check(o.absorption[c]>=last[c]-1e-6,"colour deepens smoothly");
        last=o.absorption;
    }
    for (auto x : {ClearStream,ForestStream,TanninRiver,GlacialMelt,TurbidRiver,Constituents{50,.017,200}})
    {
        check(ReduceOptics(x,o),"named water");
        for (int c=0;c<3;++c) check(std::isfinite(o.absorption[c]) && o.absorption[c]>=0 &&
            o.scattering[c]>=0 && o.absorption[c]+o.scattering[c]>0,"positive coefficients");
    }
    const auto kept=o;
    const double bad=std::numeric_limits<double>::quiet_NaN();
    for (auto x : {Constituents{-1},Constituents{bad},Constituents{1,.04},Constituents{1,.017,201},
        Constituents{1,.017,1,5},Constituents{1,.017,1,1,.6},Constituents{1,.017,1,1,.02,-1}})
        check(!ReduceOptics(x,o) && o.absorption==kept.absorption,"refuse bad water");
    check(!ReduceOptics(ClearStream,o,0) && !ReduceOptics(ClearStream,o,bad) && o.scattering==kept.scattering,"refuse bad path");
}

static double region(const Grid& g, float from)
{
    double sum = 0;
    for (int i = 0; i < int(g.cells.size()); ++i)
        if ((i % g.width + 0.5f) / g.width >= from) sum += g.cells[i].h;
    return sum*g.dx*g.dx;
}

static void run(Scene scene, int n, int frames, const char* dump, bool test, int rows=0)
{
    Grid g;
    g.Reset(scene,n,rows);
    const auto before = g.cells;
    std::ofstream out;
    if (dump)
    {
        out.open(dump, std::ios::binary);
        check(bool(out), "open output");
    }
    double peakShore = 0, restError = 0, maxError = 0, elapsed = 0;
    int steps = 0;
    for (int frame = 0; frame <= frames; ++frame)
    {
        if (frame)
        {
            auto start = std::chrono::steady_clock::now();
            steps += g.Advance(1./30., 2048);
            elapsed += std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
            check(std::abs(g.time - frame/30.) < 1.e-4, "simulation time");
        }
        if (dump)
        {
            out.write(reinterpret_cast<const char*>(g.cells.data()), g.cells.size()*sizeof(Cell));
            check(bool(out), "write output");
        }
        for (size_t i=0; i<g.cells.size(); ++i)
        {
            Cell c = g.cells[i];
            check(c.h >= 0 && std::isfinite(c.h) && std::isfinite(c.qx) && std::isfinite(c.qy), "finite nonnegative state");
            restError = std::max(restError, double(std::abs(c.h-before[i].h)+std::hypot(c.qx,c.qy)));
        }
        maxError = std::max(maxError, std::abs(g.Volume()+g.removed-g.initial-g.added)/g.initial);
        peakShore = std::max(peakShore,region(g,0.72f));
        if (test && scene==Scene::Breach && frame <= 15) check(region(g,0.62f)==0, "early leak");
        if (test && scene==Scene::Drain) check(g.Volume() <= g.initial+1.e-7, "drain creates water");
    }
    std::printf("{\"scene\":\"%s\",\"width\":%d,\"height\":%d,\"seconds\":%.6f,\"steps\":%d,"
        "\"cpu_ms\":%.3f,\"initial_m3\":%.9g,\"remaining_m3\":%.9g,\"added_m3\":%.9g,\"removed_m3\":%.9g,"
        "\"max_relative_error\":%.5g,\"peak_shore_m3\":%.6g,\"final_shore_m3\":%.6g,\"change\":%.7g}\n",
        Names[int(scene)],n,g.height,g.time,steps,elapsed*1000,g.initial,g.Volume(),g.added,g.removed,
        maxError,peakShore,region(g,0.72f),restError);
    if (!test) return;
    check(maxError < 2.e-5, "mass ledger");
    switch (scene)
    {
        case Scene::Lake:
        case Scene::Sink: check(restError < 1.e-5 && g.removed == 0, "still water drift"); break;
        case Scene::Drain: check(g.removed > 0.2*g.initial && region(g,0.62f)==0, "drain"); break;
        case Scene::Breach: check(g.broken && region(g,0.62f)>0.1*g.initial, "floor spill"); break;
        case Scene::Beach: check(peakShore>0.08 && region(g,0.72f)<0.8*peakShore, "run-up and retreat"); break;
        case Scene::River: check(g.added>0 && g.removed>0 && g.cells[(g.height/2)*n+int(n*0.6f)].qx>0, "river"); break;
        case Scene::Dam: check(region(g,0.72f)>0.05*g.initial, "dam front"); break;
        case Scene::Custom: break;
    }
}

// Ritter's frictionless dry-bed dam break, before either signal reaches a wall.
static void outlets()
{
    auto tank=[](int width,float pitch,Cell fill)
    {
        Grid g;
        g.Reset(Scene::Custom,width);
        g.dx=pitch;
        std::fill(g.cells.begin(),g.cells.end(),fill);
        g.initial=g.Volume();
        return g;
    };

    // Four equal columns centred on the aperture. With lateral transport
    // held off, sqrt(head) must fall linearly down to a nonzero sill.
    auto a=tank(32,.125f,{.5f,.25f,-.10f,5000});
    auto b=tank(47,.04f,{.09f,.02f,-.01f,-1700});
    Outlet p{.5f,.5f,.4f,.65f,5000.125f,.1f,.61f};
    const int centre=16+12*32;
    const double area=4*.125*.125, hole=.01*3.141592653589793/4;
    const double empty=2*area*std::sqrt(.375)/(.61*hole*std::sqrt(2*9.81));
    for (int i=1;i<=300;++i)
    {
        check(DrainInto(a,b,p,1.f/60),"open outlet");
        const double ratio=std::max(0.,1-i/(60*empty));
        const double height=.125+.375*ratio*ratio;
        const auto c=a.cells[centre];
        check(std::abs(c.h-height)<1.e-6 && c.h>=.125f,"analytic drain and sill");
        check(std::abs(c.qx/c.h-.5)<1.e-5 && std::abs(c.qy/c.h+.2)<1.e-5,"source speed");
        check(std::abs((a.initial-a.Volume())-area*(.5-height))<1.e-7,"analytic delivery");
        check(a.removed==b.added && std::abs(b.Volume()-b.initial-a.removed)<1.e-8,"dual ledger");
    }
    check(a.cells[centre].h==.125f && a.removed==.0234375,"stop at raised lip");
    for (auto c:b.cells) check(c.qx==.02f && c.qy==-.01f,"vertical arrival conserves horizontal discharge");
    for (auto bad : {Outlet{-1},Outlet{.5f,1.1f},Outlet{.2f,.3f,NAN},Outlet{.2f,.3f,1,2},
                     Outlet{.5f,.5f,.5f,.5f,INFINITY},Outlet{.5f,.5f,.5f,.5f,0,0},
                     Outlet{.5f,.5f,.5f,.5f,0,1},Outlet{.5f,.5f,.5f,.5f,0,.02f,1.1f}})
        check(!DrainInto(a,b,bad,.5f),"invalid opening");
    check(!DrainInto(a,b,p,NAN) && !DrainInto(a,b,p,0) && !DrainInto(a,a,p,.01f) &&
          a.removed==.0234375 && b.added==a.removed,"invalid step or same domain");
    std::printf("outlet: four columns at 5000 m  %.6f L  empty at %.5f s\n",a.removed*1000,empty);

    // This 0.8 mm trickle used to lose all 4.07 mL at a coarser receiver.
    a=tank(32,.01f,{.1f,0,0,0});
    b=tank(32,.25f,{1,0,0,0});
    p={.51f,.46f,.47f,.45f,0,.0008f};
    for (int i=0;i<600;++i)
    {
        check(DrainInto(a,b,p,1.f/60),"fine to coarse");
        check(b.outletReserve>=0 && b.outletReserve<=1.2e-7f,"sub-cell reserve bound");
        if (i==0)
        {
            auto bytes=Checkpoint::Encode(b);
            Grid copy;
            Checkpoint::Levels levels;
            check(b.outletReserve>0 && Checkpoint::Decode(bytes,copy,levels) &&
                  copy.outletReserve==b.outletReserve,"save pending drops");
            b=std::move(copy);
        }
    }
    const double drawn=a.initial-a.Volume(), received=b.Volume()-b.initial;
    check(drawn>4.e-6 && drawn<4.1e-6 && std::abs(drawn-received)<1.e-11 &&
          received-b.outletReserve*b.dx*b.dx>4.e-6,"receiver really gets trickle");
    std::printf("outlet: fine to coarse  %.7f mL  received %.7f mL  pending %.6f mL\n",
                drawn*1.e6,received*1.e6,b.outletReserve*b.dx*b.dx*1.e6);

    // Unequal grids and clipped footprints. Run both shallow-water solvers
    // with a dry receiving floor until a wet front passes the marked cell.
    a.Reset(Scene::Sink,64);
    b=tank(65,.0375f,{});
    p={.5f,.5f,0,1,-1,.06f};
    for (int i=0;i<90;++i)
    {
        check(DrainInto(a,b,p,1.f/60),"sink to floor");
        a.Advance(1./60);
        b.Advance(1./60);
        check(std::abs(a.initial-a.Volume()-b.Volume())<a.initial*1.e-5 &&
              a.removed==b.added && a.added==0 && b.removed==0,"coupled volume");
    }
    check(a.removed>.001 && b.cells[(b.height-4)*b.width+4].h>SurfaceDepth,"drain wets floor");
    for (auto c:b.cells) check(std::isfinite(c.h) && c.h>=0,"no negative or invalid depth");
    std::printf("outlet: sink over floor  transferred %.5f L  balance %.8g L\n",
                a.removed*1000,(a.Volume()+b.Volume()-a.initial)*1000);
}

static void checkpoints()
{
    using namespace OpenWater::Checkpoint;
    const Levels saved{.55f,-.375f};
    // The CPU reference must resume with the same bits in the same build.
    // Include the automatic wall change and deliberately odd row sizes.
    auto replay=[&](Grid a)
    {
        auto bytes=Encode(a,saved);
        check(!bytes.empty(),"checkpoint encoding");
        Grid b;
        Levels received;
        check(Decode(bytes,b,received) && a.reconstructSurface==b.reconstructSurface,"checkpoint decode");
        check(Encode(b,received)==bytes && received.still==saved.still &&
              received.receiver==saved.receiver,"canonical checkpoint round trip");
        for (int i=0;i<80;++i)
        {
            const double dt=i%2 ? 1./90 : 1./45;
            a.Advance(dt);
            b.Advance(dt);
        }
        check(Encode(a)==Encode(b) && !Encode(a).empty(),"bitwise continuation");
    };
    Grid g;
    for (int i=0;i<7;++i)
    {
        g.Reset(Scene(i),65);
        g.Advance(.29);
        replay(g);
        if (g.scene==Scene::Beach)
        {
            g.reconstructSurface=true;
            g.Advance(.1);
            replay(g);
        }
    }
    g.Reset(Scene::River,96,24);
    check(g.width==96 && g.height==24 && g.cells.size()==96*24,"narrow river dimensions");
    g.Advance(.13);
    replay(g);
    g.Reset(Scene::Lake,65,65);
    g.reconstructSurface=true;
    g.Advance(.1);
    replay(g);
    g.Reset(Scene::Custom,65);
    g.dx=.125f;
    g.drag=.11f;
    for (int i=0;i<int(g.cells.size());++i)
        g.cells[i]=i%g.width<=15 ? Cell{1.15f,1.61f,-.23f,0} : Cell{.35f,0,0,0};
    g.initial=g.Volume();
    g.rates[101]=.02f;
    g.rates[520]=-.03f;
    check(g.SetContainerMotion({-.27f,.12f,.45f,-.09f}) &&
          g.SetWaveMaker({.64f,1.92f,.78f,.46f}) &&
          g.SetOcean({true,.41f,.037f,1.3f}),"checkpoint forcings");
    check(g.wake.Begin({.13f,.26f,.88f,.72f,1.65f,1.3f,.74f,.08f},0,g.width,g.height,g.dx) &&
          g.StartPour({.3f,.63f,.2f,1.1f,.55f,.023f,1.4f}),"checkpoint sources");
    g.breakers.Enable(g.width,g.height,g.dx,true);
    g.Advance(1./90);
    check(g.breakers.Count()>0 && g.pour.Pending(g.time) && g.wake.Pending(g.time),"snapshot in flight");
    replay(g);
    g.breakers.Enable(g.width,g.height,g.dx,false);
    replay(g);
    auto packet=Encode(g,saved);
    check(packet.size()<=256+24*g.cells.size(),"checkpoint size budget");
    check(Detail::Checksum(std::array<uint8_t,9>{'1','2','3','4','5','6','7','8','9'})==0xcbf43926u,
          "standard CRC-32");
    Grid target;
    target.Reset(Scene::Drain,32);
    const auto before=Encode(target);
    Levels out{7,8};
    auto reject=[&](const auto& bytes) {
        check(!Decode(bytes,target,out) && Encode(target)==before && out.still==7 && out.receiver==8,
              "reject damaged checkpoint without changing destination");
    };
    check(!Decode(packet,target,out,64),"declared grid exceeds host width");
    for (size_t k:{size_t(0),size_t(4),size_t(17),packet.size()/2,packet.size()-1})
    {
        reject(std::span<const uint8_t>(packet.data(),k));
        packet[k]^=128;
        reject(packet);
        packet[k]^=128;
    }
    // Recompute the trailer on malformed but intact packets. The checksum
    // must never substitute for validating the actual numerical inputs.
    auto replaceWord=[&](size_t pos,uint32_t v) {
        auto copy=packet;
        auto put=[&](size_t index,uint32_t word) {
            for (unsigned i=0;i<4;++i) copy[index+i]=uint8_t(word>>(8*i));
        };
        put(pos,v);
        put(copy.size()-4,Detail::Checksum(std::span<const uint8_t>(copy).first(copy.size()-4)));
        reject(copy);
    };
    replaceWord(4,123); // unsupported version
    replaceWord(8,0xfffffff0u);
    replaceWord(12,255); // scene
    replaceWord(16,128); // unknown option
    replaceWord(16,8);  // emitting with no slots
    replaceWord(20,0);  // spacing
    const size_t field=packet.size()-4-16*g.breakers.slots.size()-20*g.cells.size();
    replaceWord(field,std::bit_cast<uint32_t>(-1.f));
    replaceWord(field+4,0x7fc00000); // NaN discharge
    replaceWord(field+16,std::bit_cast<uint32_t>(2.25f));
    replaceWord(packet.size()-8,std::bit_cast<uint32_t>(2.f));
    check(Encode(Grid{}).empty() && Encode(g,{NAN,0}).empty(),"reject missing grid or bad level");
    auto invalid=g;
    invalid.cells[42].qy=NAN;
    check(Encode(invalid).empty(),"reject non-finite discharge");
    const auto legacy=packet;
    Grid tall;
    tall.Reset(Scene::Lake,33,95);
    tall.breakers.Enable(tall.width,tall.height,tall.dx,true);
    replay(tall);
    packet=Encode(tall);
    check(packet.size()==Detail::PacketSize(33,95,true) && (packet[16]&Detail::ExplicitRows)!=0 &&
          (legacy[16]&Detail::ExplicitRows)==0,"only non-default shapes store a row count");
    check(!Decode(packet,target,out,64) && Encode(target)==before,"check both extents against host limit");
    replaceWord(20,0);
    replaceWord(20,11);
    replaceWord(20,Grid::DefaultHeight(33));
    replaceWord(20,94);
    replaceWord(20,1025);
    replaceWord(20,0xffffffffu);
    std::printf("checkpoints: 13 exact continuations, %d parcels, %zu bytes\n",g.breakers.Count(),legacy.size());
}

// Small standing wave on a one-metre-deep bed with no drag. Compare the
// fundamental with the linear solution at 30 samples per period.
static double standingWave(bool limited)
{
    Grid g;
    g.Reset(Scene::Custom,96);
    g.reconstructSurface=limited;
    g.dx=.25f;
    g.drag=0;
    const double tau=6.283185307179586, amplitude=.001, wavelength=6;
    const double period=wavelength/std::sqrt(double(Gravity));
    auto shape=[&](int i){return std::cos(tau*(i%g.width+.5)*g.dx/wavelength);};
    for (int i=0;i<int(g.cells.size());++i)
        g.cells[i].h=float(1+amplitude*shape(i));
    g.initial=g.Volume();
    double sum=0, gain=0;
    for (int frame=1;frame<=120;++frame)
    {
        g.Advance(period/30.);
        const double level=std::cos(tau*frame/30.);
        gain=0;
        for (int i=0;i<g.width;++i)
        {
            const double value=(g.cells[i].h-1)/amplitude;
            const double error=value-shape(i)*level;
            check(std::abs(value)<1.05,"no growing standing wave");
            sum+=error*error;
            gain+=2*value*shape(i)/g.width;
        }
    }
    const double rms=std::sqrt(sum/(120*g.width));
    std::printf("standing wave limited=%d  retained %.5f  RMS / amplitude %.5f\n",int(limited),gain,rms);
    check(std::abs(g.Volume()/g.initial-1)<1.e-5,"standing wave volume");
    if (limited) check(gain>.55 && gain<1,"retain a resolved wave for four periods");
    return rms;
}

// Wet and dry neighbours, two velocity components and abrupt steps. No
// sources to conceal a loss of positivity through clipping.
static void limitedFront()
{
    Grid g;
    g.Reset(Scene::Custom,65);
    g.dx=.1f;
    g.reconstructSurface=true;
    for (int y=0;y<g.height;++y)
    for (int x=0;x<g.width;++x)
    {
        const float bed=(x+y)%13==0 ? .6f : .01f*((x+2*y)%5);
        const float h=x+y<54 ? std::max(0.f,.36f+.18f*std::cos(x*.7f+y*.15f)-bed) : 0;
        g.cells[y*g.width+x]={h,h*(x%7-2),h*(y%5-1),bed};
    }
    g.initial=g.Volume();
    for (int step=0;step<300;++step)
    {
        g.Step(g.StableStep());
        check(std::abs(g.Volume()/g.initial-1)<1.e-5,"limited wet/dry volume");
        for (const auto& c : g.cells)
            check(c.h>=0 && std::isfinite(c.qx) && std::isfinite(c.qy),"limited front remained finite");
    }
    check(g.time>.25 && region(g,.8f)>0,"limited front advances");
    g.Reset(Scene::Lake,32);
    check(!g.reconstructSurface,"restore the default scheme on reset");
}

static void convergence(bool limited)
{
    double previous=1;
    for (int n : {32,64,128,256})
    {
        Grid g;
        g.Reset(Scene::Dam,n);
        g.reconstructSurface=limited;
        g.drag=0;
        g.Advance(1,1024);
        double error=0;
        const double c=std::sqrt(double(Gravity));
        for (int x=0;x<n;++x)
        {
            const double xi=((x+0.5)*g.dx-8)/g.time;
            const double root=std::clamp((2*c-xi)/(3*c),0.,1.);
            error+=std::abs(g.cells[x+n*(g.height/2)].h-root*root)/n;
        }
        std::printf("{\"scene\":\"ritter\",\"limited\":%d,\"width\":%d,\"mean_depth_error_m\":%.6g}\n",int(limited),n,error);
        check(std::abs(g.Volume()/g.initial-1)<1.e-5,"dam-break volume");
        for (const auto& cell : g.cells)
            check(cell.h>=0 && cell.h<1.001 && std::isfinite(cell.qx) && std::isfinite(cell.qy),"finite dam-break front");
        check(std::abs(g.time-1)<1.e-6 && error<0.9*previous,"dam-break refinement");
        previous=error;
    }
    check(previous<(limited ? .009 : .02),"dam-break accuracy");
}

static void impulse()
{
    Grid g;
    g.Reset(Scene::Custom,96);
    for (auto& c : g.cells) c.h=.5f;
    g.initial=g.Volume();
    check(!g.Impulse(-.1f,.5f,1,1) && !g.Impulse(.5f,.5f,.1f,1) &&
          !g.Impulse(.5f,.5f,2,5), "reject invalid impulse");
    check(g.Impulse(.5f,.5f,1.4f,1.5f), "impulse");
    check(g.Volume()==g.initial && g.added==0 && g.removed==0, "impulse changed volume");
    double totalX=0,totalY=0,peak=0;
    for (const auto& c : g.cells)
    {
        totalX+=c.qx;
        totalY+=c.qy;
        peak=std::max(peak,double(std::hypot(c.qx,c.qy)/c.h));
    }
    check(std::hypot(totalX,totalY)<1.e-5 && peak>1.4 && peak<=1.5001,"balanced peak impulse");
    g.Advance(.2,256);
    const double depression=.5-g.cells[(g.height/2)*g.width+g.width/2].h;
    check(depression>.02 && std::abs(g.Volume()-g.initial)<2.e-5*g.initial,"propagating impulse");
    g.Reset(Scene::Dam,96);
    g.Impulse(.95f,.5f,.75f,-1);
    for (const auto& c : g.cells)
        check(c.qx==0 && c.qy==0,"dry impulse");
    std::printf("{\"scene\":\"impulse\",\"peak_speed_mps\":%.6g,\"depression_m\":%.6g}\n",peak,depression);
}

// A closed 24 m wave tank with a 17% slope. The 2 cm contour tracks
// moving swash without counting a thin remnant on the receding beach.
static void breakers()
{
    for (int hz : {30,60,120})
    {
        Grid g;
        g.Reset(Scene::Lake,65);
        auto& jets=g.breakers;
        jets.Enable(g.width,g.height,g.dx,true);
        for (int i=0;i<hz;++i) g.Advance(1./hz);
        check(!jets.Count(),"no spray in a lake at rest");
        g.Reset(Scene::Custom,65);
        check(jets.slots.empty() && !jets.emitting,"reset frees parcel storage");
        g.dx=.125f;
        jets.Enable(g.width,g.height,g.dx,true);
        const float dt=1.f/hz;
        auto exchange=[&](float step){ jets.Advance(g.cells,g.width,g.height,g.dx,step); };
        auto momentum=[&](bool x)
        {
            double sum=0;
            for (const auto& c : g.cells) sum+=x ? c.qx : c.qy;
            for (const auto& p : jets.slots) sum+=(x ? p.mx : p.my)*jets.Quantum;
            return sum;
        };
        // A sharp, moving front. Only the last column on the deep side
        // can launch. The other cells are level, stationary or divergent.
        for (int i=0;i<int(g.cells.size());++i)
            g.cells[i]=i%g.width<=15 ? Cell{1.15f,-1.61f,.23f,0} : Cell{.35f,0,0,0};
        exchange(dt);
        check(!jets.Count(),"diverging flow cannot break");
        for (auto& c : g.cells) c.qx=-c.qx;
        const auto initial=g.cells;
        const double vol=g.Volume(),qx=momentum(true),qy=momentum(false);
        auto balance=[&]()
        {
            check(std::abs(g.Volume()-vol)<1.e-7,"breaking wave volume");
            check(std::abs(momentum(true)-qx)<2.e-6 && std::abs(momentum(false)-qy)<2.e-6,
                "breaking wave horizontal momentum");
            for (const auto& c : g.cells) check(c.h>=0,"nonnegative depth after transfer");
        };
        exchange(0);
        check(!jets.Count(),"paused surface launches nothing");
        exchange(dt);
        const int count=jets.Count();
        check(count>2 && jets.AirDepth()>0,"front launches water");
        balance();
        const auto airborne=jets.slots;
        const auto surface=g.cells;
        jets.Enable(g.width,g.height,g.dx,false);
        exchange(0);
        check(jets.Count()==count,"disabling retains airborne mass");
        const WaveParcel p=*std::find_if(airborne.begin(),airborne.end(),[](WaveParcel a){ return a.age>0; });
        const double rise=jets.Rise(std::hypot(p.mx,p.my)/jets.units);
        const double flight=(rise+std::sqrt(rise*rise+2*Gravity*(1.15-.35)))/Gravity;
        int frames=0;
        while (jets.Count() && frames<hz)
        {
            exchange(dt);
            balance();
            ++frames;
        }
        check(!jets.Count() && frames*dt>=flight-1.e-5 && frames*dt<=flight+dt+1.e-5,
            "gravity recaptures the jet within one update");
        double landed=0;
        for (int i=0;i<int(g.cells.size());++i)
            if (i%g.width>=30) landed+=g.cells[i].h-initial[i].h;
        check(std::abs(landed-count*jets.units*jets.Quantum)<1.e-6,"water lands downstream");

        // A narrow bed obstruction must intercept the arc even in one long step.
        g.cells=surface;
        jets.slots=airborne;
        for (int i=20;i<int(g.cells.size());i+=g.width) g.cells[i].bed=2;
        exchange(1);
        balance();
        landed=0;
        for (int i=20;i<int(g.cells.size());i+=g.width) landed+=g.cells[i].h-initial[i].h;
        check(!jets.Count() && std::abs(landed-count*jets.units*jets.Quantum)<1.e-6,"bed intercepts the jet");
        std::printf("{\"scene\":\"breakers\",\"hz\":%d,\"launches\":%d,\"flight_s\":%.4f}\n",hz,count,frames*dt);
    }
}

static void swash()
{
    Grid g;
    g.Reset(Scene::Custom,96);
    g.dx=24.f/g.width;
    for (int i=0;i<int(g.cells.size());++i)
    {
        auto& c=g.cells[i];
        const float x=(i%g.width+.5f)*g.dx;
        c.bed=std::max(-1.65f,.17f*(x-16.8f));
        c.h=std::max(0.f,-c.bed);
    }
    g.initial=g.Volume();
    check(g.SetWaveMaker({3.6f,4.4f,4.5f,0}),"start wave maker");
    check(!g.SetWaveMaker({9,1,1,0}) && !g.SetWaveMaker({1,0,1,0}) &&
          !g.SetWaveMaker({1,2,.1f,0}) && !g.SetWaveMaker({1,2,1,7}) &&
          g.waves.acceleration==3.6f,"reject invalid wave settings without edits");
    bool up=false;
    int cycles=0;
    double maxError=0;
    float peak=0;
    for (int frame=0;frame<600;++frame)
    {
        g.Advance(1./30.,64);
        float front=0;
        for (int x=0;x<g.width;++x)
        {
            const Cell c=g.cells[g.height/2*g.width+x];
            check(std::isfinite(c.h+c.qx+c.qy) && c.h>=0,"swash depth");
            if (c.h>.02f) front=(x+.5f)*g.dx;
        }
        peak=std::max(peak,front);
        if (front>18) up=true;
        if (up && front<17.6f) { ++cycles; up=false; }
        maxError=std::max(maxError,std::abs(g.Volume()-g.initial)/g.initial);
    }
    check(std::abs(g.time-20)<1.e-5 && cycles>=3 && peak<22,"repeated swash and retreat");
    check(maxError<2.e-5 && g.added==0 && g.removed==0,"waves must preserve mass");
    check(g.SetWaveMaker({}) && g.waves.acceleration==0,"stop wave maker");
    check(g.SetWaveMaker({2,3,2,1}),"angled wave maker");
    g.Reset(Scene::Lake);
    check(g.waves.acceleration==0,"wave maker reset");
    std::printf("{\"scene\":\"swash\",\"cycles\":%d,\"peak_front_m\":%.3f,\"max_relative_error\":%.6g}\n",cycles,peak,maxError);
}

static void pour(int resolution, bool cup)
{
    Grid g;
    g.Reset(Scene::Custom,resolution);
    g.dx=(cup ? 1.6f : 16.f)/g.width;
    g.time=7200.375;
    const double start=g.time;
    const PourSource source=cup ? PourSource{.2f,.473f,.19f,.54f,.023f,.00035f,.521f}
                                : PourSource{.21f,.474f,1.22625f,1.75f,1.83f,.62f,.821f};
    const double flight=std::sqrt(2*double(source.drop)/9.81);
    const double total=double(source.flow)*source.seconds;
    auto bad=source;
    bad.u=.9999f;
    check(!g.StartPour(bad),"reject out-of-domain impact");
    bad=source;
    bad.width=0;
    check(!g.StartPour(bad),"reject invalid lip width");
    bad=source;
    bad.speed=NAN;
    check(!g.StartPour(bad),"reject nonfinite speed");
    check(g.StartPour(source) && !g.StartPour(source),"do not overwrite water in flight");
    g.Advance(flight-.0001,2048);
    auto v=g.pour.Volumes(g.time);
    check(g.Volume()==0 && g.added==0 && v.airborne>0 && v.landed==0,"no early deposit");
    g.Advance(.0003);
    double x=0,y=0,depth=0,q=0;
    for (int i=0;i<int(g.cells.size());++i)
    {
        const auto c=g.cells[i];
        depth+=c.h;
        x+=c.h*(i%g.width+.5);
        y+=c.h*(i/g.width+.5);
        q+=c.qx;
    }
    check(depth>0 && std::abs(q/depth-source.speed)<1.e-6,"first impact momentum");
    check(std::abs(x/depth-(source.u*g.width+source.speed*flight/g.dx))<=.501 &&
          std::abs(y/depth-source.v*g.height)<=.501,"ballistic impact centre");
    double peak=0;
    for (int i=0;i<36;++i)
    {
        g.Advance(i%2 ? .037 : .023,2048);
        v=g.pour.Volumes(g.time);
        const double expected=source.flow*std::clamp(g.time-start-flight,0.,double(source.seconds));
        check(std::abs(g.added-expected)<total*2.e-6,"timed landing volume");
        check(v.stored>=0 && v.airborne>=0 && v.landed>=0,"nonnegative volumes");
        const double error=g.Volume()+g.removed+v.stored+v.airborne-total;
        peak=std::max(peak,std::abs(error)/total);
        for (const auto& c:g.cells)
            check(std::isfinite(c.h+c.qx+c.qy) && c.h>=0,"finite receiving pool");
    }
    check(peak<2.e-5 && v.airborne==0 && v.stored==0,"finite supply conservation");
    check(g.StartPour(source),"allow second pour after delivery");
    g.Reset(Scene::Lake);
    check(!g.pour.Pending(g.time) && g.pour.source.flow==0,"reset cancels pour");
    std::printf("{\"scene\":\"%s\",\"width\":%d,\"flight_s\":%.7f,\"litres\":%.7f,\"max_relative_error\":%.6g}\n",
                cup?"cup":"falls",resolution,flight,1000*total,peak);
}

// Linear wave energy proxy for a small pulse travelling toward negative X.
// Compare against a reflecting wall at the same resolution and elapsed time.
static void oceanPulse(int n,bool limited=false)
{
    Grid start;
    start.Reset(Scene::Custom,n);
    start.reconstructSurface=limited;
    start.dx=24.f/n;
    start.drag=0;
    for (int y=0;y<start.height;++y)
    for (int x=0;x<start.width;++x)
    {
        const float p=((x+.5f)*start.dx-6)/1.15f;
        const float h=1+.02f*std::exp(-p*p);
        start.cells[y*n+x]={h,-2*h*(std::sqrt(Gravity*h)-std::sqrt(Gravity)),0,-1};
    }
    start.initial=start.Volume();
    const double excess=start.initial-start.width*start.height*double(start.dx)*start.dx;
    auto energy=[](const Grid& grid)
    {
        double sum=0;
        for (const Cell& c:grid.cells)
            sum+=Gravity*(c.h-1.)*(c.h-1.)+double(c.qx)*c.qx;
        return sum;
    };
    Grid wall=start,sea=start;
    check(sea.SetOcean({true,0,0,4}),"open ocean");
    wall.Advance(4,2048);
    sea.Advance(4,2048);
    const double remaining=std::sqrt(energy(wall)/energy(start));
    const double reflected=std::sqrt(energy(sea)/energy(wall));
    const double exported=(sea.removed-sea.added)/excess;
    const double error=std::abs(sea.Volume()+sea.removed-sea.added-start.initial)/start.initial;
    std::printf("{\"scene\":\"open_pulse\",\"width\":%d,\"wall_norm\":%.7g,\"reflection_ratio\":%.7g,"
                "\"export_fraction\":%.7g,\"relative_error\":%.7g}\n",n,remaining,reflected,exported,error);
    check(remaining>.15 && reflected<.05,"outgoing wave leaves with little reflection");
    check(exported>.94 && exported<1.06 && error<2.e-5,"net export of wave volume");
}

static void oceanTide()
{
    Grid g;
    g.Reset(Scene::Custom,65);
    g.dx=.125f;
    g.time=43200.375;
    for (int y=0;y<g.height;++y)
    for (int x=0;x<g.width;++x)
    {
        // A sloping edge with dry cells above the initial waterline.
        const float bed=(y-34)*.015625f;
        g.cells[y*g.width+x]={std::max(0.f,-bed),0,0,bed};
    }
    g.initial=g.Volume();
    check(g.SetOcean({true,0,0,4}),"open sloping coast");
    g.Advance(1);
    check(g.Volume()==g.initial && !g.added && !g.removed,"open lake at rest");
    check(!g.SetOcean({true,0,-.5f,4}) && !g.SetOcean({true,0,.1f,0}) &&
          !g.SetOcean({true,NAN,0,4}) && g.ocean.open && !g.ocean.amplitude,"validate ocean command");
    check(g.SetOcean({true,0,.17f,6}),"oscillating tide");
    double peak=0;
    float wet=0;
    for (int i=0;i<360;++i)
    {
        g.Advance(1./30);
        peak=std::max(peak,std::abs(g.Volume()+g.removed-g.added-g.initial)/g.initial);
        wet=std::max(wet,g.cells[38*g.width].h);
        for (const Cell& c:g.cells)
            check(c.h>=0 && std::isfinite(c.h+c.qx+c.qy),"finite coastal state");
    }
    check(peak<2.e-5 && wet>.012f && g.added>.2 && g.removed>.2,"tidal exchange and wetting");
    const double balance=g.added-g.removed;
    check(g.SetOcean({}),"close at runtime");
    g.Advance(.4);
    check(g.added-g.removed==balance,"closed edge stops exchanging water");
    std::printf("{\"scene\":\"open_tide\",\"wet_m\":%.6g,\"added_m3\":%.7g,\"removed_m3\":%.7g,\"max_relative_error\":%.7g}\n",
        wet,g.added,g.removed,peak);

    // The exterior state must limit the first step even in a dry domain.
    g.Reset(Scene::Custom,48);
    check(!g.ocean.open && g.SetOcean({true,1,0,4}),"reset and fill");
    check(g.StableStep()<=.421*g.dx/std::sqrt(Gravity),"dry exterior CFL");
    g.Advance(.5);
    check(g.added>0 && std::abs(g.Volume()-g.added+g.removed)<2.e-5*g.added,"dry fill");
}

static void riverMouth()
{
    Grid g;
    g.Reset(Scene::Custom,64);
    g.dx=.125f;
    for (Cell& c:g.cells) c={.5f,0,0,-.5f};
    g.initial=g.Volume();
    for (int y=0;y<g.height;++y) g.rates[(y+1)*g.width-2]=.4f;
    check(g.SetOcean({true,0,0,4}),"open river mouth");
    g.Advance(32,4096);
    const double supply=.4*g.height*g.dx*g.dx*32;
    const double exportVolume=g.removed-(g.added-supply);
    const double residual=std::abs(g.Volume()+g.removed-g.added-g.initial)/g.initial;
    std::printf("{\"scene\":\"river_mouth\",\"supply_m3\":%.6g,\"net_export_m3\":%.6g,\"relative_error\":%.7g}\n",
                supply,exportVolume,residual);
    check(std::abs(g.time-32)<1.e-5 && residual<2.e-5,"river mouth conservation");
    check(exportVolume>.65*supply && exportVolume<1.05*supply,"river discharge reaches ocean");
}

static void wakePass(int n)
{
    Grid g;
    g.Reset(Scene::Custom,n);
    g.dx=16.f/n;
    g.drag=0;
    for (auto& c:g.cells) c={.5f,0,0,-.5f};
    g.initial=g.Volume();
    WakeSource track{.25f,.5f,.75f,.5f,2,2.4f,1,.24f};
    auto begin=[&](WakeSource p) {return g.wake.Begin(p,g.time,g.width,g.height,g.dx);};
    auto bad=track;
    bad.head=-.2f;
    check(!begin(bad),"negative pressure head");
    bad=track;
    bad.beam=3*g.dx;
    check(!begin(bad),"under-resolved load");
    bad=track;
    bad.u0=NAN;
    check(!begin(bad),"invalid path");
    bad=track;
    bad.seconds=.1f;
    check(!begin(bad),"unresolved speed");
    check(begin(track) && !begin(track),"single active track");
    check(g.StableStep()*4<.421f*g.dx,"moving pressure step");
    Grid reverse=g;
    std::swap(track.u0,track.u1);
    reverse.wake={};
    check(reverse.wake.Begin(track,0,n,g.height,g.dx),"reverse track");
    g.Advance(1.5,2048);
    reverse.Advance(1.5,2048);
    check(std::abs(g.wake.Progress(g.time)-.75f)<1.e-6,"wake clock");
    float peak=0,trough=0,mirror=0,astern=0,ahead=0;
    for (int y=0;y<g.height;++y)
    for (int x=0;x<n;++x)
    {
        Cell c=g.cells[y*n+x], back=reverse.cells[(y+1)*n-1-x];
        check(std::isfinite(c.h) && c.h>=0 && std::isfinite(c.qx+c.qy),"finite wake");
        peak=std::max(peak,c.h-.5f);
        trough=std::max(trough,.5f-c.h);
        mirror=std::max({mirror,std::abs(c.h-back.h),std::abs(c.qx+back.qx),std::abs(c.qy-back.qy)});
        const float px=(x+.5f)*g.dx,py=(y+.5f)*g.dx;
        if (px>5 && px<8 && std::abs(py-6)>.6f) astern=std::max(astern,std::abs(c.h-.5f));
        if (px>12) ahead=std::max(ahead,std::abs(c.h-.5f));
    }
    g.Advance(1.25,2048);
    const double error=std::abs(g.Volume()-g.initial)/g.initial;
    std::printf("{\"scene\":\"wake\",\"width\":%d,\"crest\":%.7g,\"trough\":%.7g,\"astern\":%.7g,"
                "\"ahead\":%.7g,\"mirror\":%.7g,\"relative_error\":%.7g}\n",n,peak,trough,astern,ahead,mirror,error);
    check(peak>.005 && trough>.005 && astern>.003f && astern>3*ahead,"trailing wake");
    check(mirror<1.e-4 && error<2.e-5 && g.added==0 && g.removed==0,"symmetric conservative wake");
    check(!g.wake.Pending(g.time) && begin(track),"track restart");
    g.Reset(Scene::Custom,n);
    check(!g.wake.Pending(0) && begin(track),"reset clears track");
    g.Advance(2.5,2048);
    check(g.Volume()==0 && g.time>2.49,"no dry wake");
}

static void containerMotion(int n,bool limited=false)
{
    Grid g;
    g.Reset(Scene::Custom,n);
    g.reconstructSurface=limited;
    g.dx=1.6f/n;
    g.drag=2.0f;
    for (Cell& c : g.cells) c.h=.22f;
    g.initial=g.Volume();
    const int left=(g.height/2)*n, right=left+n-1;
    const float head=1.5f*(n-1)*g.dx/Gravity;
    check(g.SetContainerMotion({1.5f,0,0,0}),"accelerate the tank");
    g.Advance(7,10000);
    const float drop=g.cells[left].h-g.cells[right].h;
    check(std::abs(drop-head)<.001f,"water tilts against horizontal acceleration");
    check(g.SetContainerMotion({}),"release acceleration");
    g.drag=.05f;
    const double travel=n*g.dx/std::sqrt(Gravity*.22f);
    g.Advance(travel,10000);
    const float reverse=g.cells[right].h-g.cells[left].h;
    check(reverse>.45f*head && reverse<1.1f*head,"release reverses the slosh after one crossing");
    check(std::abs(g.Volume()-g.initial)<g.initial*1.e-5,"slosh mass");
    check(g.added==0 && g.removed==0,"no sources in a moving tank");

    // Initialize a spinning equilibrium from the continuous solution. The
    // dry ridge and elevated bed are deliberate. Never tilt the stored bed.
    const float ax=.83f, ay=-.36f, spin=1.65f;
    check(g.SetContainerMotion({ax,ay,spin,0}),"set rotating equilibrium");
    for (int i=0;i<int(g.cells.size());++i)
    {
        const double x=(i%n+.5-n*.5)*g.dx, y=(i/n+.5-g.height*.5)*g.dx;
        const float height=500.25f+float(.01*std::cos(6*y)+.38*std::exp(-70*x*x));
        const double surface=500.43+(.5*spin*spin*(x*x+y*y)-ax*x-ay*y)/Gravity;
        g.cells[i]={float(std::max(0.,surface-height)),0,0,height};
    }
    g.initial=g.Volume();
    const auto steady=g.cells;
    g.Advance(1.5,10000);
    float drift=0;
    for (int i=0;i<int(g.cells.size());++i)
    {
        const auto& c=g.cells[i];
        check(c.bed==steady[i].bed && c.h>=0,"moving frame preserves bed and positive depth");
        drift=std::max(drift,std::abs(c.h-steady[i].h)+std::abs(c.qx)+std::abs(c.qy));
    }
    check(drift<.00001f,"wet and dry rotating equilibrium");
    check(std::abs(g.Volume()-g.initial)<g.initial*1.e-5,"spin mass");

    // Positive yaw acceleration pushes a point on the right toward -Y.
    for (Cell& c:g.cells) c={.1f,0,0,0};
    check(g.SetContainerMotion({0,0,0,2}),"apply angular acceleration");
    g.Advance(.001);
    check(g.cells[right].qy<-.0001f && g.cells[left].qy>.0001f,"angular acceleration direction");
    for (Cell& c:g.cells) c={.1f,.04f,0,0};
    check(g.SetContainerMotion({0,0,1,0}),"apply yaw");
    g.Advance(.001);
    check(g.cells[left+n/2].qy<-.00005f,"Coriolis direction for relative flow");
    check(!g.SetContainerMotion({0,0,NAN,0}) && g.motion.yawRate==1,"atomic invalid motion");
    g.Reset(Scene::Sink,n);
    check(!g.motion.Active(),"clear motion on reset");
    std::printf("sloshing %d  tilt %.6f expected %.6f  return %.6f  rotating drift %.2g\n",n,drop,head,reverse,drift);
}

static void spill(double duration)
{
    using namespace WaterLab::Slide;
    // Add a two-centimetre raised rim and a dry catch tray while preserving
    // the same cell centres as the viewing window in WaterLab.
    Grid g;
    g.Reset(Scene::Custom,124);
    g.dx=Pitch;
    constexpr float tray=-.18f;
    for (int i=0;i<int(g.cells.size());++i)
    {
        const double d=Distance(i%g.width,i/g.width,g.width,g.height);
        g.cells[i].bed=d<Radius ? -Fill : d<Radius+2 ? Rim : tray;
        g.cells[i].h=d<Radius ? Fill : 0.f;
    }
    g.initial=g.Volume();
    check(std::abs(g.initial-.1266608)<1.e-7,"tank fill");
    double caught=0,peak=0;
    for (int frame=0;frame<270;++frame)
    {
        const FStroke motion((frame+.5)/30.,duration);
        check(g.SetContainerMotion({motion.Acceleration,0,0,0}),"carriage acceleration");
        g.Advance(1./30.);
        double outside=0;
        for (const auto& c:g.cells)
        {
            if (c.bed==tray) outside+=c.h;
            else if (c.bed<0) peak=std::max(peak,double(c.h));
        }
        caught=std::max(caught,1000*outside*Pitch*Pitch);
        check(std::abs(g.Volume()-g.initial)<g.initial*1.e-5,"overtopping conserves mass");
    }
    check(g.added==0 && g.removed==0 && g.time>8.99,"closed tank and catch tray");
    if (duration==1.8) check(peak>.29 && peak<.33 && caught==0,"no spill on a gentle stroke");
    else check(peak>Fill+Rim && caught>.08 && caught<.25,"fast stroke sends water over both rim cells");
    std::printf("stroke %.2f s  crest depth %.5f m  caught %.6f L\n",duration,peak,caught);
}

static void buoyancy()
{
    constexpr double pi=std::numbers::pi, r=.2, sphere=4*pi*r*r*r/3;
    auto near=[](double a,double b) { return std::abs(a-b)<1.e-13; };
    check(ImmersedVolume(r,1,0)==0 && ImmersedVolume(r,1,.7)==0,"dry support");
    check(ImmersedVolume(r,-.3,1)==0 && ImmersedVolume(0,0,1)==0,"support below bed or empty");
    check(near(ImmersedVolume(r,.5,1),sphere),"fully immersed volume");
    check(near(ImmersedVolume(r,.5,.5),sphere/2),"surface bisects sphere");
    check(near(ImmersedVolume(r,0,1),sphere/2),"bed bisects sphere");
    check(near(ImmersedVolume(r,.5,.4),pi*.01*(r-.1/3)),"shallow spherical cap");
    check(near(ImmersedVolume(r,.05,.1),sphere-2*pi*.15*.15*(r-.15/3)),"thin water slice");
    check(ImmersedVolume(r,.5,NAN)==0 && ImmersedVolume(r,INFINITY,1)==0,"nonfinite support");
    check(SphereLoad(r,.5,1,1000,9.81,6,10,0).lift==0,"invalid force step");
    check(SphereLoad(r,.5,1,1000,9.81,600,1,.1).drag<=10,"drag step bound");
    auto moment=[](double angle)
    {
        double torque=0;
        for (double y : {-.5,.5})
        {
            const auto load=SphereLoad(.2,1+y*std::sin(angle),1,1000,9.81,6,10,1./60.);
            torque+=y*std::cos(angle)*load.lift;
        }
        return torque;
    };
    check(moment(0)==0 && moment(.1)<0 && near(moment(.1),-moment(-.1)),"restoring roll moment");
    for (int hz : {30,60,120})
    {
        // Half-density sphere dropped from 30 cm above the surface.
        const double dt=1./hz, mass=sphere*500, gravity=9.81;
        double z=.5,vz=0,vx=-.5,lowest=1;
        for (int i=0;i<6*hz;++i)
        {
            const auto f=SphereLoad(r,1+z,1,1000,gravity,6,mass,dt);
            vz+=dt*((f.lift-vz*f.drag)/mass-gravity);
            vx+=dt*(.75-vx)*f.drag/mass;
            z+=dt*vz;
            lowest=std::min(lowest,z);
        }
        check(lowest<-.08 && lowest>-.6 && std::abs(z)<1.e-5 && std::abs(vz)<1.e-4,"floating draft");
        check(std::abs(vx-.75)<1.e-6,"entrainment in a current");
        std::printf("float %d Hz  draft error %.6g m  minimum centre %.4f m  current %.5f m/s\n",hz,z,lowest,vx);
    }
}

// Independent exhaustive check in metres. Use cross products to solve for
// the two barycentric weights and the distance along the entire segment.
static double allTriangles(const Grid& g,TracePoint a,TracePoint b)
{
    using V=TracePoint;
    auto sub=[](V p,V q){return V{p.x-q.x,p.y-q.y,p.z-q.z};};
    auto cross=[](V p,V q){return V{p.y*q.z-p.z*q.y,p.z*q.x-p.x*q.z,p.x*q.y-p.y*q.x};};
    auto dot=[](V p,V q){return p.x*q.x+p.y*q.y+p.z*q.z;};
    const V d=sub(b,a);
    const auto vertex=[&](int i)
    {
        const auto& c=g.cells[i];
        return V{(i%g.width+.5-g.width*.5)*g.dx,(i/g.width+.5-g.height*.5)*g.dx,double(c.bed)+c.h};
    };
    double best=2;
    const auto test=[&](int i,int j,int k)
    {
        const V p=vertex(i), e=sub(vertex(j),p), f=sub(vertex(k),p), v=sub(a,p);
        const V r=cross(d,f), s=cross(v,e);
        const double det=dot(e,r);
        if (std::abs(det)<1.e-15) return;
        const double u=dot(v,r)/det, w=dot(d,s)/det, t=dot(f,s)/det;
        if (u<0 || w<0 || u+w>1 || t<0 || t>1 || t>=best) return;
        if ((1-u-w)*g.cells[i].h+u*g.cells[j].h+w*g.cells[k].h>SurfaceDepth) best=t;
    };
    for (int y=0;y<g.height-1;++y)
    for (int x=0;x<g.width-1;++x)
    {
        const int i=y*g.width+x;
        test(i,i+g.width,i+1);
        test(i+1,i+g.width,i+g.width+1);
    }
    return best>1 ? -1 : best;
}

static void surfaceTraces()
{
    Grid g;
    g.width=g.height=2;
    g.dx=.5f;
    g.cells={{1,1,2,0},{1,2,0,.25f},{1,0,-2,.5f},{1,1,1,.75f}};
    const auto cast=[&](TracePoint a,TracePoint b){return TraceSurface(g,ClipSurfacePath(g,a,b));};
    auto hit=cast({-.125,-.125,2},{-.125,-.125,0});
    check(hit.height==1.1875 && hit.depth==1 && hit.slopeX==.5 && hit.slopeY==1,"inclined plane");
    check(hit.fraction==.40625 && hit.vx==1 && hit.vy==.5,"trace interpolation");
    check(cast({.25,.25,0},{.25,.25,1.75}).fraction==1,"rising to final corner");
    check(cast({-.25,-.25,1},{.25,.25,0}).fraction==0,"start on surface");
    check(cast({0,0,0},{0,0,-1}).fraction<0,"underwater miss");
    check(cast({.26,0,2},{.26,0,0}).fraction<0,"outside footprint");
    check(cast({1,0,1.875},{-1,0,.875}).fraction<0,"coplanar ambiguity");
    check(cast({.75,-.25,1.75},{-.25,.75,1.75}).fraction==.5,"single corner touch");
    check(cast({.75,-.25,2},{-.25,.75,2}).fraction<0,"above corner");
    check(cast({0,0,1},{0,0,1}).fraction<0,"zero segment");
    check(cast({NAN,0,2},{0,0,0}).fraction<0,"NaN segment");
    g.cells={{1},{2},{2},{1}};
    hit=cast({.25,.25,1.5},{-.25,-.25,1.5});
    check(hit.fraction==.25 && hit.slopeX==-2 && hit.slopeY==-2,"nearest of two crossings");
    hit=cast({-1.e6,-1.e6,1.5},{1.e6,1.e6,1.5});
    check(std::abs(hit.fraction-(1.e6-.125)/2.e6)<1.e-12 && hit.slopeX==2,"long clipped segment");
    g.cells={{0},{0},{0},{SurfaceDepth}};
    check(cast({.25,.25,1},{.25,.25,-1}).fraction<0,"dry film");
    g.cells[3]={.5f,.25f,-.125f,3};
    check(cast({-.1,-.1,5},{-.1,-.1,-1}).fraction<0,"dry face");
    hit=cast({.125,.125,5},{.125,.125,-1});
    check(hit.depth==.25 && hit.height==1.75 && hit.vx==.25 && hit.vy==-.125,"wet bank");

    // Sloping dry banks, non-square grids, high relief, long horizontal
    // segments, vertical samples and paths entering through every edge.
    unsigned seed=8101;
    const auto rng=[&]() { seed=seed*1664525u+1013904223u; return seed/4294967296.; };
    int count=0;
    for (int n : {16,25,48})
    {
        g.Reset(Scene::Lake,n);
        for (auto& cell : g.cells)
        {
            cell.bed=float(4*rng()-2);
            cell.h=rng()<.4 ? 0 : float(rng());
        }
        const auto point=[&]() {return TracePoint{(rng()-.5)*28,(rng()-.5)*22,rng()*8-4};};
        for (int j=0;j<1200;++j)
        {
            const auto a=point();
            auto b=point();
            if (j%7==0) { b.x=a.x; b.y=a.y; }
            else if (j%5==0) b.z=a.z;
            const double ref=allTriangles(g,a,b);
            hit=cast(a,b);
            check(std::abs(ref-hit.fraction)<1.e-9,"trace versus exhaustive search");
            if (hit.fraction>=0)
            {
                ++count;
                check(std::abs(hit.height-std::lerp(a.z,b.z,ref))<1.e-8,"height at trace hit");
            }
        }
    }
    check(count>500,"trace stress coverage");
    std::printf("traces 3600 paths  %d hits  exhaustive triangle agreement\n",count);
}

static void entrainedAir()
{
    // Check the published balance directly, not the closed form in the plugin.
    float last=0;
    for (const float r : {.0005f,.00125f,.0035f,.005f})
    {
        const float v=Air::RiseSpeed(r);
        const float lift=4.f/3*3.14159265f*r*r*r*1000*9.81f;
        const float drag=.001f*r*(6*3.14159265f+.5f*3.14159265f*1000*r*v/.001f)*v;
        check(std::abs(drag/lift-1)<1.e-4f && v>last,"larger bubbles rise faster in balance");
        last=v;
    }
    // Integrate r^-3 numerically for the area share and packed thickness.
    double area=0, fine=0, volume=0;
    constexpr int bins=45000;
    for (int i=0;i<bins;++i)
    {
        const double r=.0005+(i+.5)*.0045/bins, n=1/(r*r*r);
        area+=n*r*r;
        volume+=n*r*r*r;
        if (r<.002) fine+=n*r*r;
    }
    check(std::abs(Air::FineShare()-fine/area)<1.e-5,"area share of fine bubbles");
    check(std::abs(Air::LayerThickness()/(.9068997*4/3*volume/area)-1)<1.e-5,"one packed layer");
    check(Air::TargetLoad(Air::Aeration(.8f,0),1)==0 && Air::TargetLoad(Air::Aeration(.9f,0),1)>0,"entrainment threshold");
    check(Air::Aeration(2,3)>Air::Aeration(2,0) && Air::Aeration(2,-3)==Air::Aeration(2,3),"creases entrain more air");
    std::printf("air    rise %.4f %.4f m/s  fine %.4f  layer %.4f mm\n",
        Air::RiseSpeed(.00125f),Air::RiseSpeed(.0035f),Air::FineShare(),1000*Air::LayerThickness());

    // The largest load fills 30% of the top 6.25 cm, or all of a thinner sheet.
    check(std::abs(Air::TargetLoad(100,.05f)*Air::LayerThickness()-.015f)<1.e-6f &&
          std::abs(Air::TargetLoad(1.e6f,4)*Air::LayerThickness()-.01875f)<1.e-6f,"largest air fraction");
    // Hold a converging current still. The load must not depend on frame rate.
    const auto Churn=[](float drop,int steps)
    {
        Grid g;
        g.Reset(Scene::Lake,32);
        g.dx=.25f;
        for (int j=0;j<int(g.cells.size());++j)
        {
            const float u=1.5f-drop*(j%g.width-8);
            g.cells[j]={.4f,.4f*u,0,-.4f};
        }
        PortableFoam foam;
        foam.Reset(g);
        const double start=g.time;
        for (int n=1;n<=steps;++n) { g.time=start+.5*n/steps; foam.Update(g); }
        const int i=g.height/2*g.width+8;
        return std::array<float,2>{foam.Submerged(i),foam[i]};
    };
    // Cells of 25 cm see 40% of the rate across one eddy. A drop of 0.05 m/s
    // per cell is 0.5/s there, one of 0.15 is 1.5/s and one of 0.5 is 5/s.
    check(Churn(.05f,8)[0]==0,"a gentle convergence stays clear");
    check(Churn(.15f,8)[0]>0,"a coarse grid still finds the eddies it averaged away");
    check(Air::EddyGain(.01f)==1 && Air::EddyGain(.0625f)==1 && std::abs(Air::EddyGain(.25f)-2.519842f)<1.e-5f,"eddy gain");
    // Sample one inertial-range flow, u ~ x^(1/3), at two cell sizes. Without
    // the gain they disagree by a factor of 1.6.
    const auto Rate=[](float dx){return Air::EddyGain(dx)*std::cbrt(2*dx)/(2*dx);};
    check(std::abs(Rate(.125f)/Rate(.0625f)-1)<1.e-5f && std::abs(Rate(.25f)/Rate(.0625f)-1)<1.e-5f,"entrainment is independent of cell size");
    check(Air::EddyGain(2.5f,0)==1 && Air::EddyGain(2.5f,.125f)==2.5f,"no eddies to restore in a thin sheet");
    check(Air::EddyGain(.5f)==Air::EddyGain(2) && std::abs(Air::EddyGain(2)-4)<1.e-5f,"a mean flow gains no more eddies");
    check(Air::ExposedShare(.01f)==1 && std::abs(Air::ExposedShare(1)-.5f)<1.e-6f,"exposed bubbles");
    {
        // On a 1 cm grid a crease lowers the churn needed to fold air under.
        const auto Crease=[](float dip)
        {
            Grid g;
            g.Reset(Scene::Lake,32);
            g.dx=.01f;
            for (int j=0;j<int(g.cells.size());++j)
            {
                const float u=1.2f-.004f*(j%g.width-8);
                g.cells[j]={.06f,.06f*u,0,-.06f};
            }
            const int i=g.height/2*g.width+8;
            g.cells[i]={.06f-dip,(.06f-dip)*1.2f,0,-.06f};
            PortableFoam foam;
            foam.Reset(g);
            g.time+=1./30;
            foam.Update(g);
            return foam.Submerged(i);
        };
        check(Crease(0)==0 && Crease(.003f)>0,"a crease helps to fold air under");
    }
    // 0.2 m/s per cell turns over at 2/s. A full load at 5/s is harder to follow.
    const auto slow=Churn(.2f,15), fast=Churn(.2f,240), full=Churn(.5f,15), dense=Churn(.5f,240);
    std::printf("churn  bubbles %.4f foam %.4f at 30 Hz, %.4f %.4f at 480 Hz\n",slow[0],slow[1],fast[0],fast[1]);
    std::printf("       bubbles %.4f foam %.4f at 30 Hz, %.4f %.4f at 480 Hz, full\n",full[0],full[1],dense[0],dense[1]);
    check(std::abs(full[0]/dense[0]-1)<.06f && std::abs(full[1]/dense[1]-1)<.1f,"a full load follows the frame rate closely");
    check(fast[0]>.02f && std::abs(slow[0]/fast[0]-1)<.06f && std::abs(slow[1]/fast[1]-1)<.06f,"load is independent of the frame rate");

    // Load a pool, let it rest, then follow the bubbles up at two step sizes.
    const auto Settle=[](float seconds,int steps,float depth)
    {
        Grid g;
        g.Reset(Scene::Lake,32);
        std::fill(g.cells.begin(),g.cells.end(),Cell{depth,0,0,-depth});
        check(g.StartPour({.5f,.5f,.8f,1,1,.05f,.4f}),"plunging pour");
        PortableFoam foam;
        foam.Reset(g);
        g.time=g.pour.LastImpact();
        foam.Update(g);
        const int i=g.height/2*g.width+int(g.pour.x0)+2;
        const float loaded=foam.Submerged(i), before=foam[i];
        const double start=g.time;
        for (int n=1;n<=steps;++n) { g.time=start+double(seconds)*n/steps; foam.Update(g); }
        return std::array<float,4>{loaded,foam.Submerged(i),before,foam[i]};
    };
    const auto one=Settle(.4f,1,.5f), many=Settle(.4f,64,.5f), thin=Settle(.4f,1,.1f);
    check(one[0]>.05f && one[1]<one[0] && one[1]>0,"bubbles stay down for a while");
    check(std::abs(one[1]-many[1])<2.e-5f,"rise is independent of the frame rate");
    check(std::abs(one[3]-many[3])<.002f,"foam arrival converges");
    check(thin[1]/thin[0]<.7f*one[1]/one[0],"shallow water clears first");
    const auto pause=Settle(4,1,.5f), frames=Settle(4,240,.5f);
    check(std::abs(pause[3]-frames[3])<.002f,"bubbles also burst during a long pause");
    {
        // A steady fall must not store more bubbles than its foam can cover.
        Grid g;
        g.Reset(Scene::Lake,32);
        std::fill(g.cells.begin(),g.cells.end(),Cell{.5f,0,0,-.5f});
        check(g.StartPour({.5f,.5f,.8f,1,1,.4f,10}),"steady pour");
        PortableFoam foam;
        foam.Reset(g);
        const int i=g.height/2*g.width+int(g.pour.x0)+2;
        float most=0;
        for (int n=1;n<=300;++n) { g.time=g.pour.FirstImpact()+n/30.; foam.Update(g); most=std::max(most,foam.Submerged(i)); }
        std::printf("bubbles under a steady pour %.3f\n",most);
        check(most>.05f && most<1,"a steady pour fills one layer at most");
    }
    const auto late=Settle(60,1,.5f);
    check(late[1]==0 && late[3]>=0 && late[3]<=1,"a long pause leaves no hidden load");
    std::printf("bubbles loaded %.3f  after 0.4 s %.3f  foam %.3f, %.3f refined\n",one[0],one[1],one[3],many[3]);
}

static void portableFoam()
{
    Grid g;
    g.Reset(Scene::Lake,32);
    PortableFoam foam;
    // A fast, uniform sheet does not turn white just because it is fast.
    const Cell sheet{.12f,.24f,0,0};
    std::fill(g.cells.begin(),g.cells.end(),sheet);
    const int i=g.height/2*g.width+g.width/2;
    foam.Reset(g);
    g.time=.4;
    foam.Update(g);
    for (int j=0;j<int(g.cells.size());++j) check(foam[j]==0 && foam.Submerged(j)==0,"clear uniform current");

    // Compress one crest. Foam is advected independently of the momentum.
    g.cells[i+1].qx=-sheet.qx;
    g.time+=.1;
    const auto state=Checkpoint::Encode(g);
    foam.Update(g);
    check(Checkpoint::Encode(g)==state,"foam must not alter water state");
    const float crest=foam[i];
    const float under=foam.Submerged(i);
    std::printf("whitecap foam %.4f, %.4f below\n",crest,under);
    check(crest>.05f && crest+under>.25f && crest<=1 && foam[i+1]==0,"local whitecap");
    const float cover=foam.Cover(i,g.cells[i].h);
    check(cover>crest && cover<1-(1-crest)*std::exp(-under) && foam.Cover(i+1,g.cells[i+1].h)==foam[i+1],"exposed bubbles whiten a crest");
    foam.Update(g);
    check(foam[i]==crest && foam.Submerged(i)==under,"no foam change on pause");
    g.cells[i+1]=sheet;
    g.time+=.5*g.dx/2;
    foam.Update(g);
    // Half of the raft and half of the bubbles arrive, and some of those surface.
    const float moved=.5f*g.dx/2, still=foam.Submerged(i+1);
    // They burst no faster than a raft that was there for the whole step.
    const auto Bounds=[](float value,float before,float arrived,float seconds)
    {
        const float fade=std::exp(-seconds/1.75f);
        const float risen=Air::RaftShare*arrived;
        return value>1-(1-before*fade)*std::exp(-risen*fade)-2.e-6f &&
               value<1-(1-before*fade)*std::exp(-risen)+2.e-6f;
    };
    const float carried=foam[i+1];
    check(still>0 && still<.5f*under && Bounds(carried,.5f*crest,.5f*under-still,moved),"half-cell foam transport");
    std::fill(g.cells.begin(),g.cells.end(),Cell{.25f,0,0,0});
    g.cells[i].h=0;
    g.time+=.8;
    foam.Update(g);
    check(foam[i]==0 && foam.Submerged(i)==0 &&
          Bounds(foam[i+1],carried,still-foam.Submerged(i+1),.8f),"dry cutoff and lifespan");
    g.time=0;
    foam.Update(g);
    check(foam[i+1]==0 && foam.Submerged(i+1)==0,"no stale foam on rewind");

    // Run-up on an incline. This sheet has constant velocity, so a
    // compression-only detector misses the thin, aerated leading edge.
    for (const float speed : {1.f,-1.f,0.f})
    {
        g.Reset(Scene::Custom,32);
        g.dx=.25f;
        for (int j=0;j<int(g.cells.size());++j)
        {
            const float h=std::clamp(.09f-.05f*(j%g.width-g.width/2),.01f,.33f);
            g.cells[j]={h,h*speed,0,-h};
        }
        g.initial=g.Volume();
        foam.Reset(g);
        g.time=.2;
        const auto before=Checkpoint::Encode(g);
        foam.Update(g);
        check(!before.empty() && Checkpoint::Encode(g)==before,"shore foam leaves the field alone");
        if (speed>0) check(foam[i]>.15f && foam[i-8]==0,"foam builds on run-up");
        else check(foam[i]==0,"no new bubbles in a resting or receding sheet");
    }

    // A partial-cell pour does not foam before its leading edge lands.
    g.Reset(Scene::Lake,64);
    std::fill(g.cells.begin(),g.cells.end(),Cell{.25f,0,0,0});
    check(g.StartPour({.5f,.5f,.8f,1,.08f,.01f,.1f}),"narrow pour");
    foam.Reset(g);
    g.time=g.pour.FirstImpact();
    foam.Update(g);
    const int impact=(g.height/2)*g.width+int(g.pour.x0)+1;
    check(foam[impact]==0,"no early foam");
    g.time+=.25;
    foam.Update(g);
    const float dose=.1f*5*Air::SourceScale*g.pour.signal*std::min(1.f,g.pour.depthRate)*.04f/g.dx;
    // Bubbles held back in the pool must account for the missing foam.
    const float total=dose*std::log(2.f), held=foam.Submerged(impact);
    check(held>0 && foam[impact]<=1-std::exp(held-total)+1.e-6f &&
          foam[impact]>1-std::exp((held-total)*std::exp(-.25f/1.75f))-1.e-6f &&
          foam[impact-g.width]==foam[impact] && foam[impact+g.width]==0,"space-time foam footprint");
    foam.Reset(g);
    check(foam[impact]==0,"reset clears foam");
    std::printf("foam   crest %.3f  transported %.3f  impact dose %.3f\n",crest,carried,dose);
}

static void wakeFoam()
{
    // Hold the solver still to isolate aeration due to the moving hull.
    // A long step must cover every cell crossed, without seeding bubbles
    // beyond the bow, on the dry bank or ahead of the departure.
    Grid g;
    g.Reset(Scene::Lake,96);
    std::fill(g.cells.begin(),g.cells.end(),Cell{.7f,0,0,-.7f});
    PortableFoam foam;
    foam.Reset(g);
    const WakeSource trip{.25f,.5f,.75f,.5f,2,2.4f,1,.235f};
    check(g.wake.Begin(trip,1,g.width,g.height,g.dx),"portable wake source");
    const int row=g.width*(g.height/2);
    g.cells[row+36].h=0;
    const auto water=Checkpoint::Encode(g);
    g.time=1;
    foam.Update(g);
    check(foam[row+35]==0,"no foam before departure");
    g.time=2;
    const auto secondsTwo=Checkpoint::Encode(g);
    foam.Update(g);
    check(Checkpoint::Encode(g)==secondsTwo && secondsTwo!=water,"wake foam leaves the field alone");
    for (int x=30;x<43;++x) check(foam[row+g.width*2+x]>.4f,"swept wake foam");
    check(foam[row+60]==0 && foam[row+11]==0 && foam[row+g.width*7+30]==0 && foam[row+36]==0,"bounded wake footprint");
    for (int i=0;i<30;++i)
    {
        g.time+=1./30.;
        foam.Update(g);
    }
    const int band=row+g.width*5+34;
    const float left=foam[band], right=foam[row-g.width*6+34];
    std::printf("wake foam  spread %.3f %.3f\n",left,right);
    check(left>.06f && std::abs(left-right)<1.e-4f,"wake separates on both sides");
    g.time+=4;
    foam.Update(g);
    // Bubbles below the wake keep feeding it, so allow two lifespans to fade.
    const float faded=foam[band], below=foam.Submerged(band);
    g.time+=4;
    foam.Update(g);
    std::printf("wake foam  after 4 s %.4f (%.4f below)  after 8 s %.4f\n",faded,below,foam[band]);
    check(faded<.35f*left && foam[band]<.02f,"foam clears after the boat leaves");
}

static void narrowChannel()
{
    // Only dry bank cells are removed. Spacing, brush footprints and all
    // wet faces must stay fixed when the domain is cropped about its center.
    const auto channel=[](int rows,bool limited)
    {
        Grid g;
        g.Reset(Scene::Custom,96,rows);
        g.dx=.125f;
        g.reconstructSurface=limited;
        for (int y=0;y<rows;++y)
        for (int x=0;x<g.width;++x)
        {
            Cell& c=g.cells[y*g.width+x];
            c.bed=.04f*std::sin(x*.2f)+std::max(0,std::abs(2*y+1-rows)-12)*.09f;
            c.h=std::max(0.f,.45f-c.bed);
        }
        g.initial=g.Volume();
        check(PaintDischarge(g,.1f,.5f,.6f,.08) && PaintDischarge(g,.9f,.5f,.6f,-.08),"channel flow");
        check(g.Impulse(.62f,.5f,.8f,.7f),"channel impulse");
        for (int i=0;i<120;++i) g.Advance(1./60);
        return g;
    };
    for (bool limited:{false,true})
    {
        const Grid full=channel(72,limited),narrow=channel(32,limited);
        check(full.Volume()==narrow.Volume() && full.added==narrow.added && full.removed==narrow.removed &&
              narrow.added>.15 && narrow.removed>.15,"cropped volume ledger");
        const int offset=full.width*(full.height-narrow.height)/2;
        for (size_t i=0;i<narrow.cells.size();++i)
        {
            const auto& a=full.cells[i+offset];
            const auto& b=narrow.cells[i];
            check(a.h==b.h && a.qx==b.qx && a.qy==b.qy && a.bed==b.bed,"cropped depth and momentum");
        }
    }
}

static void discharge()
{
    constexpr double pi=3.141592653589793;
    check(std::abs(Discharge::Disk{0,0,1}.Coverage(0,0)-pi/4)<1.e-12,"quarter disk");
    check(std::abs(Discharge::Disk{.5,.5,.4}.Coverage(0,0)-.16*pi)<1.e-12,"cell contains disk");
    check(Discharge::Disk{1,1,1}.Coverage(2,1)==0,"tangent cell stays untouched");
    for (int n : {32,65,96,288,512})
    {
        Grid g;
        g.Reset(Scene::Lake,n);
        for (const auto& p : {std::pair{.5f,.5f},std::pair{.945f,.5f},std::pair{.123f,.654f},
                              std::pair{0.f,0.f},std::pair{1.f,.5f}})
        {
            for (const double q : {1.755556,-.31,0.})
            {
                check(PaintDischarge(g,p.first,p.second,1.2f,q),"valid discharge");
                double total=0;
                for (float r : g.rates) total+=r;
                check(std::abs(total*g.dx*g.dx-q)<1.e-7,"discharge matches across widths and clipped edges");
            }
        }
        const double flow=.01*double(g.dx)*g.dx;
        check(PaintDischarge(g,.5f,.5f,g.dx*.01f,flow),"narrow source");
        const double start=g.Volume();
        g.Advance(.01);
        check(std::abs(g.added-.01*flow)<1.e-9 && std::abs(g.Volume()-start-g.added)<1.e-5,
              "subcell supply and volume");
        const auto prior=g.rates;
        const float bad=std::numeric_limits<float>::quiet_NaN();
        check(!PaintDischarge(g,.4f,.5f,.7f,30.) &&
              !PaintDischarge(g,.5f,.5f,0,1.) && !PaintDischarge(g,.5f,.5f,bad,1.) &&
              !PaintDischarge(g,-.01f,.5f,1,0.) && !PaintDischarge(g,.5f,1.2f,1,0.) &&
              !PaintDischarge(g,.5f,.5f,1,bad) && g.rates==prior,"invalid source is atomic");
        check(PaintDischarge(g,.21f,.5f,.3f,0.) && g.rates==prior,"clearing a disjoint disk leaves other rates");
    }
    Grid dry;
    dry.Reset(Scene::Custom,64);
    check(PaintDischarge(dry,.6f,.3f,1.2f,-.15),"dry drain request");
    dry.Advance(.05);
    check(dry.Volume()==0 && dry.removed==0,"dry drain cannot borrow");
    std::puts("discharge: clipped circles, subcell edits and total supply passed");
}

static void foamBench(Scene scene,int width)
{
    using Clock=std::chrono::steady_clock;
    using Ms=std::chrono::duration<double,std::milli>;
    Grid g;
    g.Reset(scene,width);
    PortableFoam foam;
    foam.Reset(g);
    std::array<double,240> solve,shade;
    double total=0;
    constexpr int warmup=60;
    for (int frame=-warmup;frame<int(solve.size());++frame)
    {
        const auto start=Clock::now();
        g.Advance(1./30.);
        const auto advanced=Clock::now();
        foam.Update(g);
        const auto finish=Clock::now();
        if (frame<0) continue;
        for (int i=0;i<int(g.cells.size());++i) total+=foam[i];
        solve[frame]=Ms(advanced-start).count();
        shade[frame]=Ms(finish-advanced).count();
    }
    check(total>0 && std::abs(g.time-10)<1.e-5,"foam benchmark coverage");
    std::sort(solve.begin(),solve.end());
    std::sort(shade.begin(),shade.end());
    std::printf("%s %d x %d  solve %.4f / %.4f ms  foam %.4f / %.4f ms (median / p95)  sum %.5f\n",
        Names[int(scene)],width,g.height,solve[119],solve[227],shade[119],shade[227],total);
}

static void checkpointBench(int width)
{
    using namespace Checkpoint;
    using Clock=std::chrono::steady_clock;
    using Ms=std::chrono::duration<double,std::milli>;
    Grid src,dst;
    src.Reset(Scene::River,width);
    src.breakers.Enable(src.width,src.height,src.dx,true);
    src.Advance(.05);
    Levels levels;
    std::array<double,11> save,load;
    for (size_t i=0;i<save.size();++i)
    {
        const auto start=Clock::now();
        auto bytes=Encode(src);
        const auto encoded=Clock::now();
        check(Decode(bytes,dst,levels),"benchmark decode");
        const auto restored=Clock::now();
        save[i]=Ms(encoded-start).count();
        load[i]=Ms(restored-encoded).count();
        check(bytes.size()==Detail::PacketSize(width,src.height,true) && Encode(dst,levels)==bytes,"benchmark round trip");
    }
    std::sort(save.begin(),save.end());
    std::sort(load.begin(),load.end());
    std::printf("%d x %d  %zu bytes  median encode %.3f ms  decode %.3f ms\n",
                width,src.height,Detail::PacketSize(width,src.height,true),save[5],load[5]);
}

static void rainfall()
{
    Grid g;
    check(!g.AddRainfall(1),"no rain on an empty grid");
    g.Reset(Scene::Drain,33,25);
    for (size_t i=0;i<g.cells.size();++i)
        g.cells[i]={i%2 ? 4.f : 0.f,.01f,.02f,.125f};
    g.rates[0]=-.1f;
    g.initial=g.Volume();
    RainGauge gauge;
    auto deposit=[&](float amount) { return g.AddRainfall(amount); };
    check(!g.AddRainfall(-.1f) && !g.AddRainfall(101) && !g.AddRainfall(NAN) &&
        !gauge.Advance(INFINITY,1,deposit) && !gauge.Advance(10,-1,deposit) &&
        !gauge.Advance(36,1,[](float){ return false; }) && g.added==0 &&
        gauge.remainderMm==0,"invalid or refused rain leaves both states alone");
    // At 4 m, adding 36 mm/h directly in 60 Hz frames loses the entire storm.
    for (int i=0;i<3600;++i) check(gauge.Advance(36,1./60,deposit),"catch steady rain");
    const double mm=std::floor(.6/RainGauge::StepMm)*RainGauge::StepMm;
    const auto& c=g.cells[1];
    check(g.cells[0].h==float(mm/1000) && c.h==4.f+float(mm/1000) &&
        std::abs(gauge.remainderMm+mm-.6)<1.e-10,"rain survives float rounding on deep and dry cells");
    check(c.qx==.01f && c.qy==.02f && c.bed==.125f && g.rates[0]==-.1f &&
        g.time==0 && g.removed==0,"vertical deposition leaves momentum, clocks, rates and bed alone");
    const double area=double(g.dx)*g.dx*g.cells.size();
    check(std::abs(g.Volume()-g.initial-g.added)<1.e-9 &&
        std::abs(g.added-area*mm/1000)<1.e-9,"one litre per square metre per mm");
    RainGauge burst;
    double caught=0;
    check(burst.Advance(36,60,[&](float d){ caught+=d; return true; }) && caught==mm &&
        burst.Advance(0,60,deposit) && std::abs(burst.remainderMm-gauge.remainderMm)<1.e-10,
        "pause, shelter and frame partition preserve fractional rain");
}

int main(int argc, char** argv)
{
    if (argc==2 && std::string(argv[1])=="--bench-foam")
    {
        foamBench(Scene::River,64);
        foamBench(Scene::Beach,96);
        return 0;
    }
    if (argc==2 && std::string(argv[1])=="--bench-checkpoints")
    {
        for (int width : {64,192,384,512}) checkpointBench(width);
        return 0;
    }
    if (argc==1)
    {
        optics();
        rainfall();
        const double error=standingWave(false);
        check(standingWave(true)<.5*error,"reduce standing wave error");
        for (int n : {32,65,96}) containerMotion(n);
        containerMotion(65,true);
        spill(1.8);
        spill(1.5);
        narrowChannel();
        discharge();
        entrainedAir();
        portableFoam();
        wakeFoam();
        surfaceTraces();
        buoyancy();
        checkpoints();
        outlets();
        convergence(false);
        convergence(true);
        limitedFront();
        impulse();
        breakers();
        swash();
        for (int n : {48,96,160}) oceanPulse(n);
        oceanPulse(96,true);
        oceanTide();
        riverMouth();
        for (int n : {64,128,192}) wakePass(n);
        for (int n : {32,65,128}) { pour(n,false); pour(n,true); }
        for (int n : {32,64,96})
            for (int i=0;i<7;++i) run(Scene(i),n,i==int(Scene::Beach)?240:120,nullptr,true);
        return 0;
    }
    if (argc==4 || argc==5)
    {
        auto number=[](std::string_view s,int& value,int low,int high)
        {
            const auto end=s.data()+s.size();
            auto result=std::from_chars(s.data(),end,value);
            return result.ec==std::errc{} && result.ptr==end && value>=low && value<=high;
        };
        const std::string_view size=argv[2];
        const auto sep=size.find_first_of("xX");
        int width=0,rows=0,frames=0;
        if (number(size.substr(0,sep),width,Grid::MinWidth,Grid::MaxExtent) &&
            (sep==size.npos || number(size.substr(sep+1),rows,Grid::MinHeight,Grid::MaxExtent)) &&
            number(argv[3],frames,0,1800))
        {
            for (int i=0;i<7;++i)
            {
                if (argv[1]!=std::string(Names[i])) continue;
                run(Scene(i),width,frames,argc==5?argv[4]:nullptr,false,rows);
                return 0;
            }
        }
    }
    std::fprintf(stderr, "usage: water [--bench-checkpoints | --bench-foam | scene width[xrows] frame_count [output.f32]]\n");
    return 2;
}
