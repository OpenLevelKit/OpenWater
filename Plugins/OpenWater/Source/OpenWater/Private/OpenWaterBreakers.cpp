#include "OpenWaterBreakers.h"
#include "OpenWaterGPU.h"
#include "DataDrivenShaderPlatformInfo.h"
#include "GlobalShader.h"
#include "ProfilingDebugging/RealtimeGPUProfiler.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RenderTargetPool.h"
#include "ShaderParameterStruct.h"
#include "TextureResource.h"

namespace
{
DECLARE_GPU_STAT_NAMED(OpenWaterBreakers,TEXT("OpenWaterBreakers"));

class FWaterFlightCS : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FWaterFlightCS);
    SHADER_USE_PARAMETER_STRUCT(FWaterFlightCS,FGlobalShader);
    class FHasField : SHADER_PERMUTATION_BOOL("OPENWATER_BREAK_FIELD");
    using FPermutationDomain=TShaderPermutationDomain<FHasField>;
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER(FIntPoint,GridSize)
        SHADER_PARAMETER(int32,Units)
        SHADER_PARAMETER(uint32,Emit)
        SHADER_PARAMETER(float,Pitch)
        SHADER_PARAMETER(uint32,StepCount)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<uint>,BatchClock)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<WaterCell>,InputCells)
        SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float4>,Parcels)
        SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<int4>,Exchange)
        SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>,BreakField)
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5);
    }
};
IMPLEMENT_GLOBAL_SHADER(FWaterFlightCS,"/Plugin/OpenWater/OpenWaterBreakers.usf","FlightCS",SF_Compute);

class FWaterTransferCS : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FWaterTransferCS);
    SHADER_USE_PARAMETER_STRUCT(FWaterTransferCS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER(FIntPoint,GridSize)
        SHADER_PARAMETER(int32,Units)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<int4>,Transfers)
        SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float4>,Parcels)
        SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<WaterCell>,OutputCells)
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5);
    }
};
IMPLEMENT_GLOBAL_SHADER(FWaterTransferCS,"/Plugin/OpenWater/OpenWaterBreakers.usf","TransferCS",SF_Compute);
}

void FWaterOutput::AdvanceBreakers(FRDGBuilder& Graph,FRDGBufferRef Water,FRDGBufferRef Parcels,FRDGBufferRef Clock,
    FIntPoint Size,int32 Units,bool bEmit,float Pitch) const
{
    RDG_EVENT_SCOPE_STAT(Graph,OpenWaterBreakers,"OpenWater.Breakers");
    const int32 Count=Size.X*Size.Y;
    const FIntPoint Tiles=Size/2;
    auto* Delta=Graph.CreateBuffer(FRDGBufferDesc::CreateStructuredDesc(4*sizeof(int32),Count+1),TEXT("OpenWater.Exchange"));
    auto* Map=GetGlobalShaderMap(GMaxRHIFeatureLevel);
    auto* Flight=Graph.AllocParameters<FWaterFlightCS::FParameters>();
    Flight->GridSize=Size;
    Flight->Units=Units;
    Flight->Emit=bEmit;
    Flight->Pitch=Pitch;
    Flight->StepCount=Clock->Desc.NumElements-1;
    Flight->BatchClock=Graph.CreateSRV(Clock);
    Flight->InputCells=Graph.CreateSRV(Water);
    Flight->Parcels=Graph.CreateUAV(Parcels);
    Flight->Exchange=Graph.CreateUAV(Delta);
    AddClearUAVPass(Graph,Flight->Exchange,0u);
    if (BreakField)
    {
        auto* Target=Graph.RegisterExternalTexture(CreateRenderTarget(BreakField->GetRenderTargetTexture(),TEXT("OpenWater.BreakField")));
        Flight->BreakField=Graph.CreateUAV(Target);
        AddClearUAVPass(Graph,Flight->BreakField,FLinearColor::Transparent);
        Graph.SetTextureAccessFinal(Target,ERHIAccess::SRVMask);
    }
    FWaterFlightCS::FPermutationDomain Permutation;
    Permutation.Set<FWaterFlightCS::FHasField>(BreakField!=nullptr);
    FComputeShaderUtils::AddPass(Graph,RDG_EVENT_NAME("OpenWater.Flight"),TShaderMapRef<FWaterFlightCS>(Map,Permutation),
        Flight,FIntVector((Tiles.X*Tiles.Y+127)/128,1,1));

    auto* Transfer=Graph.AllocParameters<FWaterTransferCS::FParameters>();
    Transfer->GridSize=Size;
    Transfer->Units=Units;
    Transfer->Transfers=Graph.CreateSRV(Delta);
    Transfer->Parcels=Flight->Parcels;
    Transfer->OutputCells=Graph.CreateUAV(Water);
    FComputeShaderUtils::AddPass(Graph,RDG_EVENT_NAME("OpenWater.Transfer"),TShaderMapRef<FWaterTransferCS>(Map),
        Transfer,FIntVector((Count+127)/128,1,1));
}
