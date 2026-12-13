#include "WaterLabMode.h"
#include "WaterLabScene.h"
#include "OpenWaterDomain.h"
#include "PrimitiveSceneProxy.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace
{
struct FWaveSetting
{
    const TCHAR* Name;
    OpenWater::WaveMaker Driver;
};

constexpr FWaveSetting WaveSettings[]={
    {TEXT("Rolling"),{3.15f,4.5f,4.5f,1.25f}},
    {TEXT("Oblique"),{3.f,4.3f,4.2f,2.6f}},
    {TEXT("Gentle"),{2.45f,4.9f,5.5f,1.95f}},
    {TEXT("Short"),{3.1f,3.45f,3.4f,1.7f}},
    {TEXT("Off"),{}}
};
}

const TCHAR* AWaterLabHUD::SelectWaves(int32 Index)
{
    WaveIndex=Index%UE_ARRAY_COUNT(WaveSettings);
    const auto& W=WaveSettings[WaveIndex].Driver;
    if (!Domain->SetWaveMaker(W.acceleration,W.period,W.band,W.delay))
        UE_LOG(LogTemp,Error,TEXT("Could not configure the wave maker"));
    return WaveSettings[WaveIndex].Name;
}

void AWaterLabHUD::BuildShowcase()
{
    bFallback=FParse::Param(FCommandLine::Get(),TEXT("WaterFallback"));
    bSunset=bShore && FParse::Param(FCommandLine::Get(),TEXT("WaterSunset"));
    Lighting.Apply(GetWorld(),bSunset ? EWaterLabSky::Sunset : bShore ? EWaterLabSky::Beach :
        bFalls ? EWaterLabSky::Falls : EWaterLabSky::Creek);
    FWaterLabScene Scene(GetWorld(),Domain,bFallback);
    if (bShore)
    {
        if (bInlet)
        {
            Scene.BuildInlet();
            WaveIndex=2; // Gentle
        }
        else Scene.BuildShore();
        FString Setting;
        if (FParse::Value(FCommandLine::Get(),TEXT("WaterWaves="),Setting))
        {
            for (int32 I=0;I<int32(UE_ARRAY_COUNT(WaveSettings));++I)
                if (Setting.Equals(WaveSettings[I].Name,ESearchCase::IgnoreCase)) WaveIndex=I;
        }
        const TCHAR* Waves=SelectWaves(WaveIndex);
        UE_LOG(LogTemp,Display,TEXT("WaterLab: Waves %s, sunset=%d"),Waves,bSunset);
    }
    else Scene.BuildCreek(bFalls);
    WetProps=MoveTemp(Scene.WetProps);
    Pines=MoveTemp(Scene.Pines);
    if (FParse::Param(FCommandLine::Get(),TEXT("WaterNoWind"))) Domain->SetWindWaves(0);
    CaptureFrame=bInlet ? 486 : bShore ? 343 : 135;
    FParse::Value(FCommandLine::Get(),TEXT("WaterFrame="),CaptureFrame);
    CaptureFrame=FMath::Clamp(CaptureFrame,90,3600);
    if (!Domain->AdvanceResident(0))
        UE_LOG(LogTemp,Error,TEXT("The showcase needs the resident water surface and a compute-capable GPU"));
    if (Domain->SurfaceHistory)
    {
        if (bShore) Offshore=Scene.AddOffshore();
        if (auto* Bed=Cast<UMaterialInstanceDynamic>(Domain->BedMaterial))
        {
            Bed->SetTextureParameterValue(TEXT("SurfaceHistory"),Domain->SurfaceHistory);
            if (bShore) Bed->SetTextureParameterValue(TEXT("WaterField"),Domain->WaterField);
        }
        TMap<UMaterialInterface*,UMaterialInstanceDynamic*> WetMaterials;
        for (UStaticMeshComponent* Prop : WetProps)
        {
            UMaterialInterface* Parent=Prop->GetMaterial(0);
            if (!Parent) continue;
            UMaterialInstanceDynamic*& Instance=WetMaterials.FindOrAdd(Parent);
            if (!Instance)
            {
                Instance=UMaterialInstanceDynamic::Create(Parent,this);
                Instance->SetTextureParameterValue(TEXT("SurfaceHistory"),Domain->SurfaceHistory);
            }
            Prop->SetMaterial(0,Instance);
        }
    }
    Scene.RegisterProps();
    bDelivery=bFalls && FParse::Param(FCommandLine::Get(),TEXT("WaterDelivery"));
    bDive=bShore && FParse::Param(FCommandLine::Get(),TEXT("WaterDive"));
    if (bDive)
    {
        FParse::Value(FCommandLine::Get(),TEXT("WaterDiveZ="),DiveHeight);
        Domain->SetUnderwaterView(!FParse::Param(FCommandLine::Get(),TEXT("WaterNoView")));
    }
    bExchange=bInlet && FParse::Param(FCommandLine::Get(),TEXT("WaterExchange"));
    bSwash=bShore && FParse::Param(FCommandLine::Get(),TEXT("WaterSwash"));
    bProfile=FParse::Param(FCommandLine::Get(),TEXT("WaterProfile"));
    FParse::Value(FCommandLine::Get(),TEXT("WaterOptics="),Optics);
    SelectOptics(Optics);
    FParse::Value(FCommandLine::Get(),TEXT("WaterCamera="),Shot);
    bReel=FParse::Param(FCommandLine::Get(),TEXT("WaterReel"));
    bRipple=FParse::Param(FCommandLine::Get(),TEXT("WaterRipple"));
    if (!(bReel || bCapture || bProfile || bSwash || bDelivery || bExchange))
    {
        PlayerOwner->bShowMouseCursor=true;
        FInputModeGameAndUI Input;
        Input.SetHideCursorDuringCapture(false);
        PlayerOwner->SetInputMode(Input);
    }
    FrameShowcase();
}

void AWaterLabHUD::FrameShowcase()
{
    if (bDive && !bReel)
    {
        View->GetCameraComponent()->FieldOfView=92;
        View->SetActorLocationAndRotation(FVector(-510,44,DiveHeight),
            FRotator(2+6*FMath::Clamp(-DiveHeight/65.f,0.f,1.f),10,0));
        return;
    }
    struct FShot { FVector Eye,Target,Travel; float Fov; };
    static const FShot Creek[]={
        {{834,-46,96},{-320,10,-17},{-136,26,-34},73},
        {{342,48,32},{-180,-50,5},{-57,-54,18},73},
        {{505,-155,212},{-38,33,-40},{-113,138,-49},66},
        {{35,109,54},{-480,-100,-8},{-79,-51,-15},73}};
    static const FShot Falls[]={
        {{298,-109,137},{-635,24,144},{-108,93,-50},66},
        {{-165,7,41},{-586,16,89},{-80,-43,23},67},
        {{-39,-165,305},{-638,14,172},{-75,122,-64},68},
        {{-336,-86,67},{-550,-5,5},{-35,62,-26},58}};
    static const FShot Shore[]={
        {{859,-628,294},{263,90,4},{-104,92,-55},70},
        {{785,-281,139},{320,77,9},{-73,94,-37},64},
        {{619,-202,978},{277,42,-24},{-168,176,-121},64},
        {{270,-358,115},{-150,96,-4},{-145,101,-46},66}};
    static const FShot Inlet[]={
        {{883,-130,318},{-113,80,-32},{-183,95,-73},75},
        {{510,-3,103},{-195,-125,-18},{-155,-21,-41},71},
        {{831,317,871},{26,-58,-116},{-293,-189,-181},68},
        {{-306,-80,90},{490,-76,80},{159,4,-44},69}};
    // Keep each dive inside the solved field. Cameras descend on the
    // outward shots and emerge looking across the headland and setting sun.
    static const FShot Dive[]={
        {{-630,16,73},{-72,353,5},{152,31,-122},95},
        {{-235,20,63},{-700,544,27},{-136,118,-105},93},
        {{-510,31,-63},{-87,719,-12},{92,153,171},96},
        {{-465,107,-56},{-1276,-337,62},{-172,-86,181},90}};
    Shot=FMath::Clamp(Shot,0,3);
    const FShot& Camera=bDive ? Dive[Shot] : bInlet ? Inlet[Shot] : bShore ? Shore[Shot] : bFalls ? Falls[Shot] : Creek[Shot];
    View->GetCameraComponent()->FieldOfView=Camera.Fov;
    float T=0;
    if (bReel) T=FMath::Clamp((Frames%150-30)/119.f,0.f,1.f);
    else if (bCapture) T=FParse::Param(FCommandLine::Get(),TEXT("WaterShotEnd")) ? 1.f : 0.f;
    if (bDive) T=FMath::SmoothStep(0.f,1.f,T);
    const FVector Eye=Camera.Eye+T*Camera.Travel;
    FRotator Aim=(Camera.Target-Eye).Rotation();
    if (bSunset && Shot!=2 && !bDive && !(bInlet && Shot==3)) Aim.Pitch+=6;
    View->SetActorLocationAndRotation(Eye,Aim);
}

void AWaterLabHUD::SelectOptics(int32 Index)
{
    Optics=FMath::Clamp(Index,0,2);
    const FLinearColor Absorption[]={{.008f,.0037f,.0047f},{.004f,.013f,.033f},{.052f,.13f,.21f}};
    const FLinearColor Scattering[]={{.00028f,.00082f,.00072f},{.002f,.001f,.0006f},{.0038f,.0018f,.0008f}};
    if (bShore && Optics==0)
        Domain->SetWaterOptics(FLinearColor(.009f,.003f,.0022f),FLinearColor(.00031f,.0012f,.0014f));
    else Domain->SetWaterOptics(Absorption[Optics],Scattering[Optics]);
    if (Offshore)
    {
        Offshore->SetVectorParameterValue(TEXT("AbsorptionCoefficients"),Domain->Absorption);
        Offshore->SetVectorParameterValue(TEXT("ScatteringCoefficients"),Domain->Scattering);
    }
}

void AWaterLabHUD::TickShowcase()
{
    // Let streaming and temporal lighting settle while the source clock is
    // paused. The first measurement must still see an airborne leading edge.
    if (bDelivery && DeliveryWarmup<150) { ++DeliveryWarmup; return; }
    auto Notify=[](const TCHAR* Message)
    {
        if (GEngine) GEngine->AddOnScreenDebugMessage(728,2.f,FColor::White,Message);
    };
    if (PlayerOwner->WasInputKeyJustPressed(EKeys::O))
    {
        SelectOptics((Optics+1)%3);
        Notify(Optics==0 ? TEXT("Clear water") : Optics==1 ? TEXT("Tannin-stained water") : TEXT("Coffee"));
    }
    // Change light at the cut, leaving 30 frames for Lumen and TAA to settle.
    const bool bGoldenCut=bReel && Frames==450 && !bSunset;
    if (bShore && (bGoldenCut || (!bReel && PlayerOwner->WasInputKeyJustPressed(EKeys::T))))
    {
        bSunset=!bSunset;
        Lighting.Apply(GetWorld(),bSunset ? EWaterLabSky::Sunset : EWaterLabSky::Beach);
        FrameShowcase();
        if (!bReel) Notify(bSunset ? TEXT("Sunset") : TEXT("Daylight"));
    }
    if (bShore && PlayerOwner->WasInputKeyJustPressed(EKeys::M))
        Notify(*FString::Printf(TEXT("Wave maker  /  %s"),SelectWaves(WaveIndex+1)));
    if (PlayerOwner->WasInputKeyJustPressed(EKeys::W))
    {
        Domain->SetWindWaves(Domain->WindHeightMetres>0 ? 0 : .093f);
        Notify(Domain->WindHeightMetres>0 ? TEXT("Wind waves on") : TEXT("Wind waves off"));
    }
    if (PlayerOwner->WasInputKeyJustPressed(EKeys::L))
    {
        if (auto* Setting=IConsoleManager::Get().FindConsoleVariable(TEXT("r.Water.SingleLayer.Reflection")))
        {
            const int32 Next=Setting->GetInt()==1 ? 3 : Setting->GetInt()==3 ? 0 : 1;
            Setting->Set(Next,ECVF_SetByConsole);
            Notify(Next==1 ? TEXT("Water reflections  /  Project default (Lumen)") :
                Next==3 ? TEXT("Water reflections  /  Screen space") : TEXT("Water reflections  /  Off"));
        }
    }
    if (PlayerOwner->WasInputKeyJustPressed(EKeys::N))
    {
        bFallback=!bFallback;
        for (const auto* Group : {&WetProps,&Pines})
            for (UStaticMeshComponent* Component : *Group) Component->SetForceDisableNanite(bFallback);
        Notify(bFallback ? TEXT("Landscape props  /  Fallback mesh") : TEXT("Landscape props  /  Nanite"));
    }
    if (PlayerOwner->WasInputKeyJustPressed(EKeys::SpaceBar)) bFrozen=!bFrozen;
    if (bShore && PlayerOwner->WasInputKeyJustPressed(EKeys::U))
    {
        bDive=!bDive;
        Domain->SetUnderwaterView(bDive);
        FrameShowcase();
    }
    if (PlayerOwner->WasInputKeyJustPressed(EKeys::C))
    {
        if (bDive) DiveHeight=DiveHeight>0 ? 0 : DiveHeight==0 ? -65 : 54;
        else Shot=(Shot+1)%4;
        FrameShowcase();
    }
    if (bReel)
    {
        constexpr int32 Sequence[]={0,2,1,3};
        Shot=Sequence[FMath::Clamp(Frames/150-(bShore ? 1 : 0),0,3)];
        FrameShowcase();
    }
    if (PlayerOwner->WasInputKeyJustPressed(EKeys::LeftMouseButton))
    {
        FVector Origin,Direction;
        if (PlayerOwner->DeprojectMousePositionToWorld(Origin,Direction))
        {
            const FTransform& Transform=Domain->GetActorTransform();
            const FVector A=Transform.InverseTransformPosition(Origin);
            const FVector D=Transform.InverseTransformVector(Direction);
            if (D.Z<-.001 && A.Z>=0)
            {
                // Intersect the initial level, with no readback or physics collision.
                const FVector P=A-D*(A.Z/D.Z);
                Domain->AddWaterImpulse(.5f+P.X/2400,.5f+P.Y/1800,.86f,1.5f);
            }
        }
    }
    if (PlayerOwner->WasInputKeyJustPressed(EKeys::P) || (bRipple && Frames==(bReel ? 71 : CaptureFrame-8)))
        Domain->AddWaterImpulse(bInlet ? .662f : bShore ? .61f : bFalls ? .431f : .727f,.48f,1.02f,2.45f);
    if (bRipple && bReel && Frames==217)
        Domain->AddWaterImpulse(.516f,.511f,1.16f,2.15f);
    if (!bFrozen)
        Domain->AdvanceResident((bCapture || bReel || bProfile || bSwash || bDelivery || bExchange) ? 1.f/30 : FMath::Min(GetWorld()->GetDeltaSeconds(),.05f));
    if (Offshore)
    {
        Offshore->SetScalarParameterValue(TEXT("WindHeightMetres"),Domain->WindHeightMetres);
        if (!bFrozen) Offshore->SetScalarParameterValue(TEXT("WaterTime"),float(Domain->GetWaterStats().ScheduledSeconds));
    }
    if (++Frames==90)
    {
        if (bDive) UE_LOG(LogTemp,Display,TEXT("WaterLab: Dive z=%.3f view=%d"),DiveHeight,Domain->IsUnderwaterViewActive());
        int32 SizeX=0,SizeY=0;
        PlayerOwner->GetViewportSize(SizeX,SizeY);
        UE_LOG(LogTemp,Display,TEXT("WaterLab: View %s %d x %d, camera=%d, optics=%d"),
            ShowcaseName(),SizeX,SizeY,Shot,Optics);
        for (const TCHAR* CVar : {TEXT("r.ScreenPercentage"),TEXT("r.DynamicRes.OperationMode"),TEXT("r.DynamicGlobalIlluminationMethod"),TEXT("r.ReflectionMethod"),
            TEXT("r.Lumen.Reflections.Allow"),TEXT("r.Lumen.DiffuseIndirect.Allow"),TEXT("r.Water.SingleLayer.Reflection"),TEXT("r.Nanite")})
        {
            if (auto* Setting=IConsoleManager::Get().FindConsoleVariable(CVar))
                UE_LOG(LogTemp,Display,TEXT("WaterLab: %s=%s"),CVar,*Setting->GetString());
        }
        auto CountNanite=[](const auto& Components)
        {
            FIntPoint Count(0,0);
            for (const UInstancedStaticMeshComponent* C : Components)
            {
                Count.Y+=C->GetInstanceCount();
                if (C->GetSceneProxy() && C->GetSceneProxy()->IsNaniteMesh()) Count.X+=C->GetInstanceCount();
            }
            return Count;
        };
        const FIntPoint Trees=CountNanite(Pines),Props=CountNanite(WetProps);
        UE_LOG(LogTemp,Display,TEXT("WaterLab: Nanite pines %d/%d"),Trees.X,Trees.Y);
        UE_LOG(LogTemp,Display,TEXT("WaterLab: Nanite wet instances %d/%d, resident=%d, time=%.4f, volume=%.4f"),
            Props.X,Props.Y,Domain->GetWaterStats().bResident,Domain->GetWaterStats().Seconds,Domain->GetWaterStats().Litres);
    }
    if (bExchange) { CheckExchange(); return; }
    if (bDelivery) { CheckDelivery(); return; }
    if (bSwash || bProfile) SampleShowcase();
    if (bSwash)
    {
        if (Frames>=180 && Frames<=585 && Frames%45==0)
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() /
                FString::Printf(TEXT("ShoreSeries/Frame%04d.png"),Frames),false,false);
        if (Frames>675 && !FScreenshotRequest::IsScreenshotRequested()) FPlatformMisc::RequestExit(false);
    }
    else if (bReel)
    {
        const int32 Frame=Frames-(bShore ? 150 : 0);
        if (Frame>0 && Frame<=600 && (Frame-1)%150>=30)
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() /
                FString::Printf(TEXT("%sFilm/Frame%04d.png"),bDive ? TEXT("Dive") : ShowcaseName(),FilmFrame++),false,false);
        if (Frame>610 && !FScreenshotRequest::IsScreenshotRequested()) FPlatformMisc::RequestExit(false);
    }
    else if (bProfile)
    {
        if (Frames>390) FPlatformMisc::RequestExit(false);
    }
    else if (bCapture)
    {
        if (Frames==CaptureFrame) FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("%s.png"),ShowcaseName()),false,false);
        if (Frames>CaptureFrame+10 && !FScreenshotRequest::IsScreenshotRequested()) FPlatformMisc::RequestExit(false);
    }
}

void AWaterLabHUD::CheckDelivery()
{
    // Deliberate readbacks in the finite-pour regression only. Capture both
    // ends of the flight window and the pool after the last parcel lands.
    if (Frames==12 || Frames==45 || Frames==60 || Frames==90 || Frames==105 || Frames==150)
    {
        if (!Domain->SyncWaterSnapshot())
        {
            UE_LOG(LogTemp,Error,TEXT("WaterLab: Failed to read the delivery ledger"));
            FPlatformMisc::RequestExit(false);
            return;
        }
        const auto Info=Domain->GetWaterStats();
        UE_LOG(LogTemp,Display,TEXT("WaterLab: Delivery frame=%d seconds=%.8f pool=%.7f stored=%.7f airborne=%.7f landed=%.7f added=%.7f drained=%.7f error=%.8f"),
            Frames,Info.Seconds,Info.Litres,Info.PourStoredLitres,Info.PourAirborneLitres,
            Info.PourLandedLitres,Info.AddedLitres,Info.RemovedLitres,Info.ErrorLitres);
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() /
            FString::Printf(TEXT("FallsSeries/Frame%04d.png"),Frames),false,false);
    }
    if (Frames>160 && !FScreenshotRequest::IsScreenshotRequested()) FPlatformMisc::RequestExit(false);
}

void AWaterLabHUD::SampleShowcase()
{
    // Reuse the public nonblocking probes. Profiling takes one sample after
    // the measured frames. The shore test follows the 2 cm depth contour.
    constexpr int32 Count=64;
    constexpr double Start=12.,Spacing=.16;
    if (ProbeTicket)
    {
        TArray<FVector4> Samples;
        double Time=0;
        const auto State=Domain->PollWaterProbes(ProbeTicket,Samples,Time);
        if (State==EOpenWaterProbeState::Pending) return;
        ProbeTicket=0;
        if (State!=EOpenWaterProbeState::Ready || Samples.Num()!=(bSwash ? Count : 1))
        {
            UE_LOG(LogTemp,Error,TEXT("Showcase probe failed"));
            return;
        }
        if (bSwash)
        {
            double Front=0;
            for (int32 I=0;I<Count;++I)
                if (Samples[I].X>.02) Front=Start+I*Spacing;
            const auto Stats=Domain->GetWaterStats();
            UE_LOG(LogTemp,Display,TEXT("WaterLab: Swash scheduled=%.6f seconds=%.6f front=%.3f relativeError=%.9g"),
                ProbeTime,Time,Front,Stats.ErrorLitres/FMath::Max(1.,Stats.Litres));
        }
        else
            UE_LOG(LogTemp,Display,TEXT("WaterLab: Profile scheduled=%.6f seconds=%.6f slots=%d"),
                ProbeTime,Time,Domain->GetWaterStats().SubstepSlots);
    }
    if (bSwash ? (Frames>660 || Frames%6!=0) : Frames!=365) return;
    TArray<FVector2D> Points;
    if (bSwash)
        for (int32 I=0;I<Count;++I) Points.Emplace((Start+Spacing*I)/24.,.5);
    else Points.Emplace(.5,.5);
    ProbeTime=Domain->GetWaterStats().ScheduledSeconds;
    ProbeTicket=Domain->RequestWaterProbes(Points);
    if (!ProbeTicket) UE_LOG(LogTemp,Error,TEXT("Could not request showcase probe"));
}
