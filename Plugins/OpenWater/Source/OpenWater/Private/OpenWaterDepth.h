#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "OpenWaterDepth.generated.h"

/** A single pre-water opaque depth copy, shared only while a domain needs it. */
UCLASS()
class UOpenWaterDepth : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
    virtual void Deinitialize() override;
    class UTextureRenderTarget2D* Acquire();
    void Release();
private:
    UPROPERTY(Transient)
    TObjectPtr<UTextureRenderTarget2D> OpaqueDepth;
    TSharedPtr<class FOpenWaterDepthView,ESPMode::ThreadSafe> View;
    int32 Domains=0;
};
