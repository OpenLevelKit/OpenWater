#pragma once

#include "ProceduralMeshComponent.h"
#include "OpenWaterSurfaceComponent.generated.h"

// Retain the CPU sections as inputs when ray meshes own the draws. Suppressing
// their proxy avoids duplicate geometry without saving a hidden root in a map.
UCLASS()
class UOpenWaterSurfaceComponent final : public UProceduralMeshComponent
{
    GENERATED_BODY()

public:
    void SetSourceOnly(bool Enabled)
    {
        if (bSourceOnly==Enabled) return;
        bSourceOnly=Enabled;
        MarkRenderStateDirty();
    }

    virtual FPrimitiveSceneProxy* CreateSceneProxy() override
    {
        return bSourceOnly ? nullptr : Super::CreateSceneProxy();
    }

private:
    bool bSourceOnly=false;
};
