#pragma once

#include "CoreMinimal.h"

class AActor;
class UMaterialInterface;
class UStaticMeshComponent;

namespace OpenWater
{
    /** Does this launch allow hardware ray tracing with static mesh displacement? */
    OPENWATER_API bool CanTraceWaves();

    /** Build one movable, non-colliding surface on the owner. The material displaces
     *  a horizontal grid in both raster and ray tracing. Local positions and the
     *  vertical bounds margin use centimetres. Call once at load, on the game thread.
     *  Returns null without changing the owner if the renderer is unsupported. */
    OPENWATER_API UStaticMeshComponent* CreateRaySurface(AActor& Owner,UMaterialInterface& Material,
        TConstArrayView<FVector> Vertices,TConstArrayView<FVector2D> UVs,
        TConstArrayView<int32> Indices,double HeightMarginCm);
}
