#include "WaterLabScene.h"
#include "OpenWaterDomain.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"

FWaterLabScene::FWaterLabScene(UWorld* InWorld,AOpenWaterDomain* InDomain,bool bUseFallback)
    : World(InWorld),Domain(InDomain),bFallback(bUseFallback)
{
    for (int32 Set=1;Set<=2;++Set)
        for (int32 I=0;I<5+Set;++I)
            Boulder.Add(SceneAsset<UStaticMesh>(FString::Printf(TEXT("/Game/WaterLab/Scans/SM_rock_moss_set_0%d_%d"),Set,I)));
    RockA=Material(TEXT("rock_moss_set_01"));
    RockB=Material(TEXT("rock_moss_set_02"));
    Domain->bUseGPU=true;
    Domain->bResidentSurface=true;
    Domain->bRunning=false;
}

UMaterialInterface* FWaterLabScene::Material(const FString& Name)
{
    return SceneAsset<UMaterialInterface>(TEXT("/Game/WaterLab/Materials/M_")+Name);
}

void FWaterLabScene::Place(UStaticMesh* Shape,UMaterialInterface* Mat,FVector Location,
    FRotator Rot,FVector Scale,EGroup Group,UMaterialInterface* Leaves)
{
    // Build each mesh/material combination once. All WaterLab scenery is
    // placed in domain-local coordinates and stays fixed during playback.
    auto*& C=Batches.FindOrAdd(TPair<UStaticMesh*,UMaterialInterface*>(Shape,Mat));
    if (!C)
    {
        C=NewObject<UInstancedStaticMeshComponent>(Domain);
        C->SetupAttachment(Domain->GetRootComponent());
        C->SetMobility(EComponentMobility::Movable);
        C->SetCanEverAffectNavigation(false);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetStaticMesh(Shape);
        C->SetMaterial(0,Mat);
        if (Leaves) C->SetMaterial(1,Leaves);
        if (Group!=EGroup::Other)
        {
            C->SetForceDisableNanite(bFallback);
            (Group==EGroup::Pine ? Pines : WetProps).Add(C);
        }
    }
    C->AddInstance(FTransform(Rot,Location,Scale));
}

void FWaterLabScene::RegisterProps()
{
    int32 Instances=0;
    for (const auto& Batch : Batches)
    {
        Batch.Value->RegisterComponent();
        Instances+=Batch.Value->GetInstanceCount();
    }
    UE_LOG(LogTemp,Display,TEXT("WaterLab: Scenery %d instances in %d components"),Instances,Batches.Num());
}

void FWaterLabScene::Stone(FVector P,float Radius,float Height,const FBox2D& Channel,
                           float Turn,const FQuat& Alignment)
{
    const int32 I=Random.RandRange(0,Boulder.Num()-1);
    auto* Shape=Boulder[I];
    if (!Shape) return;
    const FVector E=Shape->GetBounds().BoxExtent;
    FVector Scale(Radius/E.X,Radius*Rand(.78f,1.35f)/E.Y,Height/E.Z);
    FRotator Rotation(Rand(-16,16),Rand(0,360),Rand(-14,14));
    Rotation.Yaw+=Turn;
    if (!Alignment.IsIdentity()) Rotation=(Alignment*Rotation.Quaternion()).Rotator();
    // Only decorative bank stones get a clearance box. Never move the
    // reefs that also define the simulation bed.
    if (Channel.bIsValid)
    {
        const FBox Bounds=Shape->GetBoundingBox().TransformBy(FTransform(Rotation,P,Scale));
        if (Bounds.Max.X>=Channel.Min.X && Bounds.Min.X<=Channel.Max.X)
            P.Y+=P.Y>0 ? FMath::Max(0.,Channel.Max.Y-Bounds.Min.Y) : FMath::Min(0.,Channel.Min.Y-Bounds.Max.Y);
    }
    Place(Shape,I<6 ? RockA : RockB,P,Rotation,Scale,EGroup::WetProp);
}

int32 FWaterLabScene::GridWidth(int32 Default,int32 Portable) const
{
    int32 W=Domain->bPortableSurface ? Portable : Default;
    FParse::Value(FCommandLine::Get(),TEXT("WaterWidth="),W);
    W=FMath::Clamp(W,AOpenWaterDomain::MinResolution,AOpenWaterDomain::MaxResolution);
    const int32 H=W*3/4;
    const float Dx=24.f/W;
    UE_LOG(LogTemp,Display,TEXT("WaterLab: Grid %d x %d, cell %.6f m"),W,H,Dx);
    return W;
}

// Integrate the actual brush grid in cubic metres per second. Withdrawal
// is a request. The solver can only remove as much water as is available.
FWaterLabScene::FFlow FWaterLabScene::MeasureFlow() const
{
    const auto& Grid=Domain->GetGrid();
    FFlow Result;
    for (float Rate : Grid.rates)
    {
        const double Q=double(Rate)*Grid.dx*Grid.dx;
        if (Q>0) Result.Supply+=Q;
        else Result.Demand-=Q;
    }
    return Result;
}
