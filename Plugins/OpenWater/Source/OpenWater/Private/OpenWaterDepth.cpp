#include "OpenWaterDepth.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "UnrealClient.h"
#include "StereoRendering.h"
#include "RenderUtils.h"
#include "Engine/TextureRenderTarget2D.h"
#include "TextureResource.h"
#include "SceneView.h"
#include "SceneViewExtension.h"
#include "GlobalShader.h"
#include "RenderTargetPool.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "DataDrivenShaderPlatformInfo.h"
#include "ProfilingDebugging/RealtimeGPUProfiler.h"

DECLARE_GPU_STAT_NAMED(OpenWaterDepth,TEXT("OpenWaterDepth"));
class FOpenWaterDepthCS : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FOpenWaterDepthCS);
    SHADER_USE_PARAMETER_STRUCT(FOpenWaterDepthCS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER_STRUCT_REF(FViewUniformShaderParameters,View)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float>,Opaque)
        SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float>,Behind)
        SHADER_PARAMETER(FIntPoint,ImageSize)
        SHADER_PARAMETER(int32,StartX)
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5);
    }
};
IMPLEMENT_GLOBAL_SHADER(FOpenWaterDepthCS,"/Plugin/OpenWater/OpenWaterDepth.usf","CopyDepthCS",SF_Compute);

class FOpenWaterDepthView : public FWorldSceneViewExtension
{
public:
    FOpenWaterDepthView(const FAutoRegister& Auto,UWorld* World) : FWorldSceneViewExtension(Auto,World) {}
    // Owned and accessed on the render thread. No UObject access in the view callback.
    FTextureRHIRef Target;
    bool bReportedStereo=false;
    virtual void PostRenderBasePassDeferred_RenderThread(FRDGBuilder& Graph,FSceneView& Camera,
        const FRenderTargetBindingSlots& Targets,TRDGUniformBufferRef<FSceneTextureUniformParameters> Scene) override
    {
        if (!Target || !Camera.Family) return;
        const auto& Views=Camera.Family->Views;
        const int32 Count=Views.Num();
        // The base pass calls us once per view, after rendering the whole
        // family. Fill both halves before returning the texture to the material.
        if (Count<1 || Count>2 || Views[0]!=&Camera) return;
        for (int32 I=0;I<Count;++I)
        {
            const FSceneView& Eye=*Views[I];
            if (!Eye.bIsGameView || Eye.bIsSceneCapture || Eye.bIsPlanarReflection ||
                Eye.bIsReflectionCapture || !Eye.IsPerspectiveProjection() || !Eye.ViewUniformBuffer.IsValid() ||
                IStereoRendering::IsStereoEyeView(Eye)!=(Count==2) ||
                (Count==2 && Eye.StereoViewIndex!=I)) return;
        }
        auto* Depth=Targets.DepthStencil.GetTexture();
        if (!Depth || Depth->Desc.NumSamples!=1 || Depth->Desc.Dimension!=ETextureDimension::Texture2D) return;
        RDG_EVENT_SCOPE_STAT(Graph,OpenWaterDepth,"OpenWaterDepth");
        auto* Texture=Graph.RegisterExternalTexture(CreateRenderTarget(Target,TEXT("OpenWater.Opaque")));
        const FIntPoint Size=Texture->Desc.Extent;
        if (Size.X<3*Count) return;
        if (Count==2 && !bReportedStereo)
        {
            UE_LOG(LogTemp,Log,TEXT("OpenWater: stereo depth %d x %d instanced=%d"),Size.X,Size.Y,Camera.IsInstancedStereo());
            bReportedStereo=true;
        }
        auto* Behind=Graph.CreateUAV(Texture);
        TShaderMapRef<FOpenWaterDepthCS> Shader(GetGlobalShaderMap(Camera.GetFeatureLevel()));
        for (int32 I=0;I<Count;++I)
        {
            auto* Params=Graph.AllocParameters<FOpenWaterDepthCS::FParameters>();
            Params->View=Views[I]->ViewUniformBuffer;
            Params->StartX=Size.X*I/Count;
            Params->ImageSize=FIntPoint(Size.X*(I+1)/Count-Params->StartX,Size.Y);
            Params->Opaque=Depth;
            Params->Behind=Behind;
            FComputeShaderUtils::AddPass(Graph,RDG_EVENT_NAME("OpenWater.OpaqueDepth[%d]",I),Shader,Params,
                FComputeShaderUtils::GetGroupCount(Params->ImageSize,FIntPoint(8,8)));
        }
        Graph.UseExternalAccessMode(Texture,ERHIAccess::SRVMask);
    }
};

bool UOpenWaterDepth::ShouldCreateSubsystem(UObject* Outer) const
{
    const UWorld* World=Cast<UWorld>(Outer);
    return Super::ShouldCreateSubsystem(Outer) && World && World->IsGameWorld() && FApp::CanEverRender();
}

UTextureRenderTarget2D* UOpenWaterDepth::Acquire()
{
    if (!OpaqueDepth)
    {
        const auto Feature=GetWorld()->GetFeatureLevel();
        using Cap=EPixelFormatCapabilities;
        const auto& Info=GPixelFormats[PF_R32_FLOAT];
        if (Feature<ERHIFeatureLevel::SM5 || IsForwardShadingEnabled(GShaderPlatformForFeatureLevel[Feature]) ||
            !Info.Supported || !EnumHasAllFlags(Info.Capabilities,Cap::Texture2D | Cap::RenderTarget |
                Cap::TextureSample | Cap::TextureLoad | Cap::UAV | Cap::TypedUAVStore)) return nullptr;

        // Bound the copy to 7.91 MiB per world. Normalized viewport UVs
        // remain valid when resizing the window or changing TSR settings.
        FIntPoint Size(1920,1080);
        auto* Client=GetWorld()->GetGameViewport();
        if (Client && Client->Viewport)
        {
            const FIntPoint Initial=Client->Viewport->GetSizeXY();
            if (Initial.GetMin()>0) Size=Size.ComponentMin(Initial);
        }
        OpaqueDepth=NewObject<UTextureRenderTarget2D>(this,NAME_None,RF_Transient);
        OpaqueDepth->bCanCreateUAV=true;
        OpaqueDepth->Filter=TF_Nearest;
        OpaqueDepth->AddressX=TA_Clamp;
        OpaqueDepth->AddressY=TA_Clamp;
        OpaqueDepth->ClearColor=FLinearColor::Transparent;
        OpaqueDepth->InitCustomFormat(Size.X,Size.Y,PF_R32_FLOAT,true);
        OpaqueDepth->UpdateResourceImmediate(true);
        View=FSceneViewExtensions::NewExtension<FOpenWaterDepthView>(GetWorld());
        ENQUEUE_RENDER_COMMAND(OpenWaterAttachDepth)(
            [Ext=View,RT=OpaqueDepth->GameThread_GetRenderTargetResource()](FRHICommandListImmediate&)
            {
                Ext->Target=RT->GetRenderTargetTexture();
            });
    }
    ++Domains;
    return OpaqueDepth;
}

void UOpenWaterDepth::Release()
{
    if (Domains>0 && --Domains==0)
    {
        View.Reset();
        OpaqueDepth=nullptr;
    }
}

void UOpenWaterDepth::Deinitialize()
{
    Domains=0;
    View.Reset();
    OpaqueDepth=nullptr;
    Super::Deinitialize();
}
