#include "OpenWaterGPU.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

class FWaterTraceSequence : public IAutomationLatentCommand
{
    FAutomationTestBase* Test;
    OpenWater::Grid CPU;
    TSharedPtr<FWaterProbeJob,ESPMode::ThreadSafe> Job;
    TArray<OpenWater::SurfacePath> Paths;
    double Start=0;
    int32 Batch=0;

    void Queue()
    {
        Start=FPlatformTime::Seconds();
        Paths.Reset();
        auto Add=[&](OpenWater::TracePoint A,OpenWater::TracePoint B)
        {
            Paths.Add(OpenWater::ClipSurfacePath(CPU,A,B));
        };
        auto Stream=MakeShared<FWaterResident,ESPMode::ThreadSafe>();
        if (Batch<2)
        {
            CPU.Reset(OpenWater::Scene::Dam,67);
            Stream->Advance(CPU,1.f,2); // Budget runs out before the requested time.
            CPU.Advance(1,2);
            Add({-9,.2,.55},{9,.2,.55});
            if (Batch==1)
            {
                Add({7,.1,.5},{-7,.1,.5});
                Add({7,.1,4},{7,.1,-2}); // dry
                Add({-3,0,1},{-3,0,0});
                Add({-3,0,0},{-3,0,1});
                Add({-3,0,1},{-4,0,1}); // coplanar
                Add({30,0,1},{29,0,0}); // outside
                Add({-1.e6,0,.45},{1.e6,0,.45});
                for (int32 I=0;Paths.Num()<64;++I)
                {
                    const double X=.021*I-.62;
                    Add({X,1.17,2},{X,.87,-.5});
                }
            }
        }
        else
        {
            // 512-wide diagonal traversal, nonzero clock and a raised,
            // sloping water plane with an exactly representable gradient.
            CPU.Reset(OpenWater::Scene::Lake,512);
            CPU.time=37.875;
            for (int32 I=0;I<CPU.width*CPU.height;++I)
            {
                const float Bed=500.f+(I%CPU.width+3*(I/CPU.width))/2048.f;
                CPU.cells[I]={.25f,.1875f,-.0625f,Bed};
            }
            Stream->Advance(CPU,0,0);
            const double X=(CPU.width-1)*CPU.dx*.5,Y=(CPU.height-1)*CPU.dx*.5;
            Add({X,Y,502},{X,Y,499});
            Add({-X,-Y,502},{-X,-Y,499});
            Add({X+1,Y-1,501},{X-1,Y+1,501});
            Add({-X-1,-Y+1,500.25},{-X+1,-Y-1,500.25});
            Add({-X,-Y,501.03125},{X,Y,501.03125});
            Add({X,Y,500.28125},{-X,-Y,500.28125});
            Add({2*X,0,502},{-2*X,0,499});
            FRandomStream Random(157);
            while (Paths.Num()<64)
            {
                const double Y1=Random.FRandRange(-6,6), Y2=Random.FRandRange(-6,6);
                Add({-17,Y1,502},{19,Y2,499});
            }
        }
        Job=MakeShared<FWaterProbeJob,ESPMode::ThreadSafe>();
        Job->DispatchTraces(Stream,Paths,FIntPoint(CPU.width,CPU.height),CPU.dx);
        // Dispatch later work before polling to catch accidental use of the
        // current field or the new scheduled time in the returned results.
        Stream->Advance(CPU,.1f,4);
    }

public:
    explicit FWaterTraceSequence(FAutomationTestBase* InTest) : Test(InTest) {}
    bool Update() override
    {
        if (!Job) { Queue(); return false; }
        if (!Job->Collect())
        {
            if (FPlatformTime::Seconds()-Start<15) return false;
            Test->AddError(TEXT("Water trace timeout"));
            return true;
        }
        if (!Test->TestEqual(TEXT("Trace value count"),Job->Result.Num(),Paths.Num()*2)) return true;
        Test->TestTrue(TEXT("Trace sample time"),FMath::Abs(Job->Seconds-CPU.time)<1.e-5);
        int32 Hits=0;
        double MaxHeight=0,MaxFraction=0,MaxFlow=0,MaxSlope=0;
        for (int32 I=0;I<Paths.Num();++I)
        {
            const auto Ref=OpenWater::TraceSurface(CPU,Paths[I]);
            const FVector4 P=Job->Result[2*I], Q=Job->Result[2*I+1];
            if (P.ContainsNaN() || Q.ContainsNaN() || P.X>1 || (P.X<0)!=(Ref.fraction<0))
            {
                Test->AddError(FString::Printf(TEXT("Water trace %d/%d expected t=%.9f got clipped t=%.9f"),Batch,I,Ref.fraction,P.X));
                continue;
            }
            if (Ref.fraction<0) continue;
            ++Hits;
            MaxFraction=FMath::Max(MaxFraction,FMath::Abs(Paths[I].Fraction(P.X)-Ref.fraction));
            MaxHeight=FMath::Max(MaxHeight,FMath::Abs(P.Y-Ref.height));
            MaxSlope=FMath::Max3(MaxSlope,FMath::Abs(P.Z-Ref.slopeX),FMath::Abs(P.W-Ref.slopeY));
            MaxFlow=FMath::Max(FMath::Max3(MaxFlow,FMath::Abs(Q.X-Ref.depth),FMath::Abs(Q.Y-Ref.vx)),FMath::Abs(Q.Z-Ref.vy));
        }
        UE_LOG(LogTemp,Display,TEXT("Water traces %d/%d hits, max fraction=%.8f height=%.8f slope=%.8f flow=%.8f"),
            Hits,Paths.Num(),MaxFraction,MaxHeight,MaxSlope,MaxFlow);
        Test->TestTrue(TEXT("Wet hits"),Hits>0);
        Test->TestTrue(TEXT("Trace fraction"),MaxFraction<2.e-5);
        Test->TestTrue(TEXT("Trace elevation"),MaxHeight<5.e-5);
        Test->TestTrue(TEXT("Trace slope"),MaxSlope<1.e-4);
        Test->TestTrue(TEXT("Trace depth and velocity"),MaxFlow<1.e-4);
        Job.Reset();
        return ++Batch==3;
    }
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterTraceTest,"OpenWater.GPU.Traces",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)
bool FWaterTraceTest::RunTest(const FString&)
{
    if (!FWaterGPUJob::Supported()) return false;
    ADD_LATENT_AUTOMATION_COMMAND(FWaterTraceSequence(this));
    return true;
}

// A surface interaction can consume the trace on the GPU. No CPU hit or
// field snapshot is supplied to the impulse pass. Compare the entire field
// only after the command sequence has finished.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterTouchTest,"OpenWater.GPU.SurfaceImpulse",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)
bool FWaterTouchTest::RunTest(const FString&)
{
    if (!FWaterGPUJob::Supported()) return false;
    OpenWater::Grid Grid;
    Grid.Reset(OpenWater::Scene::Dam,67);
    auto Stream=MakeShared<FWaterResident,ESPMode::ThreadSafe>();
    Stream->Advance(Grid,.08f,12);
    auto Expected=Grid;
    Expected.Advance(.08,12);
    auto Touch=[&](OpenWater::TracePoint A,OpenWater::TracePoint B,float Speed,bool Wet)
    {
        auto Path=OpenWater::ClipSurfacePath(Grid,A,B);
        TestTrue(TEXT("Trace spans the grid"),Path.IntersectsGrid());
        Stream->Advance(Grid,0,0,{},FVector4f(0,0,1.1f,Speed),Path);
        auto Hit=OpenWater::TraceSurface(Expected,Path);
        TestTrue(TEXT("Expected wet crossing"),(Hit.fraction>=0)==Wet);
        if (Hit.fraction<0) return;
        const float U=float(.5+std::lerp(A.x,B.x,Hit.fraction)/(Expected.dx*Expected.width));
        const float V=float(.5+std::lerp(A.y,B.y,Hit.fraction)/(Expected.dx*Expected.height));
        TestTrue(TEXT("CPU impulse"),Expected.Impulse(U,V,1.1f,Speed));
    };
    Touch({-16,1,3},{16,1,-3},1.5f,true);
    Touch({6,.5,2},{6,.5,-1},1.f,false); // dry
    Touch({-4,-1,-1},{-4,-1,3},-1.6f,true);
    Touch({-5,0,3},{-5,0,1.5},-1.f,false); // miss over wet cells
    Touch({9,-3,.45},{-9,-3,.45},.8f,true); // through moving front
    if (!Stream->Snapshot(Grid)) return false;
    double MaxDelta=0;
    for (int32 I=0;I<Grid.width*Grid.height;++I)
    {
        const auto A=Grid.cells[I], B=Expected.cells[I];
        const double Difference=std::abs(A.qx-B.qx)+std::abs(A.qy-B.qy)+std::abs(A.h-B.h);
        if (!FMath::IsFinite(Difference)) return false;
        MaxDelta=FMath::Max(MaxDelta,Difference);
    }
    UE_LOG(LogTemp,Display,TEXT("Water touch max cell difference %.9f"),MaxDelta);
    TestTrue(TEXT("Trace-driven velocity changes"),MaxDelta<.0001);
    TestTrue(TEXT("Surface impulses preserve mass"),FMath::Abs(Grid.Volume()-Grid.initial)<.0001);
    TestTrue(TEXT("No clock change"),FMath::Abs(Grid.time-.08)<1.e-5);
    return true;
}
#endif
