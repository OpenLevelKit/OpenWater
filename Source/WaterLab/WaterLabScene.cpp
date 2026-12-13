#include "WaterLabScene.h"
#include "OpenWaterDomain.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureCube.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"

FWaterLabScene::FWaterLabScene(UWorld* InWorld,AOpenWaterDomain* InDomain,
    TArray<TObjectPtr<UStaticMeshComponent>>& InRocks,bool bUseFallback,bool bEvening)
    : World(InWorld),Domain(InDomain),Rocks(InRocks),bFallback(bUseFallback),bSunset(bEvening)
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

UStaticMeshComponent* FWaterLabScene::Place(UStaticMesh* Shape,UMaterialInterface* Mat,FVector Location,
    FRotator Rot,FVector Scale,bool Rock)
{
    auto* Obj=World->SpawnActor<AStaticMeshActor>(Location,Rot);
    auto* C=Obj->GetStaticMeshComponent();
    C->SetMobility(EComponentMobility::Movable);
    C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    C->SetStaticMesh(Shape);
    C->SetMaterial(0,Mat);
    C->SetWorldScale3D(Scale);
    if (Rock)
    {
        C->SetForceDisableNanite(bFallback);
        Rocks.Add(C);
    }
    return C;
}

void FWaterLabScene::Stone(FVector P,float Radius,float Height)
{
    const int32 I=Random.RandRange(0,Boulder.Num()-1);
    auto* Shape=Boulder[I];
    if (!Shape) return;
    const FVector E=Shape->GetBounds().BoxExtent;
    FVector Scale(Radius/E.X,Radius*Rand(.78f,1.35f)/E.Y,Height/E.Z);
    Place(Shape,I<6 ? RockA : RockB,P,FRotator(Rand(-16,16),Rand(0,360),Rand(-14,14)),Scale,true);
}

void FWaterLabScene::LightScene(const TCHAR* Environment,FRotator Direction,float SkyIntensity,
    float SunIntensity,FLinearColor SunColor,FLinearColor SkyScale)
{
    auto* Air=World->SpawnActor<ASkyAtmosphere>()->GetComponent();
    Air->SetSkyLuminanceFactor(SkyScale);
    auto* Sky=World->SpawnActor<ASkyLight>()->GetLightComponent();
    Sky->SetMobility(EComponentMobility::Movable);
    Sky->SourceType=SLS_SpecifiedCubemap;
    Sky->SetCubemap(SceneAsset<UTextureCube>(Environment));
    if (bSunset) Sky->SetSourceCubemapAngle(207);
    Sky->SetIntensity(SkyIntensity);
    Sky->RecaptureSky();
    auto* Sun=World->SpawnActor<ADirectionalLight>(FVector(0,0,1400),Direction);
    auto* Light=CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
    Light->SetMobility(EComponentMobility::Movable);
    Light->SetIntensity(SunIntensity);
    Light->SetAtmosphereSunLight(true);
    Light->SetLightColor(SunColor);
    Light->SetLightSourceAngle(bSunset ? 2.3f : 1.6f);
    auto* Fog=World->SpawnActor<AExponentialHeightFog>()->GetComponent();
    Fog->SetFogDensity(bSunset ? .012f : .024f);
    if (bSunset)
    {
        Fog->SetFogCutoffDistance(350000);
        Fog->SetFogMaxOpacity(.21f);
    }
    Fog->SetFogHeightFalloff(0.16f);
    Fog->SetFogInscatteringColor(bSunset ? FLinearColor(.62f,.34f,.19f) : FLinearColor(.33f,.49f,.58f));
}

int32 FWaterLabScene::GridWidth(int32 Default) const
{
    int32 W=Default;
    FParse::Value(FCommandLine::Get(),TEXT("WaterWidth="),W);
    W=FMath::Clamp(W,AOpenWaterDomain::MinResolution,AOpenWaterDomain::MaxResolution);
    const int32 H=W*3/4;
    const float Dx=24.f/W;
    UE_LOG(LogTemp,Display,TEXT("WaterLab: Grid %d x %d, cell %.6f m"),W,H,Dx);
    return W;
}
