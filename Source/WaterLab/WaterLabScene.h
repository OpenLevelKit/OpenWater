#pragma once

#include "CoreMinimal.h"

class AOpenWaterDomain;
class UMaterialInterface;
class UStaticMeshComponent;

// Short-lived builder. Spawned actors and the domain own the scene resources.
class FWaterLabScene
{
public:
    FWaterLabScene(UWorld* InWorld,AOpenWaterDomain* InDomain,
        TArray<TObjectPtr<UStaticMeshComponent>>& InRocks,bool bUseFallback,bool bEvening);

    void BuildCreek();
    void BuildShore();
    class UMaterialInstanceDynamic* AddOffshore();

private:
    UWorld* World;
    AOpenWaterDomain* Domain;
    TArray<TObjectPtr<UStaticMeshComponent>>& Rocks;
    bool bFallback;
    bool bSunset;
    FRandomStream Random{3176};
    TArray<UStaticMesh*> Boulder;
    UMaterialInterface* RockA;
    UMaterialInterface* RockB;

    float Rand(float A,float B) { return Random.FRandRange(A,B); }
    template<class T>
    T* SceneAsset(const FString& Name)
    {
        auto* Obj=LoadObject<T>(nullptr,*Name);
        if (!Obj) UE_LOG(LogTemp,Error,TEXT("Missing WaterLab asset %s"),*Name);
        return Obj;
    }
    UMaterialInterface* Material(const FString& Name);
    UStaticMeshComponent* Place(UStaticMesh* Shape,UMaterialInterface* Mat,FVector Location,
        FRotator Rot,FVector Scale,bool Rock=false);
    void Stone(FVector P,float Radius,float Height);
    void LightScene(const TCHAR* Environment,FRotator Direction,float SkyIntensity,float SunIntensity,
        FLinearColor SunColor,FLinearColor SkyScale=FLinearColor(4.6f,4.8f,5.f));
    int32 GridWidth(int32 Default) const;
};
