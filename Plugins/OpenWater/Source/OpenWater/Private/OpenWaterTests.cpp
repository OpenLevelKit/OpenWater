#include "OpenWaterGPU.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterMathTest,"OpenWater.Simulation.Conservation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWaterMathTest::RunTest(const FString&)
{
    for (int32 I=0;I<7;++I)
    {
        OpenWater::Grid Grid;
        Grid.Reset(OpenWater::Scene(I));
        Grid.Advance(2.0,2048);
        TestTrue(TEXT("Duration"),Grid.time>1.99);
        TestTrue(TEXT("Volume"),FMath::Abs(Grid.Volume()+Grid.removed-Grid.initial-Grid.added)<Grid.initial*2.e-5);
        if (I==1) TestTrue(TEXT("Drain"),Grid.removed>0);
        if (I==2) TestTrue(TEXT("Breach"),Grid.broken && Grid.cells[24*64+42].h>0);
    }
    return true;
}

class FWaterCompareCommand : public IAutomationLatentCommand
{
    FAutomationTestBase* Test;
    OpenWater::Grid GPU, CPU;
    int32 Index, Slots;
    bool bPour;
    double Started = 0;
    TSharedPtr<FWaterGPUJob,ESPMode::ThreadSafe> Job;
public:
    FWaterCompareCommand(FAutomationTestBase* InTest,int32 I,int32 InSlots=32,bool bWithPour=false)
        : Test(InTest),Index(I),Slots(InSlots),bPour(bWithPour) {}
    bool Update() override
    {
        if (!Job)
        {
            GPU.Reset(OpenWater::Scene(Index),67); // deliberately partial final group
            if (Index==2) GPU.BreakWall();
            if (Index==5) { GPU.time=7200.25; GPU.SetWaveMaker({2,3,2,1.1f}); }
            if (bPour)
            {
                GPU.time=7200.375;
                GPU.dx=1.6f/GPU.width;
                GPU.StartPour({.23f,.481f,.046f,.37f,.021f,.00013f,.029f});
            }
            else if (GPU.scene==OpenWater::Scene::Custom)
            {
                // No initial signal anywhere. Even a source in the last partial
                // group must reach the final buffer when the first step finishes.
                GPU.rates.back()=.1f;
            }
            CPU=GPU;
            Started=FPlatformTime::Seconds();
            Job=FWaterGPUJob::Dispatch(GPU,0.14f,Slots);
            return false;
        }
        if (!Job->Collect(GPU))
        {
            if (FPlatformTime::Seconds()-Started<15) return false;
            Test->AddError(TEXT("GPU readback timeout"));
            return true;
        }
        CPU.Advance(0.14f,Slots);
        float Error=0;
        for (size_t I=0;I<GPU.cells.size();++I)
        {
            const auto A=CPU.cells[I], B=GPU.cells[I];
            const float E=FMath::Abs(A.h-B.h)+FMath::Abs(A.qx-B.qx)+FMath::Abs(A.qy-B.qy)+FMath::Abs(A.bed-B.bed);
            if (!FMath::IsFinite(E) || B.h<0) { Test->AddError(TEXT("Invalid GPU state")); return true; }
            Error=FMath::Max(E,Error);
        }
        Test->AddInfo(FString::Printf(TEXT("%s max cell L1 difference %.8g"),UTF8_TO_TCHAR(OpenWater::Names[Index]),Error));
        Test->TestTrue(TEXT("CPU/GPU fields agree"),Error<0.0001f);
        Test->TestTrue(TEXT("GPU duration"),FMath::Abs(GPU.time-CPU.time)<1.e-6);
        Test->TestTrue(TEXT("GPU mass"),FMath::Abs(GPU.Volume()+GPU.removed-GPU.initial-GPU.added)<(GPU.initial+GPU.added)*2.e-5);
        if (bPour)
        {
            Test->TestTrue(TEXT("Short diagnostic pour completed"),GPU.added>0 && FMath::Abs(GPU.added-CPU.added)<1.e-9);
        }
        else if (GPU.scene==OpenWater::Scene::Custom)
        {
            Test->TestTrue(TEXT("Dry source filled"),FMath::Abs(GPU.cells.back().h-.014f)<1.e-6f);
            Test->TestTrue(TEXT("Dry source ledger"),FMath::Abs(GPU.added-CPU.added)<1.e-8);
        }
        return true;
    }
};

class FWaterBreachSequence : public IAutomationLatentCommand
{
    FAutomationTestBase* Test;
    OpenWater::Grid GPU, CPU;
    int32 Batch = 0;
    double Start;
    TSharedPtr<FWaterGPUJob,ESPMode::ThreadSafe> Job;
public:
    explicit FWaterBreachSequence(FAutomationTestBase* InTest)
        : Test(InTest),Start(FPlatformTime::Seconds())
    {
        GPU.Reset(OpenWater::Scene::Sink);
        CPU.Reset(OpenWater::Scene::Sink);
    }

    bool Update() override
    {
        if (FPlatformTime::Seconds()-Start>30)
        {
            Test->AddError(TEXT("Breach sequence timed out"));
            return true;
        }
        if (!Job)
        {
            if (Batch==5)
            {
                Test->TestTrue(TEXT("No early spill"),GPU.cells[24*64+42].h==0);
                GPU.BreakWall();
                CPU.BreakWall();
            }
            Job=FWaterGPUJob::Dispatch(GPU,0.1f,32);
            CPU.Advance(0.1f,32);
            return false;
        }
        if (!Job->Collect(GPU)) return false;
        Job.Reset();
        ++Batch;
        Test->TestTrue(TEXT("Batch time"),FMath::Abs(GPU.time-0.1*Batch)<1.e-5);
        Test->TestTrue(TEXT("Batch mass"),FMath::Abs(GPU.Volume()-GPU.initial)<GPU.initial*2.e-5);
        if (Batch<20) return false;
        double Difference=0;
        for (size_t I=0;I<GPU.cells.size();++I)
            Difference+=FMath::Abs(GPU.cells[I].h-CPU.cells[I].h);
        const double Relative=Difference*GPU.dx*GPU.dx/GPU.initial;
        Test->AddInfo(FString::Printf(TEXT("Breach after 20 batches relative depth L1 %.8g"),Relative));
        Test->TestTrue(TEXT("Breach distribution"),Relative<0.001);
        Test->TestTrue(TEXT("Wet floor"),GPU.cells[24*64+42].h>0);
        return true;
    }
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterComputeTest,"OpenWater.GPU.Parity",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)
bool FWaterComputeTest::RunTest(const FString&)
{
    if (!FWaterGPUJob::Supported()) { AddWarning(TEXT("Requires SM5 compute")); return true; }
    for (int32 I=0;I<7;++I) ADD_LATENT_AUTOMATION_COMMAND(FWaterCompareCommand(this,I));
    for (int32 Count : {1,2,3,4,15,16})
        ADD_LATENT_AUTOMATION_COMMAND(FWaterCompareCommand(this,int32(OpenWater::Scene::Custom),Count));
    ADD_LATENT_AUTOMATION_COMMAND(FWaterCompareCommand(this,int32(OpenWater::Scene::Custom),32,true));
    ADD_LATENT_AUTOMATION_COMMAND(FWaterBreachSequence(this));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterPourTest,"OpenWater.GPU.Pour",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)
bool FWaterPourTest::RunTest(const FString&)
{
    if (!FWaterGPUJob::Supported()) return false;
    for (bool Cup : {true,false})
    {
        OpenWater::Grid GPU;
        GPU.Reset(OpenWater::Scene::Custom,67);
        GPU.dx=(Cup ? 1.6f : 16.f)/GPU.width;
        GPU.time=7200.375;
        const OpenWater::PourSource Source=Cup ? OpenWater::PourSource{.2f,.473f,.19f,.54f,.023f,.00035f,.521f}
            : OpenWater::PourSource{.21f,.474f,1.22625f,1.75f,1.83f,.62f,.821f};
        if (!TestTrue(TEXT("Begin finite pour"),GPU.StartPour(Source))) return false;
        const double Total=double(Source.flow)*Source.seconds;
        auto CPU=GPU;
        auto Stream=MakeShared<FWaterResident,ESPMode::ThreadSafe>();
        double MaxDepth=0,MaxMass=0;
        // Restrict the frame spanning first contact, then recover the debt.
        const int32 Stall=Cup ? 3 : 9;
        for (int32 Frame=0;Frame<32;++Frame)
        {
            Stream->Advance(GPU,.05f,Frame==Stall ? 1 : 32);
            if (!TestTrue(TEXT("Pour snapshot"),Stream->Snapshot(GPU))) return false;
            const double Lag=Stream->Scheduled-GPU.time;
            TestTrue(TEXT("Pour backlog"),Frame==Stall ? Lag>.001 : FMath::Abs(Lag)<1.e-5);
            CPU.Advance(GPU.time-CPU.time,64);
            const auto Volumes=GPU.pour.Volumes(GPU.time);
            const double Balance=GPU.Volume()+GPU.removed+Volumes.stored+Volumes.airborne-Total;
            MaxMass=FMath::Max(MaxMass,FMath::Abs(Balance)/Total);
            TestTrue(TEXT("Airborne water excluded from inflow"),FMath::Abs(GPU.added-Volumes.landed)<Total*2.e-5);
            double Difference=0;
            for (size_t I=0;I<GPU.cells.size();++I)
            {
                const auto& C=GPU.cells[I];
                if (!(C.h>=0 && FMath::IsFinite(C.h+C.qx+C.qy))) return false;
                Difference+=FMath::Abs(C.h-CPU.cells[I].h);
            }
            MaxDepth=FMath::Max(MaxDepth,Difference*GPU.dx*GPU.dx/Total);
        }
        TestTrue(TEXT("Delivery complete"),FMath::Abs(GPU.added-Total)<Total*2.e-5);
        TestTrue(TEXT("Pour volume conserved"),MaxMass<2.e-5);
        TestTrue(TEXT("Pour field matches reference"),MaxDepth<.001);
        AddInfo(FString::Printf(TEXT("Pour %s relative depth L1 %.8g, volume error %.8g"),
            Cup ? TEXT("cup") : TEXT("falls"),MaxDepth,MaxMass));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterWakeTest,"OpenWater.GPU.Wake",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)
bool FWaterWakeTest::RunTest(const FString&)
{
    if (!FWaterGPUJob::Supported()) return false;
    for (bool bCrossing : {false,true})
    {
        OpenWater::Grid GPU;
        GPU.Reset(OpenWater::Scene::Custom,bCrossing ? 97 : 128);
        GPU.dx=16.f/GPU.width;
        GPU.time=43200.375;
        GPU.drag=0;
        for (auto& C:GPU.cells) C={.5f,0,0,-.5f};
        GPU.initial=GPU.Volume();
        const OpenWater::WakeSource Track{.25f,bCrossing ? .31f : .5f,.75f,bCrossing ? .72f : .5f,2,2.4f,1,.24f};
        if (!GPU.wake.Begin(Track,GPU.time,GPU.width,GPU.height,GPU.dx)) return false;
        if (bCrossing)
        {
            if (!GPU.SetOcean({true,0,.04f,6}) ||
                !GPU.pour.Begin({.14f,.1f,.75f,1.3f,1,.02f,1.24f},GPU.time,GPU.width,GPU.height,GPU.dx)) return false;
        }
        auto Stream=MakeShared<FWaterResident,ESPMode::ThreadSafe>();
        auto CPU=GPU;
        for (int32 Frame=1;Frame<=45;++Frame)
        {
            // Start with a deliberate short budget. Check the completed
            // solution at t=1.5 and again after the moving pressure is gone.
            Stream->Advance(GPU,.0625f,Frame==1 ? 1 : 16);
            CPU.Advance(.0625,16);
            if (Frame!=24 && Frame!=45) continue;
            if (!Stream->Snapshot(GPU)) return false;
            TestTrue(TEXT("Wake clock"),FMath::Abs(GPU.time-CPU.time)<1.e-5);
            double Depth=0,Flux=0,Peak=0;
            for (size_t I=0;I<GPU.cells.size();++I)
            {
                const auto& A=CPU.cells[I];
                const auto& B=GPU.cells[I];
                if (!(B.h>=0 && FMath::IsFinite(B.h+B.qx+B.qy))) return false;
                Depth+=FMath::Abs(A.h-B.h);
                Flux+=FMath::Abs(A.qx-B.qx)+FMath::Abs(A.qy-B.qy);
                Peak=FMath::Max(Peak,FMath::Abs(double(B.h)-.5));
            }
            Depth/=GPU.cells.size();
            Flux/=GPU.cells.size();
            const double Error=FMath::Abs(GPU.Volume()+GPU.removed-GPU.initial-GPU.added)/GPU.initial;
            AddInfo(FString::Printf(TEXT("Wake %s frame %d mean depth error %.8g flux error %.8g balance %.8g peak %.6f"),
                bCrossing ? TEXT("oblique") : TEXT("axial"),Frame,Depth,Flux,Error,Peak));
            TestTrue(TEXT("Wake elevation and momentum"),Depth<.0002 && Flux<.001);
            TestTrue(TEXT("Wake balance"),Error<2.e-5);
            if (!bCrossing)
            {
                TestTrue(TEXT("No wake volume sources"),GPU.added==0 && GPU.removed==0);
                if (Frame==24) TestTrue(TEXT("Visible wave field"),Peak>.05);
            }
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterOceanTest,"OpenWater.GPU.Ocean",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)
bool FWaterOceanTest::RunTest(const FString&)
{
    if (!FWaterGPUJob::Supported()) return false;
    enum class EScenario { Pulse, River, Tide, Dry };
    for (auto Scenario : {EScenario::Pulse,EScenario::River,EScenario::Tide,EScenario::Dry})
    {
        const bool bPulse=Scenario==EScenario::Pulse, bRiver=Scenario==EScenario::River;
        const bool bTide=Scenario==EScenario::Tide;
        const TCHAR* Name=bPulse ? TEXT("pulse") : bRiver ? TEXT("river") : bTide ? TEXT("tide") : TEXT("dry");
        OpenWater::Grid GPU;
        GPU.Reset(OpenWater::Scene::Custom,bPulse ? 96 : bRiver ? 64 : 65);
        GPU.dx=bPulse ? .25f : .125f;
        GPU.time=43200.375;
        if (bPulse) GPU.drag=0;
        for (int32 Y=0;Y<GPU.height;++Y)
        for (int32 X=0;X<GPU.width;++X)
        {
            auto& C=GPU.cells[Y*GPU.width+X];
            if (bPulse)
            {
                const float P=((X+.5f)*GPU.dx-6)/1.15f;
                C.h=1+.02f*FMath::Exp(-P*P);
                C.qx=-2*C.h*(FMath::Sqrt(OpenWater::Gravity*C.h)-FMath::Sqrt(OpenWater::Gravity));
                C.bed=-1;
            }
            else if (bRiver)
            {
                C={.5f,0,0,-.5f};
                if (X==GPU.width-2) GPU.rates[Y*GPU.width+X]=.4f;
            }
            else if (bTide)
            {
                C.bed=(Y-34)*.015625f;
                C.h=FMath::Max(0.f,-C.bed);
            }
        }
        GPU.initial=GPU.Volume();
        if (!GPU.SetOcean({true,Scenario==EScenario::Dry ? 1.f : 0.f,bTide ? .17f : 0.f,6.f})) return false;
        // Exercise the combined shader path with a second, delayed supply.
        if (bTide && !GPU.StartPour({.63f,.32f,.19f,.8f,.44f,.008f,.70f})) return false;
        auto Stream=MakeShared<FWaterResident,ESPMode::ThreadSafe>();
        auto CPU=GPU;
        const int32 Frames=bPulse ? 32 : bRiver ? 256 : bTide ? 96 : 8;
        for (int32 Frame=0;Frame<Frames;++Frame)
        {
            Stream->Advance(GPU,.125f,16);
            CPU.Advance(.125,32);
        }
        if (!TestTrue(TEXT("Open edge snapshot"),Stream->Snapshot(GPU))) return false;
        TestTrue(TEXT("Open edge clock"),FMath::Abs(GPU.time-CPU.time)<1.e-5);
        const double Scale=GPU.initial+GPU.added;
        if (!(Scale>0)) return false;
        double Delta=0;
        for (size_t I=0;I<GPU.cells.size();++I)
        {
            const auto& C=GPU.cells[I];
            if (!(C.h>=0 && FMath::IsFinite(C.h+C.qx+C.qy))) return false;
            Delta+=FMath::Abs(C.h-CPU.cells[I].h);
        }
        const double L1=Delta*GPU.dx*GPU.dx/Scale;
        const double Residual=FMath::Abs(GPU.Volume()+GPU.removed-Scale)/Scale;
        const double Exchange=FMath::Max(FMath::Abs(GPU.added-CPU.added),FMath::Abs(GPU.removed-CPU.removed))/Scale;
        const double Supply=bRiver ? 9.6 : 0;
        const double Net=GPU.removed-GPU.added+Supply;
        AddInfo(FString::Printf(TEXT("Ocean %s relative depth L1 %.8g balance %.8g exchange %.8g net %.8g"),
            Name,L1,Residual,Exchange,Net));
        TestTrue(TEXT("Ocean field matches CPU"),L1<.001);
        TestTrue(TEXT("Ocean balance"),Residual<2.e-5);
        TestTrue(TEXT("Ocean transport matches CPU"),Exchange<2.e-5);
        if (bRiver) TestTrue(TEXT("River reaches the ocean"),Net>.65*Supply && Net<1.05*Supply);
        if (bPulse)
        {
            double Peak=0;
            for (const auto& C : GPU.cells) Peak=FMath::Max(Peak,FMath::Abs(C.h-1.));
            TestTrue(TEXT("Pulse leaves the grid"),Peak<.001 && Net>0);
        }
        if (bTide) TestTrue(TEXT("Tidal exchange"),GPU.added>.2 && GPU.removed>.2);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterLedgerTest,"OpenWater.GPU.Ledger",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)
bool FWaterLedgerTest::RunTest(const FString&)
{
    if (!FWaterGPUJob::Supported()) return false;
    OpenWater::Grid GPU;
    GPU.Reset(OpenWater::Scene::Custom,65);
    GPU.dx=.1f;
    for (auto& Cell : GPU.cells) Cell.h=.25f;
    GPU.initial=GPU.Volume();
    const double Area=double(GPU.dx)*GPU.dx;
    constexpr float Flow=.08f;
    constexpr double Start=28800.375;
    GPU.time=Start;
    // A prior CPU run can have nonzero counters at handoff.
    const double BaseIn=.375,BaseOut=.125;
    GPU.added=BaseIn;
    GPU.removed=BaseOut;
    if (!GPU.StartPour({.19f,.5f,.21f,.64f,.8f,Flow,150.f})) return false;
    for (int32 Y=18;Y<30;++Y)
    for (int32 X=47;X<51;++X) GPU.rates[Y*GPU.width+X]=float(-Flow/(48*Area));
    auto Stream=MakeShared<FWaterResident,ESPMode::ThreadSafe>();
    double Peak=0,PeakMeter=0;
    int32 Reports=0;
    auto Error=[&](double T,double Added,double Removed,double Volume)
    {
        const double ExpectedIn=GPU.pour.Volumes(T).landed;
        const double ExpectedOut=(T-Start)*Flow;
        const double Scale=FMath::Max(GPU.initial,ExpectedOut);
        return FMath::Max3(FMath::Abs(Added-ExpectedIn),FMath::Abs(Removed-ExpectedOut),
            FMath::Abs(Volume+Removed-Added-GPU.initial))/Scale;
    };
    for (int32 Frame=1;Frame<=1200;++Frame)
    {
        Stream->Advance(GPU,.125f,12);
        if (Frame%100) continue;
        if (!TestTrue(TEXT("Ledger snapshot"),Stream->Snapshot(GPU))) return false;
        TestTrue(TEXT("No clock debt"),FMath::Abs(Stream->Scheduled-GPU.time)<1.e-5);
        Peak=FMath::Max(Peak,Error(GPU.time,GPU.added-BaseIn,GPU.removed-BaseOut,GPU.Volume()));
        FWaterMeterSample Report;
        while (Stream->Reports.Dequeue(Report))
        {
            ++Reports;
            PeakMeter=FMath::Max(PeakMeter,Error(Report.Seconds,
                Report.AddedDepth*Area,Report.RemovedDepth*Area,Report.Depth*Area));
        }
    }
    const double Added=GPU.added,Removed=GPU.removed;
    if (!TestTrue(TEXT("Repeat snapshot"),Stream->Snapshot(GPU))) return false;
    TestEqual(TEXT("No duplicate supply"),GPU.added,Added);
    TestEqual(TEXT("No duplicate drainage"),GPU.removed,Removed);
    AddInfo(FString::Printf(TEXT("Ledger 150 s, %d reports, snapshot error %.8g, meter error %.8g"),
        Reports,Peak,PeakMeter));
    TestTrue(TEXT("Repeated meter samples"),Reports>10);
    TestTrue(TEXT("Meter agrees with integrated supply"),PeakMeter<2.e-5);
    TestTrue(TEXT("Snapshots conserve long flow"),Peak<2.e-5);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterSlopeTest,"OpenWater.GPU.SurfaceReconstruction",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)
bool FWaterSlopeTest::RunTest(const FString&)
{
    if (!FWaterGPUJob::Supported()) return false;
    // The independent standing wave in Tests/water.cpp is aligned with X.
    // Excite both axes here so a row stride or orientation error is visible.
    OpenWater::Grid GPU;
    GPU.Reset(OpenWater::Scene::Custom,96);
    GPU.reconstructSurface=true;
    GPU.dx=.25f;
    GPU.drag=0;
    auto Shape=[&](int32 I)
    {
        const double K=2.*UE_DOUBLE_PI*GPU.dx/6.;
        return FMath::Cos(K*(I%GPU.width+.5))+.6*FMath::Cos(K*(I/GPU.width+.5));
    };
    for (int32 I=0;I<int32(GPU.cells.size());++I)
        GPU.cells[I].h=float(1.+.001*Shape(I));
    GPU.initial=GPU.Volume();
    auto Resident=MakeShared<FWaterResident,ESPMode::ThreadSafe>();
    auto CPU=GPU;
    const float Dt=float(6./FMath::Sqrt(9.81)/30.);
    for (int32 Frame=0;Frame<120;++Frame)
    {
        CPU.Advance(Dt);
        Resident->Advance(GPU,Dt,3);
    }
    if (!TestTrue(TEXT("Standing wave snapshot"),Resident->Snapshot(GPU))) return false;
    double Gain=0,Energy=0,Error=0;
    for (int32 I=0;I<int32(GPU.cells.size());++I)
    {
        const double S=Shape(I);
        Gain+=S*(GPU.cells[I].h-1)*1000;
        Energy+=S*S;
        Error+=FMath::Abs(GPU.cells[I].h-CPU.cells[I].h);
    }
    Gain/=Energy;
    Error*=1000./GPU.cells.size();
    AddInfo(FString::Printf(TEXT("Standing wave retained %.6f, mean depth difference %.6g mm"),Gain,Error));
    TestTrue(TEXT("Resolved wave retained"),Gain>.55 && Gain<1);
    TestTrue(TEXT("Standing wave CPU agreement"),Error<.01);
    TestTrue(TEXT("Standing wave volume"),FMath::Abs(GPU.Volume()/GPU.initial-1)<2.e-5);
    TestTrue(TEXT("Four complete periods"),FMath::Abs(GPU.time-CPU.time)<1.e-5);

    // Odd width, dry ledge and bed much higher than the wave. An open
    // boundary must account for the same flux used in the field update.
    GPU.Reset(OpenWater::Scene::Custom,65);
    GPU.dx=.125f;
    GPU.reconstructSurface=true;
    for (int32 I=0;I<int32(GPU.cells.size());++I)
    {
        auto& C=GPU.cells[I];
        C.bed=500.f+.009f*(I%GPU.width)+.032f*FMath::Sin(.36f*(I/GPU.width));
        C.h=FMath::Max(0.f,500.4f-C.bed);
    }
    GPU.initial=GPU.Volume();
    if (!GPU.SetOcean({true,500.4f,.065f,2}) ||
        !GPU.SetContainerMotion({.35f,-.26f,.34f,-.08f}) ||
        !GPU.SetWaveMaker({1.8f,1.9f,1.33f,1.24f})) return false;
    Resident=MakeShared<FWaterResident,ESPMode::ThreadSafe>();
    CPU=GPU;
    for (int32 Frame=0;Frame<32;++Frame)
    {
        CPU.Advance(.0625);
        Resident->Advance(GPU,.0625f,12);
    }
    if (!TestTrue(TEXT("Moving shore snapshot"),Resident->Snapshot(GPU))) return false;
    double L1=0;
    for (int32 I=0;I<int32(GPU.cells.size());++I)
    {
        const auto& C=GPU.cells[I];
        if (!(C.h>=0 && FMath::IsFinite(C.h+C.qx+C.qy))) return false;
        L1+=FMath::Abs(C.h-CPU.cells[I].h);
    }
    L1*=GPU.dx*GPU.dx/GPU.initial;
    const double Residual=FMath::Abs(GPU.Volume()+GPU.removed-GPU.initial-GPU.added)/GPU.initial;
    AddInfo(FString::Printf(TEXT("Reconstructed shore relative depth L1 %.8g, balance %.8g"),L1,Residual));
    TestTrue(TEXT("Moving shore clock"),FMath::Abs(GPU.time-CPU.time)<1.e-5);
    TestTrue(TEXT("Moving shore matches reference"),L1<.001);
    TestTrue(TEXT("Moving shore exchange"),Residual<2.e-5 && GPU.added>0 && GPU.removed>0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterSwashTest,"OpenWater.GPU.Swash",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)
bool FWaterSwashTest::RunTest(const FString&)
{
    if (!FWaterGPUJob::Supported()) return false;
    OpenWater::Grid GPU;
    GPU.Reset(OpenWater::Scene::Custom,96);
    GPU.dx=.25f;
    GPU.time=7200.375;
    for (int32 I=0;I<int32(GPU.cells.size());++I)
    {
        auto& C=GPU.cells[I];
        C.bed=FMath::Max(-1.65f,.17f*((I%GPU.width+.5f)*GPU.dx-16.8f));
        C.h=FMath::Max(0.f,-C.bed);
    }
    GPU.initial=GPU.Volume();
    if (!GPU.SetWaveMaker({3.6f,4.4f,4.5f,.65f})) return false;
    auto CPU=GPU;
    auto Stream=MakeShared<FWaterResident,ESPMode::ThreadSafe>();
    double Target=CPU.time;
    int32 Cycles=0;
    bool Up=false;
    double MaxDepthError=0,MaxVolumeError=0;
    for (int32 B=0;B<200;++B)
    {
        // Deliberately leave time debt on the GPU. Both paths must apply
        // the wave force at simulated time, including the following batch.
        const int32 Steps=B==0 ? 1 : 12;
        Target+=.1f;
        CPU.Advance(Target-CPU.time,Steps);
        Stream->Advance(GPU,.1f,Steps);
        if (B%4!=3) continue;
        if (!TestTrue(TEXT("Swash snapshot"),Stream->Snapshot(GPU))) return false;
        TestTrue(TEXT("Clock caught up"),FMath::Abs(GPU.time-Target)<1.e-5 && FMath::Abs(CPU.time-Target)<1.e-5);
        double Difference=0;
        float Front=0;
        for (int32 I=0;I<int32(GPU.cells.size());++I)
        {
            const auto& C=GPU.cells[I];
            if (!(C.h>=0 && FMath::IsFinite(C.h+C.qx+C.qy))) return false;
            Difference+=FMath::Abs(C.h-CPU.cells[I].h);
            if (I/GPU.width==GPU.height/2 && C.h>.02f) Front=(I%GPU.width+.5f)*GPU.dx;
        }
        if (Front>18) Up=true;
        if (Up && Front<17.6f) { ++Cycles; Up=false; }
        MaxDepthError=FMath::Max(MaxDepthError,Difference*GPU.dx*GPU.dx/GPU.initial);
        MaxVolumeError=FMath::Max(MaxVolumeError,FMath::Abs(GPU.Volume()-GPU.initial)/GPU.initial);
    }
    AddInfo(FString::Printf(TEXT("Swash cycles %d, relative depth L1 %.8g, volume error %.8g"),Cycles,MaxDepthError,MaxVolumeError));
    TestTrue(TEXT("Repeated run-up and retreat"),Cycles>=3);
    TestTrue(TEXT("Wave field matches reference"),MaxDepthError<.001);
    TestTrue(TEXT("Wave maker preserves mass"),MaxVolumeError<2.e-5 && GPU.added==0 && GPU.removed==0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterResidentTest,"OpenWater.GPU.Resident",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)
bool FWaterResidentTest::RunTest(const FString&)
{
    if (!FWaterGPUJob::Supported()) return false;
    for (int32 I=0;I<7;++I)
    {
        OpenWater::Grid CPU, GPU;
        CPU.Reset(OpenWater::Scene(I),67);
        GPU=CPU;
        auto Stream=MakeShared<FWaterResident,ESPMode::ThreadSafe>();
        for (int32 B=0;B<40;++B)
        {
            if (I==2 && B==10)
            {
                CPU.BreakWall();
                GPU.BreakWall();
                Stream->bDirty=true;
            }
            if (I==5 && (B==8 || B==22))
            {
                const int32 Center=25*67+18;
                CPU.rates[Center]=GPU.rates[Center]=B==8 ? 0.2f : -0.18f;
                Stream->bDirty=true;
            }
            CPU.Advance(.05f,21);
            Stream->Advance(GPU,.05f,21);
        }
        TestTrue(TEXT("CPU copy untouched during playback"),GPU.time==0 && GPU.added==0 && GPU.removed==0);
        if (!TestTrue(TEXT("Explicit snapshot"),Stream->Snapshot(GPU))) return false;
        double Error=0;
        for (size_t J=0;J<CPU.cells.size();++J)
        {
            const auto& A=GPU.cells[J];
            if (!(A.h>=0 && FMath::IsFinite(A.qx) && FMath::IsFinite(A.qy))) return false;
            Error+=FMath::Abs(A.h-CPU.cells[J].h);
        }
        Error*=GPU.dx*GPU.dx/GPU.initial;
        AddInfo(FString::Printf(TEXT("Resident %s relative depth L1 %.8g"),UTF8_TO_TCHAR(OpenWater::Names[I]),Error));
        TestTrue(TEXT("Resident depth"),Error<.001);
        TestTrue(TEXT("Resident duration"),FMath::Abs(GPU.time-CPU.time)<1.e-5);
        TestTrue(TEXT("Resident mass"),FMath::Abs(GPU.Volume()+GPU.removed-GPU.initial-GPU.added)<GPU.initial*2.e-5);
        TestTrue(TEXT("Inflow ledger"),FMath::Abs(GPU.added-CPU.added)<GPU.initial*2.e-5);
        TestTrue(TEXT("Drain ledger"),FMath::Abs(GPU.removed-CPU.removed)<GPU.initial*2.e-5);
    }
    OpenWater::Grid Reference, Sample;
    Reference.Reset(OpenWater::Scene::Lake,67);
    Sample=Reference;
    auto Surface=MakeShared<FWaterResident,ESPMode::ThreadSafe>();
    Surface->Advance(Sample,0,0);
    Surface->Advance(Sample,0,0,{},FVector4f(.32f,.47f,1.25f,1.8f));
    if (!TestTrue(TEXT("Impulse snapshot"),Surface->Snapshot(Sample))) return false;
    TestTrue(TEXT("Impulse adds no water"),Sample.Volume()==Sample.initial);
    TestTrue(TEXT("Impulse adds no time"),Sample.time==0);
    Reference.Impulse(.32f,.47f,1.25f,1.8f);
    float Peak=0;
    for (size_t I=0;I<Sample.cells.size();++I)
    {
        const auto& A=Sample.cells[I];
        const auto& B=Reference.cells[I];
        Peak=FMath::Max(Peak,FMath::Abs(A.qx)+FMath::Abs(A.qy));
        if (!(FMath::Abs(A.qx-B.qx)+FMath::Abs(A.qy-B.qy)<1.e-5f))
        {
            AddError(TEXT("GPU impulse differs from CPU"));
            return false;
        }
    }
    TestTrue(TEXT("Impulse generates momentum"),Peak>.1f);
    Surface->Advance(Sample,.2f,40);
    Reference.Advance(.2f,40);
    if (!TestTrue(TEXT("Ripple snapshot"),Surface->Snapshot(Sample))) return false;
    double Difference=0;
    for (size_t I=0;I<Sample.cells.size();++I)
        Difference+=FMath::Abs(Reference.cells[I].h-Sample.cells[I].h);
    TestTrue(TEXT("Wave matches CPU"),Difference*Sample.dx*Sample.dx/Sample.initial<1.e-5);
    TestTrue(TEXT("Wave conserves water"),FMath::Abs(Sample.Volume()-Sample.initial)<2.e-5*Sample.initial);
    return true;
}

class FWaterProbeSequence : public IAutomationLatentCommand
{
    FAutomationTestBase* Test;
    OpenWater::Grid CPU;
    TSharedPtr<FWaterProbeJob,ESPMode::ThreadSafe> Job;
    TArray<uint32> Indices;
    double Start=0;
    int32 Batch=0;
public:
    explicit FWaterProbeSequence(FAutomationTestBase* InTest) : Test(InTest) {}
    bool Update() override
    {
        if (!Job)
        {
            Start=FPlatformTime::Seconds();
            CPU.Reset(OpenWater::Scene::Dam,67);
            auto Stream=MakeShared<FWaterResident,ESPMode::ThreadSafe>();
            Stream->Advance(CPU,1.f,2); // intentionally under budget
            Indices={0,1,33,34,67*50-1,33};
            if (Batch==1)
                while (Indices.Num()<64) Indices.Add((Indices.Num()*53)%(67*50));
            Job=MakeShared<FWaterProbeJob,ESPMode::ThreadSafe>();
            Job->Dispatch(Stream,Indices);
            // Advance again before polling. The probe must sample the earlier frame.
            Stream->Advance(CPU,.1f,16);
            CPU.Advance(1,2);
            return false;
        }
        if (!Job->Collect())
        {
            if (FPlatformTime::Seconds()-Start<15) return false;
            Test->AddError(TEXT("Async probe timeout"));
            return true;
        }
        if (!Test->TestEqual(TEXT("Returned sample count"),Job->Result.Num(),Indices.Num())) return true;
        Test->TestTrue(TEXT("Time belongs to the probed frame"),FMath::Abs(CPU.time-Job->Seconds)<1.e-5);
        for (int32 I=0;I<Indices.Num();++I)
        {
            auto Cell=CPU.cells[Indices[I]];
            const float Inv=Cell.h>OpenWater::Dry ? 1.f/Cell.h : 0;
            const FVector4 Expected(Cell.h,Cell.qx*Inv,Cell.qy*Inv,Cell.bed);
            Test->TestTrue(TEXT("Matching ordered probe"),Job->Result[I].Equals(Expected,1.e-5));
        }
        Job.Reset();
        return ++Batch==2;
    }
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterProbeTest,"OpenWater.GPU.Probes",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)
bool FWaterProbeTest::RunTest(const FString&)
{
    if (!FWaterGPUJob::Supported()) return false;
    ADD_LATENT_AUTOMATION_COMMAND(FWaterProbeSequence(this));
    return true;
}
#endif
