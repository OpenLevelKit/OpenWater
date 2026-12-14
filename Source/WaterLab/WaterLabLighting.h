#pragma once

#include "CoreMinimal.h"

enum class EWaterLabSky { Creek, Falls, Beach, Sunset };

// The world owns the actors. Reuse their components across live time-of-day changes.
struct FWaterLabLighting
{
    void Apply(UWorld* World,EWaterLabSky Preset,bool bPathStill=false);
    FVector SunTravel() const;

private:
    TWeakObjectPtr<class USkyAtmosphereComponent> Air;
    TWeakObjectPtr<class USkyLightComponent> Sky;
    TWeakObjectPtr<class UDirectionalLightComponent> Sun;
    TWeakObjectPtr<class UExponentialHeightFogComponent> Fog;
    TWeakObjectPtr<class UProceduralMeshComponent> SkyBox;

    void AddSunsetSky(UWorld* World);
};
