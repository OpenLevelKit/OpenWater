#include "OpenWaterDomain.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Editor.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "TextureResource.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterCausticTest,"OpenWater.GPU.Caustics",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWaterCausticTest::RunTest(const FString&)
{
    UWorld* World=GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
    if (!TestNotNull(TEXT("Editor world"),World)) return false;
    FActorSpawnParameters Spawn;
    Spawn.ObjectFlags=RF_Transient;
    auto* Pool=World->SpawnActor<AOpenWaterDomain>(FVector(0,0,45000),FRotator::ZeroRotator,Spawn);
    if (!TestNotNull(TEXT("Temporary optical domain"),Pool)) return false;
    ON_SCOPE_EXIT { World->DestroyActor(Pool); };
    Pool->bRunning=false;
    constexpr int32 W=128,H=96;
    TArray<float> Bed;
    Bed.Init(0,W*H);
    TestTrue(TEXT("Flat basin"),Pool->LoadTerrain(W,.0625f,.8f,Bed));
    TestTrue(TEXT("Small waves"),Pool->SetWindWaves(.075f));
    if (!TestTrue(TEXT("Resident basin"),Pool->SetResidentSurface(true))) return false;
    TestNull(TEXT("No projection by default"),Pool->CausticField.Get());
    TestFalse(TEXT("Reject an upward source"),Pool->SetWaterCaustics(FVector::UpVector,.8f));
    TestFalse(TEXT("Reject zero direction"),Pool->SetWaterCaustics(FVector::ZeroVector,.8f));
    TestFalse(TEXT("Reject excessive gain"),Pool->SetWaterCaustics(FVector::DownVector,1.01f));
    const auto Initial=Pool->GetWaterStats();
    const auto Cells=Pool->GetGrid().cells;

    auto Read=[this,Pool](TArray<FFloat16Color>& Pixels)
    {
        if (!TestNotNull(TEXT("Projection target"),Pool->CausticField.Get())) return false;
        auto* Target=Pool->CausticField->GameThread_GetRenderTargetResource();
        return TestTrue(TEXT("Full projected image"),Target->ReadFloat16Pixels(Pixels) && Pixels.Num()==4*W*H);
    };
    TArray<FFloat16Color> Sun,Again,Side,Dry;
    TestTrue(TEXT("Overhead source"),Pool->SetWaterCaustics(FVector(0,0,-2),.8f));
    if (!Read(Sun)) return false;
    TestTrue(TEXT("Repeat without a clock tick"),Pool->SetWaterCaustics(FVector::DownVector,.8f));
    if (!Read(Again)) return false;
    TestTrue(TEXT("Fixed-point repeat"),FMemory::Memcmp(Sun.GetData(),Again.GetData(),Sun.Num()*sizeof(FFloat16Color))==0);
    TestTrue(TEXT("Oblique source"),Pool->SetWaterCaustics(FVector(1,0,-2),.8f));
    if (!Read(Side)) return false;

    // Interior of a flat, unoccluded bed. Refracted rays concentrate in some
    // bins, but the integrated power should stay close to the incident flux.
    double Total=0,Square=0,Change=0;
    int32 Count=0;
    bool Valid=true;
    for (int32 Y=16;Y<2*H-16;++Y)
    for (int32 X=16;X<2*W-16;++X)
    {
        const int32 I=Y*2*W+X;
        const FLinearColor C=Sun[I].GetFloats();
        Valid&=C.R>=0 && C.R<=6 && FMath::IsNearlyEqual(C.G,.8f,.001f) && C.B==0 && C.A>.99f;
        Total+=C.R;
        Square+=C.R*C.R;
        Change+=FMath::Abs(C.R-Side[I].R.GetFloat());
        ++Count;
    }
    const double Mean=Total/Count,Variance=Square/Count-Mean*Mean;
    UE_LOG(LogTemp,Display,TEXT("Projected light mean=%.6f variance=%.6f oblique difference=%.6f"),Mean,Variance,Change/Count);
    TestTrue(TEXT("Finite power, receiver heights and mask"),Valid);
    TestTrue(TEXT("Unit mean incident power"),FMath::Abs(Mean-1)<.04);
    TestTrue(TEXT("Nonuniform power"),Variance>.001);
    TestTrue(TEXT("Responds to angle"),Change/Count>.02);

    TestTrue(TEXT("Disable projection"),Pool->SetWaterCaustics(FVector::ZeroVector,0));
    TestNull(TEXT("Released projection"),Pool->CausticField.Get());
    if (!TestTrue(TEXT("Read numerical state"),Pool->SyncWaterSnapshot())) return false;
    TestEqual(TEXT("Clock unchanged"),Pool->GetWaterStats().Seconds,Initial.Seconds);
    const auto& State=Pool->GetGrid().cells;
    TestTrue(TEXT("Optical changes preserve the entire state"),State.size()==Cells.size() &&
        FMemory::Memcmp(State.data(),Cells.data(),State.size()*sizeof(OpenWater::Cell))==0);

    // Same lighting, geometry and clock. Only the second run disturbs the pool.
    auto Flash=[this,Pool,&Read,&Bed](bool Pulse,TArray<FFloat16Color>& Pixels)
    {
        if (!Pool->LoadTerrain(W,.0625f,.8f,Bed) || !Pool->SetWaterCaustics(FVector::DownVector,.8f) ||
            !Pool->SetResidentSurface(true)) return false;
        if (Pulse && !Pool->AddWaterImpulse(.5f,.5f,.72f,2.2f)) return false;
        for (int32 I=0;I<6;++I)
        {
            if (!Pool->AdvanceResident(1.f/30)) return false;
        }
        if (!Pool->SyncWaterSnapshot()) return false;
        TestTrue(TEXT("Matched ray clock"),FMath::Abs(Pool->GetWaterStats().Seconds-.2)<.0001);
        return Read(Pixels);
    };
    TArray<FFloat16Color> Quiet,Pulse;
    if (!TestTrue(TEXT("Impulse control"),Flash(false,Quiet) && Flash(true,Pulse))) return false;
    double NearChange=0,FarChange=0;
    int32 NearCount=0,FarCount=0;
    for (int32 I=0;I<Quiet.Num();++I)
    {
        const double R2=FMath::Square(I%(2*W)+.5-W)+FMath::Square(I/(2*W)+.5-H);
        const double D=FMath::Abs(Quiet[I].R.GetFloat()-Pulse[I].R.GetFloat());
        if (R2<48*48) { NearChange+=D; ++NearCount; }
        if (R2>96*96) { FarChange+=D; ++FarCount; }
    }
    NearChange/=NearCount;
    FarChange/=FarCount;
    UE_LOG(LogTemp,Display,TEXT("Projected impulse near=%.7f far=%.7f"),NearChange,FarChange);
    TestTrue(TEXT("Only the disturbed part of the pool responds"),NearChange>.03 && FarChange<.001);

    TestTrue(TEXT("Dry basin"),Pool->LoadTerrain(W,.0625f,0,Bed));
    TestTrue(TEXT("Configure before initialization"),Pool->SetWaterCaustics(FVector::DownVector,1));
    if (!TestTrue(TEXT("Restore resident projection"),Pool->SetResidentSurface(true)) || !Read(Dry)) return false;
    TestFalse(TEXT("No dry-ground light"),Dry.ContainsByPredicate([](const FFloat16Color& C)
        { return C.R.GetFloat()!=0 || C.A.GetFloat()!=0; }));
    TestTrue(TEXT("Hand off to CPU"),Pool->SetResidentSurface(false));
    TestNull(TEXT("CPU retains no light target"),Pool->CausticField.Get());
    return true;
}
#endif
