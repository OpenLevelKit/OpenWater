#include "OpenWaterDomain.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Components/MeshComponent.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterPortableTest,"OpenWater.Editor.Portable",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWaterPortableTest::RunTest(const FString&)
{
    UWorld* World=GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
    if (!TestNotNull(TEXT("Editor world"),World)) return false;
    FActorSpawnParameters Spawn;
    Spawn.ObjectFlags=RF_Transient;
    auto* Pool=World->SpawnActor<AOpenWaterDomain>(FVector(0,0,45000),FRotator::ZeroRotator,Spawn);
    if (!TestNotNull(TEXT("Temporary portable domain"),Pool)) return false;
    ON_SCOPE_EXIT { World->DestroyActor(Pool); };
    Pool->bRunning=false;
    Pool->Configure(EOpenWaterPreset::Drain,64);
    const auto* Mesh=Pool->FindComponentByClass<UMeshComponent>();
    if (!TestNotNull(TEXT("Root mesh"),Mesh)) return false;
    auto* Diagnostic=Mesh->GetMaterial(1);
    if (!TestNotNull(TEXT("Diagnostic material"),Diagnostic)) return false;

    if (!TestTrue(TEXT("Start resident"),Pool->SetResidentSurface(true))) return false;
    TestTrue(TEXT("Perturb before handoff"),Pool->AddWaterImpulse(.5f,.5f,.15f,.48f));
    for (int I=0;I<6;++I) TestTrue(TEXT("GPU time step"),Pool->AdvanceResident(1.f/30));
    // A custom material must take precedence without interrupting a running solver.
    Pool->SurfaceMaterial=Diagnostic;
    TestFalse(TEXT("Reject portable override"),Pool->SetPortableSurface(true));
    TestTrue(TEXT("Still resident"),Pool->GetWaterStats().bResident);
    Pool->SurfaceMaterial=nullptr;

    // No explicit readback. The handoff must include queued GPU work.
    if (!TestTrue(TEXT("Switch to CPU"),Pool->SetPortableSurface(true))) return false;
    const auto CPU=Pool->GetWaterStats();
    TestTrue(TEXT("Portable backend"),Pool->IsPortableSurfaceActive() && !CPU.bGPUActive && !CPU.bResident);
    TestTrue(TEXT("All six GPU steps complete"),FMath::Abs(CPU.Seconds-.2)<.0001 && CPU.RemovedLitres>0);
    auto* Surface=Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(1));
    if (!TestNotNull(TEXT("Dynamic water material"),Surface)) return false;
    TestTrue(TEXT("Material clock"),FMath::Abs(Surface->K2_GetScalarParameterValue(TEXT("WaterTime"))-.2f)<.0001f);
    TestTrue(TEXT("CPU step"),FMath::Abs(Pool->AdvanceWater(.025)-.025)<1.e-6);
    const auto After=Pool->GetWaterStats();
    TestTrue(TEXT("Still draining"),After.RemovedLitres>CPU.RemovedLitres && After.Litres<CPU.Litres);
    TestTrue(TEXT("Material follows simulation"),FMath::Abs(Surface->K2_GetScalarParameterValue(TEXT("WaterTime"))-.225f)<.0001f);
    const auto State=Pool->GetGrid().cells;
    if (!TestTrue(TEXT("Resume resident"),Pool->SetResidentSurface(true) && Pool->SyncWaterSnapshot())) return false;
    const auto Back=Pool->GetWaterStats();
    TestTrue(TEXT("Portable released"),Back.bResident && !Pool->IsPortableSurfaceActive());
    TestTrue(TEXT("Clock and ledger unchanged"),FMath::Abs(After.Seconds-Back.Seconds)<.00001 &&
        FMath::Abs(After.RemovedLitres-Back.RemovedLitres)<.001 && FMath::Abs(After.Litres-Back.Litres)<.001);
    const auto& Cells=Pool->GetGrid().cells;
    TestTrue(TEXT("Depth, momentum and terrain preserved"),State.size()==Cells.size() &&
        FMemory::Memcmp(State.data(),Cells.data(),State.size()*sizeof(OpenWater::Cell))==0);
    TestTrue(TEXT("Return to CPU"),Pool->SetResidentSurface(false) && Pool->IsPortableSurfaceActive());
    TestTrue(TEXT("Restore diagnostic"),Pool->SetPortableSurface(false) && !Pool->IsPortableSurfaceActive() &&
        Mesh->GetMaterial(1)==Diagnostic);
    return true;
}
#endif
