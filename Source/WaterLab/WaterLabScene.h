#pragma once

#include "CoreMinimal.h"

class AOpenWaterDomain;
class UMaterialInterface;
class UInstancedStaticMeshComponent;

// Short-lived builder. Spawned actors and the domain own the scene resources.
class FWaterLabScene
{
public:
    FWaterLabScene(UWorld* InWorld,AOpenWaterDomain* InDomain,bool bUseFallback);
    TArray<TObjectPtr<UInstancedStaticMeshComponent>> WetProps;
    TArray<TObjectPtr<UInstancedStaticMeshComponent>> Pines;

    void RegisterProps();
    void BuildCreek(bool bFalls);
    void BuildShore(const FBox2D& Channel);
    void BuildInlet();
    class UMaterialInstanceDynamic* AddOffshore();

private:
    UWorld* World;
    AOpenWaterDomain* Domain;
    enum class EGroup { Other, WetProp, Pine };
    bool bFallback;
    FRandomStream Random{3176};
    TMap<TPair<UStaticMesh*,UMaterialInterface*>,UInstancedStaticMeshComponent*> Batches;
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
    void Place(UStaticMesh* Shape,UMaterialInterface* Mat,FVector Location,
        FRotator Rot,FVector Scale,EGroup Group=EGroup::Other,UMaterialInterface* Leaves=nullptr);
    void AddFalls();
    void SetSand(int32 Width,float Spacing,const TArray<float>& Bed);
    void Stone(FVector P,float Radius,float Height,const FBox2D& Channel=FBox2D(ForceInit),
               float Turn=0,const FQuat& Alignment=FQuat::Identity);
    struct FFlow { double Supply=0, Demand=0; };
    FFlow MeasureFlow() const;
    int32 GridWidth(int32 Default,int32 Portable=96) const;
};
