#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "OpenWaterBuoyancyComponent.generated.h"

USTRUCT(BlueprintType)
struct OPENWATER_API FOpenWaterSphere
{
    GENERATED_BODY()
    /** Centre relative to the root component, in Unreal centimetres. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenWater")
    FVector OffsetCm=FVector::ZeroVector;
    /** World radius, independent of the body's scale. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenWater", meta=(ClampMin=".01",ClampMax="10"))
    float RadiusMetres=.2f;
};

USTRUCT(BlueprintType)
struct OPENWATER_API FOpenWaterFloatState
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="OpenWater")
    bool bRegistered=false;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater")
    bool bSimulating=false;
    /** Points with fresh samples inside the domain, including dry cells. */
    UPROPERTY(BlueprintReadOnly, Category="OpenWater")
    int32 Sampled=0;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater")
    int32 Wet=0;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater")
    double WaterSeconds=0;
    /** Ticks of latency. An exact match to the current water and cell has zero latency. */
    UPROPERTY(BlueprintReadOnly, Category="OpenWater")
    int32 FramesOld=0;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater")
    double ImmersedLitres=0;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater")
    FVector ForceNewtons=FVector::ZeroVector;
};

USTRUCT()
struct FOpenWaterFloatBody
{
    GENERATED_BODY()
    UPROPERTY()
    TObjectPtr<AActor> Actor=nullptr;
    UPROPERTY()
    TArray<FOpenWaterSphere> Spheres;
    UPROPERTY(Transient)
    FOpenWaterFloatState State;
};

/** One-way buoyancy. One independent probe batch per domain, shared by the registered bodies. */
UCLASS(BlueprintType)
class OPENWATER_API UOpenWaterBuoyancyComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UOpenWaterBuoyancyComponent();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenWater|Buoyancy", meta=(ClampMin="1",ClampMax="5000"))
    float DensityKgPerCubicMetre=1000;
    /** Linear drag per kilogram of displaced water, in inverse seconds. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenWater|Buoyancy", meta=(ClampMin="0",ClampMax="100"))
    float DragRate=6;

    /** Bind or replace supports. The root primitive must simulate physics to receive forces. */
    UFUNCTION(BlueprintCallable, Category="OpenWater|Buoyancy")
    bool SetBuoyantBody(AActor* Body,const TArray<FOpenWaterSphere>& Spheres);
    UFUNCTION(BlueprintCallable, Category="OpenWater|Buoyancy")
    bool RemoveBuoyantBody(AActor* Body);
    UFUNCTION(BlueprintPure, Category="OpenWater|Buoyancy")
    FOpenWaterFloatState GetBuoyancyState(AActor* Body) const;

    virtual void BeginPlay() override;
    virtual void TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* TickFunction) override;
    const TArray<FOpenWaterFloatBody>& GetBodies() const { return Bodies; }
    void InvalidateSamples();

private:
    UPROPERTY()
    TArray<FOpenWaterFloatBody> Bodies;
    TSharedPtr<struct FWaterProbeJob,ESPMode::ThreadSafe> Pending;
    TArray<FVector2D> Requested,Completed;
    TArray<FVector4> Samples;
    uint64 RequestedRevision=0,SampleRevision=0;
    double WaterSeconds=0;
    int32 PendingFrames=0,FramesOld=0;
};
