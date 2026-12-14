#include "OpenWaterDomain.h"
#include "OpenWaterGPU.h"

struct FOpenWaterTraceBatch
{
    FTransform Pose;
    FVector2D InverseExtent;
    TArray<FOpenWaterSegment> Segments;
    TArray<OpenWater::SurfacePath> Paths;
    TSharedPtr<FWaterProbeJob,ESPMode::ThreadSafe> Job;
    TArray<FOpenWaterHit> Results;
    double Seconds=0;

    void Add(const FOpenWaterSegment& Segment,const OpenWater::SurfaceHit& Hit)
    {
        FOpenWaterHit& Out=Results.AddDefaulted_GetRef();
        if (Hit.fraction<0) return;
        Out.bHit=true;
        Out.Fraction=Hit.fraction;
        Out.PositionCm=FMath::Lerp(Segment.StartCm,Segment.EndCm,Hit.fraction);
        Out.PositionCm.Z=Pose.GetLocation().Z+Hit.height*100;
        Out.SurfaceUV=FVector2D(.5,.5)+FVector2D(Pose.InverseTransformPosition(Out.PositionCm))*InverseExtent;
        Out.Normal=Pose.TransformVectorNoScale(FVector(-Hit.slopeX,-Hit.slopeY,1).GetSafeNormal());
        Out.DepthMetres=Hit.depth;
        Out.VelocityMetresPerSecond=Pose.TransformVectorNoScale(FVector(Hit.vx,Hit.vy,0));
    }

    bool ReadGPU()
    {
        if (Job->Result.Num()!=2*Segments.Num() || !FMath::IsFinite(Job->Seconds)) return false;
        Seconds=Job->Seconds;
        for (int32 I=0;I<Segments.Num();++I)
        {
            const auto& P=Job->Result[I*2];
            const auto& Flow=Job->Result[I*2+1];
            if (P.ContainsNaN() || Flow.ContainsNaN() || P.X>1) return false;
            Add(Segments[I],{P.X<0 ? -1. : Paths[I].Fraction(P.X),P.Y,P.Z,P.W,Flow.X,Flow.Y,Flow.Z});
        }
        return true;
    }
};

int32 AOpenWaterDomain::RequestWaterTraces(const TArray<FOpenWaterSegment>& Segments)
{
    if (Traces || Segments.IsEmpty() || Segments.Num()>MaxProbeCount || Grid.cells.empty() ||
        !GetActorScale3D().Equals(FVector::OneVector) || !GetActorUpVector().Equals(FVector::UpVector)) return 0;

    auto Batch=MakeShared<FOpenWaterTraceBatch>();
    Batch->Pose=GetActorTransform();
    Batch->InverseExtent=FVector2D(.01/(Grid.width*double(Grid.dx)),.01/(Grid.height*double(Grid.dx)));
    Batch->Results.Reserve(Segments.Num());
    if (Resident) Batch->Paths.Reserve(Segments.Num());
    const auto Local=[&](FVector World)
    {
        const FVector P=Batch->Pose.InverseTransformPosition(World)*.01;
        return OpenWater::TracePoint{P.X,P.Y,P.Z};
    };
    for (const auto& Segment : Segments)
    {
        if (Segment.StartCm.ContainsNaN() || Segment.EndCm.ContainsNaN() || Segment.StartCm==Segment.EndCm) return 0;
        const auto Path=OpenWater::ClipSurfacePath(Grid,Local(Segment.StartCm),Local(Segment.EndCm));
        if (Resident) Batch->Paths.Add(Path);
        else Batch->Add(Segment,OpenWater::TraceSurface(Grid,Path));
    }
    if (Resident)
    {
        // Sample queued edits without handing the resident field back to the CPU.
        if (Resident->bDirty) Resident->Advance(Grid,0,0,GetWaterOutput());
        Batch->Segments=Segments;
        Batch->Job=MakeShared<FWaterProbeJob,ESPMode::ThreadSafe>();
        Batch->Job->DispatchTraces(Resident,Batch->Paths,FIntPoint(Grid.width,Grid.height),Grid.dx);
    }
    else Batch->Seconds=Grid.time;
    Traces=MoveTemp(Batch);
    TraceSerial=TraceSerial==MAX_int32 ? 1 : TraceSerial+1;
    return TraceSerial;
}

EOpenWaterProbeState AOpenWaterDomain::PollWaterTraces(int32 Ticket,TArray<FOpenWaterHit>& Hits,double& Seconds)
{
    Hits.Reset();
    Seconds=0;
    if (!Traces || Ticket!=TraceSerial) return EOpenWaterProbeState::Unavailable;
    if (Traces->Job && !Traces->Job->Collect()) return EOpenWaterProbeState::Pending;
    auto Batch=MoveTemp(Traces);
    if (Batch->Job && !Batch->ReadGPU()) return EOpenWaterProbeState::Unavailable;
    Hits=MoveTemp(Batch->Results);
    Seconds=Batch->Seconds;
    return EOpenWaterProbeState::Ready;
}

void AOpenWaterDomain::CancelWaterTraces()
{
    Traces.Reset();
}
