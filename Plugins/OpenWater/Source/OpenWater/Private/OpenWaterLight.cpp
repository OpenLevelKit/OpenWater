#include "OpenWaterGPU.h"
#include "DataDrivenShaderPlatformInfo.h"
#include "GlobalShader.h"
#include "ProfilingDebugging/RealtimeGPUProfiler.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RenderTargetPool.h"
#include "RHIStaticStates.h"
#include "ShaderParameterStruct.h"
#include "TextureResource.h"

namespace
{
DECLARE_GPU_STAT_NAMED(OpenWaterCaustics,TEXT("OpenWaterCaustics"));

// Four rays per light-map pixel. Bound the integer sum even if the entire
// domain focuses onto a single bin. Normal grids keep 32 steps per axis.
constexpr uint32 SplatSteps(uint64 Pixels)
{
    uint32 Steps=32;
    while (4*Pixels*Steps*Steps>MAX_uint32) --Steps;
    return Steps;
}
static_assert(SplatSteps(1024*768)==32);
static_assert(SplatSteps(1024*1024)==31);
static_assert(SplatSteps(2048*2048)==15);

class FWaterRefractCS : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FWaterRefractCS);
    SHADER_USE_PARAMETER_STRUCT(FWaterRefractCS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER(float,Pitch)
        SHADER_PARAMETER(float,Clock)
        SHADER_PARAMETER(float,WindHeight)
        SHADER_PARAMETER(FVector3f,Travel)
        SHADER_PARAMETER(FUintVector2,MapSize)
        SHADER_PARAMETER(uint32,WeightSteps)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float4>,Water)
        SHADER_PARAMETER_SAMPLER(SamplerState,WaterSampler)
        SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<uint>,Energy)
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5);
    }
};
IMPLEMENT_GLOBAL_SHADER(FWaterRefractCS,"/Plugin/OpenWater/OpenWaterLight.usf","RefractCS",SF_Compute);

class FWaterResolveCS : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FWaterResolveCS);
    SHADER_USE_PARAMETER_STRUCT(FWaterResolveCS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER(float,Pitch)
        SHADER_PARAMETER(FVector3f,Travel)
        SHADER_PARAMETER(FUintVector2,MapSize)
        SHADER_PARAMETER(float,PowerScale)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float4>,Water)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float4>,Detail)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float2>,Air)
        SHADER_PARAMETER_SAMPLER(SamplerState,WaterSampler)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<uint>,Received)
        SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>,Illumination)
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5);
    }
};
IMPLEMENT_GLOBAL_SHADER(FWaterResolveCS,"/Plugin/OpenWater/OpenWaterLight.usf","ResolveCS",SF_Compute);
}

void FWaterOutput::ProjectLight(FRDGBuilder& Graph,FRDGTextureRef Water,FRDGTextureRef Detail,FRDGTextureRef Bubbles,float Pitch,float Clock) const
{
    RDG_EVENT_SCOPE_STAT(Graph,OpenWaterCaustics,"OpenWater.Caustics");
    auto* Dest=Graph.RegisterExternalTexture(CreateRenderTarget(Caustics->GetRenderTargetTexture(),TEXT("OpenWater.Caustics")));
    const FIntPoint Size=Dest->Desc.Extent;
    check(Size==Water->Desc.Extent*2);
    auto* Energy=Graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(sizeof(uint32),Size.X*Size.Y),TEXT("OpenWater.Sunlight"));
    auto* Map=GetGlobalShaderMap(GMaxRHIFeatureLevel);
    auto* Rays=Graph.AllocParameters<FWaterRefractCS::FParameters>();
    Rays->Water=Water;
    Rays->WaterSampler=TStaticSamplerState<SF_Bilinear,AM_Clamp,AM_Clamp,AM_Clamp>::GetRHI();
    Rays->Pitch=Pitch;
    Rays->Clock=Clock;
    Rays->WindHeight=WindHeight;
    Rays->Travel=SunTravel;
    Rays->MapSize=FUintVector2(Size.X,Size.Y);
    const uint32 Steps=SplatSteps(uint64(Size.X)*Size.Y);
    Rays->WeightSteps=Steps;
    Rays->Energy=Graph.CreateUAV(Energy);
    AddClearUAVPass(Graph,Rays->Energy,0u);
    FComputeShaderUtils::AddPass(Graph,RDG_EVENT_NAME("OpenWater.Refract"),TShaderMapRef<FWaterRefractCS>(Map),Rays,
        FComputeShaderUtils::GetGroupCount(Size*2,FIntPoint(8,8)));

    auto* Resolve=Graph.AllocParameters<FWaterResolveCS::FParameters>();
    Resolve->Water=Water;
    Resolve->Detail=Detail;
    Resolve->Air=Bubbles;
    Resolve->WaterSampler=Rays->WaterSampler;
    Resolve->Pitch=Pitch;
    Resolve->Travel=SunTravel;
    Resolve->MapSize=Rays->MapSize;
    Resolve->PowerScale=.25f/(Steps*Steps);
    Resolve->Received=Graph.CreateSRV(Energy);
    Resolve->Illumination=Graph.CreateUAV(Dest);
    FComputeShaderUtils::AddPass(Graph,RDG_EVENT_NAME("OpenWater.Resolve"),TShaderMapRef<FWaterResolveCS>(Map),Resolve,
        FComputeShaderUtils::GetGroupCount(Size,FIntPoint(8,8)));
    Graph.SetTextureAccessFinal(Dest,ERHIAccess::SRVMask);
}
