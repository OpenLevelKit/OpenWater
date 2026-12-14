#include "OpenWaterDomain.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterLayerBindingTest,"OpenWater.Editor.SubmergedMeshes",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWaterLayerBindingTest::RunTest(const FString&)
{
    UWorld* World=GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
    if (!TestNotNull(TEXT("Editor world"),World)) return false;
    FActorSpawnParameters Spawn;
    Spawn.ObjectFlags=RF_Transient;
    auto* Pool=World->SpawnActor<AOpenWaterDomain>(FVector(0,0,45000),FRotator::ZeroRotator,Spawn);
    auto* Prop=World->SpawnActor<AActor>(Spawn);
    ON_SCOPE_EXIT
    {
        if (Pool) World->DestroyActor(Pool);
        if (Prop) World->DestroyActor(Prop);
    };
    if (!Pool || !Prop) return false;
    auto* Mesh=NewObject<UStaticMeshComponent>(Prop);
    Prop->SetRootComponent(Mesh);
    Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Plane.Plane")));
    Mesh->RegisterComponent();
    auto* Original=Mesh->GetMaterial(0);
    const FLinearColor Tint(.5f,1,.3f,.45f);
    TestFalse(TEXT("Reject missing mesh"),Pool->SetSubmergedMesh(nullptr,0,Tint));
    TestFalse(TEXT("Reject missing slot"),Pool->SetSubmergedMesh(Mesh,Mesh->GetNumMaterials(),Tint));
    TestTrue(TEXT("Register layer"),Pool->SetSubmergedMesh(Mesh,0,Tint));
    TestTrue(TEXT("Update layer"),Pool->SetSubmergedMesh(Mesh,0,Tint,nullptr,1.6f));
    TestFalse(TEXT("Reject opacity"),Pool->SetSubmergedMesh(Mesh,0,FLinearColor(1,1,1,1.1f)));
    TestFalse(TEXT("Reject scale"),Pool->SetSubmergedMesh(Mesh,0,Tint,nullptr,.5f));
    Pool->ResetWater();
    const auto& Items=Pool->GetSubmergedMeshes();
    TestTrue(TEXT("Keep one valid assignment through reset"),Items.Num()==1 && Items[0].UVScale==1.6f);
    TestTrue(TEXT("Editor stores intent only"),Pool->HasSubmergedMesh(Mesh) && !Pool->HasSubmergedMesh(Mesh,0,true));
    TestTrue(TEXT("Editor leaves override alone"),Original==Mesh->GetMaterial(0) && Mesh->GetNumOverrideMaterials()==0);
    TestTrue(TEXT("Remove layer"),Pool->RemoveSubmergedMesh(Mesh));
    TestFalse(TEXT("Already removed"),Pool->RemoveSubmergedMesh(Mesh));
    return true;
}
#endif
