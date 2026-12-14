#include "OpenWaterToolset.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Editor.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterTraceEditorTest,"OpenWater.Editor.Traces",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWaterTraceEditorTest::RunTest(const FString&)
{
    using T=UOpenWaterToolset;
    using E=EOpenWaterProbeState;
    UWorld* World=GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
    if (!TestNotNull(TEXT("Editor world"),World)) return false;
    FActorSpawnParameters Spawn;
    Spawn.ObjectFlags=RF_Transient;
    auto* Water=World->SpawnActor<AOpenWaterDomain>(Spawn);
    if (!TestNotNull(TEXT("Domain"),Water)) return false;
    ON_SCOPE_EXIT { World->DestroyActor(Water); };
    Water->bRunning=false;
    const FString Id=Water->GetName();
    const FVector Origin(5012345.125,-200004.25,12500000.375);
    TArray<float> Bed;
    Bed.Init(-1.f,32*24);
    if (!Water->LoadTerrain(32,.25f,.25f,Bed) || !Water->SetWaterPose(Origin,37)) return false;
    const auto Path=[&](FVector A,FVector B)
    {
        FOpenWaterSegment S;
        S.StartCm=Water->GetActorTransform().TransformPosition(A);
        S.EndCm=Water->GetActorTransform().TransformPosition(B);
        return S;
    };
    const auto In=Path({-550,8,125},{250,8,-75});
    const auto Out=Path({500,0,-80},{500,0,125});
    const auto Up=Path({10,25,-25},{10,25,175});
    const FVector Expected=Water->GetActorTransform().TransformPosition(FVector(-150,8,25));
    TArray<FOpenWaterSegment> Many;
    Many.Init(In,AOpenWaterDomain::MaxProbeCount+1);
    TestEqual(TEXT("Batch overflow"),Water->RequestWaterTraces(Many),0);
    TestEqual(TEXT("Empty batch"),Water->RequestWaterTraces({}),0);
    TestEqual(TEXT("Whole batch rejected"),Water->RequestWaterTraces({In,FOpenWaterSegment{}}),0);
    const int32 Ticket=Water->RequestWaterTraces({In,Out,Up});
    TestTrue(TEXT("Trace ticket"),Ticket>0);
    TestEqual(TEXT("One batch per domain"),Water->RequestWaterTraces({Up}),0);
    double Time=-1;
    TArray<FOpenWaterHit> Hits;
    TestTrue(TEXT("Wrong ticket"),Water->PollWaterTraces(Ticket+1,Hits,Time)==E::Unavailable);
    TestTrue(TEXT("Move before poll"),Water->SetWaterPose(Origin+FVector(0,0,500),-24));
    Water->AdvanceWater(.1);
    TestTrue(TEXT("Use submission state"),Water->PollWaterTraces(Ticket,Hits,Time)==E::Ready && Time==0);
    if (!TestEqual(TEXT("Ordered results"),Hits.Num(),3)) return false;
    TestTrue(TEXT("Transformed hit"),Hits[0].bHit && Hits[0].PositionCm.Equals(Expected,1.e-6) &&
        Hits[0].SurfaceUV.Equals(FVector2D(.5-150./800,.5+8./600),1.e-9) &&
        FMath::Abs(Hits[0].Fraction-.5)<1.e-8 && Hits[0].Normal.Equals(FVector::UpVector) &&
        Hits[0].DepthMetres==1.25 && Hits[0].VelocityMetresPerSecond.IsNearlyZero());
    TestTrue(TEXT("Miss"),!Hits[1].bHit && Hits[1].Fraction==-1);
    TestTrue(TEXT("Rising hit"),Hits[2].bHit && FMath::Abs(Hits[2].Fraction-.25)<1.e-8);
    TestTrue(TEXT("Consumed"),Water->PollWaterTraces(Ticket,Hits,Time)==E::Unavailable && Hits.IsEmpty());
    const auto Current=Path({0,0,100},{0,0,0});
    const auto CPU=T::TraceWater(Id,{Current});
    TestTrue(TEXT("Immediate CPU MCP result"),CPU.Ready && CPU.Seconds>.09 &&
        CPU.Hits.Num()==1 && CPU.Hits[0].bHit && CPU.Hits[0].Fraction==.75);
    TestFalse(TEXT("Empty touch"),Water->AddWaterImpulseAlongSegment({},1,1));
    TestFalse(TEXT("Zero speed"),Water->AddWaterImpulseAlongSegment(Current,1,0));
    TestFalse(TEXT("Undersized impulse"),Water->AddWaterImpulseAlongSegment(Current,.1f,1));
    const auto BeforeTouch=Water->GetWaterStats().Litres;
    TestTrue(TEXT("CPU touch"),Water->AddWaterImpulseAlongSegment(Current,1,1));
    TestTrue(TEXT("Outward velocity"),Water->SampleWater(.56f,.5f).Y>.1);
    TestEqual(TEXT("Touch conserves mass"),Water->GetWaterStats().Litres,BeforeTouch);
    const int32 Reset=Water->RequestWaterTraces({Current});
    Water->ResetWater();
    TestTrue(TEXT("Reset expires ticket"),Reset>0 && Water->PollWaterTraces(Reset,Hits,Time)==E::Unavailable);
    Water->SetActorScale3D(FVector(1,2,1));
    TestEqual(TEXT("Reject non-unit pose"),Water->RequestWaterTraces({Current}),0);
    Water->SetActorScale3D(FVector::OneVector);
    Water->SetActorRotation(FRotator(10,0,0));
    TestEqual(TEXT("Reject tilted pose"),Water->RequestWaterTraces({Current}),0);
    Water->SetActorRotation(FRotator::ZeroRotator);
    if (Water->CanUseGPU(true))
    {
        const int32 Before=Water->RequestWaterTraces({Current});
        if (!TestTrue(TEXT("Enable GPU"),Water->SetResidentSurface(true))) return false;
        TestTrue(TEXT("Backend expires ticket"),Before>0 && Water->PollWaterTraces(Before,Hits,Time)==E::Unavailable);
        const auto GPU=T::TraceWater(Id,{Current});
        TestTrue(TEXT("Queued"),GPU.Ticket>0 && !GPU.Ready && GPU.Error.IsEmpty());
        TestTrue(TEXT("Independent point probe"),Water->RequestWaterProbes({FVector2D(.5,.5)})>0);
        TestTrue(TEXT("Touch while reporting"),Water->AddWaterImpulseAlongSegment(Current,1,1));
        TestFalse(TEXT("Busy trace"),T::TraceWater(Id,{Current}).Error.IsEmpty());
        TestFalse(TEXT("Ambiguous poll"),T::TraceWater(Id,{Current},GPU.Ticket).Error.IsEmpty());
        T::ControlWater(Id,TEXT("cancel_trace"));
        TestFalse(TEXT("Canceled trace"),T::TraceWater(Id,{},GPU.Ticket).Error.IsEmpty());
        TestTrue(TEXT("Reset in flight"),Water->RequestWaterTraces({Current})>0);
        Water->ResetWater();
    }
    return true;
}
#endif
