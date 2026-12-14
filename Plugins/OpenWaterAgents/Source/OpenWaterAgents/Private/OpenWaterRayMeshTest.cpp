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
    Pool->Configure(EOpenWaterPreset::Lake,128);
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
    if (!TestEqual(TEXT("Water and bed"),Meshes.Num(),2)) return false;
    auto* Surface=Meshes[0]->ComponentHasTag(OpenWater::RaySurfaceTag) ? Meshes[0] : Meshes[1];
    auto* Bed=Surface==Meshes[0] ? Meshes[1] : Meshes[0];
    TestTrue(TEXT("Only the surface carries the grid tag"),Surface->ComponentHasTag(OpenWater::RaySurfaceTag)
        && !Bed->ComponentHasTag(OpenWater::RaySurfaceTag));
    TestFalse(TEXT("The bed needs no WPO rebuilds"),Bed->EvaluateWorldPositionOffsetInRayTracing());
    TestTrue(TEXT("Root visibility is preserved"),Pool->GetRootComponent()->GetVisibleFlag());
    TestTrue(TEXT("Evaluate displacement in both passes"),Surface->bEvaluateWorldPositionOffset &&
        Surface->EvaluateWorldPositionOffsetInRayTracing() && Surface->GetStaticMesh()->bSupportRayTracing);
    const auto Bounds=Surface->GetStaticMesh()->GetBounds().BoxExtent;
    TestTrue(TEXT("Raster bounds include the displaced water"),
        Bounds.X>0 && Bounds.Y>0 && Bounds.Z>=Bounds.X);
    TestEqual(TEXT("No added collision"),Surface->GetCollisionEnabled(),ECollisionEnabled::NoCollision);
    auto Parts=[&](){return TInlineComponentArray<UStaticMeshComponent*>(Pool);};
    TestTrue(TEXT("Add tank faces while tracing"),Pool->SetWaterSides(true) && Pool->GetWaterStats().bWaterSidesActive);
    TestTrue(TEXT("Idempotent sides"),Pool->SetWaterSides(true) && Parts().Num()==3);
    TestTrue(TEXT("Remove from the ray scene"),Pool->SetWaterSides(false) && Parts().Num()==2);
    TestTrue(TEXT("Attach airborne waves"),Pool->SetBreakingWaves(true));
    TestEqual(TEXT("One particle section"),Parts().Num(),3);
    TestTrue(TEXT("Hide spray"),Pool->SetBreakingWaves(true,false));
    TestEqual(TEXT("Drop the particle section"),Parts().Num(),2);
    TestTrue(TEXT("Attach wake"),Pool->StartWaterWake(.25f,.5f,.75f,.5f,2,2.4f,1,.24f));
    TestTrue(TEXT("Attach falling water"),Pool->StartWaterPour(.2f,.5f,1,2,1,300,.6f));
    TestTrue(TEXT("Moving water"),Pool->AdvanceResident(.1f));
    const auto Active=Parts();
    TestEqual(TEXT("Water, bed, wake, sheet and impact spray"),Active.Num(),5);
    for (const auto* Part : Active)
    {
        TestFalse(TEXT("No physics triangles on visual geometry"),Part->GetStaticMesh()->ContainsPhysicsTriMeshData(false));
        if (Part!=Bed) TestTrue(TEXT("All moving parts evaluate WPO"),Part->EvaluateWorldPositionOffsetInRayTracing());
    }
    const auto Before=Pool->GetWaterStats();
    const auto Restored=Control(TEXT("procedural"));
    TestTrue(TEXT("Switch back without synchronizing the CPU copy"),Restored.Error.IsEmpty() &&
        !Restored.Stats.bRayTracingSurface && Restored.Stats.bSamplesStale && Pool->WaterField==Field &&
        Before.ScheduledSeconds==Restored.Stats.ScheduledSeconds);
    for (auto* Part : Active) TestFalse(TEXT("Released component"),Part->IsRegistered());
    TestEqual(TEXT("Only procedural geometry remains"),Parts().Num(),0);
    TestTrue(TEXT("Re-enable"),Pool->SetRayTracingSurface(true));
    TestEqual(TEXT("Restore live effects without duplicates"),Parts().Num(),Active.Num());
    TArray<uint8> Checkpoint;
    if (!TestTrue(TEXT("Save a moving surface"),Pool->CaptureWaterCheckpoint(Checkpoint))) return false;
    const double SavedTime=Pool->GetWaterStats().Seconds;
    const auto Previous=Parts();
    TestTrue(TEXT("Advance past save"),Pool->AdvanceResident(.1f));
    if (!TestTrue(TEXT("Restore moving surface"),Pool->RestoreWaterCheckpoint(Checkpoint))) return false;
    for (auto* Part : Previous) TestFalse(TEXT("Previous ray geometry released"),Part->IsRegistered());
    const auto Loaded=Pool->GetWaterStats();
    TestTrue(TEXT("Rebuild ray scene at saved time"),Loaded.Seconds==SavedTime && Loaded.bRayTracingSurface &&
        Loaded.bWakeActive && Loaded.PourAirborneLitres>0 && Parts().Num()==Active.Num());
    Pool->ResetWater();
    TestEqual(TEXT("Release all parts on reset"),Parts().Num(),0);
    TestFalse(TEXT("Reset releases the mesh"),Pool->GetWaterStats().bRayTracingSurface);
    TestTrue(TEXT("Start after reset"),Pool->AdvanceResident(.1f) && Pool->SetRayTracingSurface(true));
    TestTrue(TEXT("Leave resident"),Pool->SetResidentSurface(false));
    TestFalse(TEXT("CPU mode releases the mesh"),Pool->GetWaterStats().bRayTracingSurface);
    return true;
}
#endif
