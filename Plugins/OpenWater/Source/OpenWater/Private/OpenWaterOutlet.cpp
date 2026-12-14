#include "OpenWaterOutlet.h"
#include "OpenWaterDomain.h"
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
DECLARE_GPU_STAT_NAMED(OpenWaterOutlet,TEXT("OpenWaterOutlet"));

class FWaterOutletCS : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FWaterOutletCS);
    SHADER_USE_PARAMETER_STRUCT(FWaterOutletCS,FGlobalShader);
    class FPublish : SHADER_PERMUTATION_BOOL("OUTLET_PUBLISH");
    using FPermutationDomain=TShaderPermutationDomain<FPublish>;
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER(FIntPoint,SourceSize)
        SHADER_PARAMETER(FIntPoint,TargetSize)
        SHADER_PARAMETER(FVector4f,Inlet)
        SHADER_PARAMETER(FVector4f,Outlet)
        SHADER_PARAMETER(float,Sill)
        SHADER_PARAMETER(float,AreaRatio)
        SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<WaterCell>,SourceCells)
        SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<WaterCell>,TargetCells)
        SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float4>,Reserve)
        SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>,SourceField)
        SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>,TargetField)
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5);
    }
    static void ModifyCompilationEnvironment(const FGlobalShaderPermutationParameters& P,FShaderCompilerEnvironment& Env)
    {
        FGlobalShader::ModifyCompilationEnvironment(P,Env);
        Env.SetDefine(TEXT("OUTLET_SPAN"),OpenWater::Drain::Mouth::Span);
    }
};

IMPLEMENT_GLOBAL_SHADER(FWaterOutletCS,"/Plugin/OpenWater/OpenWaterOutlet.usf","OutletCS",SF_Compute);

FVector4f PackMouth(const OpenWater::Drain::Mouth& M)
{
    return FVector4f(M.x,M.y,M.invRadius2,M.scale);
}

void Transfer(FRHICommandListImmediate& Cmd,FWaterResident& A,FWaterResident& B,FTextureRenderTargetResource* From,
    FTextureRenderTargetResource* To,const OpenWater::Drain::Batch& Batch,FIntPoint Upper,FIntPoint Lower)
{
    FRDGBuilder Graph(Cmd);
    {
        RDG_EVENT_SCOPE_STAT(Graph,OpenWaterOutlet,"OpenWater.Outlet");
        auto* P=Graph.AllocParameters<FWaterOutletCS::FParameters>();
        P->SourceSize=Upper;
        P->TargetSize=Lower;
        P->Inlet=PackMouth(Batch.from);
        P->Outlet=PackMouth(Batch.to);
        P->Sill=Batch.sill;
        P->AreaRatio=Batch.ratio;
        P->SourceCells=Graph.CreateUAV(Graph.RegisterExternalBuffer(A.State));
        P->TargetCells=Graph.CreateUAV(Graph.RegisterExternalBuffer(B.State));
        P->Reserve=Graph.CreateUAV(B.ReserveBuffer(Graph));
        FWaterOutletCS::FPermutationDomain Variant;
        Variant.Set<FWaterOutletCS::FPublish>(From!=nullptr);
        if (From)
        {
            auto* Source=Graph.RegisterExternalTexture(CreateRenderTarget(From->GetRenderTargetTexture(),TEXT("OpenWater.Upper")));
            auto* Target=Graph.RegisterExternalTexture(CreateRenderTarget(To->GetRenderTargetTexture(),TEXT("OpenWater.Lower")));
            P->SourceField=Graph.CreateUAV(Source);
            P->TargetField=Graph.CreateUAV(Target);
            Graph.SetTextureAccessFinal(Source,ERHIAccess::SRVMask);
            Graph.SetTextureAccessFinal(Target,ERHIAccess::SRVMask);
        }
        TShaderMapRef<FWaterOutletCS> CS(GetGlobalShaderMap(GMaxRHIFeatureLevel),Variant);
        FComputeShaderUtils::AddPass(Graph,RDG_EVENT_NAME("OpenWater.Outlet"),CS,P,FIntVector(1,1,1));
    }
    Graph.Execute();
}
}

bool AOpenWaterDomain::DrainWaterTo(AOpenWaterDomain* Receiver,FVector2D InletUV,FVector2D ExitUV,float Seconds,
    float SillMetres,float DiameterMetres,float DischargeCoefficient,int32 AdvanceSlices)
{
    if (!IsValid(Receiver) || Receiver==this || GetWorld()!=Receiver->GetWorld() ||
        Pending || Receiver->Pending || Resident.IsValid()!=Receiver->Resident.IsValid() ||
        AdvanceSlices<0 || AdvanceSlices>16 || !(Seconds>0 && Seconds<=1)) return false;
    const OpenWater::Outlet Opening{float(InletUV.X),float(InletUV.Y),float(ExitUV.X),float(ExitUV.Y),
                                   SillMetres,DiameterMetres,DischargeCoefficient};
    if (!Resident)
    {
        if (AdvanceSlices || !OpenWater::DrainInto(Grid,Receiver->Grid,Opening,Seconds)) return false;
        Refresh(false);
        Receiver->Refresh(false);
        return true;
    }
    if (AdvanceSlices && (!CanAdvanceResident() || !Receiver->CanAdvanceResident())) return false;
    const float Dt=Seconds/FMath::Max(1,AdvanceSlices);
    OpenWater::Drain::Batch Batch;
    if (!Batch.Prepare(Grid,Receiver->Grid,Opening,Dt,AdvanceSlices>0)) return false;

    // Publish pending bed edits before the inlet samples them. For a
    // transfer alone the outlet shader updates both paused fields in place.
    auto Prepare=[AdvanceSlices](AOpenWaterDomain& Domain)
    {
        if (Domain.Resident->bDirty) Domain.AdvanceResidentSlice(0,0);
        ++Domain.Resident->Revision;
        Domain.Latest.bSamplesStale=true;
        return AdvanceSlices ? nullptr : Domain.GetWaterOutput().Field;
    };
    auto* From=Prepare(*this);
    auto* To=Prepare(*Receiver);
    const FIntPoint Upper(Grid.width,Grid.height),Lower(Receiver->Grid.width,Receiver->Grid.height);
    for (int32 I=0;I<FMath::Max(1,AdvanceSlices);++I)
    {
        if (DischargeCoefficient>0)
        {
            ENQUEUE_RENDER_COMMAND(OpenWaterOutlet)(
                [A=Resident,B=Receiver->Resident,From,To,Batch,Upper,Lower](FRHICommandListImmediate& Cmd)
                {
                    Transfer(Cmd,*A,*B,From,To,Batch,Upper,Lower);
                });
        }
        if (AdvanceSlices)
        {
            const float Visible=I+1==AdvanceSlices ? Seconds : 0;
            AdvanceResidentSlice(Dt,Visible);
            Receiver->AdvanceResidentSlice(Dt,Visible);
        }
    }
    return true;
}
