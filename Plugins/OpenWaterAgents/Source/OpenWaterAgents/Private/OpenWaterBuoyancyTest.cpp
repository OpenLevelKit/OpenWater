#include "OpenWaterDomain.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "OpenWaterBuoyancyComponent.h"
#include "Components/BoxComponent.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterBuoyancyTest,"OpenWater.Editor.Buoyancy",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWaterBuoyancyTest::RunTest(const FString&)
{
    UWorld* World=GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
    if (!TestNotNull(TEXT("Editor world"),World)) return false;
    FActorSpawnParameters Spawn;
    Spawn.ObjectFlags=RF_Transient;
    auto* Pool=World->SpawnActor<AOpenWaterDomain>(FVector(0,0,45000),FRotator::ZeroRotator,Spawn);
    auto* A=World->SpawnActor<AActor>(Spawn);
    auto* B=World->SpawnActor<AActor>(Spawn);
    ON_SCOPE_EXIT
    {
        if (Pool) World->DestroyActor(Pool);
        if (A) World->DestroyActor(A);
        if (B) World->DestroyActor(B);
    };
    if (!Pool || !A || !B) return false;
    auto* Float=Pool->Buoyancy.Get();
    if (!TestNotNull(TEXT("Domain buoyancy component"),Float)) return false;
    FOpenWaterSphere S;
    TestFalse(TEXT("Reject self"),Float->SetBuoyantBody(Pool,{S}));
    TestFalse(TEXT("Primitive root required"),Float->SetBuoyantBody(A,{S}));
    for (auto* Body:{A,B})
    {
        auto* Box=NewObject<UBoxComponent>(Body);
        Body->SetRootComponent(Box);
        Box->RegisterComponent();
    }
    TestFalse(TEXT("No empty sets"),Float->SetBuoyantBody(A,{}));
    TestTrue(TEXT("Register first"),Float->SetBuoyantBody(A,{S}));
    TestTrue(TEXT("Register second"),Float->SetBuoyantBody(B,{S}));
    TArray<FOpenWaterSphere> Many;
    Many.Init(S,AOpenWaterDomain::MaxProbeCount-1);
    TestTrue(TEXT("Replace and fill batch"),Float->SetBuoyantBody(A,Many));
    TestFalse(TEXT("Capacity shared between bodies"),Float->SetBuoyantBody(B,{S,S}));
    S.RadiusMetres=0;
    TestFalse(TEXT("Positive radius"),Float->SetBuoyantBody(A,{S}));
    TestTrue(TEXT("Rejected replacements preserve both"),Float->GetBodies().Num()==2 &&
        Float->GetBodies()[0].Spheres.Num()==Many.Num() && Float->GetBodies()[1].Spheres.Num()==1);
    Pool->ResetWater();
    TestTrue(TEXT("Keep binding on reset"),Float->GetBuoyancyState(A).bRegistered);
    TestTrue(TEXT("Remove first"),Float->RemoveBuoyantBody(A));
    TestFalse(TEXT("First released"),Float->GetBuoyancyState(A).bRegistered);
    TestFalse(TEXT("Already removed"),Float->RemoveBuoyantBody(A));
    TestTrue(TEXT("Remove second"),Float->RemoveBuoyantBody(B));
    TestFalse(TEXT("Idle component"),Float->IsComponentTickEnabled());
    return true;
}
#endif
