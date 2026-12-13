#pragma once

#include "CoreMinimal.h"

class AOpenWaterDomain;
class UMaterialInterface;
class UStaticMeshComponent;

// Short-lived builder. Spawned actors and the domain own the scene resources.
class FWaterLabScene
{
public:
    FWaterLabScene(UWorld* InWorld,AOpenWaterDomain* InDomain,bool bUseFallback);
    TArray<TObjectPtr<UStaticMeshComponent>> WetProps;
    TArray<TObjectPtr<UStaticMeshComponent>> Pines;

    void BuildCreek(bool bFalls);
    void BuildShore();
    void BuildInlet();
    class UMaterialInstanceDynamic* AddOffshore();

private:
    UWorld* World;
    AOpenWaterDomain* Domain;
    enum class EGroup { Other, WetProp, Pine };
    bool bFallback;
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
        FRotator Rot,FVector Scale,EGroup Group=EGroup::Other);
    void AddFalls();
    void SetSand(int32 Width,float Spacing,const TArray<float>& Bed);
    void Stone(FVector P,float Radius,float Height);
    int32 GridWidth(int32 Default) const;
};
