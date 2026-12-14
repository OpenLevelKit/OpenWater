#pragma once

#include "Components/MeshComponent.h"
#include "OpenWaterMobileSurface.generated.h"

struct FOpenWaterPortableSurface;

// Simplified mobile water draws in translucency, without a water depth pass.
// Supply a separate cell order for each view, sharing the same vertex data.
UCLASS(Transient)
class UOpenWaterMobileSurface final : public UMeshComponent
{
    GENERATED_BODY()
public:
    void UpdateGrid(const FOpenWaterPortableSurface& Surface);
    virtual int32 GetNumMaterials() const override { return GetMaterial(1) ? 2 : 1; }
    virtual FPrimitiveSceneProxy* CreateSceneProxy() override;
    virtual FBoxSphereBounds CalcBounds(const FTransform& Transform) const override
    {
        return LocalBounds.TransformBy(Transform);
    }

private:
    FBoxSphereBounds LocalBounds=FBoxSphereBounds(ForceInit);
};
