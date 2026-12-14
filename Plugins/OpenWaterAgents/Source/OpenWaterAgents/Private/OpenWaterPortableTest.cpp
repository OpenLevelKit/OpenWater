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
    TestFalse(TEXT("No extra draw by default"),Pool->bMobileDistortion || Pool->IsMobileDistortionActive());
    Pool->SetMobileDistortion(true);
    TestTrue(TEXT("Remember distortion preference without layering it over resident water"),
        Pool->bMobileDistortion && !Pool->IsMobileDistortionActive());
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
    {
        const auto Data=Pool->GetPortableSurface();
        const int32 Count=64*48;
        if (!TestTrue(TEXT("Accessible portable grid"),Data.Material==Surface && Data.Positions.Num()==Count &&
            Data.Normals.Num()==Count && Data.UV.Num()==Count && Data.Colors.Num()==Count)) return false;
        const auto& C=Pool->GetGrid().cells[0];
        TestTrue(TEXT("First vertex at cell centre"),Data.UV[0].Equals(FVector2D(.5/64,.5/48),1.e-6) &&
            FMath::IsNearlyEqual(Data.Positions[0].Z,100.*(C.bed+(C.h>OpenWater::SurfaceDepth ? C.h : -.001f)),.001));
    }
    TestFalse(TEXT("Desktop portable water already refracts"),Pool->IsMobileDistortionActive());
    Pool->SetMobileDistortion(false);
    TestTrue(TEXT("Optical change preserves simulation and mesh"),!Pool->bMobileDistortion &&
        Pool->GetWaterStats().Seconds==CPU.Seconds && Pool->GetWaterStats().Litres==CPU.Litres &&
        Mesh->GetMaterial(1)==Surface);
    TestTrue(TEXT("Material clock"),FMath::Abs(Surface->K2_GetScalarParameterValue(TEXT("WaterTime"))-.2f)<.0001f);
    TArray<FVector4> Probes;
    double Time=-1;
    const TArray<FVector2D> Sites={FVector2D(1,1),FVector2D(.33,.25),FVector2D(0,0)};
    TArray<FVector4> Before;
    for (const auto& Site:Sites) Before.Add(Pool->SampleWater(float(Site.X),float(Site.Y)));
    const int32 Ticket=Pool->RequestWaterProbes(Sites);
    TestTrue(TEXT("Portable ticket reserves a batch"),Ticket>0 && !Pool->RequestWaterProbes(Sites));
    TestTrue(TEXT("Invalid ticket preserves stored samples"),
        Pool->PollWaterProbes(Ticket+1,Probes,Time)==EOpenWaterProbeState::Unavailable);
    TestTrue(TEXT("CPU step"),FMath::Abs(Pool->AdvanceWater(.025)-.025)<1.e-6);
    const auto After=Pool->GetWaterStats();
    TestTrue(TEXT("Still draining"),After.RemovedLitres>CPU.RemovedLitres && After.Litres<CPU.Litres);
    TestTrue(TEXT("Material follows simulation"),FMath::Abs(Surface->K2_GetScalarParameterValue(TEXT("WaterTime"))-.225f)<.0001f);
    TestTrue(TEXT("CPU probes snapshot the completed clock and ordered samples"),
        Pool->PollWaterProbes(Ticket,Probes,Time)==EOpenWaterProbeState::Ready &&
        FMath::Abs(Time-CPU.Seconds)<1.e-6 && Probes==Before);
    TestTrue(TEXT("CPU tickets are single-use"),
        Pool->PollWaterProbes(Ticket,Probes,Time)==EOpenWaterProbeState::Unavailable);
    TestTrue(TEXT("Invalid CPU point rejects the entire batch"),
        !Pool->RequestWaterProbes({Sites[1],FVector2D(0,1.01)}));
    const int32 Cancelled=Pool->RequestWaterProbes(Sites);
    Pool->CancelWaterProbes();
    TestTrue(TEXT("Cancelled CPU ticket"),
        Cancelled>0 && Pool->PollWaterProbes(Cancelled,Probes,Time)==EOpenWaterProbeState::Unavailable);
    const int32 Last=Pool->RequestWaterProbes(Sites);
    const auto State=Pool->GetGrid().cells;
    if (!TestTrue(TEXT("Resume resident"),Pool->SetResidentSurface(true) && Pool->SyncWaterSnapshot())) return false;
    TestTrue(TEXT("New resident grid discards any CPU ticket"),
        Last>0 && Pool->PollWaterProbes(Last,Probes,Time)==EOpenWaterProbeState::Unavailable);
    const auto Back=Pool->GetWaterStats();
    TestTrue(TEXT("Portable released"),Back.bResident && !Pool->IsPortableSurfaceActive());
    TestTrue(TEXT("Resident has no CPU mesh view"),Pool->GetPortableSurface().Positions.IsEmpty());
    TestTrue(TEXT("Clock and ledger unchanged"),FMath::Abs(After.Seconds-Back.Seconds)<.00001 &&
        FMath::Abs(After.RemovedLitres-Back.RemovedLitres)<.001 && FMath::Abs(After.Litres-Back.Litres)<.001);
    const auto& Cells=Pool->GetGrid().cells;
    TestTrue(TEXT("Depth, momentum and terrain preserved"),State.size()==Cells.size() &&
        FMemory::Memcmp(State.data(),Cells.data(),State.size()*sizeof(OpenWater::Cell))==0);
    TestTrue(TEXT("Return to CPU"),Pool->SetResidentSurface(false) && Pool->IsPortableSurfaceActive());
    TestTrue(TEXT("Restore diagnostic"),Pool->SetPortableSurface(false) && !Pool->IsPortableSurfaceActive() &&
        Mesh->GetMaterial(1)==Diagnostic);
    // A CPU pour receives no resident texture. Follow a real pool below
    // the lip and check that its material clock follows completed steps.
    Pool->Configure(EOpenWaterPreset::Lake,64);
    if (!TestTrue(TEXT("Portable lake"),Pool->SetPortableSurface(true))) return false;
    constexpr float Plane=.72f;
    if (!TestTrue(TEXT("Start finite sheet"),Pool->StartWaterPour(.24f,.5f,.52f,.75f,1.2f,42.f,.42f,Plane)))
        return false;
    auto* Sheet=Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(2));
    auto* Spray=Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(3));
    if (!TestNotNull(TEXT("CPU sheet"),Sheet) || !TestNotNull(TEXT("CPU spray"),Spray)) return false;
    auto Contact=[&](UMaterialInstanceDynamic* MID)
    {
        const auto Height=MID->K2_GetVectorParameterValue(TEXT("PoolMid"));
        const auto UV=Pool->GetWaterStats().PourImpactUV;
        const auto Cell=Pool->SampleWater(UV.X,UV.Y);
        return Height.A>0 && FMath::Abs(Height.B-(Cell.X+Cell.W-Plane))<1.e-5 &&
            FMath::Abs(Height.R-Cell.Y)<1.e-5 && FMath::Abs(Height.G-Cell.Z)<1.e-5;
    };
    TestTrue(TEXT("CPU sheet receives pool height"),Contact(Sheet));
    for (int I=0;I<15;++I) Pool->AdvanceWater(1./30.);
    TestTrue(TEXT("CPU sheet and spray follow impact"),Contact(Sheet) && Contact(Spray));
    TestTrue(TEXT("CPU sheet clock"),FMath::Abs(Sheet->K2_GetScalarParameterValue(TEXT("PourAge"))-.5f)<1.e-5f);
    TestTrue(TEXT("Partial delivery"),Pool->GetWaterStats().PourLandedLitres>0 && Pool->GetWaterStats().PourAirborneLitres>0);
    for (int I=0;I<42;++I) Pool->AdvanceWater(1./30.);
    TestTrue(TEXT("CPU sheet and spray retire"),!Mesh->GetMaterial(2) && !Mesh->GetMaterial(3));
    TestTrue(TEXT("All emitted water landed"),FMath::Abs(Pool->GetWaterStats().PourLandedLitres-17.64)<.001);
    return true;
}
#endif
