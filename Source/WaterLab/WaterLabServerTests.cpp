#include "OpenWaterDomain.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_SERVER_CODE
#include "Engine/World.h"
#include "Misc/App.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "ProceduralMeshComponent.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FWaterServerTest,"OpenWater.Server",
    EAutomationTestFlags::ServerContext | EAutomationTestFlags::EngineFilter)

void FWaterServerTest::GetTests(TArray<FString>& Names,TArray<FString>& Commands) const
{
    // A listen server can also discover ServerContext tests.
    if (IsRunningDedicatedServer())
    {
        Names.Add(TEXT("Breach"));
        Commands.Add(TEXT("Breach"));
    }
}

bool FWaterServerTest::RunTest(const FString&)
{
    UWorld* World=AutomationCommon::GetAnyGameWorld();
    if (!TestNotNull(TEXT("Game world"),World) ||
        !TestTrue(TEXT("Headless authority"),World->GetNetMode()==NM_DedicatedServer && !FApp::CanEverRender()))
        return false;

    FActorSpawnParameters Spawn;
    Spawn.ObjectFlags=RF_Transient;
    auto* Pool=World->SpawnActor<AOpenWaterDomain>(FVector(410,760,80),FRotator(0,37,0),Spawn);
    if (!TestNotNull(TEXT("Sink"),Pool)) return false;
    ON_SCOPE_EXIT { World->DestroyActor(Pool); };
    Pool->bRunning=false;
    // A level authored with resident GPU water must still simulate here.
    Pool->bUseGPU=Pool->bResidentSurface=true;
    Pool->Configure(EOpenWaterPreset::Breach,64);
    TestTrue(TEXT("No graphics backend"),!Pool->CanUseGPU() && !Pool->SetResidentSurface(true));
    TestFalse(TEXT("No portable renderer"),Pool->SetPortableSurface(true));

    constexpr double Step=1./32;
    const FVector2D FloorUV(42.5/64,24.5/48);
    const FVector FloorPoint=Pool->GetActorTransform().TransformPosition(FVector(26.25,1.25,0));
    FOpenWaterSegment Segment;
    Segment.StartCm=FloorPoint+FVector(0,0,40);
    Segment.EndCm=FloorPoint-FVector(0,0,10);
    auto Inspect=[&](bool Wet,double Time)
    {
        double Clock=0;
        TArray<FVector4> Samples;
        TArray<FOpenWaterHit> Hits;
        const int32 Probe=Pool->RequestWaterProbes({FloorUV});
        const int32 Trace=Pool->RequestWaterTraces({Segment});
        if (!TestTrue(TEXT("Immediate CPU sample"),Probe &&
            Pool->PollWaterProbes(Probe,Samples,Clock)==EOpenWaterProbeState::Ready && Clock==Time && Samples.Num()==1) ||
            !TestTrue(TEXT("Immediate CPU segment"),Trace &&
            Pool->PollWaterTraces(Trace,Hits,Clock)==EOpenWaterProbeState::Ready && Clock==Time && Hits.Num()==1))
            return;
        TestEqual(TEXT("Floor sample"),Samples[0].X>0,Wet);
        TestEqual(TEXT("Floor crossing"),Hits[0].bHit,Wet);
        if (Wet)
        {
            TestTrue(TEXT("Hit on the rotated domain"),Hits[0].SurfaceUV.Equals(FloorUV,1.e-5));
            TestTrue(TEXT("Sample and hit agree"),FMath::Abs(Hits[0].DepthMetres-Samples[0].X)<1.e-5);
        }
    };
    for (int32 I=0;I<12;++I) Pool->AdvanceWater(Step);
    Inspect(false,12*Step);

    // Restore a second actor just before the wall breaks. Only the original
    // requests GPU water. Both must complete the same CPU steps.
    TArray<uint8> Packet;
    if (!TestTrue(TEXT("Checkpoint"),Pool->CaptureWaterCheckpoint(Packet))) return false;
    auto* Copy=World->SpawnActor<AOpenWaterDomain>(FVector::ZeroVector,FRotator::ZeroRotator,Spawn);
    if (!TestNotNull(TEXT("Second domain"),Copy)) return false;
    ON_SCOPE_EXIT { World->DestroyActor(Copy); };
    Copy->bRunning=false;
    Copy->Configure(EOpenWaterPreset::Lake,32);
    if (!TestTrue(TEXT("Restore"),Copy->RestoreWaterCheckpoint(Packet))) return false;
    const double Start=FPlatformTime::Seconds();
    for (int32 I=12;I<64;++I)
    {
        Pool->AdvanceWater(Step);
        Copy->AdvanceWater(Step);
    }
    const double Elapsed=FPlatformTime::Seconds()-Start;
    Inspect(true,2);
    const auto Result=Pool->GetWaterStats();
    TestTrue(TEXT("Complete CPU state"),Result.bBroken && Result.Seconds==2 && Result.ScheduledSeconds==2 &&
        !Result.bResident && !Result.bGPUActive && !Result.bSamplesStale);
    TestTrue(TEXT("Conserved spill"),Result.Litres>0 && FMath::Abs(Result.ErrorLitres)<Result.Litres*2.e-5);
    TArray<uint8> A,B;
    TestTrue(TEXT("Same build, same physical state"),Pool->CaptureWaterCheckpoint(A) &&
        Copy->CaptureWaterCheckpoint(B) && A==B && A.Num()>0);
    for (const auto* Actor : {Pool,Copy})
    {
        const auto* Mesh=Cast<UProceduralMeshComponent>(Actor->GetRootComponent());
        TestTrue(TEXT("No CPU mesh sections"),Mesh && Mesh->GetNumSections()==0);
        TestTrue(TEXT("No visual state"),!Actor->IsPortableSurfaceActive() && !Actor->IsUnderwaterViewActive() &&
            !Actor->WaterField && !Actor->SurfaceHistory);
    }
    AddInfo(FString::Printf(TEXT("Headless breach seconds=%.3f litres=%.6f error=%.8f floor=%.6f checkpoint=%d usPerStep=%.2f"),
        Result.Seconds,Result.Litres,Result.ErrorLitres,Pool->SampleWater(FloorUV.X,FloorUV.Y).X,Packet.Num(),Elapsed*1.e6/104));
    return true;
}
#endif
