#include "WaterLabLighting.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Engine/TextureCube.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "OpenWaterRayMesh.h"
#include "Components/StaticMeshComponent.h"

namespace
{
struct FSkySetting
{
    const TCHAR* Environment;
    FRotator Direction;
    float SkyIntensity,SunIntensity;
    FLinearColor SunColor,SkyScale;
};
const FSkySetting CreekSky={TEXT("/Game/WaterLab/Scans/monbachtal_riverbank"),
    {-38,34,0},1.25f,6.2f,{1,.84f,.64f},{4.6f,4.8f,5.f}};
const FSkySetting FallsSky={CreekSky.Environment,
    {-57,139,0},1.08f,4.5f,{1,.85f,.68f},CreekSky.SkyScale};
const FSkySetting BeachSky={TEXT("/Game/WaterLab/Scans/secluded_beach"),
    {-51,-25,0},1.1f,6.f,{1,.84f,.68f},{.62f,1.06f,1.85f}};
const FSkySetting SunsetSky={TEXT("/Game/WaterLab/Scans/qwantani_sunset_puresky"),
    {-7.4,-27,0},.56f,6.6f,{1,.525f,.23f},{1.25f,.93f,.89f}};
}

void FWaterLabLighting::Apply(UWorld* World,EWaterLabSky Preset,bool bPathStill)
{
    const bool bSunset=Preset==EWaterLabSky::Sunset;
    const bool bVisibleSky=bPathStill && Preset!=EWaterLabSky::Beach;
    const FSkySetting& Setting=bSunset ? SunsetSky : Preset==EWaterLabSky::Beach ? BeachSky :
        Preset==EWaterLabSky::Falls ? FallsSky : CreekSky;
    auto* Environment=LoadObject<UTextureCube>(nullptr,Setting.Environment);
    if (!Environment)
    {
        UE_LOG(LogTemp,Error,TEXT("Missing sky %s"),Setting.Environment);
        return;
    }
    if (!Air.IsValid())
    {
        Air=World->SpawnActor<ASkyAtmosphere>()->GetComponent();
        Sky=World->SpawnActor<ASkyLight>()->GetLightComponent();
        Sky->SetMobility(EComponentMobility::Movable);
        Sky->SourceType=SLS_SpecifiedCubemap;
        // The offline camera can see the lighting cube itself through the trees.
        if (bVisibleSky) Sky->CubemapResolution=1024;
        auto* Light=World->SpawnActor<ADirectionalLight>(FVector(0,0,1400),Setting.Direction);
        Sun=CastChecked<UDirectionalLightComponent>(Light->GetLightComponent());
        Sun->SetMobility(EComponentMobility::Movable);
        Sun->SetAtmosphereSunLight(true);
        Fog=World->SpawnActor<AExponentialHeightFog>()->GetComponent();
        Fog->SetFogHeightFalloff(.16f);
    }
    Air->SetSkyLuminanceFactor(Setting.SkyScale);
    Sky->SetCubemap(Environment);
    // Face the forest canopy in the gap above the falls.
    const float Angle=bSunset ? 207 : bVisibleSky && Preset==EWaterLabSky::Falls ? 225 : 0;
    Sky->SetSourceCubemapAngle(Angle);
    if (bVisibleSky)
        UE_LOG(LogTemp,Display,TEXT("WaterLab: Path sky resolution=%d angle=%.0f"),Sky->CubemapResolution,Angle);
    // The mobile forward path lacks the desktop indirect shadows.
    // Reduce skylight fill in the cove to keep contact shadows visible.
    const bool bMobileBeach=Preset==EWaterLabSky::Beach && World->GetFeatureLevel()<ERHIFeatureLevel::SM5;
    Sky->SetIntensity(bMobileBeach ? .407f : Setting.SkyIntensity);
    Sky->RecaptureSky();
    // Directional light actors have a default relative pitch on their light component.
    Sun->SetWorldRotation(Setting.Direction);
    Sun->SetIntensity(bMobileBeach ? 6.54f : Setting.SunIntensity);
    Sun->SetLightColor(Setting.SunColor);
    Sun->SetLightSourceAngle(bSunset ? 2.3f : 1.6f);
    Fog->SetFogDensity(bSunset ? .012f : .024f);
    Fog->SetFogCutoffDistance(bSunset ? 350000 : 0);
    Fog->SetFogMaxOpacity(bSunset ? .21f : 1.f);
    Fog->SetFogInscatteringColor(bSunset ? FLinearColor(.62f,.34f,.19f) : FLinearColor(.33f,.49f,.58f));
    if (bSunset && !SkyBox.IsValid()) AddSunsetSky(World);
    if (SkyBox.IsValid()) SkyBox->SetVisibility(bSunset);
    UE_LOG(LogTemp,Display,TEXT("WaterLab: Sky %s"),Setting.Environment);
}

FVector FWaterLabLighting::SunTravel() const
{
    return Sun.IsValid() ? Sun->GetForwardVector() : FVector::DownVector;
}

void FWaterLabLighting::AddSunsetSky(UWorld* World)
{
    auto* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/WaterLab/Materials/M_Sunset"));
    if (!Material)
    {
        UE_LOG(LogTemp,Error,TEXT("Missing WaterLab sunset material"));
        return;
    }
    // Keep the large sky bounds separate from the offshore water mesh.
    auto* Owner=World->SpawnActor<AActor>();
    auto* Source=NewObject<UProceduralMeshComponent>(Owner);
    Source->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Source->SetCastShadow(false);
    constexpr double D=610000.;
    TArray<FVector> Box={{-D,-D,-D},{D,-D,-D},{D,D,-D},{-D,D,-D},
                         {-D,-D,D},{D,-D,D},{D,D,D},{-D,D,D}};
    TArray<int32> Sides={0,2,1,0,3,2,4,5,6,4,6,7,0,1,5,0,5,4,
                         1,2,6,1,6,5,2,3,7,2,7,6,3,0,4,3,4,7};
    Source->CreateMeshSection(0,Box,Sides,{},{},{},{},false);
    auto* SkyMaterial=UMaterialInstanceDynamic::Create(Material,Owner);
    SkyMaterial->SetScalarParameterValue(TEXT("Rotation"),153.f);
    SkyMaterial->SetScalarParameterValue(TEXT("SkyGain"),.09f);
    Source->SetMaterial(0,SkyMaterial);
    if (OpenWater::CanTraceWaves())
    {
        auto* Root=NewObject<USceneComponent>(Owner);
        Owner->SetRootComponent(Root);
        Root->RegisterComponent();
        SkyBox=OpenWater::CreateRaySection(*Source,0);
        if (SkyBox.IsValid()) return;
        UE_LOG(LogTemp,Error,TEXT("Could not build the sunset ray mesh"));
        Source->SetupAttachment(Root);
    }
    else Owner->SetRootComponent(Source);
    Source->RegisterComponent();
    SkyBox=Source;
}
