#include "OpenWaterGPU.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterBreakerTest,"OpenWater.GPU.Breakers",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)
bool FWaterBreakerTest::RunTest(const FString&)
{
    if (!FWaterGPUJob::Supported()) return false;
    OpenWater::Grid GPU;
    GPU.Reset(OpenWater::Scene::Custom,65);
    GPU.dx=.125f;
    GPU.time=7200.125;
    for (int32 I=0;I<int32(GPU.cells.size());++I)
        GPU.cells[I]=I%GPU.width<=15 ? OpenWater::Cell{1.15f,1.61f,.23f,0} : OpenWater::Cell{.35f,0,0,0};
    GPU.initial=GPU.Volume();
    auto CPU=GPU;
    auto Stream=MakeShared<FWaterResident,ESPMode::ThreadSafe>();
    double Target=GPU.time;
    auto Step=[&](float Seconds,int32 Steps)
    {
        Target+=Seconds;
        CPU.Advance(Target-CPU.time,Steps);
        Stream->Advance(GPU,Seconds,Steps);
    };
    double Error=0,Field=0;
    auto Compare=[&]()
    {
        if (!TestTrue(TEXT("Breaker snapshot"),Stream->Snapshot(GPU))) return false;
        if (!TestTrue(TEXT("Breaker clock"),FMath::Abs(GPU.time-CPU.time)<=1.e-5)) return false;
        Error=FMath::Max(Error,FMath::Abs(GPU.Volume()-GPU.initial)/GPU.initial);
        if (!TestEqual(TEXT("Airborne count"),GPU.breakers.Count(),CPU.breakers.Count())) return false;
        for (int32 J=0;J<int32(GPU.breakers.slots.size());++J)
        {
            const auto A=GPU.breakers.slots[J],B=CPU.breakers.slots[J];
            if (A.mx!=B.mx || A.my!=B.my || FMath::Abs(A.age-B.age)>1.e-5 || FMath::Abs(A.level-B.level)>1.e-5)
            {
                AddError(FString::Printf(TEXT("Slot %d GPU (%g %g %g %g), CPU (%g %g %g %g)"),J,
                    A.mx,A.my,A.level,A.age,B.mx,B.my,B.level,B.age));
                return false;
            }
        }
        for (int32 I=0;I<GPU.width*GPU.height;++I)
        {
            const auto A=GPU.cells[I],B=CPU.cells[I];
            const double D=FMath::Abs(A.qx-B.qx)+FMath::Abs(A.qy-B.qy)+FMath::Abs(A.h-B.h);
            if (!FMath::IsFinite(D) || A.h<0) return false;
            Field=FMath::Max(Field,D);
        }
        return true;
    };
    // Activate with a debt on an existing resident simulation. The first
    // flight step must see the elapsed solver time, even in a short batch.
    Step(.1f,1);
    if (!TestTrue(TEXT("Initial debt"),Compare() && GPU.time<Target-.05)) return false;
    FWaterMeterSample Report;
    TestTrue(TEXT("Initial meter"),Stream->Reports.Dequeue(Report) && Report.FlyingParcels==0);
    for (auto* G : {&GPU,&CPU}) G->breakers.Enable(G->width,G->height,G->dx,true);
    Stream->NextMeter=0;
    Step(.001f,1);
    if (!TestTrue(TEXT("Launch sites and momentum"),Compare())) return false;
    const int32 Launches=GPU.breakers.Count();
    TestTrue(TEXT("Moving front breaks"),Launches>0);
    TestTrue(TEXT("Meter tracks both reservoirs"),Stream->Reports.Dequeue(Report) &&
        Report.FlyingParcels==Launches && FMath::Abs(Report.BreakDepth-GPU.breakers.AirDepth())<1.e-6 &&
        FMath::Abs(Report.Depth*GPU.dx*GPU.dx-GPU.Volume())<.0001);
    for (auto* G : {&GPU,&CPU}) G->breakers.Enable(G->width,G->height,G->dx,false);
    Step(0,0);
    if (!TestTrue(TEXT("Paused, retain jets"),Compare() && GPU.breakers.Count()==Launches)) return false;
    Step(.01f,2);
    if (!TestTrue(TEXT("Advance by solved time"),Compare() && GPU.breakers.Count()>0)) return false;
    // Reupload an explicit snapshot, then let the parcels meet moving water.
    Stream=MakeShared<FWaterResident,ESPMode::ThreadSafe>();
    Target=CPU.time;
    Step(0,0);
    if (!TestTrue(TEXT("Restore without relaunch"),Compare())) return false;
    for (int32 I=0;I<30;++I) Step(1.f/30,12);
    if (!TestTrue(TEXT("Airborne water returns"),Compare() && GPU.breakers.Count()==0)) return false;

    // Force concurrent landings in a single cell, with signed momentum.
    Stream=MakeShared<FWaterResident,ESPMode::ThreadSafe>();
    for (auto& C : GPU.cells) C={.6f,0,0,0};
    const int32 Centre=15*GPU.width+16;
    for (int32 J=0;J<int32(GPU.breakers.slots.size());++J)
    {
        const int32 Site=OpenWater::BreakingWaves::Site(J,GPU.width);
        const int32 X=16-Site%GPU.width,Y=15-Site/GPU.width;
        if (FMath::Abs(X)<=6 && FMath::Abs(Y)<=6)
            GPU.breakers.slots[J]={float(X*192),float(Y*192),.7f,.495f};
    }
    GPU.initial=GPU.Volume();
    Target=GPU.time;
    CPU=GPU;
    const int32 Arrivals=GPU.breakers.Count();
    Step(.005f,4);
    if (!TestTrue(TEXT("All simultaneous arrivals accounted for"),Compare() && Arrivals>24 &&
        GPU.breakers.Count()==0 && FMath::Abs(GPU.cells[Centre].h-.6f-Arrivals*768*GPU.breakers.Quantum)<1.e-5f)) return false;
    UE_LOG(LogTemp,Display,TEXT("Water breakers %d launched, %d at one landing, volume %.9g field %.9g"),
        Launches,Arrivals,Error,Field);
    TestTrue(TEXT("Depth and horizontal discharge match"),Field<.0005);
    TestTrue(TEXT("Closed volume"),Error<2.e-5);
    return true;
}
#endif
