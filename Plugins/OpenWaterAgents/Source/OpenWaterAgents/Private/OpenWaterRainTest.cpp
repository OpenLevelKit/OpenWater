#include "OpenWaterDomain.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Editor.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "OpenWaterRain.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterRainTest,"OpenWater.GPU.Rainfall",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWaterRainTest::RunTest(const FString&)
{
    UWorld* World=GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
    if (!TestNotNull(TEXT("Editor world"),World)) return false;
    FActorSpawnParameters Spawn;
    Spawn.ObjectFlags=RF_Transient;
    auto* Basin=World->SpawnActor<AOpenWaterDomain>(FVector(0,0,45000),FRotator::ZeroRotator,Spawn);
    if (!TestNotNull(TEXT("Temporary basin"),Basin)) return false;
    ON_SCOPE_EXIT { World->DestroyActor(Basin); };
    Basin->bRunning=false;
    TArray<float> Bed;
    constexpr int32 W=65, H=37;
    constexpr float Dx=.125f;
    Bed.Init(0,W*H);
    Bed.Last()=4.25f;
    constexpr double Area=W*H*double(Dx)*Dx;
    for (bool GPU : {false,true})
    {
        if (!TestTrue(TEXT("Rectangular basin with a dry bank"),
            Basin->LoadTerrain(W,Dx,4,Bed,H) && Basin->SetResidentSurface(GPU) &&
            Basin->SetFlow(.5f,.5f,.75f,-.025f))) return false;
        auto Reference=Basin->GetGrid();
        TestTrue(TEXT("Reject bad depths without advancing"),
            !Basin->AddRainfall(-1) && !Basin->AddRainfall(101) && Basin->AddRainfall(0));
        OpenWater::RainGauge Gauge;
        for (int32 I=0;I<600;++I)
        {
            if (!Gauge.Advance(36,1./60,[&](float D){ return Basin->AddRainfall(D); }))
                return TestTrue(TEXT("Deposit each accumulated batch"),false);
        }
        TestTrue(TEXT("GPU samples stale until synchronized"),Basin->GetWaterStats().bSamplesStale==GPU);
        if (!TestTrue(TEXT("Snapshot deposition"),Basin->SyncWaterSnapshot())) return false;
        const auto& G=Basin->GetGrid();
        const double Mm=.1-Gauge.remainderMm;
        TestTrue(TEXT("Dry and deep cells received the same rain without advancing"),G.time==0 &&
            G.cells.back().h==float(Mm/1000) && G.cells.front().h==4+float(Mm/1000) &&
            G.rates==Reference.rates && G.removed==0);
        TestTrue(TEXT("Actual cubic metres balance"),FMath::Abs(G.added-Area*Mm/1000)<1.e-8 &&
            FMath::Abs(G.Volume()-G.initial-G.added)<1.e-8);
        TArray<uint8> Saved;
        TestTrue(TEXT("Rain survives checkpoint"),Basin->CaptureWaterCheckpoint(Saved) &&
            Basin->AddRainfall(2) && Basin->RestoreWaterCheckpoint(Saved) && Basin->SyncWaterSnapshot() &&
            FMath::Abs(Basin->GetGrid().added-Area*Mm/1000)<1.e-8);
    }
    return true;
}
#endif
