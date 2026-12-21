#include "WaterLabMode.h"
#include "WaterLabScene.h"
#include "OpenWaterDomain.h"
#include "ProceduralMeshComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/Texture2D.h"
#include "Misc/CommandLine.h"
#include "ContentStreaming.h"
#include "Engine/LocalPlayer.h"
#include "RenderUtils.h"
#include "RenderingThread.h"
#include "ShaderPipelineCache.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#include "ShaderCompiler.h"
#endif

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
    bFallback=bPortable || FParse::Param(FCommandLine::Get(),TEXT("WaterFallback"));
    bSunset=IsCoast() && FParse::Param(FCommandLine::Get(),TEXT("WaterSunset"));
    Lighting.Apply(GetWorld(),bSunset ? EWaterLabSky::Sunset : IsCoast() ? EWaterLabSky::Beach :
        Showcase==EShowcase::Falls ? EWaterLabSky::Falls : EWaterLabSky::Creek,PathSamples>0);
    const auto Platform=GetFeatureLevelShaderPlatform(GetWorld()->GetFeatureLevel());
    if (IsMobilePlatform(Platform) && !IsUsingSingleLayerWaterFallback(Platform))
    {
        // On full mobile water, let the sky capture take over from noisy
        // screen traces as subpixel waves broaden the specular lobe.
        auto& Settings=View->GetCameraComponent()->PostProcessSettings;
        Settings.bOverride_ScreenSpaceReflectionMaxRoughness=true;
        Settings.ScreenSpaceReflectionMaxRoughness=.35f;
        UE_LOG(LogTemp,Display,TEXT("WaterLab: Mobile SSR camera roughness=%.3f"),Settings.ScreenSpaceReflectionMaxRoughness);
    }
    FWaterLabScene Scene(GetWorld(),Domain,bFallback);
    if (bPortable && !Domain->SetPortableSurface(true))
        UE_LOG(LogTemp,Error,TEXT("The portable water surface needs its lightweight material and no custom water override"));
    if (FParse::Param(FCommandLine::Get(),TEXT("WaterDistortion"))) Domain->SetMobileDistortion(true);
    if (IsCoast())
    {
        if (Showcase==EShowcase::Inlet)
        {
            Scene.BuildInlet();
            CaptureFrame=486;
            PulseU=.662f;
            WaveIndex=2; // Gentle
        }
        else
        {
            Scene.BuildShore(Showcase==EShowcase::Survey ? SurveyClearance() : FBox2D(ForceInit));
            if (Showcase==EShowcase::Survey)
            {
                WaveIndex=4; // Off, isolate the wake
                WindOnMetres=.016f;
                Domain->SetWindWaves(WindOnMetres);
                CaptureFrame=90;
                PulseU=.187f;
            }
            else
            {
                CaptureFrame=343;
                PulseU=.61f;
            }
        }
        FString Setting;
        if (FParse::Value(FCommandLine::Get(),TEXT("WaterWaves="),Setting))
        {
            for (int32 I=0;I<int32(UE_ARRAY_COUNT(WaveSettings));++I)
                if (Setting.Equals(WaveSettings[I].Name,ESearchCase::IgnoreCase)) WaveIndex=I;
        }
        if (FParse::Param(FCommandLine::Get(),TEXT("WaterBreakers")))
        {
            const bool bDraw=!FParse::Param(FCommandLine::Get(),TEXT("WaterHideBreakers"));
            if (!Domain->SetBreakingWaves(true,bDraw))
                UE_LOG(LogTemp,Error,TEXT("Could not enable breaking waves"));
            UE_LOG(LogTemp,Display,TEXT("WaterLab: Breaker spray=%d"),Domain->bShowBreakerSpray);
        }
        const TCHAR* Waves=SelectWaves(WaveIndex);
        UE_LOG(LogTemp,Display,TEXT("WaterLab: Waves %s, sunset=%d"),Waves,bSunset);
    }
    else
    {
        Scene.BuildCreek(Showcase==EShowcase::Falls);
        if (Showcase==EShowcase::Falls) PulseU=.431f;
    }
    const auto& SimGrid=Domain->GetGrid();
    UE_LOG(LogTemp,Display,TEXT("WaterLab: Grid %d x %d, cell %.6f m"),SimGrid.width,SimGrid.height,SimGrid.dx);
    const bool bFineByDefault=bPortable && Showcase==EShowcase::Shore;
    const bool bLimited=FParse::Param(FCommandLine::Get(),TEXT("WaterReconstruct")) ||
        (bFineByDefault && !FParse::Param(FCommandLine::Get(),TEXT("WaterFirstOrder")));
    Domain->SetSurfaceReconstruction(bLimited);
    UE_LOG(LogTemp,Display,TEXT("WaterLab: Solver %s"),bLimited ? TEXT("Limited") : TEXT("FirstOrder"));
    WetProps=MoveTemp(Scene.WetProps);
    Pines=MoveTemp(Scene.Pines);
    if (FParse::Param(FCommandLine::Get(),TEXT("WaterNoWind"))) Domain->SetWindWaves(0);
    float Rain=0;
    if (FParse::Value(FCommandLine::Get(),TEXT("WaterRain="),Rain) && Domain->SetRainRipples(Rain))
        UE_LOG(LogTemp,Display,TEXT("WaterLab: optical rain %.1f mm/h"),Rain);
    const bool bTank=Showcase==EShowcase::Creek && FParse::Param(FCommandLine::Get(),TEXT("WaterTank"));
    if (bTank) CaptureFrame=222;
    FParse::Value(FCommandLine::Get(),TEXT("WaterFrame="),CaptureFrame);
    CaptureFrame=FMath::Clamp(CaptureFrame,bFilmCamera ? 1 : 90,3600);
    if (FParse::Param(FCommandLine::Get(),TEXT("WaterCaustics")))
        Domain->SetWaterCaustics(Lighting.SunTravel(),.82f);
    if (!bPortable && !Domain->AdvanceResident(0))
        UE_LOG(LogTemp,Error,TEXT("The showcase needs the resident water surface and a compute-capable GPU"));
    if (FParse::Param(FCommandLine::Get(),TEXT("WaterRays")))
    {
        const double Start=FPlatformTime::Seconds();
        if (!Domain->SetRayTracingSurface(true))
        {
            UE_LOG(LogTemp,Error,TEXT("D3D12 hardware ray tracing with static mesh WPO is required for this view"));
            FPlatformMisc::RequestExit(false);
            return;
        }
        UE_LOG(LogTemp,Display,TEXT("WaterLab: Displaced ray mesh created in %.3f ms"),1000*(FPlatformTime::Seconds()-Start));
    }
    if (bPortable && IsCoast())
    {
        CreatePortableBed();
        BuildPortableSea();
    }
    UTexture* History=Domain->SurfaceHistory.Get();
    UTexture* Field=Domain->WaterField.Get();
    if (PortableBed) History=Field=PortableBed.Get();
    if (History)
    {
        if (IsCoast() && !bPortable) Offshore=Scene.AddOffshore();
        const bool bShallows=PortableBed && GetWorld()->GetFeatureLevel()<ERHIFeatureLevel::SM5 &&
            !FParse::Param(FCommandLine::Get(),TEXT("WaterNoShallows"));
        if (auto* Bed=Cast<UMaterialInstanceDynamic>(Domain->BedMaterial))
        {
            Bed->SetTextureParameterValue(TEXT("SurfaceHistory"),History);
            if (IsCoast()) Bed->SetTextureParameterValue(TEXT("WaterField"),Field);
            if (bShallows) ShallowReceivers.Add(Bed);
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
                Instance->SetTextureParameterValue(TEXT("SurfaceHistory"),History);
                if (Showcase==EShowcase::Shore || Showcase==EShowcase::Survey)
                {
                    Instance->SetTextureParameterValue(TEXT("WaterField"),Field);
                    if (bShallows) ShallowReceivers.Add(Instance);
                }
            }
            Prop->SetMaterial(0,Instance);
        }
    }
    Scene.RegisterProps();
    if (bTank && !BuildTank())
    {
        UE_LOG(LogTemp,Error,TEXT("WaterLab could not build the tank fixture"));
        FPlatformMisc::RequestExit(false);
        return;
    }
    FString Transmission;
    if (FParse::Value(FCommandLine::Get(),TEXT("WaterTransmission="),Transmission))
    {
        bTransmission=BuildTransmission(Transmission);
        if (!bTransmission) UE_LOG(LogTemp,Error,TEXT("WaterLab: Failed to set up transmission fixture"));
    }
    if (Showcase==EShowcase::Survey)
    {
        bNoLoad=FParse::Param(FCommandLine::Get(),TEXT("WaterNoLoad"));
        Domain->bWakeSpray=!bPortable && !FParse::Param(FCommandLine::Get(),TEXT("WaterNoSpray"));
        BuildLaunch();
        if (FParse::Param(FCommandLine::Get(),TEXT("WaterBuoy"))) BuildBuoy();
        UpdateLaunch();
    }
    bDive=IsCoast() && FParse::Param(FCommandLine::Get(),TEXT("WaterDive"));
    if (bDive)
    {
        FParse::Value(FCommandLine::Get(),TEXT("WaterDiveZ="),DiveHeight);
        if (!Domain->SetUnderwaterView(!FParse::Param(FCommandLine::Get(),TEXT("WaterNoView"))))
            UE_LOG(LogTemp,Error,TEXT("WaterLab: Could not enable underwater rendering on this device"));
        if (FParse::Param(FCommandLine::Get(),TEXT("WaterFar")))
        {
            // Exercise sub-centimetre near-plane precision beyond the
            // range of a single float. Keep yaw fixed for paired views.
            if (!Domain->SetWaterPose(FVector(5000000.125,-11000000.25,12500000.375),0))
                UE_LOG(LogTemp,Error,TEXT("WaterLab: Failed to move distant water"));
            UE_LOG(LogTemp,Display,TEXT("WaterLab: Far origin %s"),*Domain->GetActorLocation().ToString());
        }
    }
    FParse::Value(FCommandLine::Get(),TEXT("WaterOptics="),Optics);
    SelectOptics(Optics);
    FParse::Value(FCommandLine::Get(),TEXT("WaterCamera="),Shot);
    bRipple=FParse::Param(FCommandLine::Get(),TEXT("WaterRipple"));
    if (Playback==ERun::Capture)
    {
        FParse::Value(FCommandLine::Get(),TEXT("WaterPickY="),PickY);
        FParse::Value(FCommandLine::Get(),TEXT("WaterDelay="),CaptureDelay);
        CaptureDelay=FMath::Clamp(CaptureDelay,0,1024);
    }
    if (Playback==ERun::Play)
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
    if (Tank) { FrameTank(); return; }
    if (bTransmission)
    {
        const FTransform Transform=Domain->GetActorTransform();
        const FVector Eye=Transform.TransformPosition(FVector(-580,-315,176));
        View->GetCameraComponent()->FieldOfView=65;
        View->SetActorLocationAndRotation(Eye,(Transform.TransformPosition(FVector(-580,15,-55))-Eye).Rotation());
        return;
    }
    if (bDive && !UsesFilmTimeline())
    {
        View->GetCameraComponent()->FieldOfView=92;
        View->SetActorLocationAndRotation(Domain->GetActorLocation()+FVector(-510,44,DiveHeight),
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
    static const FShot Survey[]={
        {{-46,-122,748},{-732,0,-15},{-158,204,-139},77},
        {{-1098,-360,171},{-736,0,0},{154,-216,-42},75},
        {{-580,0,1292},{-746,0,0},{-112,85,-147},71},
        {{-289,411,141},{-729,0,18},{-130,160,-51},67}};
    static const FShot Buoy[]={
        {{-359,-133,98},{-638,25,24},{-43,132,-51},62},
        {{-443,318,75},{-638,42,19},{49,-182,-35},63},
        {{-575,-49,512},{-655,23,7},{-155,109,-269},66},
        {{-1010,288,402},{-642,24,10},{124,-180,-338},58}};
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
    const FShot* Shots=Creek;
    switch (Showcase)
    {
        case EShowcase::Falls: Shots=Falls; break;
        case EShowcase::Shore: Shots=Shore; break;
        case EShowcase::Inlet: Shots=Inlet; break;
        case EShowcase::Survey: Shots=FloatingBody ? Buoy : Survey; break;
        default: break;
    }
    const FShot& Camera=bDive ? Dive[Shot] : Shots[Shot];
    View->GetCameraComponent()->FieldOfView=Camera.Fov;
    float T=0;
    if (UsesFilmTimeline()) T=FMath::Clamp((Frames%150-30)/119.f,0.f,1.f);
    else if (Playback==ERun::Capture) T=FParse::Param(FCommandLine::Get(),TEXT("WaterShotEnd")) ? 1.f : 0.f;
    if (bDive) T=FMath::SmoothStep(0.f,1.f,T);
    const FVector Eye=Camera.Eye+T*Camera.Travel;
    FVector Target=Camera.Target;
    if (Showcase==EShowcase::Survey && !bDive && Launch && !FloatingBody)
    {
        if (Shot==1 || Shot==3) Target.Y=.84*Launch->GetRelativeLocation().Y;
        if (Shot==0 && UsesFilmTimeline()) Target.Y+=FMath::Lerp(-68.f,180.f,T);
    }
    FRotator Aim=(Target-Eye).Rotation();
    if (bSunset && Shot!=2 && !bDive && Showcase!=EShowcase::Survey && !(Showcase==EShowcase::Inlet && Shot==3)) Aim.Pitch+=6;
    View->SetActorLocationAndRotation(Eye,Aim);
}

void AWaterLabHUD::SelectOptics(int32 Index)
{
    Optics=FMath::Clamp(Index,0,2);
    const FLinearColor Absorption[]={{.008f,.0037f,.0047f},{.004f,.013f,.033f},{.052f,.13f,.21f}};
    const FLinearColor Scattering[]={{.00028f,.00082f,.00072f},{.002f,.001f,.0006f},{.0038f,.0018f,.0008f}};
    if (Tank)
    {
        for (auto* Basin : {Tank.Get(),CatchTank.Get()})
        {
            if (!Basin) continue;
            if (!Optics) Basin->SetWaterOptics(FLinearColor(.020f,.0068f,.0062f),FLinearColor(.0003f,.00118f,.00141f));
            else Basin->SetWaterOptics(Absorption[Optics],Scattering[Optics]);
        }
        return;
    }
    const bool Mobile=bPortable && GetWorld()->GetFeatureLevel()<ERHIFeatureLevel::SM5;
    if (IsCoast() && Optics==0)
    {
        // Absorption under water is RGB on every path. Keep the surface
        // calibration for the preview out of the camera's extinction.
        Domain->SetWaterOptics(FLinearColor(.009f,.003f,.0022f),FLinearColor(.00031f,.0012f,.0014f));
        if (Mobile)
        {
            if (auto* Surface=Cast<UMaterialInstanceDynamic>(Domain->GetPortableSurface().Material))
            {
                Surface->SetVectorParameterValue(TEXT("AbsorptionCoefficients"),FLinearColor(.0136f,.0045f,.0031f));
                Surface->SetVectorParameterValue(TEXT("ScatteringCoefficients"),FLinearColor(.00105f,.00321f,.00336f));
            }
        }
    }
    else if (Mobile && !Optics)
        Domain->SetWaterOptics(FLinearColor(.020f,.006f,.0033f),FLinearColor(.00016f,.00135f,.00178f));
    else Domain->SetWaterOptics(Absorption[Optics],Scattering[Optics]);
    if (Offshore)
    {
        Offshore->SetVectorParameterValue(TEXT("AbsorptionCoefficients"),Domain->Absorption);
        Offshore->SetVectorParameterValue(TEXT("ScatteringCoefficients"),Domain->Scattering);
    }
}

void AWaterLabHUD::PickWater()
{
    AOpenWaterDomain* Pool=Tank ? Tank.Get() : Domain.Get();
    const bool bTest=PickY>0;
    if (!PickTicket)
    {
        if (bTest ? Frames!=CaptureFrame-16 : !PlayerOwner->WasInputKeyJustPressed(EKeys::LeftMouseButton)) return;
        float X=0,Y=0;
        if (bTest)
        {
            int32 W=0,H=0;
            PlayerOwner->GetViewportSize(W,H);
            X=.5f*W;
            // Deprojection works in integer pixels. Record the same sample.
            Y=FMath::TruncToFloat(PickY*H);
        }
        else if (!PlayerOwner->GetMousePosition(X,Y)) return;
        FOpenWaterSegment Segment;
        FVector Direction;
        if (!PlayerOwner->DeprojectScreenPositionToWorld(X,Y,Segment.StartCm,Direction)) return;
        Segment.EndCm=Segment.StartCm+Direction*10000.;
        // Apply directly on the active backend. Only the regression also
        // requests a report to measure contact and readback latency.
        if (bTest) PickTicket=Pool->RequestWaterTraces({Segment});
        if (!Pool->AddWaterImpulseAlongSegment(Segment,Tank ? .069f : .86f,Tank ? .64f : 1.5f))
        {
            if (bTest) UE_LOG(LogTemp,Error,TEXT("WaterLab pick impulse rejected"));
            return;
        }
        if (!PickTicket) return;
        PickFrame=Frames;
        PickPixel=FVector2D(X,Y);
    }

    TArray<FOpenWaterHit> Hits;
    double Seconds=0;
    const auto State=Domain->PollWaterTraces(PickTicket,Hits,Seconds);
    if (State==EOpenWaterProbeState::Pending) return;
    PickTicket=0;
    if (State!=EOpenWaterProbeState::Ready || Hits.Num()!=1 || !Hits[0].bHit) return;
    const auto& Hit=Hits[0];
    FVector2D Pixel;
    if (!PlayerOwner->ProjectWorldLocationToScreen(Hit.PositionCm,Pixel)) return;
    UE_LOG(LogTemp,Display,TEXT("WaterLab pick age=%d time=%.6f z=%.6f depth=%.6f uv=%.6f,%.6f error=%.6f"),
        Frames-PickFrame,Seconds,Hit.PositionCm.Z-Domain->GetActorLocation().Z,Hit.DepthMetres,
        Hit.SurfaceUV.X,Hit.SurfaceUV.Y,(Pixel-PickPixel).Size());
}

bool AWaterLabHUD::ReadyForCapture()
{
    // Render the first view during shader compilation, with the simulation
    // and camera on their starting marks. A fixed delay misses cold caches.
    const uint32 PendingPSOs=FShaderPipelineCache::NumPrecompilesRemaining();
    bool bCompiling=false;
    int32 Assets=0;
#if WITH_EDITOR
    bCompiling=GShaderCompilingManager && GShaderCompilingManager->IsCompiling();
    Assets=FAssetCompilingManager::Get().GetNumRemainingAssets();
#endif
    const int32 Tick=CaptureTicks++;
    if (Tick<CaptureDelay) return false;
    // A cold tree or rock changes both the incident light and its reflection.
    // Give the streamer a few frames of the actual camera before draining
    // visible resource requests. This path only runs for automated captures.
    int32 Streams=0;
    if (CaptureWarmup==8 && !PendingPSOs && !bCompiling && !Assets)
        Streams=IStreamingManager::Get().StreamAllResources(1.f);
    if (PendingPSOs || bCompiling || Assets || Streams)
    {
        const double Now=FPlatformTime::Seconds();
        if (CaptureWaitStart==0)
        {
            CaptureWaitStart=Now;
            UE_LOG(LogTemp,Display,TEXT("WaterLab waiting for shaders=%d PSOs=%u assets=%d streams=%d"),bCompiling,PendingPSOs,Assets,Streams);
        }
        if (Now-CaptureWaitStart>600)
        {
            UE_LOG(LogTemp,Error,TEXT("WaterLab capture timed out waiting for shaders=%d PSOs=%u assets=%d streams=%d"),bCompiling,PendingPSOs,Assets,Streams);
            FPlatformMisc::RequestExit(false);
        }
        CaptureWarmup=0;
        return false;
    }

    // A multiple of 64 alone does not align a view whose shaders arrived
    // late. Restart its sample sequence, then render two complete cycles.
    constexpr int32 ResetAt=32;
    if (CaptureWarmup==ResetAt)
    {
        // A bright wake in Survey also depends on global frame history
        // outside the local player's view state. Include the delayed control
        // in the same launch window on both RHIs.
        if (Tick%64 || (Showcase==EShowcase::Survey && Tick<320)) return false;
        FlushRenderingCommands();
        ULocalPlayer* Local=PlayerOwner->GetLocalPlayer();
        if (!Local || !Local->Exec(GetWorld(),TEXT("r.ResetViewState"),*GLog))
        {
            UE_LOG(LogTemp,Error,TEXT("Could not reset WaterLab capture view"));
            FPlatformMisc::RequestExit(false);
            return false;
        }
        UE_LOG(LogTemp,Display,TEXT("WaterLab reset view at tick %d"),Tick);
    }
    if (CaptureWarmup++<ResetAt+128) return false;
    UE_LOG(LogTemp,Display,TEXT("WaterLab first view ready at tick %d after %d steady frames"),Tick,CaptureWarmup-1);
    return true;
}

void AWaterLabHUD::TickShowcase()
{
    if (PathSamples && Frames>=CaptureFrame) { TraceStill(); return; }
    if (Frames==0 && Playback!=ERun::Play && Playback!=ERun::Profile && !ReadyForCapture()) return;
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
    const bool bGoldenCut=UsesFilmTimeline() && Frames==450 && !bSunset;
    if (IsCoast() && (bGoldenCut || (!UsesFilmTimeline() && PlayerOwner->WasInputKeyJustPressed(EKeys::T))))
    {
        bSunset=!bSunset;
        Lighting.Apply(GetWorld(),bSunset ? EWaterLabSky::Sunset : EWaterLabSky::Beach,PathSamples>0);
        Domain->SetWaterCaustics(Lighting.SunTravel(),Domain->CausticStrength);
        FrameShowcase();
        if (!UsesFilmTimeline()) Notify(bSunset ? TEXT("Sunset") : TEXT("Daylight"));
    }
    if (IsCoast() && PlayerOwner->WasInputKeyJustPressed(EKeys::M))
        Notify(*FString::Printf(TEXT("Wave maker  /  %s"),SelectWaves(WaveIndex+1)));
    if (!bPortable && Showcase==EShowcase::Survey && !bNoLoad && PlayerOwner->WasInputKeyJustPressed(EKeys::S))
    {
        Domain->bWakeSpray=!Domain->bWakeSpray;
        Notify(Domain->bWakeSpray ? TEXT("Wake spray on") : TEXT("Wake spray off"));
    }
    AOpenWaterDomain* Pool=Tank ? Tank.Get() : Domain.Get();
    if (!bPortable && PlayerOwner->WasInputKeyJustPressed(EKeys::K))
    {
        Pool->SetWaterCaustics(Lighting.SunTravel(),Pool->CausticStrength>0 ? 0 : .82f);
        if (CatchTank) CatchTank->SetWaterCaustics(Lighting.SunTravel(),Pool->CausticStrength);
        Notify(Pool->CausticField ? TEXT("Projected caustics") : TEXT("Simple caustics"));
    }
    if (PlayerOwner->WasInputKeyJustPressed(EKeys::W))
    {
        Pool->SetWindWaves(Pool->WindHeightMetres>0 ? 0 : Tank ? .006f : WindOnMetres);
        if (CatchTank) CatchTank->SetWindWaves(Pool->WindHeightMetres);
        Notify(Pool->WindHeightMetres>0 ? TEXT("Wind waves on") : TEXT("Wind waves off"));
    }
    if (!bPortable && PlayerOwner->WasInputKeyJustPressed(EKeys::L))
    {
        if (auto* Setting=IConsoleManager::Get().FindConsoleVariable(TEXT("r.Water.SingleLayer.Reflection")))
        {
            const int32 Next=Setting->GetInt()==1 ? 3 : Setting->GetInt()==3 ? 0 : 1;
            Setting->Set(Next,ECVF_SetByConsole);
            Notify(Next==1 ? TEXT("Water reflections  /  Project default (Lumen)") :
                Next==3 ? TEXT("Water reflections  /  Screen space") : TEXT("Water reflections  /  Off"));
        }
    }
    if (!bPortable && PlayerOwner->WasInputKeyJustPressed(EKeys::N))
    {
        bFallback=!bFallback;
        for (const auto* Group : {&WetProps,&Pines})
            for (UStaticMeshComponent* Component : *Group) Component->SetForceDisableNanite(bFallback);
        Notify(bFallback ? TEXT("Landscape props  /  Fallback mesh") : TEXT("Landscape props  /  Nanite"));
    }
    if (CatchTank && Playback==ERun::Play)
    {
        if (PlayerOwner->WasInputKeyJustPressed(EKeys::V))
        {
            bValveClosed=!bValveClosed;
            Notify(bValveClosed ? TEXT("Outlet closing") : TEXT("Outlet opening"));
        }
        if (PlayerOwner->WasInputKeyJustPressed(EKeys::R))
        {
            ResetOutlet();
            Notify(TEXT("Basins refilled"));
        }
    }
    if (PlayerOwner->WasInputKeyJustPressed(EKeys::SpaceBar)) bFrozen=!bFrozen;
    if (IsCoast() && PlayerOwner->WasInputKeyJustPressed(EKeys::U))
    {
        if (Domain->SetUnderwaterView(!bDive))
        {
            bDive=!bDive;
            FrameShowcase();
        }
        else Notify(TEXT("Underwater optics unavailable on this device"));
    }
    if (PlayerOwner->WasInputKeyJustPressed(EKeys::C))
    {
        if (bDive) DiveHeight=DiveHeight>0 ? 0 : DiveHeight==0 ? -65 : 54;
        else Shot=(Shot+1)%4;
        FrameShowcase();
    }
    if (UsesFilmTimeline())
    {
        constexpr int32 Sequence[]={0,2,1,3};
        Shot=Sequence[FMath::Clamp((Frames-PrerollFrames())/150,0,3)];
        if (Showcase!=EShowcase::Survey && !Tank) FrameShowcase();
    }
    if (Playback==ERun::Play || PickY>0) PickWater();
    if (PlayerOwner->WasInputKeyJustPressed(EKeys::P) || (bRipple && Frames==(UsesFilmTimeline() ? 71 : CaptureFrame-8)))
    {
        if (Tank) Tank->AddWaterImpulse(.4f,.47f,.069f,.65f);
        else Domain->AddWaterImpulse(PulseU,.48f,1.02f,2.45f);
    }
    if (bRipple && UsesFilmTimeline() && Frames==217)
        Domain->AddWaterImpulse(.516f,.511f,1.16f,2.15f);
    if (!bFrozen)
    {
        const float Seconds=Playback!=ERun::Play ? 1.f/30 : FMath::Min(GetWorld()->GetDeltaSeconds(),.05f);
        if (bPortable)
        {
            Domain->AdvanceWater(Seconds);
            if (PortableSea) UpdatePortableSea();
        }
        else Domain->AdvanceResident(Seconds);
        if (Tank) StepTank(Seconds);
    }
    if (Tank) FrameTank();
    if (Showcase==EShowcase::Survey)
    {
        if (!bFrozen) UpdateLaunch();
        FrameShowcase();
    }
    if (Offshore)
    {
        Offshore->SetScalarParameterValue(TEXT("WindHeightMetres"),Domain->WindHeightMetres);
        if (!bFrozen) Offshore->SetScalarParameterValue(TEXT("WaterTime"),float(Domain->GetWaterStats().ScheduledSeconds));
    }
    RecordShowcase();
}
