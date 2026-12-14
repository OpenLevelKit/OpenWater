#include "OpenWaterDomain.h"
#include "OpenWaterGPU.h"

namespace
{
bool CanTrace(const FTransform& Pose)
{
    return Pose.GetScale3D().Equals(FVector::OneVector) && Pose.GetRotation().GetUpVector().Equals(FVector::UpVector);
}

bool PreparePath(const OpenWater::Grid& Grid,const FTransform& Pose,const FOpenWaterSegment& Segment,
    OpenWater::SurfacePath& Path)
{
    if (Segment.StartCm.ContainsNaN() || Segment.EndCm.ContainsNaN() || Segment.StartCm==Segment.EndCm) return false;
    const auto Local=[&](FVector World)
    {
        const FVector P=Pose.InverseTransformPosition(World)*.01;
        return OpenWater::TracePoint{P.X,P.Y,P.Z};
    };
    Path=OpenWater::ClipSurfacePath(Grid,Local(Segment.StartCm),Local(Segment.EndCm));
    return true;
}

FVector2D NormalizedXY(const OpenWater::Grid& Grid,const FTransform& Pose,FVector World)
{
    const FVector P=Pose.InverseTransformPosition(World)*.01;
    return FVector2D(.5+P.X/(Grid.width*double(Grid.dx)),.5+P.Y/(Grid.height*double(Grid.dx)));
}
}

struct FOpenWaterTraceBatch
{
    FTransform Pose;
    TArray<FOpenWaterSegment> Segments;
    TArray<OpenWater::SurfacePath> Paths;
    TSharedPtr<FWaterProbeJob,ESPMode::ThreadSafe> Job;
    TArray<FOpenWaterHit> Results;
    double Seconds=0;

    void Add(const OpenWater::Grid& Grid,const FOpenWaterSegment& Segment,const OpenWater::SurfaceHit& Hit)
    {
        FOpenWaterHit& Out=Results.AddDefaulted_GetRef();
        if (Hit.fraction<0) return;
        Out.bHit=true;
        Out.Fraction=Hit.fraction;
        Out.PositionCm=FMath::Lerp(Segment.StartCm,Segment.EndCm,Hit.fraction);
        Out.PositionCm.Z=Pose.GetLocation().Z+Hit.height*100;
        Out.SurfaceUV=NormalizedXY(Grid,Pose,Out.PositionCm);
        Out.Normal=Pose.TransformVectorNoScale(FVector(-Hit.slopeX,-Hit.slopeY,1).GetSafeNormal());
        Out.DepthMetres=Hit.depth;
        Out.VelocityMetresPerSecond=Pose.TransformVectorNoScale(FVector(Hit.vx,Hit.vy,0));
    }

    bool ReadGPU(const OpenWater::Grid& Grid)
    {
        if (Job->Result.Num()!=2*Segments.Num() || !FMath::IsFinite(Job->Seconds)) return false;
        Seconds=Job->Seconds;
        for (int32 I=0;I<Segments.Num();++I)
        {
            const auto& P=Job->Result[I*2];
            const auto& Flow=Job->Result[I*2+1];
            if (P.ContainsNaN() || Flow.ContainsNaN() || P.X>1) return false;
            Add(Grid,Segments[I],{P.X<0 ? -1. : Paths[I].Fraction(P.X),P.Y,P.Z,P.W,Flow.X,Flow.Y,Flow.Z});
        }
        return true;
    }
};

int32 AOpenWaterDomain::RequestWaterTraces(const TArray<FOpenWaterSegment>& Segments)
{
    if (Traces || Segments.IsEmpty() || Segments.Num()>MaxProbeCount || Grid.cells.empty() ||
        !CanTrace(GetActorTransform())) return 0;

    auto Batch=MakeShared<FOpenWaterTraceBatch>();
    Batch->Pose=GetActorTransform();
    Batch->Results.Reserve(Segments.Num());
    if (Resident) Batch->Paths.Reserve(Segments.Num());
    for (const auto& Segment : Segments)
    {
        OpenWater::SurfacePath Path;
        if (!PreparePath(Grid,Batch->Pose,Segment,Path)) return 0;
        if (Resident) Batch->Paths.Add(Path);
        else Batch->Add(Grid,Segment,OpenWater::TraceSurface(Grid,Path));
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
    if (Batch->Job && !Batch->ReadGPU(Grid)) return EOpenWaterProbeState::Unavailable;
    Hits=MoveTemp(Batch->Results);
    Seconds=Batch->Seconds;
    return EOpenWaterProbeState::Ready;
}

void AOpenWaterDomain::CancelWaterTraces()
{
    Traces.Reset();
}

bool AOpenWaterDomain::AddWaterImpulseAlongSegment(const FOpenWaterSegment& Segment,
    float RadiusMetres,float SpeedMetresPerSecond)
{
    const FTransform& Pose=GetActorTransform();
    OpenWater::SurfacePath Path;
    if (!CanTrace(Pose) || !Grid.CanImpulse(.5f,.5f,RadiusMetres,SpeedMetresPerSecond) ||
        !PreparePath(Grid,Pose,Segment,Path)) return false;
    if (!Path.IntersectsGrid()) return true;
    if (Resident)
    {
        if (Resident->bDirty) Resident->Advance(Grid,0,0,GetWaterOutput());
        Resident->Advance(Grid,0,0,GetWaterOutput(),FVector4f(0,0,RadiusMetres,SpeedMetresPerSecond),Path);
        Latest.bSamplesStale=true;
        return true;
    }
    const auto Hit=OpenWater::TraceSurface(Grid,Path);
    if (Hit.fraction<0) return true;
    const FVector2D UV=NormalizedXY(Grid,Pose,FMath::Lerp(Segment.StartCm,Segment.EndCm,Hit.fraction));
    return AddWaterImpulse(float(UV.X),float(UV.Y),RadiusMetres,SpeedMetresPerSecond);
}
