#include "OpenWaterDomain.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "OpenWaterCheckpoint.h"
#include "Editor.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

// Own the transient domain through early exits and the final GPU readback.
// Poll once per automation frame. Flushing the render thread alone does not
// guarantee that the GPU fence has signaled by the next poll.
namespace
{
class FPausedCheckpoint final : public IAutomationLatentCommand
{
    FAutomationTestBase& Test;
    TWeakObjectPtr<AOpenWaterDomain> Domain;
public:
    FPausedCheckpoint(FAutomationTestBase& InTest,AOpenWaterDomain* InDomain)
        : Test(InTest), Domain(InDomain) {}
    ~FPausedCheckpoint() override
    {
        if (auto* Pool=Domain.Get()) Pool->Destroy();
    }
    bool Update() override
    {
        auto* Pool=Domain.Get();
        if (!Test.TestNotNull(TEXT("Paused domain"),Pool)) return true;
        TArray<uint8> Packet;
        if (!Pool->CaptureWaterCheckpoint(Packet))
        {
            if (GetCurrentRunTime()<15) return false;
            Test.AddError(TEXT("Paused checkpoint GPU readback timed out"));
            return true;
        }
        OpenWater::Grid Saved;
        OpenWater::Checkpoint::Levels Levels;
        Test.TestTrue(TEXT("Paused poll collects the completed step"),
            !Pool->bRunning && !Packet.IsEmpty() && OpenWater::Checkpoint::Decode(
                {Packet.GetData(),size_t(Packet.Num())},Saved,Levels) &&
            Saved.time>0 && Saved.time==Pool->GetWaterStats().Seconds);
        return true;
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterCheckpointTest,"OpenWater.Editor.Checkpoints",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FWaterCheckpointTest::RunTest(const FString&)
{
    UWorld* World=GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
    if (!TestNotNull(TEXT("Editor world"),World)) return false;
    FActorSpawnParameters Spawn;
    Spawn.ObjectFlags=RF_Transient;
    const FVector Origin(5730,-4200,83000);
    auto* Pool=World->SpawnActor<AOpenWaterDomain>(Origin,FRotator(0,51,0),Spawn);
    if (!TestNotNull(TEXT("Receiving domain"),Pool)) return false;
    const auto PausedCheck=MakeShared<FPausedCheckpoint>(*this,Pool);
    Pool->bRunning=false;
    Pool->Configure(EOpenWaterPreset::Drain,32);
    if (!TestTrue(TEXT("Resident receiver"),Pool->SetResidentSurface(true) && Pool->SetWaterSides(true))) return false;
    TestTrue(TEXT("Distinct previous clock"),Pool->AdvanceResident(.0625f));
    const auto* Previous=Pool->WaterField.Get();
    const int32 Ticket=Pool->RequestWaterProbes({FVector2D(.5,.5)});
    TestTrue(TEXT("Previous readback"),Ticket!=0);

    OpenWater::Grid Ref;
    Ref.Reset(OpenWater::Scene::Custom,65);
    Ref.dx=.125f;
    Ref.time=7312.125;
    for (int32 I=0;I<int32(Ref.cells.size());++I)
        Ref.cells[I]=I%Ref.width<=15 ? OpenWater::Cell{1.15f,1.61f,-.23f,0} : OpenWater::Cell{.35f,0,0,0};
    Ref.cells.back()={0,0,0,7};
    Ref.initial=Ref.Volume();
    Ref.rates[101]=.02f;
    Ref.rates[520]=-.03f;
    TestTrue(TEXT("Motion, tide, pour and wake"),Ref.SetContainerMotion({-.27f,.12f,.45f,-.09f}) &&
        Ref.SetWaveMaker({.64f,1.92f,.78f,.46f}) && Ref.SetOcean({true,.41f,.037f,1.3f}) &&
        Ref.wake.Begin({.13f,.26f,.88f,.72f,1.65f,1.3f,.74f,.08f},Ref.time,Ref.width,Ref.height,Ref.dx) &&
        Ref.StartPour({.3f,.63f,.2f,1.1f,.55f,.023f,1.4f}));
    Ref.breakers.Enable(Ref.width,Ref.height,Ref.dx,true);
    // After 9 ms, 23 jets are airborne. The next step catches 11 in the rising front.
    Ref.Advance(.009);
    Ref.breakers.Enable(Ref.width,Ref.height,Ref.dx,false);
    const OpenWater::Checkpoint::Levels Levels{.55f,-.375f};
    const auto Binary=OpenWater::Checkpoint::Encode(Ref,Levels);
    if (!TestTrue(TEXT("Stopped launch with water in flight"),Ref.breakers.Count()>0 && !Binary.empty())) return false;
    TArray<uint8> Packet(Binary.data(),int32(Binary.size()));
    Packet.Last()^=1;
    TestTrue(TEXT("Corrupt data does not disturb pending work"),!Pool->RestoreWaterCheckpoint(Packet) &&
        Pool->WaterField==Previous && Pool->Resolution==32 && !Pool->RequestWaterProbes({FVector2D(.3,.7)}));
    Packet.Last()^=1;
    if (!TestTrue(TEXT("CPU to GPU"),Pool->RestoreWaterCheckpoint(Packet))) return false;
    const auto S=Pool->GetWaterStats();
    TArray<FVector4> Samples;
    double Seconds=0;
    TestTrue(TEXT("New resources and invalidated probe"),Pool->WaterField!=Previous &&
        Pool->PollWaterProbes(Ticket,Samples,Seconds)==EOpenWaterProbeState::Unavailable);
    TestTrue(TEXT("Receiver keeps pose, display and pause"),Pool->GetActorLocation().Equals(Origin) &&
        FMath::Abs(Pool->GetActorRotation().Yaw-51)<.001 && !Pool->bRunning && S.bResident && S.bWaterSidesActive);
    TestTrue(TEXT("Restored geometry"),Pool->Resolution==65 && Pool->Preset==EOpenWaterPreset::Custom &&
        Pool->CellMetres==Ref.dx && Pool->WaterLevelMetres==Levels.still &&
        Pool->BedMetres.Num()==65*48 && Pool->BedMetres.Last()==7);
    TestTrue(TEXT("Restored sources"),S.Seconds==Ref.time && S.ScheduledSeconds==S.Seconds &&
        S.bOpenOcean && S.bWakeActive && !S.bBreakingWaves && S.FlyingParcels==Ref.breakers.Count() &&
        S.PourAirborneLitres>0);
    TArray<uint8> Out;
    TestTrue(TEXT("No drift during upload"),Pool->CaptureWaterCheckpoint(Out) && Out==Packet);

    constexpr float Step=.005f;
    const int32 Before=Ref.breakers.Count();
    Ref.Advance(Step);
    if (!TestTrue(TEXT("Save resident step"),Pool->AdvanceResident(Step) && Pool->CaptureWaterCheckpoint(Out))) return false;
    OpenWater::Grid Solved;
    OpenWater::Checkpoint::Levels Saved;
    if (!TestTrue(TEXT("Read resident bytes"),OpenWater::Checkpoint::Decode(
        {Out.GetData(),size_t(Out.Num())},Solved,Saved) && Ref.cells.size()==Solved.cells.size())) return false;
    double Peak=0;
    for (int32 I=0;I<int32(Ref.cells.size());++I)
    {
        const auto A=Ref.cells[I],B=Solved.cells[I];
        Peak=FMath::Max(Peak,FMath::Abs(A.qx-B.qx)+FMath::Abs(A.qy-B.qy)+FMath::Abs(A.h-B.h));
    }
    AddInfo(FString::Printf(TEXT("Checkpoint %d bytes, %d parcels, peak h+qx+qy difference %g"),
        Out.Num(),Solved.breakers.Count(),Peak));
    TestTrue(TEXT("Same physical step"),FMath::Abs(Solved.time-Ref.time)<1.e-6 && Peak<1.e-4 &&
        Solved.rates==Ref.rates && Solved.breakers.Count()==Ref.breakers.Count() &&
        Solved.breakers.Count()>0 && Solved.breakers.Count()<Before &&
        FMath::Abs(Solved.Volume()-Ref.Volume())<.00001 && FMath::Abs(Solved.added-Ref.added)<1.e-6 &&
        FMath::Abs(Solved.removed-Ref.removed)<1.e-6 && Saved.receiver==Levels.receiver);

    // Unsatisfied substep budget belongs to the old scheduler, not the save.
    Pool->MaxResidentSteps=1;
    if (!TestTrue(TEXT("Save with debt"),Pool->AdvanceResident(.1f) && Pool->CaptureWaterCheckpoint(Out))) return false;
    const auto Behind=Pool->GetWaterStats();
    TestTrue(TEXT("Debt confirmed"),Behind.Seconds<Behind.ScheduledSeconds-.05);
    if (!TestTrue(TEXT("Restore over running backend"),Pool->RestoreWaterCheckpoint(Out))) return false;
    TestEqual(TEXT("Schedule starts at completed clock"),Pool->GetWaterStats().ScheduledSeconds,Behind.Seconds);

    if (!TestTrue(TEXT("Switch to CPU"),Pool->SetPortableSurface(true))) return false;
    Pool->Configure(EOpenWaterPreset::Breach,48);
    if (!TestTrue(TEXT("GPU to CPU"),Pool->RestoreWaterCheckpoint(Out))) return false;
    TestTrue(TEXT("Exact CPU reload"),Pool->IsPortableSurfaceActive() &&
        Pool->CaptureWaterCheckpoint(Packet) && Out==Packet);
    Pool->ResetWater();
    TestTrue(TEXT("Reset uses restored terrain and still level"),Pool->SampleWater(.25,.25).X==Levels.still &&
        Pool->SampleWater(1,1).W==7 && Pool->GetWaterStats().Seconds==0);

    // The diagnostic compute path returns later. A pause must allow a pending
    // batch to finish, without exposing the old CPU field as a successful save.
    Pool->SetPortableSurface(false);
    Pool->bUseGPU=true;
    Pool->bRunning=true;
    Pool->Tick(.005f);
    Pool->bRunning=false;
    TestTrue(TEXT("First poll waits"),!Pool->CaptureWaterCheckpoint(Out) && Out.IsEmpty());
    FAutomationTestFramework::Get().EnqueueLatentCommand(PausedCheck);
    return true;
}
#endif
