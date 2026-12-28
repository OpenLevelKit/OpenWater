#include "OpenWaterGPU.h"
#include "GlobalShader.h"
#include "RenderGraphBuilder.h"
#include "RenderGraphUtils.h"
#include "ShaderParameterStruct.h"
#include "DataDrivenShaderPlatformInfo.h"
#include "RHI.h"
#include "RHIStaticStates.h"
#include "ProfilingDebugging/RealtimeGPUProfiler.h"
#include "TextureResource.h"
#include "RenderTargetPool.h"

namespace
{
DECLARE_GPU_STAT_NAMED(OpenWaterSolver,TEXT("OpenWaterSolver"));
DECLARE_GPU_STAT_NAMED(OpenWaterSurface,TEXT("OpenWaterSurface"));
DECLARE_GPU_STAT_NAMED(OpenWaterMeter,TEXT("OpenWaterMeter"));
DECLARE_GPU_STAT_NAMED(OpenWaterProbes,TEXT("OpenWaterProbes"));
DECLARE_GPU_STAT_NAMED(OpenWaterTraces,TEXT("OpenWaterTraces"));

struct FPacket
{
    OpenWater::Cell Cell;
    float Rate, Added, Elapsed, Removed;
};
static_assert(sizeof(FPacket)==32);

// Compile away source terms when the domain does not use them.
class FWaterReconstruct : SHADER_PERMUTATION_BOOL("OPENWATER_RECONSTRUCT");
class FWaterHasMotion : SHADER_PERMUTATION_BOOL("OPENWATER_MOTION");
class FWaterHasPour : SHADER_PERMUTATION_BOOL("OPENWATER_POUR");
class FWaterHasWake : SHADER_PERMUTATION_BOOL("OPENWATER_WAKE");
class FWaterHasOcean : SHADER_PERMUTATION_BOOL("OPENWATER_OCEAN");

class FWaterStepCS : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FWaterStepCS);
    SHADER_USE_PARAMETER_STRUCT(FWaterStepCS, FGlobalShader);
    using FPermutationDomain=TShaderPermutationDomain<FWaterHasPour,FWaterHasOcean,FWaterHasWake,FWaterHasMotion,FWaterReconstruct>;
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER(FVector4f,PourBounds)
        SHADER_PARAMETER(FVector4f,PourWindow)
        SHADER_PARAMETER(float,PourSignal)
        SHADER_PARAMETER(uint32,Count)
        SHADER_PARAMETER(uint32,Width)
        SHADER_PARAMETER(float,Pitch)
        SHADER_PARAMETER(float,Duration)
        SHADER_PARAMETER(float,TimedBreach)
        SHADER_PARAMETER(float,Drag)
        SHADER_PARAMETER(FVector4f,WaveDrive)
        SHADER_PARAMETER(float,WaveLag)
        SHADER_PARAMETER(FVector4f,Motion)
        SHADER_PARAMETER(float,MotionSignal)
        SHADER_PARAMETER(FVector4f,OceanStage)
        SHADER_PARAMETER(float,OceanSignal)
        SHADER_PARAMETER(FVector4f,WakeTrack)
        SHADER_PARAMETER(FVector4f,WakeShape)
        SHADER_PARAMETER(FVector4f,WakeWindow)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<WaterCell>,InputCells)
        SHADER_PARAMETER(uint32,StepIndex)
        SHADER_PARAMETER(uint32,StepCount)
        SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<uint>,MaxSignal)
        SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<WaterCell>,OutputCells)
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5);
    }
};

class FWaterTracedImpulse : SHADER_PERMUTATION_BOOL("OPENWATER_TRACED_IMPULSE");

class FWaterPrepareCS : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FWaterPrepareCS);
    SHADER_USE_PARAMETER_STRUCT(FWaterPrepareCS,FGlobalShader);
    using FPermutationDomain=TShaderPermutationDomain<FWaterTracedImpulse>;
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER(uint32,Count)
        SHADER_PARAMETER(uint32,ApplyEdits)
        SHADER_PARAMETER(uint32,StepCount)
        SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<uint>,MaxSignal)
        SHADER_PARAMETER(float,FrameSeconds)
        SHADER_PARAMETER(float,RainDepth)
        SHADER_PARAMETER(uint32,Width)
        SHADER_PARAMETER(float,Pitch)
        SHADER_PARAMETER(FVector4f,Impulse)
        SHADER_PARAMETER(FVector4f,TraceUV)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>,TraceResult)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float2>,Edits)
        SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<WaterCell>,OutputCells)
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5);
    }
};
IMPLEMENT_GLOBAL_SHADER(FWaterPrepareCS,"/Plugin/OpenWater/OpenWater.usf","PrepareCS",SF_Compute);

class FWaterSurfaceCS : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FWaterSurfaceCS);
    SHADER_USE_PARAMETER_STRUCT(FWaterSurfaceCS,FGlobalShader);
    using FPermutationDomain=TShaderPermutationDomain<FWaterHasPour,FWaterHasWake>;
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER(FVector4f,WakeTrack)
        SHADER_PARAMETER(FVector4f,WakeShape)
        SHADER_PARAMETER(FVector4f,WakeWindow)
        SHADER_PARAMETER(FVector4f,PourBounds)
        SHADER_PARAMETER(FVector4f,PourWindow)
        SHADER_PARAMETER(float,PourSignal)
        SHADER_PARAMETER(uint32,Count)
        SHADER_PARAMETER(uint32,Width)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<WaterCell>,InputCells)
        SHADER_PARAMETER(float,Pitch)
        SHADER_PARAMETER(float,FrameSeconds)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float4>,PreviousHistory)
        SHADER_PARAMETER_SAMPLER(SamplerState,HistorySampler)
        SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>,HistoryOutput)
        SHADER_PARAMETER_RDG_TEXTURE(Texture2D<float2>,PreviousAir)
        SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float2>,AirOutput)
        SHADER_PARAMETER_RDG_TEXTURE_UAV(RWTexture2D<float4>,Surface)
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5);
    }
};
IMPLEMENT_GLOBAL_SHADER(FWaterSurfaceCS,"/Plugin/OpenWater/OpenWater.usf","SurfaceCS",SF_Compute);

class FWaterTraceCS : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FWaterTraceCS);
    SHADER_USE_PARAMETER_STRUCT(FWaterTraceCS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER(uint32,ProbeCount)
        SHADER_PARAMETER(FIntPoint,GridSize)
        SHADER_PARAMETER(float,Pitch)
        SHADER_PARAMETER(float,MinDepth)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<WaterCell>,InputCells)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<float4>,Endpoints)
        SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float4>,ProbeValues)
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5);
    }
};
IMPLEMENT_GLOBAL_SHADER(FWaterTraceCS,"/Plugin/OpenWater/OpenWaterTrace.usf","TraceCS",SF_Compute);

class FWaterProbeCS : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FWaterProbeCS);
    SHADER_USE_PARAMETER_STRUCT(FWaterProbeCS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER(uint32,ProbeCount)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<WaterCell>,InputCells)
        SHADER_PARAMETER_RDG_BUFFER_SRV(StructuredBuffer<uint>,ProbeIndices)
        SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float4>,ProbeValues)
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5);
    }
};
IMPLEMENT_GLOBAL_SHADER(FWaterProbeCS,"/Plugin/OpenWater/OpenWater.usf","ProbeCS",SF_Compute);

class FWaterTotalsCS : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FWaterTotalsCS);
    SHADER_USE_PARAMETER_STRUCT(FWaterTotalsCS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER(uint32,Count)
        SHADER_PARAMETER(uint32,MeterGroups)
        SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<WaterCell>,OutputCells)
        SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float4>,Totals)
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5);
    }
};
IMPLEMENT_GLOBAL_SHADER(FWaterTotalsCS,"/Plugin/OpenWater/OpenWater.usf","TotalsCS",SF_Compute);

class FWaterCombineTotalsCS : public FGlobalShader
{
    DECLARE_GLOBAL_SHADER(FWaterCombineTotalsCS);
    SHADER_USE_PARAMETER_STRUCT(FWaterCombineTotalsCS,FGlobalShader);
    BEGIN_SHADER_PARAMETER_STRUCT(FParameters,)
        SHADER_PARAMETER(uint32,MeterGroups)
        SHADER_PARAMETER_RDG_BUFFER_UAV(RWStructuredBuffer<float4>,Totals)
    END_SHADER_PARAMETER_STRUCT()
    static bool ShouldCompilePermutation(const FGlobalShaderPermutationParameters& P)
    {
        return IsFeatureLevelSupported(P.Platform,ERHIFeatureLevel::SM5);
    }
};
IMPLEMENT_GLOBAL_SHADER(FWaterCombineTotalsCS,"/Plugin/OpenWater/OpenWater.usf","CombineTotalsCS",SF_Compute);

// Either ping-pong buffer can hold the last step. Both need copy source
// usage for snapshots, as do the smaller meter and probe readbacks.
template<typename T>
FRDGBufferRef CreateCopySource(FRDGBuilder& Graph,const TCHAR* Name,uint32 Count,const T* Data=nullptr)
{
    FRDGBufferDesc Desc=FRDGBufferDesc::CreateStructuredDesc(sizeof(T),Count);
    Desc.Usage|=EBufferUsageFlags::SourceCopy;
    auto* Buffer=Graph.CreateBuffer(Desc,Name);
    // Initial cells belong to the enclosing render command until Graph.Execute().
    if (Data) Graph.QueueBufferUpload(Buffer,Data,sizeof(T)*Count,ERDGInitialDataFlags::NoCopy);
    return Buffer;
}

void PackSegment(const OpenWater::SurfacePath& Path,FVector4f* Out)
{
    const float Mode=!Path.IntersectsGrid() ? 0.f : Path.first==Path.last ? 2.f : 1.f;
    Out[0]=FVector4f(float(Path.a.x),float(Path.a.y),float(Path.a.z),Mode);
    Out[1]=FVector4f(float(Path.b.x),float(Path.b.y),float(Path.b.z),0.f);
}

FRDGBufferRef TraceSegments(FRDGBuilder& Graph,FRDGBufferRef State,TConstArrayView<FVector4f> Endpoints,
    FIntPoint GridSize,float Pitch)
{
    RDG_EVENT_SCOPE_STAT(Graph,OpenWaterTraces,"OpenWater.Traces %d segments",Endpoints.Num()/2);
    auto* Values=CreateCopySource<FVector4f>(Graph,TEXT("OpenWater.TraceOutput"),Endpoints.Num()+1);
    auto* P=Graph.AllocParameters<FWaterTraceCS::FParameters>();
    P->ProbeCount=Endpoints.Num()/2;
    P->GridSize=GridSize;
    P->Pitch=Pitch;
    P->MinDepth=OpenWater::SurfaceDepth;
    P->InputCells=Graph.CreateSRV(State);
    P->Endpoints=Graph.CreateSRV(CreateStructuredBuffer(Graph,TEXT("OpenWater.Endpoints"),Endpoints));
    P->ProbeValues=Graph.CreateUAV(Values);
    FComputeShaderUtils::AddPass(Graph,RDG_EVENT_NAME("OpenWater.Traces"),
        TShaderMapRef<FWaterTraceCS>(GetGlobalShaderMap(GMaxRHIFeatureLevel)),P,FIntVector(1,1,1));
    return Values;
}

// Diagnostic clocks start at zero. Resident clocks end at zero and can
// carry negative debt. Wrap the reference time in double before upload.
FVector4f WaveParams(const OpenWater::Grid& Grid,double ReferenceTime)
{
    const auto& W=Grid.waves;
    return W.acceleration>0 ? FVector4f(W.acceleration,UE_TWO_PI/W.period,W.band,float(W.Phase(ReferenceTime)))
                            : FVector4f(0,0,0,0);
}

struct FWaterBatch
{
    float Duration;
    int32 Steps;
    FVector4f WaveDrive;
    float WaveLag;
    FVector4f Motion{0,0,0,0};
    float MotionSignal=0;
    FVector4f OceanStage{0,0,0,0};
    float OceanSignal=0;
    FVector4f WakeTrack{0,0,0,0},WakeShape{0,0,0,0},WakeWindow{0,0,0,0};
    float FrameSeconds=0, RainDepth=0;
    float BreakAt=1.f;
    FVector4f Impulse{0,0,0,0};
    OpenWater::SurfacePath Path;
    bool bWaiting=false;

    FWaterStepCS::FPermutationDomain StepPermutation;
    FWaterSurfaceCS::FPermutationDomain SurfacePermutation;
    FVector4f Bounds{0,0,0,0};
    FVector4f Window{0,0,0,0};
    float Signal=0;

    FWaterBatch(const OpenWater::Grid& Grid,double ReferenceTime,float InDuration,int32 InSteps,double Confirmed=0)
        : Duration(InDuration),Steps(InSteps),WaveDrive(WaveParams(Grid,ReferenceTime)),WaveLag(Grid.waves.delay)
    {
        StepPermutation.Set<FWaterReconstruct>(Grid.reconstructSurface);
        const auto& Accel=Grid.motion;
        StepPermutation.Set<FWaterHasMotion>(Accel.Active());
        if (Accel.Active())
        {
            Motion=FVector4f(Accel.ax,Accel.ay,Accel.yawRate,Accel.yawAcceleration);
            MotionSignal=Accel.Signal(Grid.width,Grid.height,Grid.dx);
        }
        const auto& Wake=Grid.wake;
        const double Completed=FMath::Max(Confirmed,Grid.time);
        const bool bWake=Wake.Pending(Completed);
        const bool bTrail=Wake.source.head>0 && Completed<Wake.End()+2.;
        StepPermutation.Set<FWaterHasWake>(bWake);
        SurfacePermutation.Set<FWaterHasWake>(bTrail);
        if (bTrail)
        {
            const auto& S=Wake.source;
            WakeTrack=FVector4f(Wake.x,Wake.y,Wake.tx,Wake.ty);
            WakeShape=FVector4f(4/(S.length*S.length),4/(S.beam*S.beam),S.head,Wake.ramp);
            WakeWindow=FVector4f(float(Wake.start-ReferenceTime),S.seconds,Wake.speed,Wake.signal);
        }
        const auto& Pour=Grid.pour;
        const auto& Sea=Grid.ocean;
        StepPermutation.Set<FWaterHasOcean>(Sea.open);
        if (Sea.open)
        {
            OceanStage=FVector4f(Sea.mean,Sea.amplitude,UE_TWO_PI/Sea.period,
                float(OpenWater::CyclePhase(ReferenceTime,Sea.period)));
            OceanSignal=Grid.OceanSignal();
        }
        StepPermutation.Set<FWaterHasPour>(Pour.source.flow>0);
        SurfacePermutation.Set<FWaterHasPour>(Pour.source.flow>0);
        if (Pour.source.flow>0)
        {
            Bounds=FVector4f(Pour.x0,Pour.y0,Pour.x1,Pour.y1);
            Window=FVector4f(float(Pour.FirstImpact()-ReferenceTime),float(Pour.LastImpact()-ReferenceTime),
                Pour.depthRate,Pour.source.speed);
            Signal=Pour.signal;
        }
    }

    template<typename T>
    void BindSources(T& Pass) const
    {
        Pass.WakeTrack=WakeTrack;
        Pass.WakeShape=WakeShape;
        Pass.WakeWindow=WakeWindow;
        Pass.PourBounds=Bounds;
        Pass.PourWindow=Window;
        Pass.PourSignal=Signal;
    }
};

FRDGBufferRef Simulate(FRDGBuilder& Graph,FRDGBufferRef Input,uint32 N,int32 Width,float Pitch,
    float Drag,const FWaterBatch& Batch,const TArray<FVector2f>& Updates={},FRDGBufferRef* BatchClock=nullptr)
{
    const FIntVector Groups((N+127)/128,1,1);
    auto* Map=GetGlobalShaderMap(GMaxRHIFeatureLevel);
    // A slot is only written by the preceding dispatch. RDG orders the UAV
    // accesses so no step can start until all groups have contributed.
    auto* Signals=Graph.CreateUAV(Graph.CreateBuffer(
        FRDGBufferDesc::CreateStructuredDesc(sizeof(uint32),Batch.Steps+1),TEXT("OpenWater.Speed")));
    if (BatchClock) *BatchClock=Signals->GetParent();
    if (Batch.Steps>0) AddClearUAVPass(Graph,Signals,0u);
    auto* P=Graph.AllocParameters<FWaterPrepareCS::FParameters>();
    P->Count=N;
    P->FrameSeconds=Batch.FrameSeconds;
    P->RainDepth=Batch.RainDepth;
    P->Width=Width;
    P->Pitch=Pitch;
    P->Impulse=Batch.Impulse;
    P->ApplyEdits=Updates.Num() ? (Batch.bWaiting ? 1 : 2) : 0;
    P->Edits=Graph.CreateSRV(CreateStructuredBuffer(Graph,TEXT("OpenWater.Edits"),Updates));
    P->OutputCells=Graph.CreateUAV(Input);
    P->StepCount=Batch.Steps;
    P->MaxSignal=Signals;
    const bool bTrace=Batch.Path.IntersectsGrid();
    if (bTrace)
    {
        // The trace reads the old state. The dependency on its result orders
        // this impulse before the solver without a round trip to the CPU.
        const int32 Height=N/Width;
        FVector4f Ends[2];
        PackSegment(Batch.Path,Ends);
        P->TraceResult=Graph.CreateSRV(TraceSegments(Graph,Input,Ends,FIntPoint(Width,Height),Pitch));
        P->TraceUV=FVector4f((Ends[0].X+.5f)/Width,(Ends[0].Y+.5f)/Height,
            (Ends[1].X+.5f)/Width,(Ends[1].Y+.5f)/Height);
    }
    FWaterPrepareCS::FPermutationDomain Prepare;
    Prepare.Set<FWaterTracedImpulse>(bTrace);
    FComputeShaderUtils::AddPass(Graph,RDG_EVENT_NAME("OpenWater.Prepare"),TShaderMapRef<FWaterPrepareCS>(Map,Prepare),P,Groups);
    if (!Batch.Steps) return Input;

    auto* Output=CreateCopySource<FPacket>(Graph,TEXT("OpenWater.B"),N);
    TShaderMapRef<FWaterStepCS> Integrate(Map,Batch.StepPermutation);
    for (int32 I=0;I<Batch.Steps;++I)
    {
        auto* S=Graph.AllocParameters<FWaterStepCS::FParameters>();
        S->Count=N;
        S->Width=Width;
        S->Pitch=Pitch;
        S->Drag=Drag;
        Batch.BindSources(*S);
        S->WaveDrive=Batch.WaveDrive;
        S->WaveLag=Batch.WaveLag;
        S->Motion=Batch.Motion;
        S->MotionSignal=Batch.MotionSignal;
        S->OceanStage=Batch.OceanStage;
        S->OceanSignal=Batch.OceanSignal;
        S->Duration=Batch.Duration;
        S->TimedBreach=Batch.BreakAt;
        S->InputCells=Graph.CreateSRV(Input);
        S->StepIndex=I;
        S->StepCount=Batch.Steps;
        S->MaxSignal=Signals;
        S->OutputCells=Graph.CreateUAV(Output);
        FComputeShaderUtils::AddPass(Graph,RDG_EVENT_NAME("OpenWater.Step"),Integrate,S,Groups);
        Swap(Input,Output);
    }
    return Input;
}

IMPLEMENT_GLOBAL_SHADER(FWaterStepCS,"/Plugin/OpenWater/OpenWater.usf","IntegrateCS",SF_Compute);
}

bool FWaterGPUJob::Supported()
{
    return FApp::CanEverRender() && !GUsingNullRHI && GMaxRHIFeatureLevel>=ERHIFeatureLevel::SM5;
}

TSharedPtr<FWaterGPUJob,ESPMode::ThreadSafe> FWaterGPUJob::Dispatch(const OpenWater::Grid& Grid,float Duration,int32 Steps)
{
    auto Job=MakeShared<FWaterGPUJob,ESPMode::ThreadSafe>();
    Job->Count=int32(Grid.cells.size());
    TArray<FPacket> Data;
    Data.Reserve(Job->Count);
    for (int32 I=0;I<Job->Count;++I) Data.Add(FPacket{Grid.cells[I],Grid.rates[I],0,0,0});

    ENQUEUE_RENDER_COMMAND(OpenWaterSimulate)(
        [Job,Data=MoveTemp(Data),Batch=FWaterBatch(Grid,Grid.time,Duration,Steps),
            Width=Grid.width,Pitch=Grid.dx,Drag=Grid.drag](FRHICommandListImmediate& RHICmdList)
        {
            FRDGBuilder Graph(RHICmdList);
            const uint32 N=Data.Num();
            const uint32 Bytes=N*sizeof(FPacket);
            auto* Input=CreateCopySource(Graph,TEXT("OpenWater.A"),N,Data.GetData());
            Input=Simulate(Graph,Input,N,Width,Pitch,Drag,Batch);
            AddEnqueueCopyPass(Graph,&Job->Readback,Input,Bytes);
            Graph.Execute();
        });
    return Job;
}

bool FWaterGPUJob::Collect(OpenWater::Grid& Grid)
{
    if (!Ready.Load())
    {
        if (!PollQueued.Exchange(true))
        {
            ENQUEUE_RENDER_COMMAND(OpenWaterCollect)(
                [Job=AsShared()](FRHICommandListImmediate&)
                {
                    if (!Job->Readback.IsReady())
                    {
                        Job->PollQueued.Store(false);
                        return;
                    }
                    const FPacket* Data=static_cast<const FPacket*>(Job->Readback.Lock(Job->Count*sizeof(FPacket)));
                    if (Data)
                    {
                        Job->Elapsed=Data[0].Elapsed;
                        Job->Result.SetNumUninitialized(Job->Count);
                        for (int32 I=0;I<Job->Count;++I)
                        {
                            Job->Result[I]=Data[I].Cell;
                            Job->AddedDepth+=Data[I].Added;
                            Job->RemovedDepth+=Data[I].Removed;
                        }
                        Job->Readback.Unlock();
                    }
                    Job->Ready.Store(true);
                });
        }
        return false;
    }
    check(Count==int32(Grid.cells.size()));
    if (Result.Num()==Count)
    {
        Grid.time+=Elapsed;
        Grid.added+=AddedDepth*Grid.dx*Grid.dx;
        Grid.removed+=RemovedDepth*Grid.dx*Grid.dx;
        FMemory::Memcpy(Grid.cells.data(),Result.GetData(),Count*sizeof(OpenWater::Cell));
        Grid.breakers.Advance(Grid.cells,Grid.width,Grid.height,Grid.dx,Elapsed);
    }
    return true;
}

FRDGBufferRef FWaterResident::ReserveBuffer(FRDGBuilder& Graph,float Depth)
{
    if (OutletReserve) return Graph.RegisterExternalBuffer(OutletReserve);
    auto* Buffer=CreateCopySource<FVector4f>(Graph,TEXT("OpenWater.OutletReserve"),1);
    const FVector4f Value(Depth,0,0,0);
    Graph.QueueBufferUpload(Buffer,&Value,sizeof(Value),ERDGInitialDataFlags::None);
    Graph.QueueBufferExtraction(Buffer,&OutletReserve);
    return Buffer;
}

bool FWaterResident::CollectMeter()
{
    if (!bReading) return true;
    if (!Meter.IsReady()) return false;
    const int32 Count=1+int32(bReadingBreakers)+int32(bReadingReserve);
    const void* Src=Meter.Lock(Count*sizeof(FVector4f));
    if (!ensure(Src)) return false;
    const FVector4f Sample=*static_cast<const FVector4f*>(Src);
    const FVector4f Air=bReadingBreakers ? static_cast<const FVector4f*>(Src)[1] : FVector4f(0,0,0,0);
    const float Held=bReadingReserve ? static_cast<const FVector4f*>(Src)[Count-1].X : 0;
    Meter.Unlock();
    bReading=false;
    IntegratedDepth+=FVector2d(Sample.Y,Sample.Z);
    Reports.Enqueue(FWaterMeterSample{MeterTime+Sample.W,double(Sample.X)+Air.Z+Held,IntegratedDepth.X,IntegratedDepth.Y,
        Air.Z,int32(Air.Y),Held});
    return true;
}

void FWaterResident::Advance(const OpenWater::Grid& Grid,float Seconds,int32 Steps,FWaterOutput Output,FVector4f Impulse,
    const OpenWater::SurfacePath& Path,float RainDepth)
{
    if (!bInitialized || bDirty || Steps>0 || Impulse.Z>0 || RainDepth>0) ++Revision;
    const uint32 N=uint32(Grid.cells.size());
    TArray<FPacket> Initial;
    TArray<FVector2f> Updates;
    if (!bInitialized)
    {
        Scheduled=Grid.time;
        AddedBase=Grid.added;
        RemovedBase=Grid.removed;
        Initial.Reserve(N);
        for (uint32 I=0;I<N;++I) Initial.Add(FPacket{Grid.cells[I],Grid.rates[I],0,0,0});
        bInitialized=true;
    }
    else if (bDirty)
    {
        Updates.Reserve(N);
        for (uint32 I=0;I<N;++I) Updates.Emplace(Grid.rates[I],Grid.cells[I].bed);
    }
    const uint32 SlotCount=uint32(Grid.breakers.slots.size());
    TArray<OpenWater::WaveParcel> Air;
    if (!SlotCount) bBreakersInitialized=false;
    if (SlotCount && !bBreakersInitialized)
    {
        Air.Append(Grid.breakers.slots.data(),SlotCount);
        Air.AddDefaulted(); // totals for the last exchange
        bBreakersInitialized=true;
    }
    bDirty=false;
    Scheduled+=Seconds;
    FWaterBatch Batch(Grid,Scheduled,0,Steps,Confirmed);
    Batch.FrameSeconds=Seconds;
    Batch.Impulse=Impulse;
    Batch.RainDepth=RainDepth;
    Batch.Path=Path;
    Batch.bWaiting=Grid.scene==OpenWater::Scene::Breach && !Grid.broken;
    Batch.BreakAt=Batch.bWaiting && Scheduled>=.5 ? float(.5-Scheduled) : 1.f;
    const bool bRead=Scheduled>=NextMeter || Batch.BreakAt<=0;
    if (bRead) NextMeter=Scheduled+0.25;
    ENQUEUE_RENDER_COMMAND(OpenWaterResident)(
        [Owner=AsShared(),Initial=MoveTemp(Initial),Updates=MoveTemp(Updates),Batch,Output,N,
            Air=MoveTemp(Air),SlotCount,Units=Grid.breakers.units,bEmit=Grid.breakers.emitting,
            Width=Grid.width,Pitch=Grid.dx,Drag=Grid.drag,Held=Grid.outletReserve,bRead,Time=Scheduled](FRHICommandListImmediate& Cmd)
        {
            Owner->CollectMeter();
            FRDGBuilder Graph(Cmd);
            auto* Input=Initial.Num() ? CreateCopySource(Graph,TEXT("OpenWater.Initial"),N,Initial.GetData())
                : Graph.RegisterExternalBuffer(Owner->State);
            auto* Reserve=Initial.Num() && Held>0 ? Owner->ReserveBuffer(Graph,Held) : nullptr;
            FRDGBufferRef Parcels=nullptr;
            if (!SlotCount) Owner->BreakState.SafeRelease();
            else
            {
                Parcels=Air.Num() ? CreateCopySource(Graph,TEXT("OpenWater.Parcels"),SlotCount+1,Air.GetData())
                    : Graph.RegisterExternalBuffer(Owner->BreakState);
            }
            const FIntVector Groups((N+127)/128,1,1);
            auto* Map=GetGlobalShaderMap(GMaxRHIFeatureLevel);
            FRDGBufferRef Clock=nullptr;
            {
                RDG_EVENT_SCOPE_STAT(Graph,OpenWaterSolver,"OpenWater.Solver %u cells x %d",N,Batch.Steps);
                Input=Simulate(Graph,Input,N,Width,Pitch,Drag,Batch,Updates,&Clock);
            }
            if (Parcels)
            {
                Output.AdvanceBreakers(Graph,Input,Parcels,Clock,FIntPoint(Width,N/Width),Units,bEmit,Pitch);
                Graph.QueueBufferExtraction(Parcels,&Owner->BreakState);
            }
            if (Output.Field && Output.History && Output.Air)
            {
                auto* Texture=Graph.RegisterExternalTexture(CreateRenderTarget(Output.Field->GetRenderTargetTexture(),TEXT("OpenWater.Surface")));
                auto* Detail=Graph.RegisterExternalTexture(CreateRenderTarget(Output.History->GetRenderTargetTexture(),TEXT("OpenWater.History")));
                auto* Bubbles=Graph.RegisterExternalTexture(CreateRenderTarget(Output.Air->GetRenderTargetTexture(),TEXT("OpenWater.Air")));
                {
                    RDG_EVENT_SCOPE_STAT(Graph,OpenWaterSurface,"OpenWater.Surface");
                    auto* Prior=Graph.CreateTexture(Detail->Desc,TEXT("OpenWater.PreviousHistory"));
                    AddCopyTexturePass(Graph,Detail,Prior);
                    auto* PriorAir=Graph.CreateTexture(Bubbles->Desc,TEXT("OpenWater.PreviousAir"));
                    AddCopyTexturePass(Graph,Bubbles,PriorAir);
                    auto* S=Graph.AllocParameters<FWaterSurfaceCS::FParameters>();
                    S->PreviousHistory=Prior;
                    S->HistorySampler=TStaticSamplerState<SF_Bilinear,AM_Clamp,AM_Clamp,AM_Clamp>::GetRHI();
                    S->HistoryOutput=Graph.CreateUAV(Detail);
                    S->PreviousAir=PriorAir;
                    S->AirOutput=Graph.CreateUAV(Bubbles);
                    S->Pitch=Pitch;
                    S->FrameSeconds=Output.SurfaceSeconds<0 ? Batch.FrameSeconds : Output.SurfaceSeconds;
                    Batch.BindSources(*S);
                    S->Count=N;
                    S->Width=Width;
                    S->InputCells=Graph.CreateSRV(Input);
                    S->Surface=Graph.CreateUAV(Texture);
                    FComputeShaderUtils::AddPass(Graph,RDG_EVENT_NAME("OpenWater.Surface"),TShaderMapRef<FWaterSurfaceCS>(Map,Batch.SurfacePermutation),S,Groups);
                }
                if (Output.Caustics) Output.ProjectLight(Graph,Texture,Detail,Bubbles,Pitch,float(Time));
                Graph.SetTextureAccessFinal(Texture,ERHIAccess::SRVMask);
                Graph.SetTextureAccessFinal(Detail,ERHIAccess::SRVMask);
                Graph.SetTextureAccessFinal(Bubbles,ERHIAccess::SRVMask);
            }
            if (bRead && !Owner->bReading)
            {
                RDG_EVENT_SCOPE_STAT(Graph,OpenWaterMeter,"OpenWater.Meter");
                // At most 128 partial sums so one final group can combine them.
                const uint32 MeterGroups=FMath::Min(128u,(N+511u)/512u);
                if (!Reserve && Owner->OutletReserve) Reserve=Owner->ReserveBuffer(Graph);
                const uint32 Records=1u+uint32(Parcels!=nullptr)+uint32(Reserve!=nullptr);
                auto* Summary=CreateCopySource<FVector4f>(Graph,TEXT("OpenWater.Totals"),FMath::Max(Records,MeterGroups));
                auto* T=Graph.AllocParameters<FWaterTotalsCS::FParameters>();
                T->Count=N;
                T->MeterGroups=MeterGroups;
                T->OutputCells=Graph.CreateUAV(Input);
                T->Totals=Graph.CreateUAV(Summary);
                FComputeShaderUtils::AddPass(Graph,RDG_EVENT_NAME("OpenWater.Totals"),TShaderMapRef<FWaterTotalsCS>(Map),T,FIntVector(MeterGroups,1,1));
                if (MeterGroups>1)
                {
                    auto* C=Graph.AllocParameters<FWaterCombineTotalsCS::FParameters>();
                    C->MeterGroups=MeterGroups;
                    C->Totals=T->Totals;
                    FComputeShaderUtils::AddPass(Graph,RDG_EVENT_NAME("OpenWater.Combine"),TShaderMapRef<FWaterCombineTotalsCS>(Map),C,FIntVector(1,1,1));
                }
                if (Parcels)
                    AddCopyBufferPass(Graph,Summary,sizeof(FVector4f),Parcels,SlotCount*sizeof(FVector4f),sizeof(FVector4f));
                if (Reserve)
                    AddCopyBufferPass(Graph,Summary,(Records-1)*sizeof(FVector4f),Reserve,0,sizeof(FVector4f));
                Owner->bReadingBreakers=Parcels!=nullptr;
                Owner->bReadingReserve=Reserve!=nullptr;
                AddEnqueueCopyPass(Graph,&Owner->Meter,Summary,Records*sizeof(FVector4f));
                Owner->bReading=true;
                Owner->MeterTime=Time;
            }
            Graph.QueueBufferExtraction(Input,&Owner->State);
            Graph.Execute();
        });
}

bool FWaterResident::Snapshot(OpenWater::Grid& Grid)
{
    if (!bInitialized) return false;
    if (bDirty) Advance(Grid,0,0);
    TArray<FPacket> Data;
    TArray<OpenWater::WaveParcel> Air;
    const int32 Slots=bBreakersInitialized ? int32(Grid.breakers.slots.size()) : 0;
    FVector2d Integrated{0,0};
    float Held=0;
    const int32 Count=int32(Grid.cells.size());
    ENQUEUE_RENDER_COMMAND(OpenWaterSnapshot)(
        [Owner=AsShared(),&Data,&Integrated,Count,&Air,Slots,&Held](FRHICommandListImmediate& Cmd)
        {
            FRHIGPUBufferReadback Transfer(TEXT("OpenWater.Handoff")),Flights(TEXT("OpenWater.FlightHandoff"));
            FRHIGPUBufferReadback Reserve(TEXT("OpenWater.OutletHandoff"));
            const uint32 FlightBytes=Slots*sizeof(OpenWater::WaveParcel);
            const uint32 Bytes=Count*sizeof(FPacket);
            FRDGBuilder Graph(Cmd);
            AddEnqueueCopyPass(Graph,&Transfer,Graph.RegisterExternalBuffer(Owner->State),Bytes);
            if (Slots) AddEnqueueCopyPass(Graph,&Flights,Graph.RegisterExternalBuffer(Owner->BreakState),FlightBytes);
            if (Owner->OutletReserve)
                AddEnqueueCopyPass(Graph,&Reserve,Owner->ReserveBuffer(Graph),sizeof(FVector4f));
            Graph.Execute();
            Cmd.SubmitAndBlockUntilGPUIdle();
            Cmd.ImmediateFlush(EImmediateFlushType::FlushRHIThread);
            // The field only carries increments since the most recent meter pass.
            // An in-flight interval must land before handing the field to the CPU.
            if (!Owner->CollectMeter()) return;
            Integrated=Owner->IntegratedDepth;
            if (Owner->OutletReserve)
            {
                const void* Value=Reserve.Lock(sizeof(FVector4f));
                if (!Value) return;
                Held=static_cast<const FVector4f*>(Value)->X;
                Reserve.Unlock();
            }
            if (Slots)
            {
                const void* Src=Flights.Lock(FlightBytes);
                if (!Src) return;
                Air.Append(static_cast<const OpenWater::WaveParcel*>(Src),Slots);
                Flights.Unlock();
            }
            if (const void* Src=Transfer.Lock(Bytes))
            {
                Data.Append(static_cast<const FPacket*>(Src),Count);
                Transfer.Unlock();
            }
        });
    FlushRenderingCommands();
    if (Data.Num()!=Count || Air.Num()!=Slots) return false;
    if (Slots) FMemory::Memcpy(Grid.breakers.slots.data(),Air.GetData(),Slots*sizeof(OpenWater::WaveParcel));
    Grid.time=Scheduled+Data[0].Elapsed;
    Grid.outletReserve=Held;
    if (Grid.scene==OpenWater::Scene::Breach && Grid.time>=.5-1.e-7) Grid.broken=true;
    Grid.added=AddedBase+Integrated.X*Grid.dx*Grid.dx;
    Grid.removed=RemovedBase+Integrated.Y*Grid.dx*Grid.dx;
    for (int32 I=0;I<Count;++I)
    {
        Grid.cells[I]=Data[I].Cell;
        Grid.added+=double(Data[I].Added)*Grid.dx*Grid.dx;
        Grid.removed+=double(Data[I].Removed)*Grid.dx*Grid.dx;
    }
    return true;
}

void FWaterProbeJob::Dispatch(TSharedPtr<FWaterResident,ESPMode::ThreadSafe> Owner,TArray<uint32> Indices)
{
    Count=Indices.Num();
    Seconds=Owner->Scheduled;
    Readback.Emplace(TEXT("OpenWater.Probes"));
    ENQUEUE_RENDER_COMMAND(OpenWaterProbes)(
        [Job=AsShared(),Owner,Indices=MoveTemp(Indices)](FRHICommandListImmediate& Cmd)
        {
            FRDGBuilder Graph(Cmd);
            {
                RDG_EVENT_SCOPE_STAT(Graph,OpenWaterProbes,"OpenWater.Probes %d points",Job->Count);
                auto* Values=CreateCopySource<FVector4f>(Graph,TEXT("OpenWater.ProbeOutput"),Job->Count+1);
                auto* P=Graph.AllocParameters<FWaterProbeCS::FParameters>();
                P->ProbeCount=Job->Count;
                P->InputCells=Graph.CreateSRV(Graph.RegisterExternalBuffer(Owner->State));
                P->ProbeIndices=Graph.CreateSRV(CreateStructuredBuffer(Graph,TEXT("OpenWater.ProbeIndices"),Indices));
                P->ProbeValues=Graph.CreateUAV(Values);
                FComputeShaderUtils::AddPass(Graph,RDG_EVENT_NAME("OpenWater.Probes"),TShaderMapRef<FWaterProbeCS>(GetGlobalShaderMap(GMaxRHIFeatureLevel)),P,FIntVector(1,1,1));
                AddEnqueueCopyPass(Graph,&Job->Readback.GetValue(),Values,(Job->Count+1)*sizeof(FVector4f));
            }
            Graph.Execute();
        });
}

void FWaterProbeJob::DispatchTraces(TSharedPtr<FWaterResident,ESPMode::ThreadSafe> Owner,
    TConstArrayView<OpenWater::SurfacePath> Paths,FIntPoint GridSize,float Pitch)
{
    check(Paths.Num()>0 && Paths.Num()<=64);
    TArray<FVector4f> Endpoints;
    Endpoints.SetNumUninitialized(2*Paths.Num());
    for (int32 I=0;I<Paths.Num();++I) PackSegment(Paths[I],Endpoints.GetData()+2*I);
    Count=Endpoints.Num();
    Seconds=Owner->Scheduled;
    Readback.Emplace(TEXT("OpenWater.Probes"));
    ENQUEUE_RENDER_COMMAND(OpenWaterTraces)(
        [Job=AsShared(),Owner,Endpoints=MoveTemp(Endpoints),GridSize,Pitch](FRHICommandListImmediate& Cmd)
        {
            FRDGBuilder Graph(Cmd);
            auto* Values=TraceSegments(Graph,Graph.RegisterExternalBuffer(Owner->State),Endpoints,GridSize,Pitch);
            AddEnqueueCopyPass(Graph,&Job->Readback.GetValue(),Values,(Job->Count+1)*sizeof(FVector4f));
            Graph.Execute();
        });
}

bool FWaterProbeJob::Collect()
{
    if (Ready.Load()) return true;
    if (!PollQueued.Exchange(true))
    {
        ENQUEUE_RENDER_COMMAND(OpenWaterCollectProbes)(
            [Job=AsShared()](FRHICommandListImmediate&)
            {
                if (!Job->Readback->IsReady())
                {
                    Job->PollQueued.Store(false);
                    return;
                }
                const uint32 Bytes=(Job->Count+1)*sizeof(FVector4f);
                if (const auto* Data=static_cast<const FVector4f*>(Job->Readback->Lock(Bytes)))
                {
                    Job->Seconds+=Data[0].X;
                    Job->Result.Reserve(Job->Count);
                    for (int32 I=1;I<=Job->Count;++I) Job->Result.Emplace(Data[I]);
                    Job->Readback->Unlock();
                }
                Job->Ready.Store(true);
            });
    }
    return false;
}
