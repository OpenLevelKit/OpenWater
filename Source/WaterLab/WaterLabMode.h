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
    void StartWaterLab();
#if PLATFORM_WASM
    bool bCheckBrowser=false;
    double NextBrowserSample=0;
    int32 BrowserFrames=0;
    void ReportBrowserState();
#endif
    UPROPERTY() TObjectPtr<class AOpenWaterDomain> Domain;
    UPROPERTY() TObjectPtr<class ACameraActor> View;
    UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> Offshore;
    UPROPERTY() TObjectPtr<class UProceduralMeshComponent> PortableSea;
    TArray<FVector> SeaStrip,SeaNormals;
    TArray<FColor> SeaColors;
    UPROPERTY() TObjectPtr<class UTexture2D> PortableBed;
    TArray<FVector2f> BedMarks;
    double BedTime=-1;
    UPROPERTY() TArray<TObjectPtr<class UMaterialInstanceDynamic>> ShallowReceivers;
    void CreatePortableBed();
    void UpdatePortableBed();
    void BuildPortableSea();
    void UpdatePortableSea();
    void ReportPortableSea() const;
    int32 Frames=0;
    int32 Shot=0;
    enum class EShowcase { Lab,Creek,Falls,Shore,Inlet,Survey };
    enum class ERun { Play,Capture,Reel,Profile,Swash,Delivery,Exchange,Wake,Buoyancy };
    EShowcase Showcase=EShowcase::Lab;
    ERun Playback=ERun::Play;
    bool IsCoast() const { return Showcase==EShowcase::Shore || Showcase==EShowcase::Inlet || Showcase==EShowcase::Survey; }
    bool bFilmCamera=false;
    bool UsesFilmTimeline() const { return Playback==ERun::Reel || bFilmCamera; }
    int32 ShowcaseFilmIndex() const;
    int32 PrerollFrames() const { return IsCoast() && Showcase!=EShowcase::Survey ? 150 : 0; }
    const TCHAR* ShowcaseName() const;
    void SelectPlayback();
    void RecordShowcase();
    uint32 PathSamples=0;
    double PathTime=0;
    bool bPathSaved=false;
    void TraceStill();
    bool bPortable=false;
    bool bNoLoad=false;
    int32 Passage=-1;
    double Departure=1;
    UPROPERTY() TObjectPtr<class UMeshComponent> Launch;
    UPROPERTY() TObjectPtr<class UMaterialInstanceDynamic> LaunchMID;
    static FBox2D SurveyClearance();
    void BuildLaunch();
    void BuildBuoy();
    void UpdateLaunch();
    void CheckWake();
    UPROPERTY() TObjectPtr<AActor> FloatingBody;
    UPROPERTY() TObjectPtr<AOpenWaterDomain> Tank;
    UPROPERTY() TObjectPtr<AOpenWaterDomain> CatchTank;
    UPROPERTY() TObjectPtr<UMeshComponent> ValveWheel;
    bool bValveClosed=false;
    float ValveTravel=0;
    UMeshComponent* BuildOutlet(class UMaterialInterface* Paint,bool bTrace);
    void StepOutlet(float Seconds);
    void ResetOutlet();
    void ReportOutlet();
    bool bNoSlosh=false;
    bool BuildTank();
    void StepTank(float Seconds);
    void FrameTank();
    void ReportTank();
    bool bFloatTest=false, bFloatFilm=false;
    int32 FloatTicket=0;
    bool SpawnFloat(FVector LocalCm,FVector HalfSizeCm,const TArray<struct FOpenWaterSphere>& Supports);
    void StartFloatTest(bool GPU);
    void RecordFloat();
    FWaterLabLighting Lighting;
    bool bSunset=false;
    int32 WaveIndex=0;
    const TCHAR* SelectWaves(int32 Index);
    int32 CaptureFrame=135;
    int32 ClipFrames=1;
    float PulseU=.727f;
    float WindOnMetres=.093f;
    bool bFrozen=false;
    void CheckExchange();
    bool bDive=false;
    float DiveHeight=0;
    double CaptureWaitStart=0;
    int32 CaptureTicks=0;
    int32 CaptureWarmup=0;
    int32 CaptureDelay=0;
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
    bool BuildTransmission(const FString& Mode);
    bool bTransmission=false;
    void BuildShowcase();
    void FrameShowcase();
    bool ReadyForCapture();
    void PickWater();
    int32 PickTicket=0, PickFrame=0;
    FVector2D PickPixel=FVector2D::ZeroVector;
    float PickY=0;
    void TickShowcase();
    bool bCapture=false;
    bool bFilm=false;
    int32 FilmFrame=0;
    TSet<int32> FilmSamples;
    std::vector<float> PreviousRates;
    void Select(int32 Index);
};
