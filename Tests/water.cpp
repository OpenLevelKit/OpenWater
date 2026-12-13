#include "OpenWaterGrid.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <fstream>

using namespace OpenWater;
static void check(bool pass, const char* message)
{
    if (!pass) { std::fprintf(stderr, "FAILED %s\n", message); std::exit(1); }
}

static double region(const Grid& g, float from)
{
    double sum = 0;
    for (int i = 0; i < int(g.cells.size()); ++i)
        if ((i % g.width + 0.5f) / g.width >= from) sum += g.cells[i].h;
    return sum*g.dx*g.dx;
}

static void run(Scene scene, int n, int frames, const char* dump, bool test)
{
    Grid g;
    g.Reset(scene,n);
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
static void convergence()
{
    double previous=1;
    for (int n : {32,64,128,256})
    {
        Grid g;
        g.Reset(Scene::Dam,n);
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
        std::printf("{\"scene\":\"ritter\",\"width\":%d,\"mean_depth_error_m\":%.6g}\n",n,error);
        check(std::abs(g.time-1)<1.e-6 && error<0.9*previous,"dam-break refinement");
        previous=error;
    }
    check(previous<0.02,"dam-break accuracy");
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
static void oceanPulse(int n)
{
    Grid start;
    start.Reset(Scene::Custom,n);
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

int main(int argc, char** argv)
{
    if (argc==1)
    {
        convergence();
        impulse();
        swash();
        for (int n : {48,96,160}) oceanPulse(n);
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
        int n = std::atoi(argv[2]), frames = std::atoi(argv[3]);
        for (int i=0;i<7;++i)
            if (argv[1]==std::string(Names[i]) && n>=16 && n<=512 && frames>=0 && frames<=1800)
            {
                run(Scene(i),n,frames,argc==5?argv[4]:nullptr,false);
                return 0;
            }
    }
    std::fprintf(stderr, "usage: water [scene width frame_count [output.f32]]\n");
    return 2;
}
