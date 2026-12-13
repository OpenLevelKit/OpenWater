#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "WaterLabLighting.h"
#include <vector>
#include "WaterLabMode.generated.h"

UCLASS()
class AWaterLabMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    AWaterLabMode();
};

UCLASS()
class AWaterLabHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void BeginPlay() override;
    virtual void DrawHUD() override;
private:
    UPROPERTY() TObjectPtr<class AOpenWaterDomain> Domain;
    UPROPERTY() TObjectPtr<class ACameraActor> View;
    UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> Offshore;
    int32 Frames=0;
    int32 Shot=0;
    bool bShowcase=false;
    bool bShore=false;
    bool bInlet=false;
    bool bFalls=false;
    const TCHAR* ShowcaseName() const { return bInlet ? TEXT("Inlet") : bShore ? TEXT("Shore") : bFalls ? TEXT("Falls") : TEXT("Creek"); }
    FWaterLabLighting Lighting;
    bool bSunset=false;
    int32 WaveIndex=0;
    const TCHAR* SelectWaves(int32 Index);
    int32 CaptureFrame=135;
    bool bReel=false;
    bool bFrozen=false;
    bool bProfile=false;
    bool bSwash=false;
    bool bExchange=false;
    void CheckExchange();
    bool bDive=false;
    float DiveHeight=0;
    bool bDelivery=false;
    int32 DeliveryWarmup=0;
    void CheckDelivery();
    int32 ProbeTicket=0;
    double ProbeTime=0;
    void SampleShowcase();
    bool bRipple=false;
    bool bFallback=false;
    int32 Optics=0;
    void SelectOptics(int32 Index);
    UPROPERTY()
    TArray<TObjectPtr<class UInstancedStaticMeshComponent>> WetProps;
    UPROPERTY()
    TArray<TObjectPtr<class UInstancedStaticMeshComponent>> Pines;
    void BuildShowcase();
    void FrameShowcase();
    void TickShowcase();
    bool bCapture=false;
    bool bFilm=false;
    int32 FilmFrame=0;
    std::vector<float> PreviousRates;
    void Select(int32 Index);
};
