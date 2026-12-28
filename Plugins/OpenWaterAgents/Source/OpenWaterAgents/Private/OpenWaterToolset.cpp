#include "OpenWaterToolset.h"
#include "OpenWaterCheckpointStore.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "ScopedTransaction.h"
#include "ToolsetRegistry/UToolsetRegistry.h"
#include "Engine/Level.h"
#include "Components/SceneComponent.h"
#include "Components/MeshComponent.h"
#include "Engine/Texture2D.h"
#include "Misc/PackageName.h"

void UOpenWaterToolset::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    UToolsetRegistry::RegisterToolsetClass(StaticClass());
}

void UOpenWaterToolset::Deinitialize()
{
    UToolsetRegistry::UnregisterToolsetClass(StaticClass());
    Super::Deinitialize();
}

namespace
{
UWorld* WaterWorld()
{
    if (!GEditor) return nullptr;
    if (GEditor->PlayWorld) return GEditor->PlayWorld;
    return GEditor->GetEditorWorldContext().World();
}

AOpenWaterDomain* FindWater(const FString& Id)
{
    if (UWorld* World = WaterWorld())
        for (TActorIterator<AOpenWaterDomain> It(World); It; ++It)
            if (It->GetName()==Id) return *It;
    return nullptr;
}

AActor* FindWorldActor(UWorld* World,const FString& ActorPath)
{
    for (TActorIterator<AActor> It(World); It; ++It)
        if (It->GetPathName()==ActorPath) return *It;
    return nullptr;
}

UTexture2D* WaterTexture(const FString& TexturePath)
{
    if (TexturePath.IsEmpty() || !FPackageName::IsValidObjectPath(TexturePath)) return nullptr;
    return LoadObject<UTexture2D>(nullptr,*TexturePath,nullptr,LOAD_NoWarn|LOAD_Quiet);
}

FWaterReport Failure(const TCHAR* Reason)
{
    FWaterReport R;
    R.Error=Reason;
    return R;
}

FWaterReport Report(AOpenWaterDomain* Actor, float U=0.5f, float V=0.5f)
{
    if (!Actor) return Failure(TEXT("Unknown domain. Call ListWater."));
    if (!(U>=0 && U<=1 && V>=0 && V<=1)) return Failure(TEXT("U and V must be in [0,1]."));
    FWaterReport R;
    R.Id=Actor->GetName();
    const FIntPoint Size=Actor->GetWaterResolution();
    R.Width=Size.X;
    R.Height=Size.Y;
    R.Scenario=UTF8_TO_TCHAR(OpenWater::Names[int(Actor->Preset)]);
    R.Running=Actor->bRunning;
    R.WorldCm=Actor->GetActorLocation();
    R.YawDegrees=Actor->GetActorRotation().Yaw;
    R.SpacingMetres=Actor->GetGrid().dx;
    R.Stats=Actor->GetWaterStats();
    for (const auto& Entry:Actor->Buoyancy->GetBodies())
    {
        if (!IsValid(Entry.Actor)) continue;
        auto& Body=R.Buoyancy.AddDefaulted_GetRef();
        Body.ActorPath=Entry.Actor->GetPathName();
        Body.Spheres=Entry.Spheres;
        Body.State=Entry.State;
        Body.State.bRegistered=true;
    }
    for (const auto& Entry : Actor->GetSubmergedMeshes())
    {
        auto* Mesh=Entry.Component.Get();
        if (!Mesh || !IsValid(Mesh->GetOwner())) continue;
        auto& Item=R.SubmergedMeshes.AddDefaulted_GetRef();
        Item.ActorPath=Mesh->GetOwner()->GetPathName();
        Item.ComponentName=Mesh->GetName();
        Item.Slot=Entry.Slot;
        Item.Tint=Entry.Tint;
        Item.ImageScale=Entry.UVScale;
        if (Entry.Texture) Item.TexturePath=Entry.Texture->GetPathName();
        Item.Active=Actor->HasSubmergedMesh(Mesh,Entry.Slot,true);
    }
    const auto& Sea=Actor->GetGrid().ocean;
    R.OceanMeanMetres=Sea.mean;
    R.OceanAmplitudeMetres=Sea.amplitude;
    R.OceanPeriodSeconds=Sea.period;
    const auto& Motion=Actor->GetGrid().motion;
    R.AccelerationX=Motion.ax;
    R.AccelerationY=Motion.ay;
    R.YawRateRadians=Motion.yawRate;
    R.YawAccelerationRadians=Motion.yawAcceleration;
    const auto& Waves=Actor->GetGrid().waves;
    R.UnderwaterEnabled=Actor->bUnderwaterView;
    R.UnderwaterActive=Actor->IsUnderwaterViewActive();
    if (Actor->UnderwaterBed) R.UnderwaterBedPath=Actor->UnderwaterBed->GetPathName();
    R.BedTileMetres=Actor->BedTileMetres;
    R.BedBrightness=Actor->BedBrightness;
    R.WindHeightMetres=Actor->WindHeightMetres;
    R.RainMmPerHour=Actor->RainMmPerHour;
    R.CausticStrength=Actor->CausticStrength;
    R.CausticsActive=Actor->CausticField!=nullptr;
    R.SunTravel=Actor->SunTravel;
    R.PortableActive=Actor->IsPortableSurfaceActive();
    R.MobileDistortionEnabled=Actor->bMobileDistortion;
    R.MobileDistortionActive=Actor->IsMobileDistortionActive();
    R.WaveAcceleration=Waves.acceleration;
    R.WavePeriodSeconds=Waves.period;
    R.WaveBandMetres=Waves.band;
    R.WavePhaseLag=Waves.delay;
    R.Absorption=Actor->Absorption;
    R.Scattering=Actor->Scattering;
    const FVector4 Point=Actor->SampleWater(U,V);
    R.DepthMetres=Point.X;
    R.VelocityX=Point.Y;
    R.VelocityY=Point.Z;
    R.BedMetres=Point.W;
    return R;
}

int32 PresetIndex(const FString& Name)
{
    for (int32 I=0; I<int32(std::size(OpenWater::Names)); ++I)
        if (Name.Equals(UTF8_TO_TCHAR(OpenWater::Names[I]),ESearchCase::IgnoreCase)) return I;
    return INDEX_NONE;
}
}

TArray<FWaterReport> UOpenWaterToolset::ListWater()
{
    TArray<FWaterReport> Result;
    if (UWorld* World = WaterWorld())
        for (TActorIterator<AOpenWaterDomain> It(World); It; ++It) Result.Add(Report(*It));
    return Result;
}

FWaterReport UOpenWaterToolset::CreateWater(const FString& Scenario,int32 Width,float X,float Y,float Z,int32 Rows)
{
    UWorld* World=WaterWorld();
    const int32 Index=PresetIndex(Scenario);
    if (!World || Index<0 || !AOpenWaterDomain::IsValidResolution(Width,Rows) || FVector(X,Y,Z).ContainsNaN())
        return Failure(TEXT("Invalid world, position, scenario or dimensions. Use width 32-1024 and rows 24-1024 or 0."));
    const FScopedTransaction Edit(NSLOCTEXT("OpenWater","Create","Create OpenWater domain"), !World->IsGameWorld());
    if (!World->IsGameWorld()) World->GetCurrentLevel()->Modify();
    auto* Actor=World->SpawnActor<AOpenWaterDomain>(FVector(X,Y,Z),FRotator::ZeroRotator);
    if (!Actor) return Failure(TEXT("Cannot spawn domain."));
    Actor->bRunning=false;
    Actor->Configure(EOpenWaterPreset(Index),Width,Rows);
    return Report(Actor);
}

FWaterReport UOpenWaterToolset::MoveWaterDomain(const FString& Id,FVector WorldCm,double YawDegrees,bool Continuous)
{
    auto* Actor=FindWater(Id);
    if (!Actor) return Failure(TEXT("Unknown domain. Call ListWater."));
    FScopedTransaction Edit(NSLOCTEXT("OpenWater","Move","Move OpenWater domain"), !Actor->GetWorld()->IsGameWorld());
    Actor->Modify();
    Actor->GetRootComponent()->Modify();
    if (!Actor->SetWaterPose(WorldCm,YawDegrees,Continuous))
    {
        Edit.Cancel();
        return Failure(TEXT("Check mobility, unit scale, world position in centimetres and yaw in degrees."));
    }
    return Report(Actor);
}

FWaterReport UOpenWaterToolset::ConfigureWater(const FString& Id,const FString& Scenario,int32 Width,int32 Rows)
{
    auto* Actor=FindWater(Id);
    const int32 Index=PresetIndex(Scenario);
    if (!Actor || Index<0 || !AOpenWaterDomain::IsValidResolution(Width,Rows))
        return Failure(TEXT("Invalid Id, scenario or dimensions. Use width 32-1024 and rows 24-1024 or 0."));
    const FScopedTransaction Edit(NSLOCTEXT("OpenWater","Configure","Configure OpenWater"), !Actor->GetWorld()->IsGameWorld());
    Actor->Modify();
    Actor->Configure(EOpenWaterPreset(Index),Width,Rows);
    return Report(Actor);
}

FWaterReport UOpenWaterToolset::InspectWater(const FString& Id,float U,float V)
{
    return Report(FindWater(Id),U,V);
}

FWaterProbeReport UOpenWaterToolset::ProbeWater(const FString& Id,int32 Ticket,float U,float V)
{
    FWaterProbeReport R;
    auto* Actor=FindWater(Id);
    if (!Actor) { R.Error=TEXT("Unknown domain."); return R; }
    if (!Ticket)
    {
        R.Ticket=Actor->RequestWaterProbes({FVector2D(U,V)});
        if (!R.Ticket) R.Error=TEXT("Check UV, finish the prior probe or wait for a pending diagnostic step.");
        return R;
    }
    R.Ticket=Ticket;
    TArray<FVector4> Samples;
    const auto State=Actor->PollWaterProbes(Ticket,Samples,R.Seconds);
    if (State==EOpenWaterProbeState::Unavailable) R.Error=TEXT("Unknown or expired probe.");
    if (State==EOpenWaterProbeState::Ready)
    {
        R.Ready=true;
        R.DepthMetres=Samples[0].X;
        R.VelocityX=Samples[0].Y;
        R.VelocityY=Samples[0].Z;
        R.BedMetres=Samples[0].W;
    }
    return R;
}

FWaterTraceReport UOpenWaterToolset::TraceWater(const FString& Id,const TArray<FOpenWaterSegment>& Segments,int32 Ticket)
{
    FWaterTraceReport R;
    auto* Actor=FindWater(Id);
    if (!Actor) { R.Error=TEXT("Unknown domain."); return R; }
    if (Ticket && !Segments.IsEmpty()) { R.Error=TEXT("Poll with an empty segments array."); return R; }
    R.Ticket=Ticket ? Ticket : Actor->RequestWaterTraces(Segments);
    if (!R.Ticket)
    {
        R.Error=TEXT("Use 1-64 finite, nonzero segments on an upright unit-scale domain. Finish any prior trace.");
        return R;
    }
    const auto State=Actor->PollWaterTraces(R.Ticket,R.Hits,R.Seconds);
    if (State==EOpenWaterProbeState::Unavailable) R.Error=TEXT("Unknown, expired or unreadable trace.");
    R.Ready=State==EOpenWaterProbeState::Ready;
    return R;
}

FWaterReport UOpenWaterToolset::SetWaterOptics(const FString& Id,float AbsorbRed,float AbsorbGreen,
    float AbsorbBlue,float ScatterRed,float ScatterGreen,float ScatterBlue)
{
    auto* Actor=FindWater(Id);
    if (!Actor) return Report(nullptr);
    FScopedTransaction Edit(NSLOCTEXT("OpenWater","Optics","Change water optics"),!Actor->GetWorld()->IsGameWorld());
    Actor->Modify();
    if (!Actor->SetWaterOptics(FLinearColor(AbsorbRed,AbsorbGreen,AbsorbBlue),FLinearColor(ScatterRed,ScatterGreen,ScatterBlue)))
    {
        Edit.Cancel();
        return Failure(TEXT("Use coefficients between 0 and 100 per centimetre."));
    }
    return Report(Actor);
}

FWaterReport UOpenWaterToolset::SetWaterConstituents(const FString& Id,float Cdom440,float Particle550,
    float Sediment440,float CdomSlope,float ParticleExponent,float BackscatterRatio,float PathMetres)
{
    auto* Actor=FindWater(Id);
    if (!Actor) return Report(nullptr);
    FScopedTransaction Edit(NSLOCTEXT("OpenWater","Constituents","Change what the water carries"),!Actor->GetWorld()->IsGameWorld());
    Actor->Modify();
    FOpenWaterConstituents Water;
    Water.Cdom440=Cdom440;
    Water.Particle550=Particle550;
    Water.Sediment440=Sediment440;
    Water.CdomSlope=CdomSlope;
    Water.ParticleExponent=ParticleExponent;
    Water.BackscatterRatio=BackscatterRatio;
    if (!Actor->SetWaterConstituents(Water,PathMetres))
    {
        Edit.Cancel();
        return Failure(TEXT("Use coefficients per metre: Cdom440 and Sediment440 0-50, Particle550 0-200, CdomSlope 0.005-0.03, ParticleExponent -1 to 4, BackscatterRatio 0-0.5 and PathMetres 0.1-20."));
    }
    return Report(Actor);
}

FWaterReport UOpenWaterToolset::SetWaterCaustics(const FString& Id,float SunX,float SunY,float SunZ,float Strength)
{
    auto* Actor=FindWater(Id);
    if (!Actor) return Report(nullptr);
    FScopedTransaction Edit(NSLOCTEXT("OpenWater","Caustics","Project sunlight through water"),!Actor->GetWorld()->IsGameWorld());
    Actor->Modify();
    if (!Actor->SetWaterCaustics(FVector(SunX,SunY,SunZ),Strength))
    {
        Edit.Cancel();
        return Failure(TEXT("Use strength from 0 to 1 and a downward direction of travel (sunZ < 0)."));
    }
    return Report(Actor);
}

FWaterReport UOpenWaterToolset::SetUnderwaterView(const FString& Id,bool Enabled)
{
    auto* Actor=FindWater(Id);
    if (!Actor) return Report(nullptr);
    FScopedTransaction Edit(NSLOCTEXT("OpenWater","Underwater","Set underwater view"),!Actor->GetWorld()->IsGameWorld());
    Actor->Modify();
    if (!Actor->SetUnderwaterView(Enabled))
    {
        Edit.Cancel();
        return Failure(TEXT("Check underwater materials, mobile HDR and texture filtering support."));
    }
    return Report(Actor);
}

FWaterReport UOpenWaterToolset::SetUnderwaterBed(const FString& Id,const FString& TexturePath,float TileMetres,float Brightness)
{
    auto* Actor=FindWater(Id);
    if (!Actor) return Report(nullptr);
    UTexture2D* Texture=WaterTexture(TexturePath);
    if (!TexturePath.IsEmpty() && !Texture)
        return Failure(TEXT("Supply the object path of a Texture2D or an empty string."));
    FScopedTransaction Edit(NSLOCTEXT("OpenWater","Bed","Set underwater bed"),!Actor->GetWorld()->IsGameWorld());
    Actor->Modify();
    if (!Actor->SetUnderwaterBed(Texture,TileMetres,Brightness))
    {
        Edit.Cancel();
        return Failure(TEXT("Use a wrapping non-virtual sRGB texture, tileMetres in [0.01,1000] and brightness in [0,4]."));
    }
    return Report(Actor);
}

FWaterReport UOpenWaterToolset::SetWaterTranslucency(const FString& Id,const FString& ActorPath,bool Enabled,
    int32 Slot,const FString& ComponentName,const FString& TexturePath,float Red,float Green,float Blue,float Opacity,float ImageScale)
{
    auto* Water=FindWater(Id);
    if (!Water) return Report(nullptr);
    auto* Target=FindWorldActor(Water->GetWorld(),ActorPath);
    if (!Target) return Failure(TEXT("Specify the full path of an actor in the active world."));
    UMeshComponent* Mesh=nullptr;
    if (ComponentName.IsEmpty()) Mesh=Cast<UMeshComponent>(Target->GetRootComponent());
    else
    {
        TInlineComponentArray<UMeshComponent*> Components(Target);
        for (auto* Item : Components)
            if (Item->GetName()==ComponentName) { Mesh=Item; break; }
    }
    if (!Mesh) return Failure(TEXT("Supply a mesh component name, or leave it empty for a mesh root."));
    UTexture2D* Texture=Enabled ? WaterTexture(TexturePath) : nullptr;
    if (Enabled && !TexturePath.IsEmpty() && !Texture)
        return Failure(TEXT("Supply the object path of a Texture2D or an empty string."));
    FScopedTransaction Edit(NSLOCTEXT("OpenWater","Layers","Change submerged mesh"),!Water->GetWorld()->IsGameWorld());
    Water->Modify();
    const bool Changed=Enabled ? Water->SetSubmergedMesh(Mesh,Slot,FLinearColor(Red,Green,Blue,Opacity),Texture,ImageScale) :
        Water->RemoveSubmergedMesh(Mesh,Slot);
    if (!Changed)
    {
        Edit.Cancel();
        return Failure(!Enabled ? TEXT("Mesh slot is not registered.") :
            TEXT("Use a free mesh slot, nonnegative RGB, opacity in [0,1], imageScale in [1,8] and an optional sRGB Texture2D. Active layers require deferred rendering."));
    }
    return Report(Water);
}

FWaterReport UOpenWaterToolset::SetWaterBuoyancy(const FString& Id,const FString& ActorPath,
    const TArray<FOpenWaterSphere>& Spheres)
{
    auto* Water=FindWater(Id);
    if (!Water) return Report(nullptr);
    auto* Body=FindWorldActor(Water->GetWorld(),ActorPath);
    if (!Body) return Failure(TEXT("Specify the full path of an actor in the active world."));
    auto* Buoyancy=Water->Buoyancy.Get();
    FScopedTransaction Edit(NSLOCTEXT("OpenWater","Float","Change OpenWater buoyancy"),!Water->GetWorld()->IsGameWorld());
    Buoyancy->Modify();
    const bool Changed=Spheres.IsEmpty() ? Buoyancy->RemoveBuoyantBody(Body) : Buoyancy->SetBuoyantBody(Body,Spheres);
    if (!Changed)
    {
        Edit.Cancel();
        return Failure(Spheres.IsEmpty() ? TEXT("Body is not registered.") :
            TEXT("Use a separate actor with a primitive root and radii of 0.01 to 10 m. Limit the domain to 64 spheres."));
    }
    return Report(Water);
}

TArray<FString> UOpenWaterToolset::ListWaterCheckpoints()
{
    return OpenWater::Slots::List();
}

FWaterReport UOpenWaterToolset::SaveWaterCheckpoint(const FString& Id,const FString& Slot,bool Replace)
{
    auto* Actor=FindWater(Id);
    if (!Actor) return Report(nullptr);
    const FString File=OpenWater::Slots::File(Slot);
    if (File.IsEmpty()) return Failure(TEXT("Use 1-48 lowercase ASCII letters, digits, '-' or '_' for the slot."));
    if (!Replace && IFileManager::Get().FileExists(*File))
        return Failure(TEXT("Slot exists. Choose a new slot or explicitly set Replace."));
    TArray<uint8> Bytes;
    if (!Actor->CaptureWaterCheckpoint(Bytes))
        return Failure(TEXT("Cannot capture water. Pause and retry if a compute batch is pending."));
    if (!OpenWater::Slots::Write(File,Bytes,Replace)) return Failure(TEXT("Cannot write the water checkpoint."));
    return Report(Actor);
}

FWaterReport UOpenWaterToolset::LoadWaterCheckpoint(const FString& Id,const FString& Slot)
{
    auto* Actor=FindWater(Id);
    if (!Actor) return Report(nullptr);
    const FString File=OpenWater::Slots::File(Slot);
    if (File.IsEmpty()) return Failure(TEXT("Use 1-48 lowercase ASCII letters, digits, '-' or '_' for the slot."));
    TArray<uint8> Bytes;
    if (!OpenWater::Slots::Read(File,Bytes)) return Failure(TEXT("Missing, oversized or unreadable checkpoint."));
    const bool bEditor=!Actor->GetWorld()->IsGameWorld();
    FScopedTransaction Edit(NSLOCTEXT("OpenWater","Load","Load OpenWater checkpoint"),bEditor);
    if (bEditor) Actor->Modify(false);
    if (!Actor->RestoreWaterCheckpoint(Bytes))
    {
        Edit.Cancel();
        return Failure(TEXT("Invalid or incompatible water checkpoint. Domain unchanged."));
    }
    if (bEditor) Actor->MarkPackageDirty();
    return Report(Actor);
}

FWaterReport UOpenWaterToolset::ControlWater(const FString& Id,const FString& Action,float Seconds)
{
    auto* Actor=FindWater(Id);
    if (!Actor) return Report(nullptr);
    if (Action==TEXT("step") && Seconds>0 && Seconds<=1) Actor->AdvanceWater(Seconds);
    else if (Action==TEXT("resident") || Action==TEXT("diagnostic"))
    {
        if (!Actor->SetResidentSurface(Action==TEXT("resident"))) return Failure(TEXT("Surface backend unavailable."));
        if (Action==TEXT("diagnostic") && Actor->bPortableSurface) Actor->SetPortableSurface(false);
    }
    else if (Action==TEXT("ray_mesh") || Action==TEXT("procedural"))
    {
        if (!Actor->SetRayTracingSurface(Action==TEXT("ray_mesh")))
            return Failure(TEXT("Start the resident surface and enable hardware ray tracing with static mesh WPO."));
    }
    else if (Action==TEXT("portable"))
    {
        if (!Actor->SetPortableSurface(true)) return Failure(TEXT("Check the portable material and remove any custom water override."));
    }
    else if (Action==TEXT("gpu_step"))
    {
        if (!Actor->AdvanceResident(Seconds)) return Failure(TEXT("Enable resident first and use 0 to 1 seconds."));
    }
    else if (Action==TEXT("cancel_probe")) Actor->CancelWaterProbes();
    else if (Action==TEXT("cancel_trace")) Actor->CancelWaterTraces();
    else if (Action==TEXT("sync"))
    {
        if (!Actor->SyncWaterSnapshot()) return Failure(TEXT("GPU snapshot unavailable."));
    }
    else if (Action==TEXT("break") && Actor->Preset<=EOpenWaterPreset::Breach) Actor->BreakSink();
    else if (Action==TEXT("reset")) Actor->ResetWater();
    else if (Action==TEXT("play") || Action==TEXT("pause")) Actor->bRunning=Action==TEXT("play");
    else return Failure(TEXT("Invalid action, duration or incompatible preset."));
    return Report(Actor);
}

FWaterReport UOpenWaterToolset::ImpulseWater(const FString& Id,float U,float V,float RadiusMetres,float SpeedMetresPerSecond)
{
    auto* Actor=FindWater(Id);
    if (!Actor || !Actor->AddWaterImpulse(U,V,RadiusMetres,SpeedMetresPerSecond))
        return Failure(TEXT("Check Id, UV, radius between one cell and domain width, and nonzero speed up to 4 m/s."));
    return Report(Actor,U,V);
}

FWaterReport UOpenWaterToolset::ImpulseWaterAlongSegment(const FString& Id,const FOpenWaterSegment& Segment,
    float RadiusMetres,float SpeedMetresPerSecond)
{
    auto* Actor=FindWater(Id);
    if (!Actor || !Actor->AddWaterImpulseAlongSegment(Segment,RadiusMetres,SpeedMetresPerSecond))
        return Failure(TEXT("Check domain, pose, segment, radius and nonzero speed up to 4 m/s."));
    return Report(Actor);
}

FWaterReport UOpenWaterToolset::StartWaterWake(const FString& Id,float StartU,float StartV,float EndU,float EndV,
    float DurationSeconds,float LengthMetres,float BeamMetres,float HeadMetres)
{
    auto* Actor=FindWater(Id);
    if (!Actor || !Actor->StartWaterWake(StartU,StartV,EndU,EndV,DurationSeconds,LengthMetres,BeamMetres,HeadMetres))
        return Failure(TEXT("Check Id, UVs, speed <=20 m/s, beam >=4 cells, length >=beam, positive head <=half the beam and no active track."));
    return Report(Actor,StartU,StartV);
}

FWaterReport UOpenWaterToolset::PourWater(const FString& Id,float U,float V,float DropMetres,float SpeedMetresPerSecond,
    float WidthMetres,float LitresPerSecond,float DurationSeconds,float ReceivingPlaneMetres)
{
    auto* Actor=FindWater(Id);
    if (!Actor || !Actor->StartWaterPour(U,V,DropMetres,SpeedMetresPerSecond,WidthMetres,LitresPerSecond,DurationSeconds,ReceivingPlaneMetres))
        return Failure(TEXT("Check Id, positive source settings, space for the landing or a pour still in progress."));
    const auto UV=Actor->GetWaterStats().PourImpactUV;
    return Report(Actor,float(UV.X),float(UV.Y));
}

FWaterReport UOpenWaterToolset::SetMobileDistortion(const FString& Id,bool Enabled)
{
    auto* Actor=FindWater(Id);
    if (!Actor) return Failure(TEXT("Unknown water domain."));
    Actor->SetMobileDistortion(Enabled);
    return Report(Actor);
}

FWaterReport UOpenWaterToolset::SetWindWaves(const FString& Id,float MaxHeightMetres)
{
    auto* Actor=FindWater(Id);
    if (!Actor || !Actor->SetWindWaves(MaxHeightMetres))
        return Failure(TEXT("Check Id and visual wind height from 0 to 0.12 m."));
    return Report(Actor);
}

FWaterReport UOpenWaterToolset::SetRainRipples(const FString& Id,float MillimetresPerHour)
{
    auto* Actor=FindWater(Id);
    if (!Actor || !Actor->SetRainRipples(MillimetresPerHour))
        return Failure(TEXT("Check Id and rain ring intensity from 0 to 500 mm/h."));
    return Report(Actor);
}

FWaterReport UOpenWaterToolset::AddRainfall(const FString& Id,float Millimetres)
{
    auto* Actor=FindWater(Id);
    if (!Actor || !Actor->AddRainfall(Millimetres))
        return Failure(TEXT("Check Id, outstanding work and rainfall depth from 0 to 100 mm."));
    return Report(Actor);
}

FWaterReport UOpenWaterToolset::SetOceanEdge(const FString& Id,bool Enabled,float MeanMetres,
    float AmplitudeMetres,float PeriodSeconds)
{
    auto* Actor=FindWater(Id);
    if (!Actor || !Actor->SetOceanEdge(Enabled,MeanMetres,AmplitudeMetres,PeriodSeconds))
        return Failure(TEXT("Check Id, mean level within +/-10000 m, amplitude 0-100 m and period 0.5-86400 s."));
    return Report(Actor);
}

FWaterReport UOpenWaterToolset::SetSurfaceReconstruction(const FString& Id,bool Enabled)
{
    auto* Actor=FindWater(Id);
    if (!Actor) return Failure(TEXT("Unknown domain. Call ListWater."));
    FScopedTransaction Edit(NSLOCTEXT("OpenWater","SurfaceReconstruction","Change water solver"),!Actor->GetWorld()->IsGameWorld());
    Actor->Modify();
    Actor->SetSurfaceReconstruction(Enabled);
    return Report(Actor);
}

FWaterReport UOpenWaterToolset::SetBreakingWaves(const FString& Id,bool Enabled,bool DrawSpray)
{
    auto* Actor=FindWater(Id);
    if (!Actor) return Failure(TEXT("Unknown domain. Call ListWater."));
    FScopedTransaction Edit(NSLOCTEXT("OpenWater","Breakers","Change breaking waves"),!Actor->GetWorld()->IsGameWorld());
    Actor->Modify();
    if (!Actor->SetBreakingWaves(Enabled,DrawSpray))
    {
        Edit.Cancel();
        return Failure(TEXT("Configure the grid before enabling breakers."));
    }
    return Report(Actor);
}

FWaterReport UOpenWaterToolset::SetWaterSides(const FString& Id,bool Enabled)
{
    auto* Actor=FindWater(Id);
    if (!Actor) return Report(nullptr);
    FScopedTransaction Edit(NSLOCTEXT("OpenWater","Sides","Change tank sides"),!Actor->GetWorld()->IsGameWorld());
    Actor->Modify();
    if (!Actor->SetWaterSides(Enabled))
    {
        Edit.Cancel();
        return Failure(TEXT("Could not build the resident water sides."));
    }
    return Report(Actor);
}

FWaterReport UOpenWaterToolset::SetContainerMotion(const FString& Id,float AccelerationX,float AccelerationY,
    float YawRateRadians,float YawAccelerationRadians)
{
    auto* Actor=FindWater(Id);
    if (!Actor) return Report(nullptr);
    if (!Actor->SetContainerMotion(FVector2D(AccelerationX,AccelerationY),YawRateRadians,YawAccelerationRadians))
        return Failure(TEXT("The grid and finite local accelerations are required."));
    return Report(Actor);
}

FWaterReport UOpenWaterToolset::SetWaveMaker(const FString& Id,float PeakAcceleration,float PeriodSeconds,
    float BandMetres,float PhaseLag)
{
    auto* Actor=FindWater(Id);
    if (!Actor || !Actor->SetWaveMaker(PeakAcceleration,PeriodSeconds,BandMetres,PhaseLag))
        return Failure(TEXT("Check Id, acceleration 0-8, period 0.5-30 s, band from two cells to half the grid, lag within +/-2 pi."));
    return Report(Actor);
}

FWaterReport UOpenWaterToolset::DrainWaterTo(const FString& Id,const FString& ReceiverId,FVector2D InletUV,FVector2D ExitUV,
    float Seconds,float SillMetres,float DiameterMetres,float DischargeCoefficient,int32 AdvanceSlices)
{
    auto* Source=FindWater(Id);
    auto* Target=FindWater(ReceiverId);
    if (!Source || !Target || Source==Target) return Failure(TEXT("Choose two distinct domains from ListWater."));
    if (!Source->DrainWaterTo(Target,InletUV,ExitUV,Seconds,SillMetres,DiameterMetres,DischargeCoefficient,AdvanceSlices))
        return Failure(TEXT("Check matching CPU or resident modes, UVs, 0 < seconds and coefficient <= 1, diameter up to 16 cells. AdvanceSlices 1..16 requires resident mode and allows a closed valve (coefficient 0)."));
    return Report(Source,float(InletUV.X),float(InletUV.Y));
}

FWaterReport UOpenWaterToolset::PaintFlow(const FString& Id,float U,float V,float Radius,float MetresPerSecond)
{
    auto* Actor=FindWater(Id);
    if (!Actor || !Actor->SetFlow(U,V,Radius,MetresPerSecond)) return Failure(TEXT("Invalid Id or empty/invalid brush."));
    return Report(Actor,U,V);
}

FWaterReport UOpenWaterToolset::SetWaterDischarge(const FString& Id,float U,float V,float RadiusMetres,float LitresPerSecond)
{
    auto* Actor=FindWater(Id);
    if (!Actor || !Actor->SetWaterDischarge(U,V,RadiusMetres,LitresPerSecond))
        return Failure(TEXT("Check Id, UV, positive radius in metres and finite L/s. Widen the disk if a depth rate exceeds 2 m/s."));
    return Report(Actor,U,V);
}

FWaterReport UOpenWaterToolset::SetWaterPreview(const FString& Id,bool UseGPU,float Red,float Green,float Blue)
{
    auto* Actor=FindWater(Id);
    if (!Actor || !(Red>=0 && Red<=1 && Green>=0 && Green<=1 && Blue>=0 && Blue<=1))
        return Failure(TEXT("Invalid Id or RGB outside [0,1]."));
    const FScopedTransaction Edit(NSLOCTEXT("OpenWater","Preview","Change water preview"), !Actor->GetWorld()->IsGameWorld());
    Actor->Modify();
    if (!UseGPU && !Actor->SetResidentSurface(false)) return Failure(TEXT("CPU handoff failed."));
    Actor->bUseGPU=UseGPU;
    Actor->SetLiquidTint(FLinearColor(Red,Green,Blue));
    return Report(Actor);
}

FWaterReport UOpenWaterToolset::LoadWaterTerrain(const FString& Id,int32 Width,float Spacing,float Level,
    const TArray<float>& Elevations,int32 Rows)
{
    auto* Actor=FindWater(Id);
    if (!Actor) return Failure(TEXT("Unknown domain. Call ListWater."));
    FScopedTransaction Edit(NSLOCTEXT("OpenWater","LoadTerrain","Load water terrain"), !Actor->GetWorld()->IsGameWorld());
    Actor->Modify();
    if (!Actor->LoadTerrain(Width,Spacing,Level,Elevations,Rows))
    {
        Edit.Cancel();
        return Failure(TEXT("Check grid dimensions, elevation count, spacing (0.01-10 m), level and elevations (within 10000 m)."));
    }
    return Report(Actor);
}

FWaterReport UOpenWaterToolset::BakeWaterTerrain(const FString& Id,float Spacing,float Level,float HalfRange)
{
    return BakeWaterLayer(Id,Spacing,Level,-HalfRange,HalfRange,{});
}

FWaterReport UOpenWaterToolset::BakeWaterLayer(const FString& Id,float Spacing,float Level,
    float BottomMetres,float TopMetres,const TArray<AActor*>& IgnoredActors)
{
    auto* Actor=FindWater(Id);
    if (!Actor || !(Spacing>=.01f && Spacing<=10 && FMath::Abs(Level)<=10000 &&
        BottomMetres>=-1000 && TopMetres<=1000 && BottomMetres<TopMetres))
        return Failure(TEXT("Check domain, spacing [0.01,10], level and increasing local Z limits within [-1000,1000] metres."));
    FScopedTransaction Edit(NSLOCTEXT("OpenWater","Terrain","Bake water terrain"), !Actor->GetWorld()->IsGameWorld());
    Actor->Modify();
    const float OldSpacing=Actor->CellMetres, OldLevel=Actor->WaterLevelMetres;
    Actor->CellMetres=Spacing;
    Actor->WaterLevelMetres=Level;
    if (!Actor->SampleTerrainLayer(BottomMetres,TopMetres,IgnoredActors))
    {
        Actor->CellMetres=OldSpacing;
        Actor->WaterLevelMetres=OldLevel;
        Edit.Cancel();
        return Failure(TEXT("Check collision coverage, ignored actors, unit scale, upright Z and at most 49152 cells. Start traces above the floor."));
    }
    return Report(Actor);
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Components/BoxComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "TextureResource.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterToolTest,"OpenWater.Editor.Tools",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWaterToolTest::RunTest(const FString&)
{
    using T = UOpenWaterToolset;
    TestTrue(TEXT("Registered"), UToolsetRegistry::IsToolsetClassRegistered(T::StaticClass()));
    const FString Schema = UToolsetRegistry::GetToolsetJsonSchema(T::StaticClass());
    TestTrue(TEXT("Schema"),Schema.Contains(TEXT("CreateWater"), ESearchCase::IgnoreCase) || Schema.Contains(TEXT("create_water")));
    TestFalse(TEXT("Reject invalid scene"),T::CreateWater(TEXT("unknown")).Error.IsEmpty());
    const auto R=T::CreateWater(TEXT("sink"),64,0,0,50000);
    if (!TestTrue(TEXT("Created"),R.Error.IsEmpty())) return false;
    TestTrue(TEXT("Break"),T::ControlWater(R.Id,TEXT("break")).Stats.bBroken);
    TestTrue(TEXT("Step"),T::ControlWater(R.Id,TEXT("step"),0.25f).Stats.Seconds>0.2);
    TestTrue(TEXT("Spill"),T::InspectWater(R.Id,0.64f,0.5f).DepthMetres>0);
    TestTrue(TEXT("Reset"),T::ConfigureWater(R.Id,TEXT("lake")).Stats.Seconds==0);
    TestTrue(TEXT("Open ocean"),T::SetOceanEdge(R.Id,true,.88f,.1f,7).Stats.bOpenOcean);
    TestFalse(TEXT("Refuse invalid tide"),T::SetOceanEdge(R.Id,true,0,-.1f).Error.IsEmpty());
    TestEqual(TEXT("Keep prior tide"),T::InspectWater(R.Id).OceanPeriodSeconds,7.f);
    TestFalse(TEXT("Close ocean"),T::SetOceanEdge(R.Id,false).Stats.bOpenOcean);
    TestFalse(TEXT("Reject thin wake"),T::StartWaterWake(R.Id,.25f,.5f,.75f,.5f,2,2,.025f,.01f).Error.IsEmpty());
    TestTrue(TEXT("Accept track"),T::StartWaterWake(R.Id,.25f,.5f,.75f,.5f,2,2.4f,1,.24f).Stats.bWakeActive);
    TestFalse(TEXT("Reject simultaneous track"),T::StartWaterWake(R.Id,.25f,.5f,.75f,.5f,2,2.4f,1,.24f).Error.IsEmpty());
    TestFalse(TEXT("Clear wake"),T::ControlWater(R.Id,TEXT("reset")).Stats.bWakeActive);
    TestEqual(TEXT("Rotating tank"),T::SetContainerMotion(R.Id,.8f,.2f,1.f,.6f).YawRateRadians,1.f);
    TestEqual(TEXT("Local acceleration"),T::InspectWater(R.Id).AccelerationX,.8f);
    TestEqual(TEXT("Release forcing"),T::SetContainerMotion(R.Id).YawRateRadians,0.f);
    TestFalse(TEXT("Reject narrow wave strip"),T::SetWaveMaker(R.Id,1,3,.1f).Error.IsEmpty());
    TestFalse(TEXT("First order by default"),T::InspectWater(R.Id).Stats.bReconstructSurface);
    TestTrue(TEXT("Reconstruct wet slopes"),T::SetSurfaceReconstruction(R.Id,true).Stats.bReconstructSurface);
    TestFalse(TEXT("Disable reconstruction"),T::SetSurfaceReconstruction(R.Id,false).Stats.bReconstructSurface);
    TestTrue(TEXT("Enable breakers"),T::SetBreakingWaves(R.Id,true).Stats.bBreakingWaves);
    TestFalse(TEXT("Disable breakers"),T::SetBreakingWaves(R.Id,false).Stats.bBreakingWaves);
    TestTrue(TEXT("Wave maker"),T::SetWaveMaker(R.Id,2,3,3,.35f).WaveAcceleration==2);
    TestTrue(TEXT("Wave phase"),T::InspectWater(R.Id).WavePhaseLag==.35f);
    TestTrue(TEXT("Disable wave maker"),T::SetWaveMaker(R.Id,0).WaveAcceleration==0);
    TestTrue(TEXT("Source"),T::PaintFlow(R.Id,0.1f,0.5f,0.1f,0.1f).Error.IsEmpty());
    TestTrue(TEXT("Added"),T::ControlWater(R.Id,TEXT("step")).Stats.AddedLitres>0);
    TestTrue(TEXT("Preview"),T::SetWaterPreview(R.Id,false,0.1f,0.4f,0.6f).Error.IsEmpty());
    auto* Actor=FindWater(R.Id);
    TArray<float> Bed;
    Bed.Init(0.25f,32*24);
    TestFalse(TEXT("Reject wrong size"),Actor->LoadTerrain(64,0.1f,0.5f,Bed));
    TestTrue(TEXT("Custom terrain"),Actor->LoadTerrain(32,0.1f,0.5f,Bed));
    TestTrue(TEXT("Custom litres"),FMath::Abs(Actor->GetWaterStats().Litres-1920)<0.01);
    TestTrue(TEXT("Paint 20 L/s"),T::SetWaterDischarge(R.Id,.5f,.5f,.26f,20).Error.IsEmpty());
    TestFalse(TEXT("Reject excess flow"),T::SetWaterDischarge(R.Id,.5f,.5f,.26f,-2000).Error.IsEmpty());
    TestTrue(TEXT("Source intact after rejection"),
        FMath::Abs(T::ControlWater(R.Id,TEXT("step"),.05f).Stats.AddedLitres-1)<.001);
    TestTrue(TEXT("Clear total flow"),T::SetWaterDischarge(R.Id,.5f,.5f,.26f,0).Error.IsEmpty());
    TestTrue(TEXT("Stopped source"),
        FMath::Abs(T::ControlWater(R.Id,TEXT("step"),.05f).Stats.AddedLitres-1)<.001);
    Actor->ResetWater();
    TestTrue(TEXT("Custom reset"),Actor->SampleWater(0,0).X==0.25);
    FActorSpawnParameters Params;
    Params.ObjectFlags=RF_Transient;
    AActor* Floor=Actor->GetWorld()->SpawnActor<AActor>(Params);
    UBoxComponent* Box=NewObject<UBoxComponent>(Floor);
    Floor->SetRootComponent(Box);
    Box->SetBoxExtent(FVector(200,200,10));
    Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Box->SetCollisionResponseToAllChannels(ECR_Block);
    Box->SetWorldLocation(Actor->GetActorLocation()-FVector(0,0,35));
    Box->RegisterComponent();
    const auto Baked=T::BakeWaterTerrain(R.Id,0.1f,0,1);
    TestTrue(TEXT("Collision bake"),Baked.Error.IsEmpty() && FMath::Abs(Baked.BedMetres+0.25)<0.001);
    TestFalse(TEXT("Partial coverage rejected"),T::BakeWaterTerrain(R.Id,1,0,1).Error.IsEmpty());
    TestTrue(TEXT("Original bake intact"),Actor->CellMetres==0.1f && Actor->BedMetres.Num()==768);
    Actor->Configure(EOpenWaterPreset::Breach,64);
    Actor->MaxResidentSteps=1;
    const auto Requested=T::SetUnderwaterView(R.Id,true);
    TestTrue(TEXT("No underwater rendering on diagnostic geometry"),Requested.UnderwaterEnabled && !Requested.UnderwaterActive);
    if (Actor->SetResidentSurface(true))
    {
        TestTrue(TEXT("Activate underwater rendering"),T::InspectWater(R.Id).UnderwaterActive);
        TestTrue(TEXT("Repeat active request"),T::SetUnderwaterView(R.Id,true).UnderwaterActive);
        const auto Portable=T::ControlWater(R.Id,TEXT("portable"));
        TestTrue(TEXT("Handoff view to the CPU mesh"),Portable.PortableActive && Portable.UnderwaterActive && !Portable.Stats.bResident);
        TestFalse(TEXT("Release portable view"),T::SetUnderwaterView(R.Id,false).UnderwaterActive);
        TestTrue(TEXT("Enable portable view while paused"),T::SetUnderwaterView(R.Id,true).UnderwaterActive);
        TestTrue(TEXT("Switch directly to resident view"),T::ControlWater(R.Id,TEXT("resident")).UnderwaterActive);
        TestFalse(TEXT("Release view in diagnostic mode"),T::ControlWater(R.Id,TEXT("diagnostic")).UnderwaterActive);
        TestTrue(TEXT("Restore view after handoff"),T::ControlWater(R.Id,TEXT("resident")).UnderwaterActive);
        TestFalse(TEXT("Disable underwater rendering"),T::SetUnderwaterView(R.Id,false).UnderwaterActive);
        TestFalse(TEXT("Reject excess displacement"),T::SetWindWaves(R.Id,.2f).Error.IsEmpty());
        TestTrue(TEXT("Visual wind waves"),T::SetWindWaves(R.Id,.05f).WindHeightMetres==.05f);
        TestFalse(TEXT("Reject negative rain"),T::AddRainfall(R.Id,-1).Error.IsEmpty());
        TestFalse(TEXT("Reject excessive ring rate"),T::SetRainRipples(R.Id,501).Error.IsEmpty());
        TestTrue(TEXT("Rain rings respond"),T::SetRainRipples(R.Id,12).RainMmPerHour==12);
        TestFalse(TEXT("Reject bad optics"),T::SetWaterOptics(R.Id,-.001f,0,0,0,0,0).Error.IsEmpty());
        const auto Stream=T::SetWaterConstituents(R.Id,1.5f,.5f);
        TestTrue(TEXT("Forest stream per centimetre"),Stream.Error.IsEmpty() && FMath::IsNearlyEqual(Stream.Absorption.B,.01448f,2.e-4f) &&
            Stream.Absorption.B>4*Stream.Absorption.R && Actor->bRefractedPath);
        TestFalse(TEXT("Reject negative organics"),T::SetWaterConstituents(R.Id,-1.f,.5f).Error.IsEmpty());
        TestTrue(TEXT("Keep optics after a refused edit"),Actor->Absorption==Stream.Absorption && Actor->Scattering==Stream.Scattering);
        TestTrue(TEXT("Absorption updated"),T::SetWaterOptics(R.Id,.02f,.01f,.01f,0,0,0).Absorption.R==.02f);
        TestFalse(TEXT("Raw optics keep the engine path"),Actor->bRefractedPath);
        TestTrue(TEXT("Invalid UV refused"),Actor->RequestWaterProbes({FVector2D(0,-1)})==0);
        TArray<FVector2D> Points;
        Points.Init(FVector2D(.5,.5),65);
        TestTrue(TEXT("Refuse too many probes"),Actor->RequestWaterProbes(Points)==0);
        const int32 Ticket=T::ProbeWater(R.Id).Ticket;
        TestTrue(TEXT("One outstanding batch"),Ticket>0 && T::ProbeWater(R.Id).Ticket==0);
        T::ControlWater(R.Id,TEXT("cancel_probe"));
        TestFalse(TEXT("Discard stale probe"),T::ProbeWater(R.Id,Ticket).Error.IsEmpty());
        TestTrue(TEXT("Schedule past the break with a tiny budget"),Actor->AdvanceResident(.8f));
        TestTrue(TEXT("Read clock before breach"),Actor->SyncWaterSnapshot());
        TestTrue(TEXT("Budget limited clock"),Actor->GetWaterStats().Seconds<.5);
        TestFalse(TEXT("No early breach when running behind"),Actor->GetWaterStats().bBroken);
        TestTrue(TEXT("Wall remains closed"),Actor->SampleWater(.58f,.5f).W>.2);
        Actor->MaxResidentSteps=64;
        for (int32 I=0;I<20;++I) Actor->AdvanceResident(.05f);
        TestTrue(TEXT("Read clock after breach"),Actor->SyncWaterSnapshot());
        TestTrue(TEXT("Breach follows simulated clock"),Actor->GetWaterStats().bBroken);
        TestTrue(TEXT("Breach reaches floor"),Actor->SampleWater(.64f,.5f).X>0);

        Bed.Init(-.18f,64*48);
        Actor->LoadTerrain(64,.125f,0,Bed);
        Actor->AdvanceResident(0);
        auto ReadFoam=[this,Actor](int32 MinX=0,int32 MaxX=64)
        {
            TArray<FFloat16Color> Pixels;
            auto* Target=Actor->SurfaceHistory->GameThread_GetRenderTargetResource();
            if (!Target->ReadFloat16Pixels(Pixels) || Pixels.Num()!=64*48)
            {
                AddError(TEXT("Surface history readback failed"));
                return -1.f;
            }
            float Peak=0;
            for (int32 I=0;I<Pixels.Num();++I)
            {
                const auto& C=Pixels[I];
                const float Foam=C.R.GetFloat();
                if (!(Foam>=0 && Foam<=1 && C.G.GetFloat()>=0 && C.G.GetFloat()<=1 &&
                    FMath::IsFinite(C.B.GetFloat()) && FMath::IsFinite(C.A.GetFloat())))
                {
                    AddError(TEXT("Surface history out of bounds"));
                    return -1.f;
                }
                if (I%64>=MinX && I%64<MaxX) Peak=FMath::Max(Peak,Foam);
            }
            return Peak;
        };
        const auto ReadAir=[this,Actor]()
        {
            // Vulkan has no color conversion for two half floats. Copy the raw texels.
            FVector2f Peak(-1,-1);
            auto* Target=Actor->EntrainedAir->GameThread_GetRenderTargetResource();
            ENQUEUE_RENDER_COMMAND(ReadEntrainedAir)([Target,&Peak](FRHICommandListImmediate& RHI)
            {
                FRHITexture* Texture=Target->GetRenderTargetTexture();
                FRHIGPUTextureReadback Readback(TEXT("OpenWater.AirTest"));
                RHI.Transition(FRHITransitionInfo(Texture,ERHIAccess::SRVMask,ERHIAccess::CopySrc));
                Readback.EnqueueCopy(RHI,Texture);
                RHI.Transition(FRHITransitionInfo(Texture,ERHIAccess::CopySrc,ERHIAccess::SRVMask));
                RHI.SubmitAndBlockUntilGPUIdle();
                int32 Pitch=0,Rows=0;
                const auto* Texels=static_cast<const FFloat16*>(Readback.Lock(Pitch,&Rows));
                if (!Texels) return;
                bool bValid=Pitch>=64 && Rows>=48;
                FVector2f Most(0,0);
                for (int32 Y=0;bValid && Y<48;++Y)
                for (int32 X=0;X<64;++X)
                {
                    const float Coarse=Texels[2*(Y*Pitch+X)].GetFloat(), Fine=Texels[2*(Y*Pitch+X)+1].GetFloat();
                    if (!(Coarse>=0 && Fine>=0 && Coarse+Fine<64)) { bValid=false; break; }
                    Most=FVector2f(FMath::Max(Most.X,Coarse),FMath::Max(Most.Y,Fine));
                }
                Readback.Unlock();
                if (bValid) Peak=Most;
            });
            FlushRenderingCommands();
            if (Peak.X<0) AddError(TEXT("Entrained air missing or out of bounds"));
            return Peak;
        };
        TestTrue(TEXT("Still water starts clear"),ReadFoam()==0 && ReadAir().IsZero());
        TestTrue(TEXT("Pulse applied"),T::ImpulseWater(R.Id,.5f,.5f,1.1f,2.f).Error.IsEmpty());
        for (int32 I=0;I<5;++I) Actor->AdvanceResident(1.f/30);
        const float Crest=ReadFoam();
        const FVector2f Stirred=ReadAir();
        TestTrue(TEXT("Compressive wave creates foam"),Crest>.03f);
        for (int32 I=0;I<105;++I) Actor->AdvanceResident(1.f/30);
        const FVector2f Rested=ReadAir();
        // Bubbles keep feeding the raft. Wait for them before timing its decay.
        for (int32 I=0;I<60;++I) Actor->AdvanceResident(1.f/30);
        const float Settled=ReadFoam();
        AddInfo(FString::Printf(TEXT("Crest foam %.6f, remaining %.6f"),Crest,Settled));
        AddInfo(FString::Printf(TEXT("Crest bubbles %.6f %.6f, remaining %.6f %.6f"),Stirred.X,Stirred.Y,Rested.X,Rested.Y));
        TestTrue(TEXT("Crest entrains bubbles"),Stirred.X>.01f && Stirred.Y>.01f);
        TestTrue(TEXT("Coarse bubbles surface first"),Rested.Y<Stirred.Y && Rested.X*Stirred.Y<=Rested.Y*Stirred.X);
        TestTrue(TEXT("Foam fades"),Settled>=0 && Settled<Crest*.25);
        TestTrue(TEXT("Read volume"),Actor->SyncWaterSnapshot());
        TestTrue(TEXT("No foam mass feedback"),FMath::Abs(Actor->GetWaterStats().ErrorLitres)<.2);
        Actor->ResetWater();
        Actor->AdvanceResident(0);
        TestTrue(TEXT("Reset clears history"),ReadFoam()==0 && ReadAir().IsZero());
        // A fast passage must leave aeration astern, with no production ahead
        // of the moving field. Compare a deep, flat basin with the dry case.
        TArray<float> Channel;
        Channel.Init(-1.2f,64*48);
        Actor->LoadTerrain(64,.125f,0,Channel);
        TestTrue(TEXT("Pressurize channel"),Actor->StartWaterWake(.25f,.5f,.75f,.5f,1,2.4f,1,.24f));
        for (int32 I=0;I<24;++I) Actor->AdvanceResident(1.f/32);
        const float Trail=ReadFoam(17,27),Ahead=ReadFoam(56,64);
        AddInfo(FString::Printf(TEXT("Wake foam trail %.6f, ahead %.6f"),Trail,Ahead));
        TestTrue(TEXT("Wake leaves a trail"),Trail>.2f && Ahead==0);
        TestTrue(TEXT("Check wake volume"),Actor->SyncWaterSnapshot() && FMath::Abs(Actor->GetWaterStats().ErrorLitres)<.2);
        Channel.Init(0,64*48);
        Actor->LoadTerrain(64,.125f,0,Channel);
        TestTrue(TEXT("Dry passage"),Actor->StartWaterWake(.25f,.5f,.75f,.5f,1,2.4f,1,.24f));
        for (int32 I=0;I<8;++I) Actor->AdvanceResident(1.f/32);
        TestTrue(TEXT("No dry wake"),ReadFoam()==0);
        Actor->LoadTerrain(64,.125f,0,Bed);
        Actor->AdvanceResident(0);
        TestFalse(TEXT("Reject pour outside pool"),T::PourWater(R.Id,.99f,.5f,1,2,1,300,.6f).Error.IsEmpty());
        const auto Pour=T::PourWater(R.Id,.2f,.5f,1,2,1,300,.6f);
        TestTrue(TEXT("Accept pour"),Pour.Error.IsEmpty() && FMath::Abs(Pour.Stats.PourStoredLitres-180)<.001);
        TestFalse(TEXT("Reject overlapping pour"),T::PourWater(R.Id,.2f,.5f,1,2,1,300,.6f).Error.IsEmpty());
        for (int32 I=0;I<7;++I) Actor->AdvanceResident(.05f);
        TestTrue(TEXT("No foam mid-flight"),ReadFoam()==0 && ReadAir().IsZero());
        if (!TestTrue(TEXT("Read mid-flight"),Actor->SyncWaterSnapshot())) return false;
        const auto Aloft=Actor->GetWaterStats();
        TestTrue(TEXT("Pour in flight"),FMath::Abs(Aloft.PourAirborneLitres-105)<.001 && Aloft.AddedLitres==0);
        for (int32 I=0;I<6;++I) Actor->AdvanceResident(.05f);
        TestTrue(TEXT("Impact aerates pool"),ReadFoam()>.6f && ReadAir().Y>.05f);
        for (int32 I=0;I<12;++I) Actor->AdvanceResident(.05f);
        if (!TestTrue(TEXT("Read settled delivery"),Actor->SyncWaterSnapshot())) return false;
        const auto Delivered=Actor->GetWaterStats();
        TestTrue(TEXT("Pour reaches pool"),FMath::Abs(Delivered.AddedLitres-180)<.01 && Delivered.PourAirborneLitres==0);
        TestTrue(TEXT("Pour ledger"),FMath::Abs(Delivered.ErrorLitres)<.1);
        Actor->ResetWater();
        Actor->AdvanceResident(0);
        TestTrue(TEXT("Reset clears supply"),Actor->GetWaterStats().PourLandedLitres==0);
        TestTrue(TEXT("Drain entire test pool"),Actor->SetFlow(.5f,.5f,1,-1.f));
        Actor->AdvanceResident(.25f);
        const auto Wetness=[Actor]()
        {
            TArray<FFloat16Color> Pixels;
            auto* Target=Actor->SurfaceHistory->GameThread_GetRenderTargetResource();
            if (!Target->ReadFloat16Pixels(Pixels) || Pixels.Num()!=64*48) return -1.f;
            return Pixels[24*64+32].G.GetFloat();
        };
        TestTrue(TEXT("Wet mark remains after water recedes"),Wetness()>.9f);
        TestTrue(TEXT("Pool has drained"),Actor->SyncWaterSnapshot() && Actor->GetWaterStats().Litres<.001);
        for (int32 I=0;I<10;++I) Actor->AdvanceResident(.8f);
        TestTrue(TEXT("Exposed surface dries over time"),Wetness()==0);
    }
    Floor->Destroy();
    FindWater(R.Id)->Destroy();
    return true;
}
#endif
