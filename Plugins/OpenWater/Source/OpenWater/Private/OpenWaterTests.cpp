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
    OpenWater::Grid GPU;
    int32 Index;
    double Started = 0;
    TSharedPtr<FWaterGPUJob,ESPMode::ThreadSafe> Job;
public:
    FWaterCompareCommand(FAutomationTestBase* InTest,int32 I) : Test(InTest),Index(I) {}
    bool Update() override
    {
        if (!Job)
        {
            GPU.Reset(OpenWater::Scene(Index),67); // deliberately partial final group
            if (Index==2) GPU.BreakWall();
            Started=FPlatformTime::Seconds();
            Job=FWaterGPUJob::Dispatch(GPU,0.14f,32);
            return false;
        }
        if (!Job->Collect(GPU))
        {
            if (FPlatformTime::Seconds()-Started<15) return false;
            Test->AddError(TEXT("GPU readback timeout"));
            return true;
        }
        OpenWater::Grid CPU;
        CPU.Reset(OpenWater::Scene(Index),67);
        if (Index==2) CPU.BreakWall();
        CPU.Advance(0.14f,32);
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
        Test->TestTrue(TEXT("GPU mass"),FMath::Abs(GPU.Volume()+GPU.removed-GPU.initial-GPU.added)<GPU.initial*2.e-5);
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
    ADD_LATENT_AUTOMATION_COMMAND(FWaterBreachSequence(this));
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
            Stream->Advance(GPU,.05f,21,nullptr);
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
    Surface->Advance(Sample,0,0,nullptr);
    Surface->Advance(Sample,0,0,nullptr,nullptr,FVector4f(.32f,.47f,1.25f,1.8f));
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
    Surface->Advance(Sample,.2f,40,nullptr);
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
            Stream->Advance(CPU,1.f,2,nullptr); // intentionally under budget
            Indices={0,1,33,34,67*50-1,33};
            if (Batch==1)
                while (Indices.Num()<64) Indices.Add((Indices.Num()*53)%(67*50));
            Job=MakeShared<FWaterProbeJob,ESPMode::ThreadSafe>();
            Job->Dispatch(Stream,Indices);
            // Advance again before polling. The probe must sample the earlier frame.
            Stream->Advance(CPU,.1f,16,nullptr);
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
