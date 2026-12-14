#include "OpenWaterDomain.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Editor.h"
#include "Components/MeshComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "TextureResource.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterBreakerDrawTest,"OpenWater.GPU.BreakerDraw",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWaterBreakerDrawTest::RunTest(const FString&)
{
    UWorld* World=GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
    if (!TestNotNull(TEXT("Editor world"),World)) return false;
    FActorSpawnParameters Spawn;
    Spawn.ObjectFlags=RF_Transient;
    auto* Pool=World->SpawnActor<AOpenWaterDomain>(FVector(0,0,45000),FRotator::ZeroRotator,Spawn);
    if (!TestNotNull(TEXT("Temporary breaker domain"),Pool)) return false;
    ON_SCOPE_EXIT { World->DestroyActor(Pool); };
    Pool->bRunning=false;
    Pool->Configure(EOpenWaterPreset::Lake,128);
    if (!TestTrue(TEXT("Resident lake"),Pool->SetResidentSurface(true))) return false;
    TestNull(TEXT("No cost by default"),Pool->BreakField.Get());
    if (!Pool->SetBreakingWaves(true) || !Pool->AddWaterImpulse(.5f,.5f,1.5f,4)) return false;
    for (int32 I=0;I<4;++I) Pool->AdvanceResident(.05f);
    if (!Pool->SyncWaterSnapshot()) return false;
    const auto Before=Pool->GetWaterStats();
    if (!TestTrue(TEXT("Impulse fires jets"),Before.FlyingParcels>0 && Before.BreakerLitres>0)) return false;
    // Change drawing while paused. This deliberately compacts the active
    // slots again. Compare as a set, since the draw order is unspecified.
    if (!Pool->SetBreakingWaves(true,false)) return false;
    TestNull(TEXT("Release the target"),Pool->BreakField.Get());
    if (!Pool->SetBreakingWaves(true,true)) return false;
    if (!TestNotNull(TEXT("Recreate the target"),Pool->BreakField.Get())) return false;
    TArray<FLinearColor> Data;
    auto* Target=Pool->BreakField->GameThread_GetRenderTargetResource();
    if (!TestTrue(TEXT("Read draw records"),Target->ReadLinearColorPixels(Data) &&
        Data.Num()==Pool->BreakField->SizeX*Pool->BreakField->SizeY)) return false;
    const auto& Grid=Pool->GetGrid();
    const auto& Jets=Grid.breakers;
    TSet<int32> Found;
    for (int32 I=0;I<Data.Num();I+=2)
    {
        const auto P=Data[I],V=Data[I+1];
        if (P.A==0)
        {
            if (P!=FLinearColor::Transparent || V!=FLinearColor::Transparent) return false;
            continue;
        }
        if (Found.Num()*2!=I) return false;
        int32 Match=INDEX_NONE;
        for (int32 J=0;J<int32(Jets.slots.size());++J)
        {
            const auto& A=Jets.slots[J];
            if (A.age==0 || !FMath::IsNearlyEqual(A.age,P.A,1.e-5f)) continue;
            const float VX=A.mx/Jets.units,VY=A.my/Jets.units,Rise=Jets.Rise(FMath::Sqrt(VX*VX+VY*VY));
            const int32 Cell=Jets.Site(J,Grid.width);
            const float X=(Cell%Grid.width+.5f-.5f*Grid.width)*Grid.dx+VX*A.age;
            const float Y=(Cell/Grid.width+.5f-.5f*Grid.height)*Grid.dx+VY*A.age;
            const float Z=A.level+A.age*(Rise-4.905f*A.age);
            const float VZ=Rise-9.81f*A.age;
            if (P.Equals(FLinearColor(X,Y,Z,A.age),1.e-4f) && V.Equals(FLinearColor(VX,VY,VZ,V.A),1.e-4f)
                && V.A>=0 && V.A<1)
            {
                Match=J;
                break;
            }
        }
        if (!TestTrue(TEXT("Unique jet position and velocity"),Match>=0 && !Found.Contains(Match))) return false;
        Found.Add(Match);
    }
    TestEqual(TEXT("All active parcels drawn"),Found.Num(),Before.FlyingParcels);
    TestEqual(TEXT("Visibility preserves volume"),Pool->GetWaterStats().BreakerLitres,Before.BreakerLitres);
    if (!TestTrue(TEXT("Hand live parcels to CPU"),Pool->SetPortableSurface(true))) return false;
    TestTrue(TEXT("Portable spray active"),Pool->GetWaterStats().bBreakerSprayActive);
    TestNull(TEXT("Release resident target on handoff"),Pool->BreakField.Get());
    TestEqual(TEXT("Portable parcel count"),Pool->GetWaterStats().FlyingParcels,Before.FlyingParcels);
    TestTrue(TEXT("Hide portable spray"),Pool->SetBreakingWaves(true,false) &&
        !Pool->GetWaterStats().bBreakerSprayActive);
    TestTrue(TEXT("Show portable spray while paused"),Pool->SetBreakingWaves(true,true) &&
        Pool->GetWaterStats().bBreakerSprayActive);
    TestEqual(TEXT("Visibility preserves airborne water on CPU"),Pool->GetWaterStats().BreakerLitres,Before.BreakerLitres);
    if (!TestTrue(TEXT("Return parcels to GPU"),Pool->SetResidentSurface(true) && Pool->SyncWaterSnapshot())) return false;
    TestNotNull(TEXT("Rebuild resident target"),Pool->BreakField.Get());
    TestEqual(TEXT("Handoff preserves airborne water"),Pool->GetWaterStats().BreakerLitres,Before.BreakerLitres);
    Pool->SetPortableSurface(false);
    TestTrue(TEXT("Stop new launches"),Pool->SetBreakingWaves(false));
    for (int32 I=0;I<24;++I) Pool->AdvanceResident(.05f);
    if (!Pool->SyncWaterSnapshot()) return false;
    TestTrue(TEXT("All parcels down"),Pool->GetWaterStats().FlyingParcels==0);
    Pool->AdvanceResident(0);
    TestNull(TEXT("Retire visual state"),Pool->BreakField.Get());
    TestTrue(TEXT("Retire slots"),Pool->GetGrid().breakers.slots.empty());
    TestTrue(TEXT("Re-enable after retirement"),Pool->SetBreakingWaves(true) && Pool->SyncWaterSnapshot());
    TestTrue(TEXT("Closed ledger after restart"),FMath::Abs(Pool->GetWaterStats().ErrorLitres)<.1);
    auto* Surface=CastChecked<UMeshComponent>(Pool->GetRootComponent());
    const int32 SpraySlot=Surface->GetNumMaterials()-1;
    TestNotNull(TEXT("Breaker material installed"),Surface->GetMaterial(SpraySlot));
    Pool->ResetWater();
    TestNull(TEXT("Diagnostic mesh releases old spray and its texture"),Surface->GetMaterial(SpraySlot));
    TestTrue(TEXT("Reset keeps the preference and clears flight state"),
        Pool->GetWaterStats().bBreakingWaves && !Pool->GetWaterStats().bBreakerSprayActive &&
        Pool->GetWaterStats().FlyingParcels==0 && Pool->GetWaterStats().BreakerLitres==0);
    if (!Pool->SetPortableSurface(true) || !Pool->AddWaterImpulse(.5f,.5f,1.5f,4)) return false;
    for (int32 I=0;I<4;++I) Pool->AdvanceWater(.05);
    TestTrue(TEXT("CPU launches spray"),Pool->GetWaterStats().FlyingParcels>0 && Pool->GetWaterStats().bBreakerSprayActive);
    TestTrue(TEXT("Keep rendering during last flight"),Pool->SetBreakingWaves(false) &&
        Pool->GetWaterStats().bBreakerSprayActive);
    for (int32 I=0;I<24;++I) Pool->AdvanceWater(.05);
    TestTrue(TEXT("Retire portable spray after landing"),Pool->GetGrid().breakers.slots.empty() &&
        !Pool->GetWaterStats().bBreakerSprayActive);
    TestNull(TEXT("Release portable material"),Surface->GetMaterial(SpraySlot));
    return true;
}
#endif
