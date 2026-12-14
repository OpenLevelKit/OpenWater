#pragma once

#include "CoreMinimal.h"
#include "OpenWaterTranslucency.generated.h"

/** The assignment is saved with the water domain. Only game worlds
 *  install a transient material on the chosen mesh slot. */
USTRUCT()
struct FOpenWaterSubmergedMesh
{
    GENERATED_BODY()

    UPROPERTY()
    TWeakObjectPtr<class UMeshComponent> Component;
    UPROPERTY()
    int32 Slot=0;
    UPROPERTY()
    FLinearColor Tint=FLinearColor::White;
    UPROPERTY()
    TObjectPtr<class UTexture2D> Texture;
    UPROPERTY()
    float UVScale=1.f;

    UPROPERTY(Transient)
    TObjectPtr<class UMaterialInterface> Original;
    UPROPERTY(Transient)
    TObjectPtr<class UMaterialInstanceDynamic> Layer;

    bool OwnsSlot() const;
    void Restore();
};
