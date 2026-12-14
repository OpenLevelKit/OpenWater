#include "WaterLabMode.h"
#include "OpenWaterDomain.h"
#include "OpenWaterRayMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Misc/CommandLine.h"
#include "Engine/Canvas.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/Paths.h"
#include "RenderingThread.h"
#include "SceneInterface.h"
#include "SceneManagement.h"
#include "UnrealClient.h"
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

// Only called for stills. The solver and camera stop before the view mode
// changes. The renderer can discard samples when a shader or texture arrives.
void AWaterLabHUD::TraceStill()
{
#if RHI_RAYTRACING
    const bool bFlat=FParse::Param(FCommandLine::Get(),TEXT("WaterFlatControl"));
    if (Frames++==CaptureFrame)
    {
#if WITH_EDITOR
        UE_LOG(LogTemp,Display,TEXT("WaterLab: Path async shaders=%d"),
            GShaderCompilingManager && GShaderCompilingManager->AllowAsynchronousShaderCompiling());
#endif
        if (IsValid(FloatingBody))
            CastChecked<UPrimitiveComponent>(FloatingBody->GetRootComponent())->SetSimulatePhysics(false);
        if (bFlat)
        {
            int32 Count=0;
            for (auto* Part : TInlineComponentArray<UStaticMeshComponent*>(Domain))
            {
                if (!Part->ComponentHasTag(OpenWater::RaySurfaceTag)) continue;
                Part->SetEvaluateWorldPositionOffsetInRayTracing(false);
                if (!Part->EvaluateWorldPositionOffsetInRayTracing()) ++Count;
            }
            UE_LOG(LogTemp,Display,TEXT("WaterLab: Disabled wave displacement on %d grids"),Count);
            if (Count!=(IsCoast() ? 2 : 1))
            {
                UE_LOG(LogTemp,Error,TEXT("Could not disable displacement for the flat control"));
                FPlatformMisc::RequestExit(false);
                return;
            }
        }
        PathTime=Domain->GetWaterStats().ScheduledSeconds;
        PlayerOwner->ConsoleCommand(TEXT("viewmode pathtracing"),true);
        GetWorld()->Scene->InvalidatePathTracedOutput();
        return;
    }
    if (bPathSaved)
    {
        if (!FScreenshotRequest::IsScreenshotRequested()) FPlatformMisc::RequestExit(false);
        return;
    }
    if (Frames-CaptureFrame>4*int32(PathSamples)+240)
    {
        UE_LOG(LogTemp,Error,TEXT("Path tracing did not reach %u samples"),PathSamples);
        FPlatformMisc::RequestExit(false);
        return;
    }
    FSceneViewStateInterface* State=Canvas->SceneView ? Canvas->SceneView->State : nullptr;
    if (!State) return;
    uint32 Samples=0,Limit=0;
    ENQUEUE_RENDER_COMMAND(WaterPathCount)([State,&Samples,&Limit](FRHICommandListImmediate&)
    {
        Samples=State->GetPathTracingSampleIndex();
        Limit=State->GetPathTracingSampleCount();
    });
    // This also keeps the captured locals alive through the read.
    FlushRenderingCommands();
    if (Limit!=PathSamples || Samples<Limit || Frames-CaptureFrame<4) return;
    const auto Stats=Domain->GetWaterStats();
    if (Stats.ScheduledSeconds!=PathTime)
    {
        UE_LOG(LogTemp,Error,TEXT("Water advanced during path tracing"));
        FPlatformMisc::RequestExit(false);
        return;
    }
    UE_LOG(LogTemp,Display,TEXT("WaterLab: Path traced frame=%d samples=%u seconds=%.6f displaced=%d"),
        CaptureFrame,Samples,PathTime,Stats.bRayTracingSurface && !bFlat);
    bPathSaved=true;
    FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/FString::Printf(TEXT("%s.png"),ShowcaseName()),false,false);
#else
    UE_LOG(LogTemp,Error,TEXT("This target has no path tracer"));
    FPlatformMisc::RequestExit(false);
#endif
}
