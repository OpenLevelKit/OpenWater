#include "OpenWaterToolset.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "OpenWaterRayMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterRayMeshTest,"OpenWater.Editor.RaySurface",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWaterRayMeshTest::RunTest(const FString&)
{
    UWorld* World=GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
    if (!TestNotNull(TEXT("Editor world"),World)) return false;
    FActorSpawnParameters Spawn;
    Spawn.ObjectFlags=RF_Transient;
    auto* Pool=World->SpawnActor<AOpenWaterDomain>(FVector(0,0,55800),FRotator::ZeroRotator,Spawn);
    if (!TestNotNull(TEXT("Water actor"),Pool)) return false;
    ON_SCOPE_EXIT { World->DestroyActor(Pool); };
    Pool->bRunning=false;
    Pool->Configure(EOpenWaterPreset::Lake,32);
    const FString Id=Pool->GetName();
    auto Control=[&](const TCHAR* Action){return UOpenWaterToolset::ControlWater(Id,Action);};
    TestFalse(TEXT("Reject missing resident field"),Control(TEXT("ray_mesh")).Error.IsEmpty());
    if (!TestTrue(TEXT("Start resident"),Control(TEXT("resident")).Stats.bResident)) return false;
    if (FParse::Param(FCommandLine::Get(),TEXT("WaterRequireRays")))
        TestTrue(TEXT("Hardware ray tracing requested"),OpenWater::CanTraceWaves());
    auto* Field=Pool->WaterField.Get();
    const auto Enabled=Control(TEXT("ray_mesh"));
    if (!OpenWater::CanTraceWaves())
    {
        TestFalse(TEXT("Unavailable mode returns an error"),Enabled.Error.IsEmpty());
        TestFalse(TEXT("Unsupported renderer keeps the procedural mesh"),Pool->GetWaterStats().bRayTracingSurface);
        TestTrue(TEXT("Resident remains usable"),Pool->AdvanceResident(.1f) && Pool->WaterField==Field);
        return true;
    }

    if (!TestTrue(TEXT("Ray tracing mesh active"),Enabled.Error.IsEmpty() && Enabled.Stats.bRayTracingSurface)) return false;
    TestTrue(TEXT("Idempotent"),Control(TEXT("ray_mesh")).Stats.bRayTracingSurface);
    TInlineComponentArray<UStaticMeshComponent*> Meshes(Pool);
    if (!TestEqual(TEXT("One surface"),Meshes.Num(),1)) return false;
    auto* Surface=Meshes[0];
    TestTrue(TEXT("Evaluate displacement in both passes"),Surface->bEvaluateWorldPositionOffset &&
        Surface->EvaluateWorldPositionOffsetInRayTracing() && Surface->GetStaticMesh()->bSupportRayTracing);
    const auto Bounds=Surface->GetStaticMesh()->GetBounds().BoxExtent;
    TestTrue(TEXT("Raster bounds include the displaced water"),
        Bounds.X>0 && Bounds.Y>0 && Bounds.Z>=Bounds.X);
    TestEqual(TEXT("No added collision"),Surface->GetCollisionEnabled(),ECollisionEnabled::NoCollision);
    TestTrue(TEXT("Moving water"),Pool->AdvanceResident(.1f));
    const auto Before=Pool->GetWaterStats();
    const auto Restored=Control(TEXT("procedural"));
    TestTrue(TEXT("Switch back without synchronizing the CPU copy"),Restored.Error.IsEmpty() &&
        !Restored.Stats.bRayTracingSurface && Restored.Stats.bSamplesStale && Pool->WaterField==Field &&
        Before.ScheduledSeconds==Restored.Stats.ScheduledSeconds);
    TestFalse(TEXT("Released component"),Surface->IsRegistered());
    TestTrue(TEXT("Re-enable"),Pool->SetRayTracingSurface(true));
    Pool->ResetWater();
    TestFalse(TEXT("Reset releases the mesh"),Pool->GetWaterStats().bRayTracingSurface);
    TestTrue(TEXT("Start after reset"),Pool->AdvanceResident(.1f) && Pool->SetRayTracingSurface(true));
    TestTrue(TEXT("Leave resident"),Pool->SetResidentSurface(false));
    TestFalse(TEXT("CPU mode releases the mesh"),Pool->GetWaterStats().bRayTracingSurface);
    return true;
}
#endif
