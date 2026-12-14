#include "OpenWaterBuoyancyComponent.h"
#include "OpenWaterBuoyancy.h"
#include "OpenWaterDomain.h"
#include "OpenWaterGPU.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "ProfilingDebugging/CsvProfiler.h"

CSV_DEFINE_CATEGORY(OpenWater,true);

UOpenWaterBuoyancyComponent::UOpenWaterBuoyancyComponent()
{
    PrimaryComponentTick.bCanEverTick=true;
    PrimaryComponentTick.bStartWithTickEnabled=false;
    PrimaryComponentTick.TickGroup=TG_PrePhysics;
}

void UOpenWaterBuoyancyComponent::BeginPlay()
{
    Super::BeginPlay();
    AddTickPrerequisiteActor(GetOwner());
    SetComponentTickEnabled(!Bodies.IsEmpty());
}

void UOpenWaterBuoyancyComponent::InvalidateSamples()
{
    Pending.Reset();
    Requested.Reset();
    Completed.Reset();
    Samples.Reset();
    RequestedRevision=SampleRevision=0;
    PendingFrames=FramesOld=0;
    for (auto& Entry:Bodies) Entry.State={};
}

bool UOpenWaterBuoyancyComponent::SetBuoyantBody(AActor* Body,const TArray<FOpenWaterSphere>& Spheres)
{
    if (!IsValid(Body) || Body==GetOwner() || Body->GetWorld()!=GetWorld() ||
        !Cast<UPrimitiveComponent>(Body->GetRootComponent()) || Spheres.IsEmpty() ||
        Spheres.Num()>AOpenWaterDomain::MaxProbeCount) return false;
    for (const auto& Sphere:Spheres)
        if (!(Sphere.RadiusMetres>=.01f && Sphere.RadiusMetres<=10) || Sphere.OffsetCm.ContainsNaN())
            return false;
    int32 Count=Spheres.Num();
    FOpenWaterFloatBody* Found=nullptr;
    for (auto& Entry:Bodies)
    {
        if (Entry.Actor==Body) Found=&Entry;
        else Count+=Entry.Spheres.Num();
    }
    if (Count>AOpenWaterDomain::MaxProbeCount) return false;
    auto& Target=Found ? *Found : Bodies.AddDefaulted_GetRef();
    Target.Actor=Body;
    Target.Spheres=Spheres;
    InvalidateSamples();
    SetComponentTickEnabled(true);
    return true;
}

bool UOpenWaterBuoyancyComponent::RemoveBuoyantBody(AActor* Body)
{
    if (!Body || !Bodies.RemoveAll([Body](const FOpenWaterFloatBody& Entry){return Entry.Actor==Body;}))
        return false;
    InvalidateSamples();
    SetComponentTickEnabled(!Bodies.IsEmpty());
    return true;
}

FOpenWaterFloatState UOpenWaterBuoyancyComponent::GetBuoyancyState(AActor* Body) const
{
    for (const auto& Entry:Bodies)
    {
        if (Entry.Actor==Body && IsValid(Body))
        {
            auto Result=Entry.State;
            Result.bRegistered=true;
            return Result;
        }
    }
    return {};
}

void UOpenWaterBuoyancyComponent::TickComponent(float DeltaTime,ELevelTick TickType,
    FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(DeltaTime,TickType,TickFunction);
    CSV_SCOPED_TIMING_STAT(OpenWater,Buoyancy);
    if (Bodies.RemoveAll([](const FOpenWaterFloatBody& Entry){return !IsValid(Entry.Actor);}))
        InvalidateSamples();
    if (Bodies.IsEmpty())
    {
        SetComponentTickEnabled(false);
        return;
    }
    auto* Domain=Cast<AOpenWaterDomain>(GetOwner());
    if (!Domain || Domain->GetGrid().cells.empty() || !(DeltaTime>0) ||
        !Domain->GetActorScale3D().Equals(FVector::OneVector) || Domain->GetActorUpVector().Z<.99999 ||
        !(DensityKgPerCubicMetre>=1 && DensityKgPerCubicMetre<=5000 && DragRate>=0 && DragRate<=100))
    {
        InvalidateSamples();
        return;
    }

    // Never wait or read back the whole field. Keep the last valid water
    // samples, but always evaluate forces at the CURRENT pose and velocity.
    const auto& Grid=Domain->GetGrid();
    const bool GPU=Domain->Resident.IsValid();
    if (FramesOld<=8) ++FramesOld;
    if (Pending && PendingFrames<=8) ++PendingFrames;
    if (Pending && Pending->Collect())
    {
        Samples=MoveTemp(Pending->Result);
        Swap(Completed,Requested);
        WaterSeconds=Pending->Seconds;
        SampleRevision=RequestedRevision;
        FramesOld=PendingFrames;
        Pending.Reset();
    }
    const bool Queue=GPU && !Pending;
    if (Queue) Requested.Reset();
    const double Now=GPU ? Domain->Resident->Scheduled : Grid.time;
    // A paused field may be unchanged for thousands of frames. Solver time
    // alone cannot identify it because a zero-duration edit can change cells.
    const bool Unchanged=GPU && !Domain->Resident->bDirty && SampleRevision==Domain->Resident->Revision;
    // Start aging only after motion resumes. This keeps the last exact
    // reading available until the first moving sample comes back.
    if (Unchanged) FramesOld=0;
    const bool Behind=GPU && Now-WaterSeconds>.25;
    const FVector2D Span(Grid.width*Grid.dx,Grid.height*Grid.dx);
    const FTransform& Water=Domain->GetActorTransform();
    const double Gravity=FMath::Max(0.,-.01*GetWorld()->GetGravityZ());
    int32 Slot=0;
    bool NeedsRead=false;
    for (auto& Entry:Bodies)
    {
        auto& State=Entry.State;
        State={};
        auto* Root=Cast<UPrimitiveComponent>(Entry.Actor->GetRootComponent());
        State.bSimulating=Root && Root->IsSimulatingPhysics();
        const double Share=State.bSimulating ? Root->GetMass()/Entry.Spheres.Num() : 0;
        for (const auto& Sphere:Entry.Spheres)
        {
            const int32 I=Slot++;
            const FVector Point=Entry.Actor->GetActorTransform().TransformPosition(Sphere.OffsetCm);
            const FVector Local=.01*Water.InverseTransformPosition(Point);
            const FVector2D UV(.5+Local.X/Span.X,.5+Local.Y/Span.Y);
            const bool Inside=UV.X>=0 && UV.X<=1 && UV.Y>=0 && UV.Y<=1;
            if (Queue) Requested.Add(Inside ? UV : FVector2D(-1,-1));
            if (!Inside || !State.bSimulating) continue;
            if (GPU)
            {
                const bool Valid=Samples.IsValidIndex(I) && Completed[I].X>=0;
                const bool Exact=Unchanged && Valid &&
                    Domain->ProbeCell(float(UV.X),float(UV.Y))==
                    Domain->ProbeCell(float(Completed[I].X),float(Completed[I].Y));
                NeedsRead|=!Exact;
                if (!Valid || Behind || (!Exact && (Unchanged || FramesOld>8 ||
                    ((Completed[I]-UV)*Span).Size()>FMath::Max(Sphere.RadiusMetres,2*Grid.dx)))) continue;
            }
            const FVector4 Sample=GPU ? Samples[I] : Domain->SampleWater(float(UV.X),float(UV.Y));
            if (Sample.ContainsNaN()) continue;
            ++State.Sampled;
            State.WaterSeconds=GPU ? WaterSeconds : Now;
            State.FramesOld=GPU ? FramesOld : 0;
            const auto Load=OpenWater::SphereLoad(Sphere.RadiusMetres,Local.Z-Sample.W,Sample.X,
                DensityKgPerCubicMetre,Gravity,DragRate,Share,DeltaTime);
            if (Load.volume<=0) continue;
            const FVector Flow=Water.TransformVectorNoScale(FVector(Sample.Y,Sample.Z,0));
            const FVector Velocity=.01*Root->GetPhysicsLinearVelocityAtPoint(Point);
            const FVector Force=FVector::UpVector*Load.lift+(Flow-Velocity)*Load.drag;
            Root->AddForceAtLocation(100*Force,Point);
            ++State.Wet;
            State.ImmersedLitres+=1000*Load.volume;
            State.ForceNewtons+=Force;
        }
    }
    if (Queue && NeedsRead)
    {
        // Preserve the offset of every support in this batch, including
        // those outside the grid. Their values are discarded above.
        TArray<FVector2D> Points=Requested;
        for (auto& P:Points) if (P.X<0) P=FVector2D::ZeroVector;
        Pending=Domain->QueueWaterProbes(Points);
        RequestedRevision=Domain->Resident->Revision;
        PendingFrames=0;
    }
}
