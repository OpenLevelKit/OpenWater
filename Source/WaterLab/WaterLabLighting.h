#pragma once

#include "CoreMinimal.h"

// The world owns the actors. Reuse their components across live time-of-day changes.
struct FWaterLabLighting
{
    void Apply(UWorld* World,bool bShore,bool bSunset);

private:
    TWeakObjectPtr<class USkyAtmosphereComponent> Air;
    TWeakObjectPtr<class USkyLightComponent> Sky;
    TWeakObjectPtr<class UDirectionalLightComponent> Sun;
    TWeakObjectPtr<class UExponentialHeightFogComponent> Fog;
    TWeakObjectPtr<class UProceduralMeshComponent> SkyBox;

    void AddSunsetSky(UWorld* World);
};
