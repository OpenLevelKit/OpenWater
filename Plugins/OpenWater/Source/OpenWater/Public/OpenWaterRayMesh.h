#pragma once

#include "CoreMinimal.h"

class AActor;
class UProceduralMeshComponent;
class UMaterialInterface;
class UStaticMeshComponent;

namespace OpenWater
{
    /** Does this launch allow hardware ray tracing with static mesh displacement? */
    OPENWATER_API bool CanTraceWaves();

    /** Component tag for finding registered water grids, including optical extensions. */
    inline const FName RaySurfaceTag(TEXT("OpenWater.Surface"));

    /** Build one movable, non-colliding surface on the owner. The material displaces
     *  a horizontal grid in both raster and ray tracing. Local positions and the
     *  vertical bounds margin use centimetres. Call once at load, on the game thread.
     *  Returns null without changing the owner if the renderer is unsupported. */
    OPENWATER_API UStaticMeshComponent* CreateRaySurface(AActor& Owner,UMaterialInterface& Material,
        TConstArrayView<FVector> Vertices,TConstArrayView<FVector2D> UVs,
        TConstArrayView<int32> Indices,double HeightMarginCm);

    /** Snapshot a section in owner-local space. Preserves UV0, UV1, vertex colors,
     *  tangents and the material. A positive bounds margin in cm enables ray WPO.
     *  Register only the returned component when the source is a staging mesh. */
    OPENWATER_API UStaticMeshComponent* CreateRaySection(UProceduralMeshComponent& Mesh,
        int32 Index,FVector MarginCm=FVector::ZeroVector);
}
