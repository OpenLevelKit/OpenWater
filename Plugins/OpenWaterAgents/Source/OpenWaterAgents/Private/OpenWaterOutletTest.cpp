#include "OpenWaterDomain.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "OpenWaterOutlet.h"
#include "Editor.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "TextureResource.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterOutletTest,"OpenWater.GPU.Outlet",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FWaterOutletTest::RunTest(const FString&)
{
    UWorld* World=GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
    if (!TestNotNull(TEXT("Editor world"),World)) return false;
    FActorSpawnParameters Spawn;
    Spawn.ObjectFlags=RF_Transient;
    auto* A=World->SpawnActor<AOpenWaterDomain>(FVector(0,0,92000),FRotator(0,-25,0),Spawn);
    auto* B=World->SpawnActor<AOpenWaterDomain>(FVector(0,0,91000),FRotator(0,70,0),Spawn);
    ON_SCOPE_EXIT
    {
        if (A) World->DestroyActor(A);
        if (B) World->DestroyActor(B);
    };
    if (!A || !B) return false;
    A->bRunning=B->bRunning=false;
    auto Tank=[](AOpenWaterDomain* Actor,int32 Width,float Pitch,float Bed,float Fill)
    {
        TArray<float> Terrain;
        Terrain.Init(Bed,Width*(3*Width/4));
        return Actor->LoadTerrain(Width,Pitch,Fill,Terrain);
    };
    const FVector2D Mid(.5,.5),End(.4,.65);
    constexpr float Dt=1.f/60;
    auto Transfer=[&](){return A->DrainWaterTo(B,Mid,End,Dt,5000.125f,.1f);};
    auto Sync=[&](){return A->SyncWaterSnapshot() && B->SyncWaterSnapshot();};
    if (!TestTrue(TEXT("Initial basins"),Tank(A,32,.125f,5000,5000.5f) && Tank(B,47,.04f,0,.09f))) return false;
    TestFalse(TEXT("No self loop"),A->DrainWaterTo(A,Mid,End,Dt,0));
    TestFalse(TEXT("Invalid receiver"),A->DrainWaterTo(nullptr,Mid,End,Dt,0));
    TestFalse(TEXT("Bad opening"),A->DrainWaterTo(B,Mid,End,Dt,0,2));
    auto Slices=[&](int32 Count,float Coefficient=.61f)
    {
        return A->DrainWaterTo(B,Mid,{0,1},3*Dt,-1,.06f,Coefficient,Count);
    };
    TestFalse(TEXT("No implicit solver on CPU"),Slices(3));
    TestTrue(TEXT("GPU inlet"),A->SetResidentSurface(true));
    TestFalse(TEXT("No implicit CPU handoff"),Transfer());
    if (!TestTrue(TEXT("GPU receiver"),B->SetResidentSurface(true))) return false;
    TestFalse(TEXT("Bad slice count"),Slices(17) || Slices(-1));
    TestFalse(TEXT("Valve requires a solver or a positive opening"),Slices(0,0));
    for (int I=0;I<60;++I) if (!Transfer()) return false;
    TestTrue(TEXT("Both mirrors stale"),A->GetWaterStats().bSamplesStale && B->GetWaterStats().bSamplesStale);
    if (!TestTrue(TEXT("First paired read"),Sync())) return false;
    const double T=2*.0625*FMath::Sqrt(.375)/(.61*.01*UE_DOUBLE_PI/4*FMath::Sqrt(2*9.81));
    const double Expected=.125+.375*FMath::Square(1.-1./T);
    TestTrue(TEXT("Analytic solution"),FMath::Abs(A->SampleWater(.5f,.5f).X-Expected)<1.e-6);
    auto CheckField=[&](AOpenWaterDomain* Actor)
    {
        TArray<FLinearColor> Pixels;
        auto* Resource=Actor->WaterField->GameThread_GetRenderTargetResource();
        if (!Resource->ReadLinearColorPixels(Pixels,FReadSurfaceDataFlags(RCM_MinMax))) return false;
        const auto& Grid=Actor->GetGrid();
        if (Pixels.Num()!=int32(Grid.cells.size())) return false;
        for (int32 I=0;I<Pixels.Num();++I)
        {
            const auto& C=Grid.cells[I];
            const float Inv=C.h>OpenWater::Dry ? 1.f/C.h : 0;
            if (!Pixels[I].Equals(FLinearColor(C.h,C.qx*Inv,C.qy*Inv,C.bed),1.e-5f)) return false;
        }
        return true;
    };
    TestTrue(TEXT("Paused textures published"),CheckField(A) && CheckField(B));
    const double Out=A->GetWaterStats().RemovedLitres;
    A->AdvanceResident(0);
    TestEqual(TEXT("Earlier equal-time meter stays retired"),A->GetWaterStats().RemovedLitres,Out);
    for (int I=0;I<240;++I) if (!Transfer()) return false;
    if (!Sync()) return false;
    auto Near=[](double X,double Y,double Tol=1.e-4){return FMath::Abs(X-Y)<Tol;};
    TestTrue(TEXT("Exactly down to lip"),A->GetWaterStats().Seconds==0 && A->SampleWater(.5f,.5f).X==.125 &&
        Near(A->GetWaterStats().RemovedLitres,23.4375) && Near(B->GetWaterStats().AddedLitres,23.4375) &&
        Near(B->GetWaterStats().ErrorLitres,0));

    // The receiving cell cannot represent one pulse, even with the entire
    // discharge assigned to it. Save and reload the first pulse underwater.
    if (!Tank(A,32,.01f,0,.1f) || !Tank(B,32,.25f,0,1) ||
        !A->SetResidentSurface(true) || !B->SetResidentSurface(true)) return false;
    auto Trickle=[&](){return A->DrainWaterTo(B,{.51,.46},{.47,.45},Dt,0,.0008f);};
    B->SetBreakingWaves(true,false);
    TArray<uint8> Packet;
    if (!TestTrue(TEXT("Keep the first drop"),Trickle() && B->CaptureWaterCheckpoint(Packet))) return false;
    const double Held=B->GetWaterStats().OutletReserveLitres;
    if (!TestTrue(TEXT("Restore tiny reserve"),Held>0 && B->RestoreWaterCheckpoint(Packet) &&
        B->SyncWaterSnapshot() && B->GetWaterStats().OutletReserveLitres==Held)) return false;
    for (int I=1;I<600;++I) if (!Trickle()) return false;
    if (!Sync()) return false;
    const double Drawn=A->GetWaterStats().RemovedLitres;
    const auto Fine=B->GetWaterStats();
    TestTrue(TEXT("Tiny discharge actually reaches cells"),Near(Drawn,.004068,.00001) &&
        Near(Drawn,Fine.AddedLitres,1.e-7) && Near(Fine.ErrorLitres,0,1.e-7) &&
        1000*(B->GetGrid().Volume()-B->GetGrid().initial)-Fine.OutletReserveLitres>.004);
    B->AdvanceResident(.27f);
    if (!TestTrue(TEXT("Breakers and reserve share the meter"),B->SyncWaterSnapshot())) return false;

    // Compare coupled integration on unequal grids, including a corner exit.
    A->Configure(EOpenWaterPreset::Sink,64);
    B->SetBreakingWaves(false);
    if (!Tank(B,65,.0375f,0,0) || !A->SetResidentSurface(true) || !B->SetResidentSurface(true)) return false;
    auto Source=A->GetGrid(),Target=B->GetGrid();
    for (int I=0;I<90;++I)
    {
        if (I%3==0 && !Slices(3)) return false;
        if (!OpenWater::DrainInto(Source,Target,{.5f,.5f,0,1,-1,.06f},Dt)) return false;
        Source.Advance((I+1)*double(Dt)-Source.time);
        Target.Advance((I+1)*double(Dt)-Target.time);
    }
    if (!Sync()) return false;
    double Error=0;
    const auto& Lower=B->GetGrid();
    for (int I=0;I<int32(Target.cells.size());++I)
        Error+=FMath::Abs(Lower.cells[I].h-Target.cells[I].h);
    Error*=Lower.dx*Lower.dx/Target.Volume();
    const double Balance=A->GetGrid().Volume()+Lower.Volume()-Source.initial;
    AddInfo(FString::Printf(TEXT("Outlet drawn=%.9g mL, received=%.9g mL, sink=%.8g L, floor L1=%.7g, balance=%.7g L"),
        Drawn*1000,Fine.AddedLitres*1000,Lower.Volume()*1000,Error,Balance*1000));
    TestTrue(TEXT("Drain wets lower floor"),Lower.Volume()>.003 && Error<.001 &&
        FMath::Abs(Balance)<Source.initial*1.e-5 && Near(A->GetWaterStats().RemovedLitres,B->GetWaterStats().AddedLitres));
    const double Check=Lower.Volume(),Start=Lower.time;
    if (!TestTrue(TEXT("Shut valve steps both clocks"),Slices(3,0) && Sync())) return false;
    TestTrue(TEXT("Stationary ledger"),Near(B->GetGrid().Volume(),Check,1.e-7) &&
        Near(B->GetGrid().time,Start+3*Dt,1.e-6) && Near(A->GetGrid().time,B->GetGrid().time,1.e-6));
    if (!A->SetPortableSurface(true) || !B->SetPortableSurface(true)) return false;
    const double Before=B->GetWaterStats().AddedLitres;
    TestTrue(TEXT("CPU handoff keeps connection"),A->DrainWaterTo(B,Mid,{0,1},Dt,-1,.06f) &&
        B->GetWaterStats().AddedLitres>Before);
    return true;
}
#endif
