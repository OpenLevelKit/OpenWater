#include "OpenWaterDomain.h"
#include "OpenWaterGPU.h"
#include "Components/PostProcessComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Materials/MaterialInstanceDynamic.h"

void AOpenWaterDomain::ReleaseView()
{
    if (UnderwaterPass) UnderwaterPass->DestroyComponent();
    UnderwaterPass=nullptr;
    UnderwaterMID=nullptr;
}

void AOpenWaterDomain::UpdateViewTransform()
{
    const FVector Origin=GetActorLocation();
    const FVector Forward=GetActorForwardVector();
    UnderwaterMID->SetVectorParameterValue(TEXT("DomainOrigin"),FLinearColor(Origin.X,Origin.Y,Origin.Z));
    UnderwaterMID->SetVectorParameterValue(TEXT("DomainX"),FLinearColor(Forward.X,Forward.Y,0));
}

bool AOpenWaterDomain::SetUnderwaterView(bool Enabled)
{
    if (Enabled && !UnderwaterMaterial) return false;
    bUnderwaterView=Enabled;
    if (!Enabled)
    {
        ReleaseView();
        return true;
    }
    // Keep the preference through reset and CPU handoff. Register no pass
    // until the resident field and both shader textures are available.
    if (!Resident || UnderwaterMID) return true;
    UnderwaterMID=UMaterialInstanceDynamic::Create(UnderwaterMaterial,this);
    UnderwaterMID->SetTextureParameterValue(TEXT("WaterField"),WaterField);
    UnderwaterMID->SetTextureParameterValue(TEXT("SurfaceHistory"),SurfaceHistory);
    UnderwaterMID->SetScalarParameterValue(TEXT("CellMetres"),Grid.dx);
    UnderwaterMID->SetScalarParameterValue(TEXT("WaterTime"),float(Resident->Scheduled));
    UpdateViewTransform();
    SetWaterOptics(Absorption,Scattering);
    SetWindWaves(WindHeightMetres);

    // Do the vertical and horizontal bounds tests against the live height
    // field on the GPU. No camera probe, CPU wait or project configuration.
    UnderwaterPass=NewObject<UPostProcessComponent>(this,NAME_None,RF_Transient);
    UnderwaterPass->SetupAttachment(GetRootComponent());
    UnderwaterPass->bUnbound=true;
    UnderwaterPass->AddOrUpdateBlendable(UnderwaterMID.Get());
    UnderwaterPass->RegisterComponent();
    return true;
}
