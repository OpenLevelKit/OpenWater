#include "OpenWaterGPU.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOpenWaterMotionTest,"OpenWater.GPU.Motion",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FOpenWaterMotionTest::RunTest(const FString&)
{
    if (!FWaterGPUJob::Supported()) return false;
    for (const bool Balanced : {false,true})
    {
        OpenWater::Grid GPU;
        GPU.Reset(OpenWater::Scene::Custom,65);
        GPU.dx=1.6f/GPU.width;
        const OpenWater::ContainerMotion Spin{.83f,-.36f,1.65f,0};
        for (int I=0;I<int(GPU.cells.size());++I)
        {
            auto& Cell=GPU.cells[I];
            if (!Balanced) { Cell.h=.22f; continue; }
            const double X=(I%GPU.width+.5-GPU.width*.5)*GPU.dx;
            const double Y=(I/GPU.width+.5-GPU.height*.5)*GPU.dx;
            Cell.bed=500.25f+float(.01*FMath::Cos(6*Y)+.38*FMath::Exp(-70*X*X));
            const double Z=500.43+(.5*Spin.yawRate*Spin.yawRate*(X*X+Y*Y)-Spin.ax*X-Spin.ay*Y)/OpenWater::Gravity;
            Cell.h=float(FMath::Max(0.,Z-Cell.bed));
        }
        GPU.initial=GPU.Volume();
        auto CPU=GPU;
        auto Stream=MakeShared<FWaterResident,ESPMode::ThreadSafe>();
        const auto Initial=GPU.cells;
        double PeakError=0,PeakMass=0,PeakMotion=0;
        for (int Frame=0;Frame<80;++Frame)
        {
            // Change the driving terms without draining, replacing or uploading
            // the resident state. The last 20 frames use the stationary variant.
            OpenWater::ContainerMotion Drive;
            if (Balanced) Drive=Spin;
            else if (Frame<20) Drive={1.5f,0,0,0};
            else if (Frame<40) Drive={-.5f,.23f,(Frame-19.5f)*.04f,1.6f};
            else if (Frame<60) Drive={0,-.3f,(59.5f-Frame)*.04f,-1.6f};
            if (!GPU.SetContainerMotion(Drive) || !CPU.SetContainerMotion(Drive)) return false;
            Stream->Advance(GPU,.025f,12);
            CPU.Advance(.025f,12);
            if ((Frame+1)%10) continue;
            if (!TestTrue(TEXT("Motion snapshot"),Stream->Snapshot(GPU))) return false;
            TestTrue(TEXT("Motion clock"),FMath::Abs(CPU.time-GPU.time)<1.e-5 && FMath::Abs(Stream->Scheduled-GPU.time)<1.e-5);
            TestTrue(TEXT("No water exchanged"),GPU.added==0 && GPU.removed==0);
            PeakMass=FMath::Max(PeakMass,FMath::Abs(GPU.Volume()/GPU.initial-1));
            double Error=0;
            for (int I=0;I<int(GPU.cells.size());++I)
            {
                const auto& C=GPU.cells[I];
                const auto& Ref=CPU.cells[I];
                if (C.bed!=Initial[I].bed || !(C.h>=0) || !FMath::IsFinite(C.h+C.qx+C.qy))
                    return TestTrue(TEXT("Finite positive state and unchanged bed"),false);
                Error+=FMath::Abs(C.h-Ref.h)+FMath::Abs(C.qx-Ref.qx)+FMath::Abs(C.qy-Ref.qy);
                PeakMotion=FMath::Max(PeakMotion,double(FMath::Abs(C.h-Initial[I].h)));
            }
            PeakError=FMath::Max(PeakError,Error/GPU.cells.size());
        }
        AddInfo(FString::Printf(TEXT("Tank balance=%d depth change=%.9g mean state error=%.9g mass drift=%.9g"),
            Balanced,PeakMotion,PeakError,PeakMass));
        TestTrue(TEXT("Stable elevated shoreline or moving tank"),Balanced ? PeakMotion<1.e-5 : PeakMotion>.075);
        TestTrue(TEXT("Small state error vs CPU"),PeakError<1.e-5);
        TestTrue(TEXT("Motion conserves volume"),PeakMass<1.e-5);
    }
    return true;
}
#endif
