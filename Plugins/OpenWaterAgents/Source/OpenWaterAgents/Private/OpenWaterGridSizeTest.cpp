#include "OpenWaterDomain.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Editor.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "TextureResource.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterGridSizeTest,"OpenWater.GPU.GridSize",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWaterGridSizeTest::RunTest(const FString&)
{
    UWorld* World=GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
    if (!TestNotNull(TEXT("Editor world"),World)) return false;
    FActorSpawnParameters Spawn;
    Spawn.ObjectFlags=RF_Transient;
    auto* Pool=World->SpawnActor<AOpenWaterDomain>(FVector(0,0,45000),FRotator::ZeroRotator,Spawn);
    if (!TestNotNull(TEXT("Temporary basin"),Pool)) return false;
    ON_SCOPE_EXIT { World->DestroyActor(Pool); };
    Pool->bRunning=false;
    TArray<float> Bed;
    constexpr float Step=1.f/256;
    // A rectangular field and its transpose have equal storage. Check both
    // after a live resize, including the last partial compute group.
    for (const FIntPoint Size : {FIntPoint(97,33),FIntPoint(33,97)})
    {
        const int32 W=Size.X,H=Size.Y;
        Bed.Init(0,W*H);
        Bed.Last()=.125f;
        if (!TestTrue(TEXT("Odd rectangular terrain"),Pool->LoadTerrain(W,.125f,.5f,Bed,H))) return false;
        TestTrue(TEXT("Reject wrong extent without replacing terrain"),
            !Pool->LoadTerrain(W,.5f,0,Bed,H-1) && !Pool->LoadTerrain(W,.5f,0,Bed,MAX_int32) &&
            Pool->GetWaterResolution()==Size && Pool->SampleWater(1,1).W==.125);
        if (!TestTrue(TEXT("Supply at far corner"),Pool->SetFlow(1-.5f/W,1-.5f/H,.001f,.5f))) return false;
        auto Reference=Pool->GetGrid();
        Reference.Advance(Step);
        if (!TestTrue(TEXT("Complete resident step"),Pool->SetResidentSurface(true) &&
            Pool->AdvanceResident(Step) && Pool->SyncWaterSnapshot())) return false;
        const auto& Grid=Pool->GetGrid();
        TestTrue(TEXT("Water and foam targets follow both dimensions"),Pool->WaterField && Pool->SurfaceHistory &&
            Pool->WaterField->SizeX==W && Pool->WaterField->SizeY==H &&
            Pool->SurfaceHistory->SizeX==W && Pool->SurfaceHistory->SizeY==H);
        float Error=0;
        for (size_t I=0;I<Reference.cells.size();++I)
            Error=FMath::Max(Error,FMath::Abs(Grid.cells[I].h-Reference.cells[I].h));
        TestTrue(TEXT("Corner depth and volume agree with CPU"),Error<1.e-5f &&
            Grid.cells.back().h>.375f && FMath::Abs(Grid.Volume()-Reference.Volume())<1.e-5);

        TArray<uint8> Packet;
        if (!TestTrue(TEXT("Capture nonstandard footprint"),Pool->CaptureWaterCheckpoint(Packet))) return false;
        Pool->Configure(EOpenWaterPreset::Custom,H,W);
        TestTrue(TEXT("Transposed grid cannot reinterpret the old bed"),Pool->GetGrid().Volume()==0);
        if (!TestTrue(TEXT("Restore shape and corner"),Pool->RestoreWaterCheckpoint(Packet) &&
            Pool->GetWaterResolution()==Size && Pool->GetGrid().cells.back().h>.375f)) return false;
        Pool->ResetWater();
        TestTrue(TEXT("Reset keeps shape and imported bed"),Pool->GetWaterResolution()==Size &&
            Pool->SampleWater(1,1).X==.375 && Pool->SampleWater(1,1).W==.125);
    }

    // At this size the old 10-bit weight could overflow a concentrated
    // bin. The adaptive scale must still give a flat bed unit irradiance.
    constexpr int32 Side=AOpenWaterDomain::MaxResolution;
    Bed.Init(0,Side*Side);
    if (!TestTrue(TEXT("Largest square resident pool"),Pool->LoadTerrain(Side,.125f,.5f,Bed,Side) &&
        Pool->SetWindWaves(0) && Pool->SetResidentSurface(true) &&
        Pool->SetWaterCaustics(FVector::DownVector,.8f) && Pool->AdvanceResident(Step) &&
        Pool->SyncWaterSnapshot())) return false;
    TestTrue(TEXT("Level square preserves volume"),FMath::Abs(Pool->GetGrid().Volume()-Side*Side/128.)<.001);
    if (!TestNotNull(TEXT("Large light map"),Pool->CausticField.Get())) return false;
    TArray<FFloat16Color> Sun;
    auto* Target=Pool->CausticField->GameThread_GetRenderTargetResource();
    if (!TestTrue(TEXT("Full square projection"),Target->ReadFloat16Pixels(Sun) && Sun.Num()==4*Side*Side)) return false;
    double Sum=0;
    constexpr int32 Border=32,Stride=2*Side;
    for (int32 Y=Border;Y<Stride-Border;++Y)
    for (int32 X=Border;X<Stride-Border;++X)
        Sum+=Sun[Y*Stride+X].R.GetFloat();
    const double Mean=Sum/FMath::Square(Stride-2*Border);
    UE_LOG(LogTemp,Display,TEXT("Water grid %dx%d light mean=%.6f volume=%.4f"),Side,Side,Mean,Pool->GetGrid().Volume());
    TestTrue(TEXT("Large projection retains unit power"),FMath::Abs(Mean-1)<.01);
    return !HasAnyErrors();
}
#endif
