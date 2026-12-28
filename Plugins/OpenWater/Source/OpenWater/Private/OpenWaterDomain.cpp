#include "OpenWaterDomain.h"
#include "OpenWaterDischarge.h"
#include "OpenWaterOptics.h"
#include "OpenWaterBuoyancyComponent.h"
#include "OpenWaterGPU.h"
#include "PixelFormat.h"
#include "Engine/World.h"
#include "OpenWaterSurfaceComponent.h"
#include "OpenWaterMobileSurface.h"
#include "Misc/App.h"
#include "RenderUtils.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/TextureRenderTarget2D.h"
#include "UObject/ConstructorHelpers.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarPortableFoam(
    TEXT("OpenWater.PortableFoam"),1,
    TEXT("Draw foam on the portable surface. 0 shows the clear water beneath it. The simulation is unchanged."));

CSV_DECLARE_CATEGORY_EXTERN(OpenWater);

// A dedicated PIE world can share a rendering process with its clients.
static bool CanDrawWater(const UWorld* World)
{
    return World && FApp::CanEverRender() && !World->IsNetMode(NM_DedicatedServer);
}

AOpenWaterDomain::AOpenWaterDomain()
{
    PrimaryActorTick.bCanEverTick = true;
    Buoyancy = CreateDefaultSubobject<UOpenWaterBuoyancyComponent>(TEXT("Buoyancy"));
    Mesh = CreateDefaultSubobject<UOpenWaterSurfaceComponent>(TEXT("Surface"));
    SetRootComponent(Mesh);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetCastShadow(false);
    if (IsRunningCookCommandlet() || (!IsRunningCommandlet() && FApp::CanEverRender()))
    {
        static ConstructorHelpers::FObjectFinder<UMaterialInterface> Preview(
            TEXT("/OpenWater/Materials/M_OpenWaterPreview.M_OpenWaterPreview"));
        PreviewMaterial = Preview.Object;
        static ConstructorHelpers::FObjectFinder<UMaterialInterface> Water(
            TEXT("/OpenWater/Materials/M_OpenWater.M_OpenWater"));
        WaterMaterial = Water.Object;
        static ConstructorHelpers::FObjectFinder<UMaterialInterface> Sides(
            TEXT("/OpenWater/Materials/M_OpenWaterSides.M_OpenWaterSides"));
        SideMaterial=Sides.Object;
        static ConstructorHelpers::FObjectFinder<UMaterialInterface> Portable(
            TEXT("/OpenWater/Materials/M_OpenWaterPortable.M_OpenWaterPortable"));
        PortableMaterial=Portable.Object;
        static ConstructorHelpers::FObjectFinder<UMaterialInterface> Bend(
            TEXT("/OpenWater/Materials/M_OpenWaterBend.M_OpenWaterBend"));
        BendMaterial=Bend.Object;
        static ConstructorHelpers::FObjectFinder<UMaterialInterface> Underwater(
            TEXT("/OpenWater/Materials/M_OpenWaterUnderwater.M_OpenWaterUnderwater"));
        UnderwaterMaterial=Underwater.Object;
        static ConstructorHelpers::FObjectFinder<UMaterialInterface> PortableView(
            TEXT("/OpenWater/Materials/M_OpenWaterPortableView.M_OpenWaterPortableView"));
        PortableViewMaterial=PortableView.Object;
        static ConstructorHelpers::FObjectFinder<UMaterialInterface> Submerged(
            TEXT("/OpenWater/Materials/M_OpenWaterSubmerged.M_OpenWaterSubmerged"));
        SubmergedMaterial=Submerged.Object;
        static ConstructorHelpers::FObjectFinder<UMaterialInterface> Sheet(
            TEXT("/OpenWater/Materials/M_OpenWaterSheet.M_OpenWaterSheet"));
        static ConstructorHelpers::FObjectFinder<UMaterialInterface> Spray(
            TEXT("/OpenWater/Materials/M_OpenWaterSpray.M_OpenWaterSpray"));
        static ConstructorHelpers::FObjectFinder<UMaterialInterface> WakeSpray(
            TEXT("/OpenWater/Materials/M_OpenWaterWakeSpray.M_OpenWaterWakeSpray"));
        static ConstructorHelpers::FObjectFinder<UMaterialInterface> Breakers(
            TEXT("/OpenWater/Materials/M_OpenWaterBreakers.M_OpenWaterBreakers"));
        BreakerMaterial=Breakers.Object;
        WakeSprayMaterial=WakeSpray.Object;
        SheetMaterial=Sheet.Object;
        SprayMaterial=Spray.Object;
    }
}

void AOpenWaterDomain::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    ResetWater();
}

void AOpenWaterDomain::BeginPlay()
{
    Super::BeginPlay();
    ResetWater();
}

void AOpenWaterDomain::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    // Drop game-thread ownership while the renderer is still running.
    // In-flight render commands retain their jobs until submission finishes.
    Pending.Reset();
    ReleaseSurface();
    Super::EndPlay(EndPlayReason);
}

void AOpenWaterDomain::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (SubmergedDepth) RetireSubmergedMeshes();
    if (UnderwaterMID || SubmergedDepth) UpdateViewTransform();
    if (bResidentSurface && bUseGPU && CanUseGPU(true))
    {
        if (bRunning || !Resident || Resident->bDirty)
            AdvanceResident(bRunning ? FMath::Clamp(DeltaSeconds*TimeScale,0.f,0.1f) : 0.f);
        return;
    }
    if (!LeaveResident()) return;
    if (!bRunning) return;
    if (!bUseGPU || !CanUseGPU())
    {
        AdvanceWater(DeltaSeconds * TimeScale);
        return;
    }
    Backlog = FMath::Clamp(Backlog + DeltaSeconds * TimeScale,0.0,0.15);
    if (!CollectPendingBatch()) return;
    double Duration = Backlog;
    if (Grid.scene==OpenWater::Scene::Breach && !Grid.broken)
    {
        if (Grid.time >= 0.5-1.e-7) BreakSink();
        else Duration = FMath::Min(Duration,0.5-Grid.time);
    }
    if (Duration>1.e-8)
    {
        const int32 Steps = FMath::Clamp(FMath::CeilToInt(Duration/Grid.StableStep())+2,1,32);
        Pending = FWaterGPUJob::Dispatch(Grid,float(Duration),Steps);
    }
}

bool AOpenWaterDomain::CollectPendingBatch()
{
    if (!Pending) return true;
    const double Before = Grid.time;
    if (!Pending->Collect(Grid)) return false;
    const bool bComplete=Pending->Result.Num()==Pending->Count;
    Pending.Reset();
    if (!bComplete) return false;
    Backlog = FMath::Max(0.0,Backlog-(Grid.time-Before));
    RetireBreakers();
    Refresh(false);
    return true;
}

bool AOpenWaterDomain::SetWaterOptics(FLinearColor InAbsorption,FLinearColor InScattering)
{
    auto Valid=[](FLinearColor V)
    {
        return V.R>=0 && V.G>=0 && V.B>=0 && V.R<=100 && V.G<=100 && V.B<=100;
    };
    if (!Valid(InAbsorption) || !Valid(InScattering)) return false;
    Absorption=InAbsorption;
    Scattering=InScattering;
    bRefractedPath=false;
    ApplyOptics();
    return true;
}

void AOpenWaterDomain::ApplyOptics()
{
    UpdatePourTint();
    for (auto* Instance : {WaterMID.Get(),SideMID.Get(),UnderwaterMID.Get(),PortableMID.Get()})
        if (Instance) BindOptics(Instance);
    for (auto& Binding : SubmergedMeshes)
        if (Binding.Layer) BindOptics(Binding.Layer);
}

bool AOpenWaterDomain::SetWaterConstituents(const FOpenWaterConstituents& Water,float PathMetres)
{
    OpenWater::Optics Result;
    if (!OpenWater::ReduceOptics({Water.Cdom440,Water.CdomSlope,Water.Particle550,Water.ParticleExponent,
        Water.BackscatterRatio,Water.Sediment440},Result,PathMetres)) return false;
    // The water volume in Unreal integrates over centimetres.
    const auto PerCm=[](const std::array<double,3>& V)
    {
        return FLinearColor(float(V[0]*.01),float(V[1]*.01),float(V[2]*.01));
    };
    if (!SetWaterOptics(PerCm(Result.absorption),PerCm(Result.scattering))) return false;
    bRefractedPath=true;
    ApplyOptics();
    return true;
}

void AOpenWaterDomain::BindOptics(UMaterialInstanceDynamic* Instance) const
{
    Instance->SetVectorParameterValue(TEXT("AbsorptionCoefficients"),Absorption);
    Instance->SetVectorParameterValue(TEXT("ScatteringCoefficients"),Scattering);
    if (Instance==WaterMID || Instance==PortableMID)
        Instance->SetScalarParameterValue(TEXT("RefractedPath"),bRefractedPath ? 1.f : 0.f);
    if (Instance!=PortableMID && Instance!=UnderwaterMID && Instance!=SideMID)
        Instance->SetScalarParameterValue(TEXT("TankEdges"),bWaterSides ? 1.f : 0.f);
}

bool AOpenWaterDomain::SetWindWaves(float MaxHeightMetres)
{
    if (!(MaxHeightMetres>=0 && MaxHeightMetres<=.12f)) return false;
    WindHeightMetres=MaxHeightMetres;
    for (auto& Binding : SubmergedMeshes)
        if (Binding.Layer) Binding.Layer->SetScalarParameterValue(TEXT("WindHeightMetres"),WindHeightMetres);
    for (auto* Instance : {WaterMID.Get(),SideMID.Get(),UnderwaterMID.Get(),PortableMID.Get(),BendMID.Get()})
        if (Instance) Instance->SetScalarParameterValue(TEXT("WindHeightMetres"),WindHeightMetres);
    return true;
}

bool AOpenWaterDomain::SetRainRipples(float MillimetresPerHour)
{
    if (!(MillimetresPerHour>=0 && MillimetresPerHour<=500)) return false;
    RainMmPerHour=MillimetresPerHour;
    for (auto* Instance : {WaterMID.Get(),PortableMID.Get(),BendMID.Get()})
        if (Instance) Instance->SetScalarParameterValue(TEXT("RainMmPerHour"),RainMmPerHour);
    return true;
}

bool AOpenWaterDomain::SupportsResidentSurface()
{
    if (!FWaterGPUJob::Supported()) return false;
    using Cap=EPixelFormatCapabilities;
    const auto Required=Cap::Texture2D | Cap::RenderTarget | Cap::TextureSample | Cap::TextureFilterable |
        Cap::TextureLoad | Cap::UAV | Cap::TypedUAVStore;
    for (const EPixelFormat Format : {PF_A32B32G32R32F,PF_FloatRGBA,PF_G16R16F})
    {
        const auto& Info=GPixelFormats[Format];
        if (!Info.Supported || !EnumHasAllFlags(Info.Capabilities,Required)) return false;
    }
    return true;
}

bool AOpenWaterDomain::CanUseGPU(bool bRequireResidentSurface) const
{
    // A mobile preview world can use a lower feature level than the editor's RHI.
    const UWorld* World=GetWorld();
    if (!CanDrawWater(World) || World->GetFeatureLevel()<ERHIFeatureLevel::SM5) return false;
    return bRequireResidentSurface ? WaterMaterial && SupportsResidentSurface() : FWaterGPUJob::Supported();
}

bool AOpenWaterDomain::SetPortableSurface(bool Enabled)
{
    if (Enabled)
    {
        if (!CanDrawWater(GetWorld()) || !PortableMaterial || SurfaceMaterial || !LeaveResident(false)) return false;
        bUseGPU=false;
        bResidentSurface=false;
        Pending.Reset();
        Backlog=0;
    }
    bPortableSurface=Enabled;
    if (!Resident && !Grid.cells.empty()) Refresh(true);
    return true;
}

bool AOpenWaterDomain::SetResidentSurface(bool Enabled)
{
    if (!Enabled)
    {
        if (!LeaveResident()) return false;
        bResidentSurface=false;
        if (PortableMID && !bPortableSurface) Refresh(true);
        return true;
    }
    if (!CanUseGPU(true) || Grid.cells.empty()) return false;
    bUseGPU=true;
    bResidentSurface=true;
    return AdvanceResident(0);
}

int32 AOpenWaterDomain::ProbeCell(float U,float V) const
{
    const int32 X=FMath::Min(Grid.width-1,int32(U*Grid.width));
    const int32 Y=FMath::Min(Grid.height-1,int32(V*Grid.height));
    return Y*Grid.width+X;
}

TSharedPtr<FWaterProbeJob,ESPMode::ThreadSafe> AOpenWaterDomain::QueueWaterProbes(const TArray<FVector2D>& Points)
{
    if (Grid.cells.empty() || Pending || Points.IsEmpty() || Points.Num()>MaxProbeCount) return {};
    for (const FVector2D& Point : Points)
        if (!(Point.X>=0 && Point.X<=1 && Point.Y>=0 && Point.Y<=1)) return {};

    auto Job=MakeShared<FWaterProbeJob,ESPMode::ThreadSafe>();
    if (!Resident)
    {
        // Snapshot now, even if the caller polls after another CPU step.
        Job->Seconds=Grid.time;
        Job->Result.Reserve(Points.Num());
        for (const FVector2D& Point : Points)
            Job->Result.Add(SampleWater(float(Point.X),float(Point.Y)));
        Job->Ready.Store(true);
        return Job;
    }
    TArray<uint32> ProbeIndices;
    ProbeIndices.Reserve(Points.Num());
    for (const FVector2D& Point : Points)
        ProbeIndices.Add(ProbeCell(float(Point.X),float(Point.Y)));
    if (Resident->bDirty) Resident->Advance(Grid,0,0,GetWaterOutput());
    Job->Dispatch(Resident,MoveTemp(ProbeIndices));
    return Job;
}

int32 AOpenWaterDomain::RequestWaterProbes(const TArray<FVector2D>& Points)
{
    if (Probe) return 0;
    Probe=QueueWaterProbes(Points);
    if (!Probe) return 0;
    ProbeSerial=ProbeSerial==MAX_int32 ? 1 : ProbeSerial+1;
    return ProbeSerial;
}

EOpenWaterProbeState AOpenWaterDomain::PollWaterProbes(int32 Ticket,TArray<FVector4>& Samples,double& Seconds)
{
    Samples.Reset();
    Seconds=0;
    if (!Probe || Ticket!=ProbeSerial) return EOpenWaterProbeState::Unavailable;
    if (!Probe->Collect()) return EOpenWaterProbeState::Pending;
    Seconds=Probe->Seconds;
    Samples=MoveTemp(Probe->Result);
    Probe.Reset();
    return Samples.IsEmpty() ? EOpenWaterProbeState::Unavailable : EOpenWaterProbeState::Ready;
}

void AOpenWaterDomain::CancelWaterProbes()
{
    Probe.Reset();
}

bool AOpenWaterDomain::SyncWaterSnapshot()
{
    if (!Resident) return true;
    const bool WasBroken=Grid.broken;
    if (Resident->bDirty) Resident->Advance(Grid,0,0,GetWaterOutput());
    if (!Resident->Snapshot(Grid)) return false;
    // A meter queued before a paused edit can have the exact same clock.
    // Its totals are older than the blocking copy we just completed.
    Resident->Reports.Empty();
    if (WasBroken!=Grid.broken) Refresh(true);
    Latest.Seconds=Grid.time;
    Latest.Litres=1000*Grid.Volume();
    Latest.OutletReserveLitres=1000.*Grid.outletReserve*Grid.dx*Grid.dx;
    Latest.FlyingParcels=Grid.breakers.Count();
    Latest.BreakerLitres=1000*Grid.breakers.AirDepth()*Grid.dx*Grid.dx;
    Latest.AddedLitres=1000*Grid.added;
    Latest.RemovedLitres=1000*Grid.removed;
    Latest.bSamplesStale=false;
    return true;
}

UTextureRenderTarget2D* AOpenWaterDomain::MakeWaterTarget(EPixelFormat Format,int32 Scale)
{
    return MakeWaterTarget(Format,FIntPoint(Grid.width*Scale,Grid.height*Scale));
}

UTextureRenderTarget2D* AOpenWaterDomain::MakeWaterTarget(EPixelFormat Format,FIntPoint Size)
{
    auto* Texture=NewObject<UTextureRenderTarget2D>(this);
    Texture->bCanCreateUAV=true;
    Texture->Filter=TF_Bilinear;
    Texture->AddressX=TA_Clamp;
    Texture->AddressY=TA_Clamp;
    Texture->ClearColor=FLinearColor::Transparent;
    Texture->InitCustomFormat(Size.X,Size.Y,Format,true);
    Texture->UpdateResourceImmediate(true);
    return Texture;
}

FWaterOutput AOpenWaterDomain::GetWaterOutput()
{
    FWaterOutput Out;
    Out.Field=WaterField->GameThread_GetRenderTargetResource();
    Out.History=SurfaceHistory->GameThread_GetRenderTargetResource();
    Out.Air=EntrainedAir->GameThread_GetRenderTargetResource();
    if (BreakField) Out.BreakField=BreakField->GameThread_GetRenderTargetResource();
    if (CausticField)
    {
        Out.Caustics=CausticField->GameThread_GetRenderTargetResource();
        Out.SunTravel=FVector3f(GetActorQuat().UnrotateVector(SunTravel));
        Out.WindHeight=WindHeightMetres;
        const FVector Forward=GetActorForwardVector();
        WaterMID->SetVectorParameterValue(TEXT("DomainX"),FLinearColor(Forward.X,Forward.Y,0));
    }
    return Out;
}

void AOpenWaterDomain::ReleaseSurface()
{
    ReleaseRaySurface();
    CancelWaterProbes();
    CancelWaterTraces();
    Buoyancy->InvalidateSamples();
    Resident.Reset();
    if (SideMID) ClearWaterSides();
    ReleaseSubmergedMeshes();
    ReleaseView();
    WaterMID=nullptr;
    WaterField=nullptr;
    SurfaceHistory=nullptr;
    EntrainedAir=nullptr;
    BreakerMID=nullptr;
    BreakField=nullptr;
    PortableBreakField=nullptr;
    CausticField=nullptr;
}

bool AOpenWaterDomain::LeaveResident(bool bRefresh)
{
    if (!Resident) return true;
    if (!SyncWaterSnapshot()) return false;
    ReleaseSurface();
    if (bRefresh) Refresh(true);
    return true;
}

bool AOpenWaterDomain::CanAdvanceResident() const
{
    return !Grid.cells.empty() && bUseGPU && bResidentSurface && CanUseGPU(true);
}

bool AOpenWaterDomain::AdvanceResident(float Seconds)
{
    if (!(Seconds>=0 && Seconds<=1) || !CanAdvanceResident()) return false;
    AdvanceResidentSlice(Seconds,Seconds);
    return true;
}

void AOpenWaterDomain::AdvanceResidentSlice(float Seconds,float SurfaceSeconds)
{
    if (!Resident)
    {
        if (UnderwaterMID) ReleaseView();
        CancelWaterTraces();
        CancelWaterProbes();
        Pending.Reset();
        Backlog=0;
        WaterField=MakeWaterTarget(PF_A32B32G32R32F);
        SurfaceHistory=MakeWaterTarget(PF_FloatRGBA);
        EntrainedAir=MakeWaterTarget(PF_G16R16F);
        WaterMID=UMaterialInstanceDynamic::Create(WaterMaterial,this);
        WaterMID->SetTextureParameterValue(TEXT("WaterField"),WaterField);
        WaterMID->SetTextureParameterValue(TEXT("SurfaceHistory"),SurfaceHistory);
        WaterMID->SetTextureParameterValue(TEXT("EntrainedAir"),EntrainedAir);
        WaterMID->SetScalarParameterValue(TEXT("CellMetres"),Grid.dx);
        ApplyOptics();
        SetWindWaves(WindHeightMetres);
        SetRainRipples(RainMmPerHour);
        SetWaterCaustics(SunTravel,CausticStrength);
        StopBreakingAt=Grid.time;
        Latest=GetWaterStats();
        Latest.bResident=true;
        Resident=MakeShared<FWaterResident,ESPMode::ThreadSafe>();
        Resident->Scheduled=Grid.time;
        if (bUnderwaterView) SetUnderwaterView(true);
        if (GetWorld()->IsGameWorld() && !SubmergedMeshes.IsEmpty())
        {
            for (auto& Binding : SubmergedMeshes) ApplySubmergedMesh(Binding);
            RetireSubmergedMeshes();
        }
        Refresh(true);
    }
    FWaterMeterSample Report;
    while (Resident->Reports.Dequeue(Report))
    {
        if (Report.Seconds<Latest.Seconds) continue;
        const double Area=double(Grid.dx)*Grid.dx;
        Latest.Seconds=Report.Seconds;
        Latest.Litres=1000*Area*Report.Depth;
        Latest.OutletReserveLitres=1000*Area*Report.ReserveDepth;
        Latest.BreakerLitres=1000*Area*Report.BreakDepth;
        Latest.FlyingParcels=Report.FlyingParcels;
        Latest.AddedLitres=1000*(Resident->AddedBase+Area*Report.AddedDepth);
        Latest.RemovedLitres=1000*(Resident->RemovedBase+Area*Report.RemovedDepth);
    }
    RetireBreakers();
    if (Grid.scene==OpenWater::Scene::Breach && !Grid.broken && Latest.Seconds>=.5-1.e-7)
    {
        Grid.BreakWall();
        Refresh(true);
    }
    float Signal=Grid.scene<=OpenWater::Scene::Breach ? 2.8f : 5.5f;
    Resident->Confirmed=Latest.Seconds;
    if (Grid.wake.Pending(Latest.Seconds)) Signal=FMath::Max(Signal,Grid.wake.signal);
    if (Grid.motion.Active()) Signal=FMath::Max(Signal,Grid.motion.Signal(Grid.width,Grid.height,Grid.dx));
    if (Grid.ocean.open) Signal=FMath::Max(Signal,Grid.OceanSignal());
    if (Grid.pour.Pending(Latest.Seconds)) Signal=FMath::Max(Signal,Grid.pour.signal);
    const int32 Steps=Seconds>0 ? FMath::Clamp(FMath::CeilToInt(Seconds*Signal/(0.42f*Grid.dx))+1,1,
        FMath::Clamp(MaxResidentSteps,1,64)) : 0;
    // Intermediate paired slices need only the persistent simulation
    // buffers. Publish foam history, lighting and draw data once at the end.
    const bool Publish=SurfaceSeconds>0 || Seconds==0;
    auto Output=Publish ? GetWaterOutput() : FWaterOutput{};
    Output.SurfaceSeconds=SurfaceSeconds;
    Resident->Advance(Grid,Seconds,Steps,Output);
    Latest.bSamplesStale|=Seconds>0;
    Latest.SubstepSlots=Steps;
    if (!Publish) return;
    WaterMID->SetScalarParameterValue(TEXT("WaterTime"),float(Resident->Scheduled));
    if (SideMID) SideMID->SetScalarParameterValue(TEXT("WaterTime"),float(Resident->Scheduled));
    if (UnderwaterMID) UnderwaterMID->SetScalarParameterValue(TEXT("WaterTime"),float(Resident->Scheduled));
    for (auto& Binding : SubmergedMeshes)
        if (Binding.Layer) Binding.Layer->SetScalarParameterValue(TEXT("WaterTime"),float(Resident->Scheduled));
    UpdatePourMesh(Resident->Scheduled);
    UpdateWakeSpray();
}

void AOpenWaterDomain::Configure(EOpenWaterPreset Scenario, int32 Width, int32 Rows)
{
    Preset = Scenario;
    Resolution = Width;
    ResolutionRows = Rows;
    ResetWater();
}

void AOpenWaterDomain::ResetWater()
{
    ReleaseSurface();
    Pending.Reset();
    Backlog = 0;
    Resolution=FMath::Clamp(Resolution,MinResolution,MaxResolution);
    if (ResolutionRows!=0) ResolutionRows=FMath::Clamp(ResolutionRows,MinRows,MaxResolution);
    Grid.Reset(static_cast<OpenWater::Scene>(Preset),Resolution,ResolutionRows);
    if (Preset==EOpenWaterPreset::Custom)
    {
        Grid.dx = FMath::Clamp(CellMetres,0.01f,10.f);
        const bool MatchingWidth=BedWidth ? BedWidth==Grid.width : Grid.height==OpenWater::Grid::DefaultHeight(Grid.width);
        if (MatchingWidth && BedMetres.Num()==int32(Grid.cells.size()))
        {
            for (int32 I=0;I<BedMetres.Num();++I)
            {
                Grid.cells[I].bed=BedMetres[I];
                Grid.cells[I].h=FMath::Max(0.f,WaterLevelMetres-BedMetres[I]);
            }
            Grid.initial=Grid.Volume();
        }
    }
    Grid.reconstructSurface=bReconstructSurface;
    Grid.breakers.Enable(Grid.width,Grid.height,Grid.dx,bBreakingWaves);
    Refresh(true);
}

bool AOpenWaterDomain::LoadTerrain(int32 Width,float Spacing,float Level,const TArray<float>& Elevations,int32 Rows)
{
    if (!IsValidResolution(Width,Rows) || Elevations.Num()!=Width*(Rows ? Rows : OpenWater::Grid::DefaultHeight(Width)) ||
        !(Spacing>=0.01f && Spacing<=10.f && FMath::Abs(Level)<=10000.f)) return false;
    for (float Z : Elevations)
        if (!(FMath::Abs(Z)<=10000.f)) return false;
    BedMetres=Elevations;
    BedWidth=Width;
    CellMetres=Spacing;
    WaterLevelMetres=Level;
    Configure(EOpenWaterPreset::Custom,Width,Rows);
    return true;
}

bool AOpenWaterDomain::SetContainerMotion(FVector2D LocalAcceleration,float YawRateRadians,float YawAccelerationRadians)
{
    if (LocalAcceleration.ContainsNaN()) return false;
    return Grid.SetContainerMotion({float(LocalAcceleration.X),float(LocalAcceleration.Y),YawRateRadians,YawAccelerationRadians});
}

bool AOpenWaterDomain::SetWaterPose(FVector WorldCm,double YawDegrees,bool Continuous)
{
    if (WorldCm.ContainsNaN() || !FMath::IsFinite(YawDegrees) ||
        !GetActorScale3D().Equals(FVector::OneVector)) return false;
    const FQuat Previous=GetActorQuat();
    const FRotator Pose(0,FRotator::NormalizeAxis(YawDegrees),0);
    // A teleport explicitly discards previous transforms for the renderer.
    // A tracking camera then leaves trails even on a steady glass scale.
    const auto Mode=Continuous ? ETeleportType::None : ETeleportType::TeleportPhysics;
    // A primitive root returns false for a nonzero displacement below
    // transform tolerance. A smooth reversal must still advance the field.
    if (!SetActorLocationAndRotation(WorldCm,Pose,false,nullptr,Mode) &&
        (!GetRootComponent() || !GetActorLocation().Equals(WorldCm) || !GetActorRotation().Equals(Pose))) return false;

    // The solver and projected light stay in local metres. Only a turn
    // changes the local sun direction. Update paused views as well.
    if (UnderwaterMID || SubmergedDepth) UpdateViewTransform();
    if (Resident && CausticField && !GetActorQuat().Equals(Previous,1.e-8))
        Resident->Advance(Grid,0,0,GetWaterOutput());
    return true;
}

bool AOpenWaterDomain::SampleTerrain(float HalfRangeMetres)
{
    return SampleTerrainLayer(-HalfRangeMetres,HalfRangeMetres,{});
}

bool AOpenWaterDomain::SampleTerrainLayer(float BottomMetres,float TopMetres,const TArray<AActor*>& IgnoredActors)
{
    if (!GetWorld() || !(BottomMetres>=-1000 && TopMetres<=1000 && BottomMetres<TopMetres) ||
        !(CellMetres>=.01f && CellMetres<=10.f && FMath::Abs(WaterLevelMetres)<=10000.f) ||
        !IsValidResolution(Resolution,ResolutionRows)) return false;
    const int32 W=Resolution,H=ResolutionRows ? ResolutionRows : OpenWater::Grid::DefaultHeight(W);
    if (W*H>MaxTerrainTraces) return false;
    const FTransform Transform=GetActorTransform();
    if (!Transform.GetScale3D().Equals(FVector::OneVector) || GetActorUpVector().Z<.99999) return false;

    FCollisionQueryParams Query(SCENE_QUERY_STAT(OpenWaterTerrain),false,this);
    for (AActor* Actor : IgnoredActors)
    {
        if (!IsValid(Actor) || Actor->GetWorld()!=GetWorld()) return false;
        Query.AddIgnoredActor(Actor);
    }

    const FVector Start(0,0,TopMetres*100.),End(0,0,BottomMetres*100.);
    TArray<float> Data;
    Data.Reserve(W*H);
    for (int32 Y=0;Y<H;++Y)
    for (int32 X=0;X<W;++X)
    {
        const FVector XY((X+0.5-W*0.5)*CellMetres*100,(Y+0.5-H*0.5)*CellMetres*100,0);
        FHitResult Hit;
        if (!GetWorld()->LineTraceSingleByChannel(Hit,Transform.TransformPosition(XY+Start),
            Transform.TransformPosition(XY+End),ECC_Visibility,Query) || Hit.bStartPenetrating || Hit.Time<=0) return false;
        Data.Add(float(Transform.InverseTransformPosition(Hit.ImpactPoint).Z*0.01));
    }
    return LoadTerrain(W,CellMetres,WaterLevelMetres,Data,ResolutionRows);
}

void AOpenWaterDomain::SetLiquidTint(FLinearColor Tint)
{
    LiquidTint=Tint;
    if (!Grid.cells.empty()) Refresh(false);
}

void AOpenWaterDomain::BreakSink()
{
    if (Grid.BreakWall())
    {
        if (Resident) Resident->bDirty=true;
        Pending.Reset();
        Refresh(true);
    }
}

double AOpenWaterDomain::AdvanceWater(double Seconds)
{
    if (!FMath::IsFinite(Seconds) || Seconds <= 0) return 0;
    if (!LeaveResident()) return 0;
    Pending.Reset();
    Backlog = 0;
    if (Grid.cells.empty()) ResetWater();
    const double Start = Grid.time;
    const bool WasBroken = Grid.broken;
    {
        CSV_SCOPED_TIMING_STAT(OpenWater,CPUIntegration);
        Grid.Advance(FMath::Min(Seconds,1.0), FMath::Clamp(262144 / int32(Grid.cells.size()), 4, 128));
        RetireBreakers();
    }
    {
        CSV_SCOPED_TIMING_STAT(OpenWater,CPURefresh);
        Refresh(WasBroken != Grid.broken);
    }
    return Grid.time - Start;
}

bool AOpenWaterDomain::AddRainfall(float Millimetres)
{
    if (!Grid.CanRain(Millimetres)) return false;
    if (Millimetres==0) return true;
    if (Resident)
    {
        Resident->Advance(Grid,0,0,GetWaterOutput(),FVector4f(0,0,0,0),{},Millimetres/1000);
        Latest.bSamplesStale=true;
    }
    else
    {
        if (!CollectPendingBatch() || !Grid.AddRainfall(Millimetres)) return false;
        Refresh(false);
    }
    return true;
}

bool AOpenWaterDomain::AddWaterImpulse(float U,float V,float RadiusMetres,float SpeedMetresPerSecond)
{
    if (!Grid.CanImpulse(U,V,RadiusMetres,SpeedMetresPerSecond)) return false;
    if (Resident)
    {
        Resident->Advance(Grid,0,0,GetWaterOutput(),
            FVector4f(U,V,RadiusMetres,SpeedMetresPerSecond));
        Latest.bSamplesStale=true;
    }
    else
    {
        Pending.Reset();
        Grid.Impulse(U,V,RadiusMetres,SpeedMetresPerSecond);
        Refresh(false);
    }
    return true;
}

bool AOpenWaterDomain::SetOceanEdge(bool Open,float MeanMetres,float AmplitudeMetres,float PeriodSeconds)
{
    return Grid.SetOcean({Open,MeanMetres,AmplitudeMetres,PeriodSeconds});
}

bool AOpenWaterDomain::SetBreakingWaves(bool Enabled,bool DrawSpray)
{
    if (Grid.cells.empty()) return false;
    bBreakingWaves=Enabled;
    if (Enabled) bShowBreakerSpray=DrawSpray;
    Grid.breakers.Enable(Grid.width,Grid.height,Grid.dx,Enabled);
    if (Resident)
    {
        if (!Enabled) StopBreakingAt=Resident->Scheduled;
        if (!Enabled && !Latest.bSamplesStale && Latest.FlyingParcels==0) Grid.breakers={};
        RebuildBreakerMesh();
        Resident->Advance(Grid,0,0,GetWaterOutput());
    }
    else if (Enabled) RebuildBreakerMesh();
    else RetireBreakers();
    return true;
}

void AOpenWaterDomain::RetireBreakers()
{
    if (Grid.breakers.emitting || Grid.breakers.slots.empty()) return;
    // A delayed zero from before the last launch cannot retire the buffer.
    if (Resident ? (Latest.Seconds<=StopBreakingAt || Latest.FlyingParcels>0) : Grid.breakers.Count()>0) return;
    Grid.breakers={};
    RebuildBreakerMesh();
}

void AOpenWaterDomain::SetSurfaceReconstruction(bool Enabled)
{
    bReconstructSurface=Enabled;
    Grid.reconstructSurface=Enabled;
}

bool AOpenWaterDomain::SetWaveMaker(float PeakAcceleration,float PeriodSeconds,float BandMetres,float PhaseLag)
{
    return Grid.SetWaveMaker({PeakAcceleration,PeriodSeconds,BandMetres,PhaseLag});
}

bool AOpenWaterDomain::StartWaterWake(float StartU,float StartV,float EndU,float EndV,float DurationSeconds,
    float LengthMetres,float BeamMetres,float HeadMetres)
{
    // Queued batches may still be resolving the previous track.
    if (Resident && Grid.wake.Pending(Latest.Seconds)) return false;
    const OpenWater::WakeSource Source{StartU,StartV,EndU,EndV,DurationSeconds,LengthMetres,BeamMetres,HeadMetres};
    const double Start=Resident ? Resident->Scheduled : Grid.time;
    if (!Grid.wake.Begin(Source,Start,Grid.width,Grid.height,Grid.dx)) return false;
    UpdateWakeSpray(true);
    Pending.Reset();
    return true;
}

bool AOpenWaterDomain::StartWaterPour(float U,float V,float DropMetres,float SpeedMetresPerSecond,
    float WidthMetres,float LitresPerSecond,float DurationSeconds,float ReceivingPlaneMetres)
{
    if (!(FMath::Abs(ReceivingPlaneMetres)<=10000.f)) return false;
    // Start after already scheduled work. Never replace an older pour until
    // the completed clock confirms that the last packet has reached the pool.
    if (Resident && Grid.pour.Pending(Latest.Seconds)) return false;
    const OpenWater::PourSource Source{U,V,DropMetres,SpeedMetresPerSecond,WidthMetres,LitresPerSecond*.001f,DurationSeconds};
    const double Start=Resident ? Resident->Scheduled : Grid.time;
    if (!Grid.pour.Begin(Source,Start,Grid.width,Grid.height,Grid.dx)) return false;
    Pending.Reset();
    PourPlaneMetres=ReceivingPlaneMetres;
    RebuildPourMesh();
    return true;
}

bool AOpenWaterDomain::SetFlow(float U, float V, float Radius, float MetresPerSecond)
{
    if (!(U>=0 && U<=1 && V>=0 && V<=1 && Radius>0 && Radius<=1 &&
          FMath::Abs(MetresPerSecond)<=2)) return false;
    bool Applied = false;
    for (int32 I=0; I<int32(Grid.cells.size()); ++I)
    {
        const float X = (I%Grid.width + 0.5f)/Grid.width - U;
        const float Y = (I/Grid.width + 0.5f)/Grid.height - V;
        if (X*X+Y*Y <= Radius*Radius)
        {
            Grid.rates[I] = MetresPerSecond;
            Applied = true;
        }
    }
    if (Applied) CommitFlowEdit();
    return Applied;
}

bool AOpenWaterDomain::SetWaterDischarge(float U,float V,float RadiusMetres,float LitresPerSecond)
{
    if (!OpenWater::PaintDischarge(Grid,U,V,RadiusMetres,.001*LitresPerSecond)) return false;
    CommitFlowEdit();
    return true;
}

void AOpenWaterDomain::RestoreFlowRates(const std::vector<float>& Rates)
{
    if (Rates.size()!=Grid.rates.size()) return;
    for (float Rate : Rates) if (!(FMath::Abs(Rate)<=2.f)) return;
    Grid.rates=Rates;
    CommitFlowEdit();
}

void AOpenWaterDomain::CommitFlowEdit()
{
    Pending.Reset();
    if (Resident) Resident->bDirty=true;
}

FVector4 AOpenWaterDomain::SampleWater(float U, float V) const
{
    if (Grid.cells.empty() || !(U>=0 && U<=1 && V>=0 && V<=1)) return FVector4(0,0,0,0);
    const auto C = Grid.cells[ProbeCell(U,V)];
    const float Inv = C.h > OpenWater::Dry ? 1.f/C.h : 0.f;
    return FVector4(C.h,C.qx*Inv,C.qy*Inv,C.bed);
}

FOpenWaterStats AOpenWaterDomain::GetWaterStats() const
{
    FOpenWaterStats Info;
    if (Resident)
    {
        Info=Latest;
        Info.ScheduledSeconds=Resident->Scheduled;
    }
    else
    {
        Info.Seconds=Info.ScheduledSeconds=Grid.time;
        Info.Litres=1000*Grid.Volume();
        Info.OutletReserveLitres=1000.*Grid.outletReserve*Grid.dx*Grid.dx;
        Info.FlyingParcels=Grid.breakers.Count();
        Info.BreakerLitres=1000*Grid.breakers.AirDepth()*Grid.dx*Grid.dx;
        Info.AddedLitres=1000*Grid.added;
        Info.RemovedLitres=1000*Grid.removed;
        Info.bGPUActive=bUseGPU && CanUseGPU();
    }
    Info.bRayTracingSurface=RaySurface!=nullptr;
    Info.bWaterSidesActive=SideMID!=nullptr;
    Info.bReconstructSurface=Grid.reconstructSurface;
    Info.bBreakingWaves=Grid.breakers.emitting;
    Info.bBreakerSprayActive=BreakerMID!=nullptr;
    Info.bBroken=Grid.broken;
    const auto& Wake=Grid.wake;
    Info.bWakeActive=Wake.Pending(Info.Seconds) && Info.Seconds>=Wake.start;
    Info.WakeProgress=Wake.Progress(Info.Seconds);
    const auto& Track=Wake.source;
    Info.WakeUV=FVector2D(FMath::Lerp(Track.u0,Track.u1,Info.WakeProgress),
        FMath::Lerp(Track.v0,Track.v1,Info.WakeProgress));
    Info.bOpenOcean=Grid.ocean.open;
    Info.SeaLevelMetres=Grid.ocean.open ? Grid.ocean.Level(Info.Seconds) : 0;
    Info.ErrorLitres=Info.Litres+Info.RemovedLitres-Info.AddedLitres-1000*Grid.initial;
    const auto& Pour=Grid.pour;
    if (Pour.source.flow>0)
    {
        const auto V=Pour.Volumes(Info.Seconds);
        Info.PourStoredLitres=1000*V.stored;
        Info.PourAirborneLitres=1000*V.airborne;
        Info.PourLandedLitres=1000*V.landed;
        Info.PourFirstImpactSeconds=Pour.FirstImpact();
        Info.PourImpactUV=FVector2D((Pour.x0+Pour.x1)*.5/Grid.width,(Pour.y0+Pour.y1)*.5/Grid.height);
    }
    return Info;
}

void AOpenWaterDomain::CreateResidentSection()
{
    Mesh->CreateMeshSection(1,Vertices,Indices,Normals,UVs,{},{},false);
    Mesh->SetMaterial(1,WaterMID);
}

FOpenWaterPortableSurface AOpenWaterDomain::GetPortableSurface() const
{
    if (!PortableMID || Vertices.Num()!=Grid.width*Grid.height) return {};
    return {Vertices,Normals,UVs,Colors,PortableMID.Get()};
}

void AOpenWaterDomain::Refresh(bool Rebuild)
{
    if (!CanDrawWater(GetWorld()))
    {
        // Placed actors can bring preview sections from the authored map.
        // Server probes and traces use the grid directly.
        if (Rebuild && Mesh->GetNumSections()) Mesh->ClearAllMeshSections();
        PortableMID=nullptr;
        return;
    }
    const int32 W = Grid.width, H = Grid.height, N = W*H;
    const float Pitch = Grid.dx * 100;
    if (Resident && !Rebuild) return;
    Mesh->SetBoundsScale(Resident ? 2.f : 1.f);
    if (Rebuild || Vertices.Num()!=N)
    {
        Rebuild = true;
        const bool Fallback=bUseGPU && bResidentSurface && !CanUseGPU(true);
        if (!Resident && PortableMaterial && !SurfaceMaterial && (bPortableSurface || Fallback))
        {
            if (!PortableMID) PortableMID=UMaterialInstanceDynamic::Create(PortableMaterial,this);
            PortableMID->SetVectorParameterValue(TEXT("ExtentMetres"),FLinearColor(W*Grid.dx,H*Grid.dx,0));
            ApplyOptics();
            SetWindWaves(WindHeightMetres);
            SetRainRipples(RainMmPerHour);
            FoamHistory.Reset(Grid);
        }
        else
        {
            PortableMID=nullptr;
            FoamHistory={};
        }
        if (MobileSurface)
        {
            MobileSurface->DestroyComponent();
            MobileSurface=nullptr;
        }
        Mesh->ClearAllMeshSections();
        Vertices.SetNum(N);
        Normals.SetNum(N);
        UVs.SetNum(N);
        Colors.SetNum(N);
        Indices.Reset(6*N);
        for (int32 I=0; I<N; ++I)
        {
            const int32 X=I%W, Y=I/W;
            UVs[I] = FVector2D((X+0.5)/W,(Y+0.5)/H);
            Vertices[I] = FVector((X+0.5-W*0.5)*Pitch,(Y+0.5-H*0.5)*Pitch,0);
            if (X+1<W && Y+1<H) Indices.Append({I,I+W,I+1,I+1,I+W,I+W+1});
        }
    }
    if (PortableMID)
    {
        CSV_SCOPED_TIMING_STAT(OpenWater,CPUFoam);
        FoamHistory.Update(Grid);
        PortableMID->SetScalarParameterValue(TEXT("WaterTime"),float(FMath::Fmod(Grid.time,32.)));
    }
    const bool Sink = Preset <= EOpenWaterPreset::Breach;
    for (int32 Layer = Rebuild ? 0 : 1; Layer<=1; ++Layer)
    {
        if (Layer && Resident)
        {
            for (int32 I=0;I<N;++I)
            {
                Vertices[I].Z=0;
                Normals[I]=FVector::UpVector;
            }
            if (!RaySurface) CreateResidentSection();
            continue;
        }
        for (int32 I=0; I<N; ++I)
        {
            const auto C = Grid.cells[I];
            const float Depth = C.h > OpenWater::SurfaceDepth ? C.h : -0.001f;
            Vertices[I].Z = 100*(C.bed + (Layer ? Depth : 0));
        }
        const bool bPacked=Layer && PortableMID;
        const bool bDrawFoam=CVarPortableFoam.GetValueOnGameThread()!=0;
        for (int32 Y=0,I=0;Y<H;++Y)
        for (int32 X=0;X<W;++X,++I)
        {
            const double Dx=Vertices[X?I-1:I].Z-Vertices[X+1<W?I+1:I].Z;
            const double Dy=Vertices[Y?I-W:I].Z-Vertices[Y+1<H?I+W:I].Z;
            Normals[I]=FVector(Dx,Dy,2*Pitch).GetSafeNormal();
            const auto& C=Grid.cells[I];
            if (bPacked)
            {
                // Dry cells have neither current nor a foam history.
                if (C.h<=0)
                {
                    Colors[I]=FColor(0,128,128,0);
                    continue;
                }
                // Reuse the vertex upload. Depth spans 0..0.5 m, both speed
                // components span +/-4 m/s. Split alpha between the wet edge
                // (0..127) and bubbles in deeper water (127..255).
                const float Inv=C.h>OpenWater::Dry ? 1.f/C.h : 0;
                const auto Pack=[](float V){return uint8(FMath::Clamp(V+.5f,0.f,255.f));};
                Colors[I]=FColor(Pack(C.h*510),Pack(128+31.75f*C.qx*Inv),
                    Pack(128+31.75f*C.qy*Inv),Pack(127*FMath::Min(1.f,C.h*2000)+(bDrawFoam ? 128*FoamHistory.Cover(I,C.h) : 0)));
                continue;
            }
            const float Light = FMath::Clamp(float(Normals[I].Dot(FVector(-0.4,-0.45,0.8))),0.f,1.f);
            FLinearColor Color;
            if (Layer)
            {
                const float Speed = FMath::Sqrt(C.qx*C.qx+C.qy*C.qy)/FMath::Max(C.h,0.001f);
                const float U = float(UVs[I].X), V = float(UVs[I].Y);
                const float Phase = float(Grid.time)*2.f;
                const float A = FMath::Sin(61*U+4*FMath::Sin(21*V+Phase)-Phase);
                const float B = FMath::Sin(58*V+3*FMath::Sin(27*U-Phase)+Phase);
                const float Ripple = (A+B)*0.5f;
                const float Shallow = 1.f/(1.f+C.h*(Sink?40.f:6.f));
                const float Foam = FMath::Clamp((Speed-0.75f)*0.26f+0.25f*Ripple,0.f,0.85f);
                const float Glint = FMath::Square(FMath::Max(0.f,4*Ripple-3.f));
                const FLinearColor Base = LiquidTint*(0.45f+0.5f*Light+0.13f*Ripple);
                Color = FMath::Lerp(Base, LiquidTint*2.f+FLinearColor(0.03f,0.16f,0.08f),Shallow);
                Color = FMath::Lerp(Color,FLinearColor(0.75f,0.95f,1),Foam+0.14f*Glint);
                if (Grid.rates[I]<0 && Sink) Color *= 0.12f;
            }
            else
            {
                Color = Sink ? (C.bed>0 ? FLinearColor(0.67f,0.76f,0.79f) :
                    FLinearColor(0.065f,0.095f,0.125f)*(((X/6+Y/6)%2)?1.f:0.78f))
                    : FLinearColor(0.76f,0.51f,0.26f);
                Color *= 0.38f + 0.62f*Light;
                if (Grid.rates[I]<0) Color *= 0.18f;
            }
            Color.A = 1;
            Colors[I]=Color.ToFColor(false);
        }
        // Only the simplified mobile path blends the surface without depth.
        if (bPacked && Rebuild)
        {
            const auto Platform=GetFeatureLevelShaderPlatform(GetWorld()->GetFeatureLevel());
            if (IsMobilePlatform(Platform) && IsUsingSingleLayerWaterFallback(Platform))
            {
                MobileSurface=NewObject<UOpenWaterMobileSurface>(this);
                MobileSurface->SetupAttachment(Mesh);
                MobileSurface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                MobileSurface->SetCanEverAffectNavigation(false);
                MobileSurface->SetCastShadow(false);
                MobileSurface->SetMaterial(0,PortableMID);
            }
        }
        if (Layer && MobileSurface)
        {
            CSV_SCOPED_TIMING_STAT(OpenWater,CPUUpload);
            MobileSurface->UpdateGrid(GetPortableSurface());
            if (Rebuild) MobileSurface->RegisterComponent();
        }
        else if (Rebuild)
        {
            if (!Layer && BedMaterial)
            {
                TArray<FVector2D> Tiled;
                Tiled.Reserve(N);
                for (const FVector& V : Vertices) Tiled.Emplace(V.X/190,V.Y/190);
                Mesh->CreateMeshSection(0,Vertices,Indices,Normals,Tiled,Colors,{},false);
            }
            else Mesh->CreateMeshSection(Layer,Vertices,Indices,Normals,UVs,Colors,{},false);
            UMaterialInterface* Material=Layer ? SurfaceMaterial.Get() : BedMaterial.Get();
            if (Layer && PortableMID) Material=PortableMID;
            Mesh->SetMaterial(Layer,Material ? Material : PreviewMaterial.Get());
            if (!Layer)
            {
                Mesh->SetMeshSectionVisible(0,bShowBed);
                RefreshRaySection(0);
            }
        }
        else
        {
            CSV_SCOPED_TIMING_STAT(OpenWater,CPUUpload);
            // Topology and UVs only change on a rebuild.
            Mesh->UpdateMeshSection(Layer,Vertices,Normals,{},Colors,{});
        }
    }
    if (BendMID || (MobileSurface && bMobileDistortion))
    {
        CSV_SCOPED_TIMING_STAT(OpenWater,CPUDistortion);
        UpdateMobileDistortion(Rebuild);
    }
    if ((PortableMID && bUnderwaterView) || PortableField)
    {
        CSV_SCOPED_TIMING_STAT(OpenWater,CPUUnderwater);
        UpdatePortableView(Rebuild);
    }
    if (Rebuild)
    {
        RebuildPourMesh();
        UpdateWakeSpray(true);
        RebuildBreakerMesh();
        if (bWaterSides) RebuildWaterSides();
    }
    else
    {
        UpdatePourMesh(Grid.time);
        if (PortableSideField) UploadPortableSides();
        if (PortableBreakField)
        {
            CSV_SCOPED_TIMING_STAT(OpenWater,CPUBreakerUpload);
            UploadPortableBreakers();
        }
    }
}
