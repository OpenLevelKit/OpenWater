#include "CoreMinimal.h"

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "DataDrivenShaderPlatformInfo.h"
#include "GlobalShader.h"
#include "Misc/AutomationTest.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "RHIGPUReadback.h"
#include "ShaderParameterStruct.h"

namespace
{
class FWaterWindTestCS : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FWaterWindTestCS);
    SHADER_USE_PARAMETER_STRUCT(FWaterWindTestCS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER(float,Step)
        SHADER_PARAMETER(float,WindHeight)
        SHADER_PARAMETER(uint32,Count)
        SHADER_PARAMETER(uint32,TestBedLight)
        SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float4>,Samples)
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5);
    }
};
IMPLEMENT_GLOBAL_SHADER(FWaterWindTestCS,"/Plugin/OpenWater/OpenWaterWindTest.usf","SampleCS",SF_Compute);

enum class EWaterPattern { Wind, BedLight };
constexpr int32 PatternCount=1024,WindLevels=4;
constexpr float WindStep=1.f/512;

TArray<FVector4f> SampleWaterPattern(EWaterPattern Pattern)
{
    TArray<FVector4f> Data;
    ENQUEUE_RENDER_COMMAND(OpenWaterTestPattern)([&Data,Pattern](FRHICommandListImmediate& Cmd)
    {
        const bool bLight=Pattern==EWaterPattern::BedLight;
        const FIntVector Groups(PatternCount/64,bLight ? 1 : 5,bLight ? 1 : WindLevels);
        const int32 Size=PatternCount*Groups.Y*Groups.Z;
        FRHIGPUBufferReadback Readback(TEXT("OpenWater.Pattern"));
        FRDGBuilder Graph(Cmd);
        auto Desc=FRDGBufferDesc::CreateStructuredDesc(sizeof(FVector4f),Size);
        Desc.Usage|=EBufferUsageFlags::SourceCopy;
        auto* Samples=Graph.CreateBuffer(Desc,TEXT("OpenWater.PatternSamples"));
        auto* P=Graph.AllocParameters<FWaterWindTestCS::FParameters>();
        P->Step=WindStep;
        P->WindHeight=.093f;
        P->Count=PatternCount;
        P->TestBedLight=bLight;
        P->Samples=Graph.CreateUAV(Samples);
        TShaderMapRef<FWaterWindTestCS> Shader(GetGlobalShaderMap(GMaxRHIFeatureLevel));
        FComputeShaderUtils::AddPass(Graph,RDG_EVENT_NAME("OpenWater.TestPattern"),Shader,P,Groups);
        const uint32 Bytes=Size*sizeof(FVector4f);
        AddEnqueueCopyPass(Graph,&Readback,Samples,Bytes);
        Graph.Execute();
        Cmd.SubmitAndBlockUntilGPUIdle();
        Cmd.ImmediateFlush(EImmediateFlushType::FlushRHIThread);
        if (const void* Values=Readback.Lock(Bytes))
        {
            Data.Append(static_cast<const FVector4f*>(Values),Size);
            Readback.Unlock();
        }
    });
    FlushRenderingCommands();
    return Data;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterLightLoopTest,"OpenWater.GPU.PortableLight",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWaterLightLoopTest::RunTest(const FString&)
{
    const auto Data=SampleWaterPattern(EWaterPattern::BedLight);
    if (!TestEqual(TEXT("Bed light samples"),Data.Num(),PatternCount)) return false;
    float MaxError=0;
    double Motion=0;
    for (const FVector4f& V : Data)
    {
        if (V.ContainsNaN())
        {
            AddError(TEXT("Non-finite bed light"));
            return false;
        }
        MaxError=FMath::Max3(MaxError,FMath::Abs(V.X-V.Y),FMath::Abs(V.Z-V.W));
        Motion+=FMath::Abs(V.X-V.Z);
    }
    Motion/=PatternCount;
    AddInfo(FString::Printf(TEXT("Portable bed light loopError=%.7f motion=%.6f"),MaxError,Motion));
    TestTrue(TEXT("Portable bed light repeats after 32 seconds"),MaxError<.002f);
    TestTrue(TEXT("Light moves over one frame at 30 Hz"),Motion>.01 && Motion<.12);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterWindTest,"OpenWater.GPU.Wind",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWaterWindTest::RunTest(const FString&)
{
    constexpr int32 Count=PatternCount,Levels=WindLevels,Size=Count*5*Levels;
    constexpr float Step=WindStep;
    const auto Data=SampleWaterPattern(EWaterPattern::Wind);
    if (!TestEqual(TEXT("Wind samples"),Data.Num(),Size)) return false;

    float MaxHeight=0,MaxError=0;
    double Height2=0,Slope2=0;
    for (int32 I=0;I<Size;++I)
    {
        const FVector4f V=Data[I];
        if (V.ContainsNaN() || FMath::Abs(V.Z)>V.W+1.e-6f)
        {
            AddError(FString::Printf(TEXT("Unbounded wind sample %d (height %g, limit %g)"),I,V.Z,V.W));
            return false;
        }
        if (I>=Count*5*(Levels-1) && (V.X!=0 || V.Y!=0 || V.Z!=0))
        {
            AddError(FString::Printf(TEXT("Unresolved wave at two metre pitch, sample %d"),I));
            return false;
        }
        if ((I/Count)%5!=0) continue;

        const float Dx=(Data[I+2*Count].Z-Data[I+Count].Z)/(2*Step);
        const float Dy=(Data[I+4*Count].Z-Data[I+3*Count].Z)/(2*Step);
        MaxError=FMath::Max3(MaxError,FMath::Abs(Dx-V.X),FMath::Abs(Dy-V.Y));
        if (I<Count)
        {
            MaxHeight=FMath::Max(MaxHeight,FMath::Abs(V.Z));
            Height2+=V.Z*V.Z;
            Slope2+=V.X*V.X+V.Y*V.Y;
        }
    }
    const double Height=FMath::Sqrt(Height2/Count),Slope=FMath::Sqrt(Slope2/Count);
    AddInfo(FString::Printf(TEXT("Wind peak=%.6f heightRMS=%.6f slopeRMS=%.6f derivativeError=%.6f"),
        MaxHeight,Height,Slope,MaxError));
    TestTrue(TEXT("Wind has visible relief"),Height>.017 && Height<.045 && Slope>.06 && Slope<.18);
    TestTrue(TEXT("Analytic slopes match the height field"),MaxError<.003f);
    return true;
}
#endif
