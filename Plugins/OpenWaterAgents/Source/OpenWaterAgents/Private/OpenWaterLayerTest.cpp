#include "OpenWaterToolset.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Components/BoxComponent.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterLayerTest,"OpenWater.Editor.Layers",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWaterLayerTest::RunTest(const FString&)
{
    using T=UOpenWaterToolset;
    UWorld* World=GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
    if (!TestNotNull(TEXT("Editor world"),World)) return false;
    FActorSpawnParameters Spawn;
    Spawn.ObjectFlags=RF_Transient;
    auto* Pool=World->SpawnActor<AOpenWaterDomain>(FVector(0,0,69000),FRotator::ZeroRotator,Spawn);
    auto* Floor=World->SpawnActor<AActor>(Spawn);
    auto* Bridge=World->SpawnActor<AActor>(Spawn);
    ON_SCOPE_EXIT
    {
        if (Pool) World->DestroyActor(Pool);
        if (Floor) World->DestroyActor(Floor);
        if (Bridge) World->DestroyActor(Bridge);
    };
    if (!Pool || !Floor || !Bridge) return false;
    const FString Id=Pool->GetName();
    Pool->Configure(EOpenWaterPreset::Lake,32);
    Pool->bRunning=false;
    const FVector Origin(5000001.375,-400004.625,52000.625);
    const auto Start=T::MoveWaterDomain(Id,Origin,37);
    TestTrue(TEXT("Distant yawed domain"),Start.Error.IsEmpty() && Start.WorldCm.Equals(Origin) &&
        FMath::IsNearlyEqual(Start.YawDegrees,37.,.0001));
    auto Slab=[&](AActor* Owner,double Top)
    {
        auto* Box=NewObject<UBoxComponent>(Owner);
        Owner->SetRootComponent(Box);
        Box->SetBoxExtent(FVector(225,175,10));
        Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Box->SetCollisionResponseToAllChannels(ECR_Block);
        Box->SetWorldLocationAndRotation(Origin+FVector(0,0,Top-10),Pool->GetActorRotation());
        Box->RegisterComponent();
    };
    Slab(Floor,-125);
    Slab(Bridge,90);
    auto Near=[](double A,double B){return FMath::Abs(A-B)<.001;};
    const auto Roof=T::BakeWaterTerrain(Id,.12f,0,2);
    TestTrue(TEXT("Default samples roof"),Roof.Error.IsEmpty() && Near(Roof.BedMetres,.9) && Roof.DepthMetres==0);
    const auto Below=T::BakeWaterLayer(Id,.12f,0,-2,.5f,{});
    TestTrue(TEXT("Start in the opening"),Below.Error.IsEmpty() && Near(Below.DepthMetres,1.25));
    const auto Through=T::BakeWaterLayer(Id,.12f,.1f,-2,2,{Bridge});
    TestTrue(TEXT("Exclude only the bridge"),Through.Error.IsEmpty() && Near(Through.DepthMetres,1.35));
    TestTrue(TEXT("Step water"),Pool->AdvanceWater(.02)>0);
    const auto Before=Pool->GetWaterStats();
    TestFalse(TEXT("No floor"),T::BakeWaterLayer(Id,.05f,2,-.5f,.5f,{}).Error.IsEmpty());
    TestFalse(TEXT("Missing coverage"),T::BakeWaterLayer(Id,.3f,1,-2,.5f,{}).Error.IsEmpty());
    TestFalse(TEXT("Missing actor"),Pool->SampleTerrainLayer(-2,2,{nullptr}));
    TestFalse(TEXT("Inverted range"),Pool->SampleTerrainLayer(1,-1,{}));
    TestFalse(TEXT("Excluding the floor"),Pool->SampleTerrainLayer(-2,2,{Bridge,Floor}));
    const auto Kept=T::InspectWater(Id);
    TestTrue(TEXT("Failures keep state"),Kept.Stats.Seconds==Before.Seconds && Near(Kept.SpacingMetres,.12) &&
        Near(Pool->WaterLevelMetres,.1) && Near(Kept.DepthMetres,1.35));

    const auto Moved=T::MoveWaterDomain(Id,FVector(19,33,86000),-83);
    TestTrue(TEXT("Motion carries the solved bed"),Moved.Error.IsEmpty() && Near(Moved.YawDegrees,-83) &&
        Moved.Stats.Seconds==Before.Seconds && Moved.Stats.Litres==Before.Litres && Near(Moved.BedMetres,-1.25));
    Pool->SetActorScale3D(FVector(2));
    TestFalse(TEXT("Cannot bake a scaled grid"),Pool->SampleTerrain(2));
    TestFalse(TEXT("No implicit resizing"),Pool->SetWaterPose(Origin,37));
    Pool->SetActorScale3D(FVector::OneVector);
    TestTrue(TEXT("Return"),Pool->SetWaterPose(Origin,37));

    // Height input exceeds 320 m. Verify the full-precision resident
    // state and manual handoff as well as CPU construction.
    TArray<float> Bed;
    Bed.Init(500.25f,32*24);
    if (!TestTrue(TEXT("High bed"),Pool->LoadTerrain(32,.12f,500.75f,Bed))) return false;
    TestTrue(TEXT("Half metre above the plateau"),Pool->SampleWater(.5,.5).X==.5);
    if (!TestTrue(TEXT("Resident surface"),Pool->SetResidentSurface(true))) return false;
    TestTrue(TEXT("Waterline"),Pool->SetUnderwaterView(true));
    TestTrue(TEXT("Enable caustics"),Pool->SetWaterCaustics(FVector(.3,.5,-1),.75f));
    TestTrue(TEXT("Resident step"),Pool->AdvanceResident(.02f));
    const auto InFlight=Pool->GetWaterStats();
    const int32 Ticket=Pool->RequestWaterProbes({FVector2D(.5,.5)});
    const auto Carried=T::MoveWaterDomain(Id,FVector(17,0,12345),143);
    TestTrue(TEXT("Resident move keeps clock and view"),Carried.Error.IsEmpty() && Carried.Stats.bResident &&
        Carried.UnderwaterActive && Carried.CausticsActive &&
        Carried.Stats.ScheduledSeconds==InFlight.ScheduledSeconds && Carried.Stats.bSamplesStale);
    // A smooth reversal leaves a tiny, non-zero displacement. Primitive
    // roots report no movement when this is below their transform tolerance.
    const FVector Stop=Pool->GetActorLocation();
    const FVector Reversing=Stop+FVector(0,1.e-7,0);
    TestTrue(TEXT("Nonzero displacement"),Reversing.Y!=Stop.Y);
    TestTrue(TEXT("Keep stepping during a smooth reversal"),Pool->SetWaterPose(Reversing,143,true));
    TestTrue(TEXT("At the requested stop"),Pool->GetActorLocation().Equals(Reversing));
    TestTrue(TEXT("Move past the stop"),Pool->SetWaterPose(Stop+FVector(0,.1,0),143,true) &&
        Pool->GetActorLocation().Equals(Stop+FVector(0,.1,0)));
    TestTrue(TEXT("Local probe was not cancelled"),Ticket>0 && Pool->RequestWaterProbes({FVector2D(.5,.5)})==0);
    TestTrue(TEXT("Sync plateau"),Pool->SyncWaterSnapshot());
    TestTrue(TEXT("Depth and bed after move"),Pool->SampleWater(.5,.5).X==.5 &&
        Pool->SampleWater(.5,.5).W==500.25 && FMath::Abs(Pool->GetWaterStats().ErrorLitres)<.01);
    return true;
}
#endif
