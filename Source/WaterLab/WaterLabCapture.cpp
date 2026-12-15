#include "WaterLabMode.h"
#include "OpenWaterDomain.h"
#include "PrimitiveSceneProxy.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "RenderUtils.h"
#include "RHIGlobals.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

const TCHAR* AWaterLabHUD::ShowcaseName() const
{
    switch (Showcase)
    {
        case EShowcase::Creek: return TEXT("Creek");
        case EShowcase::Falls: return TEXT("Falls");
        case EShowcase::Shore: return TEXT("Shore");
        case EShowcase::Inlet: return TEXT("Inlet");
        case EShowcase::Survey: return TEXT("Survey");
        default: return TEXT("Lab");
    }
}

void AWaterLabHUD::SelectPlayback()
{
    const TCHAR* Args=FCommandLine::Get();
    bFloatFilm=FParse::Param(Args,TEXT("WaterFloatFilm"));
    if (Showcase==EShowcase::Survey && FParse::Param(Args,TEXT("WaterWakeTest"))) Playback=ERun::Wake;
    else if (Showcase==EShowcase::Survey && FParse::Param(Args,TEXT("WaterBuoyTest"))) Playback=ERun::Buoyancy;
    else if (Showcase==EShowcase::Inlet && FParse::Param(Args,TEXT("WaterExchange"))) Playback=ERun::Exchange;
    else if (Showcase==EShowcase::Falls && FParse::Param(Args,TEXT("WaterDelivery"))) Playback=ERun::Delivery;
    else if (Showcase==EShowcase::Shore && FParse::Param(Args,TEXT("WaterSwash"))) Playback=ERun::Swash;
    else if (FParse::Param(Args,TEXT("WaterReel")))
    {
        Playback=ERun::Reel;
        FString List;
        if (FParse::Value(Args,TEXT("WaterReelSamples="),List))
        {
            TArray<FString> Parts;
            List.ParseIntoArray(Parts,TEXT(":"));
            for (const FString& Part : Parts)
            {
                int32 Index=0;
                if (!LexTryParseString(Index,*Part) || Index<0 || Index>=480)
                {
                    UE_LOG(LogTemp,Error,TEXT("Expected film frame 0 through 479"));
                    FPlatformMisc::RequestExit(false);
                    return;
                }
                FilmSamples.Add(Index);
            }
        }
    }
    else if (FParse::Param(Args,TEXT("WaterProfile"))) Playback=ERun::Profile;
    else if (FParse::Param(Args,TEXT("WaterCapture")))
    {
        Playback=ERun::Capture;
        bFilmCamera=FParse::Param(Args,TEXT("WaterFilmCamera"));
        if (FParse::Value(Args,TEXT("WaterClipFrames="),ClipFrames))
            ClipFrames=FMath::Clamp(ClipFrames,1,480);
        if (FParse::Value(Args,TEXT("WaterPathSamples="),PathSamples))
            PathSamples=FMath::Clamp(PathSamples,1u,4096u);
    }
}

int32 AWaterLabHUD::ShowcaseFilmIndex() const
{
    // Four 150-step shots each include 30 unrecorded steps after the cut.
    const int32 Step=Frames-PrerollFrames()-1;
    if (Step<0 || Step>=600 || Step%150<30) return INDEX_NONE;
    return (Step/150)*120+Step%150-30;
}

void AWaterLabHUD::RecordShowcase()
{
    if (++Frames==((bPortable || bFilmCamera) && Playback==ERun::Capture ? CaptureFrame : 90))
    {
        if (bFilmCamera)
            UE_LOG(LogTemp,Display,TEXT("WaterLab: Film index=%d step=%d camera=%d sunset=%d"),
                ShowcaseFilmIndex(),Frames,Shot,bSunset);
        if (bDive) UE_LOG(LogTemp,Display,TEXT("WaterLab: Dive z=%.3f view=%d"),DiveHeight,Domain->IsUnderwaterViewActive());
        if (bDive) UE_LOG(LogTemp,Display,TEXT("WaterLab: Bed reflection=%d tile=%.3f gain=%.3f"),
            Domain->UnderwaterBed!=nullptr,Domain->BedTileMetres,Domain->BedBrightness);
        int32 SizeX=0,SizeY=0;
        PlayerOwner->GetViewportSize(SizeX,SizeY);
        UE_LOG(LogTemp,Display,TEXT("WaterLab: View %s %d x %d, camera=%d, optics=%d"),
            ShowcaseName(),SizeX,SizeY,Shot,Optics);
        const auto Platform=GetFeatureLevelShaderPlatform(GetWorld()->GetFeatureLevel());
        if (IsMobilePlatform(Platform))
        {
            UE_LOG(LogTemp,Display,TEXT("WaterLab: Mobile deferred=%d fetch=%d fallback=%d hdr=%d"),
                int32(IsMobileDeferredShadingEnabled(Platform)),int32(MobileAllowFramebufferFetch(Platform)),
                int32(IsUsingSingleLayerWaterFallback(Platform)),int32(IsMobileHDR()));
            UE_LOG(LogTemp,Display,TEXT("WaterLab: Mobile distortion enabled=%d active=%d"),
                int32(Domain->bMobileDistortion),int32(Domain->IsMobileDistortionActive()));
        }
        UE_LOG(LogTemp,Display,TEXT("WaterLab: Caustics projected=%d strength=%.3f"),Domain->CausticField ? 1 : 0,Domain->CausticStrength);
        for (const TCHAR* CVar : {TEXT("r.ScreenPercentage"),TEXT("r.DynamicRes.OperationMode"),TEXT("r.DynamicGlobalIlluminationMethod"),TEXT("r.ReflectionMethod"),
            TEXT("r.PathTracing.Denoiser"),TEXT("r.PathTracing.EnableReferenceAtmosphere"),TEXT("r.RayTracing.NonBlockingPipelineCreation"),
            TEXT("r.Lumen.HardwareRayTracing"),
            TEXT("r.Lumen.Reflections.Allow"),TEXT("r.Lumen.DiffuseIndirect.Allow"),TEXT("r.Nanite"),
            TEXT("r.Water.SingleLayer"),TEXT("r.Water.SingleLayer.Reflection"),
            TEXT("r.AntiAliasingMethod"),TEXT("r.TSR.History.ScreenPercentage"),
            TEXT("r.Mobile.AntiAliasing"),TEXT("r.SSR.Quality"),TEXT("r.SSR.MaxRoughness"),TEXT("r.Mobile.ScreenSpaceReflections.Intensity"),
            TEXT("r.Water.SingleLayer.Reflection.Denoising"),TEXT("r.Water.SingleLayer.Reflection.DownsampleFactor"),
            TEXT("r.Water.SingleLayer.Reflection.DownsampleCheckerboard"),TEXT("r.Water.SingleLayer.RefractionDownsampleFactor"),
            TEXT("r.Water.SingleLayer.ShadersSupportVSMFiltering"),TEXT("r.Water.SingleLayer.VSMFiltering"),
            TEXT("r.Water.SingleLayer.DepthPrepass"),TEXT("r.Shadow.Virtual.Enable"),TEXT("r.Shadow.Virtual.NonNanite.UseHZB")})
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
        const auto Info=Domain->GetWaterStats();
        if (PortableSea) ReportPortableSea();
        if (bPortable && Launch)
        {
            const auto Pose=Launch->GetRelativeRotation();
            const FVector Centre=Launch->GetRelativeLocation();
            UE_LOG(LogTemp,Display,TEXT("WaterLab: Portable hull y=%.4f z=%.5f pitch=%.4f roll=%.4f"),
                .01*Centre.Y,.01*Centre.Z,Pose.Pitch,Pose.Roll);
        }
        if (bPortable)
            UE_LOG(LogTemp,Display,TEXT("WaterLab: Portable active=%d gpu=%d resident=%d seconds=%.6f litres=%.6f error=%.8f"),
                Domain->IsPortableSurfaceActive(),Info.bGPUActive,Info.bResident,Info.Seconds,Info.Litres,Info.ErrorLitres);
        UE_LOG(LogTemp,Display,TEXT("WaterLab: Nanite wet instances %d/%d, resident=%d, time=%.4f, volume=%.4f"),
            Props.X,Props.Y,Info.bResident,Info.Seconds,Info.Litres);
    }
    if (Playback==ERun::Buoyancy) { RecordFloat(); return; }
    if (Playback==ERun::Wake) { CheckWake(); return; }
    if (Playback==ERun::Exchange) { CheckExchange(); return; }
    if (Playback==ERun::Delivery) { CheckDelivery(); return; }
    if (Playback==ERun::Swash || Playback==ERun::Profile) SampleShowcase();
    if (Playback==ERun::Swash)
    {
        if (Frames>=180 && Frames<=585 && Frames%45==0)
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() /
                FString::Printf(TEXT("ShoreSeries/Frame%04d.png"),Frames),false,false);
        if (Frames>675 && !FScreenshotRequest::IsScreenshotRequested()) FPlatformMisc::RequestExit(false);
    }
    else if (Playback==ERun::Reel)
    {
        const int32 Index=ShowcaseFilmIndex();
        if (Index!=INDEX_NONE)
        {
            // Play the entire timeline so waves and camera history stay in sync.
            const bool bSampling=!FilmSamples.IsEmpty();
            if (!bSampling || FilmSamples.Contains(Index))
            {
                // Partial controls can use different renderers, resolutions or visibility.
                // Keep the complete film intact for later encoding and inspection.
                const FString Folder=bSampling ? FString(TEXT("WaterSamples")) :
                    FString::Printf(TEXT("%sFilm"),bDive ? TEXT("Dive") : ShowcaseName());
                FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / Folder /
                    FString::Printf(TEXT("Frame%04d.png"),Index),false,false);
            }
        }
        if (Frames>PrerollFrames()+610 && !FScreenshotRequest::IsScreenshotRequested()) FPlatformMisc::RequestExit(false);
    }
    else if (Playback==ERun::Profile)
    {
        if (Tank && Frames==380) ReportTank();
        if (Frames>390) FPlatformMisc::RequestExit(false);
    }
    else if (Playback==ERun::Capture)
    {
        if (Frames==CaptureFrame)
        {
            if (Tank) ReportTank();
            if (PathSamples) { TraceStill(); return; }
            if (Domain->bBreakingWaves)
            {
                // Read back once for this still. Never performed during live playback.
                if (!Domain->SyncWaterSnapshot()) UE_LOG(LogTemp,Error,TEXT("Breaker snapshot failed"));
                const auto Stats=Domain->GetWaterStats();
                UE_LOG(LogTemp,Display,TEXT("WaterLab: Breakers draw=%d time=%.6f parcels=%d air=%.6f litres=%.6f error=%.6f"),
                    Stats.bBreakerSprayActive,Stats.Seconds,Stats.FlyingParcels,Stats.BreakerLitres,Stats.Litres,Stats.ErrorLitres);
            }
        }
        // DrawHUD queues the tank update after this view has been submitted.
        // Its side readout and the next rendered view refer to the same step.
        // Film stills use the same submission step as the full reel.
        const int32 Index=Frames-(Tank && !bFilmCamera ? 1 : 0);
        if (Index>=CaptureFrame && Index<CaptureFrame+ClipFrames)
        {
            const FString File=ClipFrames>1 ?
                FString::Printf(TEXT("WaterClip/Frame%04d.png"),Index) :
                FString::Printf(TEXT("%s.png"),ShowcaseName());
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/File,false,false);
        }
        if (Index>=CaptureFrame+ClipFrames+10 && !FScreenshotRequest::IsScreenshotRequested()) FPlatformMisc::RequestExit(false);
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
    if (bPortable && Playback==ERun::Profile)
    {
        // CPU steps have already completed. Compare against the requested
        // wall clock, so a solver hitting the substep cap fails the profile.
        if (Frames==365)
            UE_LOG(LogTemp,Display,TEXT("WaterLab: Profile scheduled=%.6f seconds=%.6f slots=0"),
                Frames/30.,Domain->GetGrid().time);
        return;
    }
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
        if (State!=EOpenWaterProbeState::Ready || Samples.Num()!=(Playback==ERun::Swash ? Count : 1))
        {
            UE_LOG(LogTemp,Error,TEXT("Showcase probe failed"));
            return;
        }
        if (Playback==ERun::Swash)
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
    if (Playback==ERun::Swash ? (Frames>660 || Frames%6!=0) : Frames!=365) return;
    TArray<FVector2D> Points;
    if (Playback==ERun::Swash)
        for (int32 I=0;I<Count;++I) Points.Emplace((Start+Spacing*I)/24.,.5);
    else Points.Emplace(.5,.5);
    ProbeTime=bPortable ? Frames/30. : Domain->GetWaterStats().ScheduledSeconds;
    ProbeTicket=Domain->RequestWaterProbes(Points);
    if (!ProbeTicket) UE_LOG(LogTemp,Error,TEXT("Could not request showcase probe"));
}
