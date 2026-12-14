#include "OpenWaterDomain.h"
#include "OpenWaterGPU.h"
#include "Math/DoubleFloat.h"
#include "Components/PostProcessComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Materials/MaterialInstanceDynamic.h"

void AOpenWaterDomain::BindCaustics()
{
    for (auto* Instance : {WaterMID.Get(),UnderwaterMID.Get()})
    {
        if (!Instance) continue;
        // Release any old projection without leaving an unbound sampler.
        Instance->SetTextureParameterValue(TEXT("CausticField"),CausticField ? CausticField.Get() : SurfaceHistory.Get());
        Instance->SetScalarParameterValue(TEXT("CausticStrength"),CausticField ? CausticStrength : 0.f);
    }
}

bool AOpenWaterDomain::SetWaterCaustics(FVector LightDirection,float Strength)
{
    if (!(Strength>=0 && Strength<=1) || LightDirection.ContainsNaN()) return false;
    if (Strength>0)
    {
        if (!LightDirection.Normalize() || !(LightDirection.Z<0)) return false;
        SunTravel=LightDirection;
    }
    CausticStrength=Strength;
    if (!WaterMID) return true;
    if (Strength==0) CausticField=nullptr;
    else if (!CausticField) CausticField=MakeWaterTarget(PF_FloatRGBA,2);
    BindCaustics();
    // A paused domain should show the new lighting without advancing its clock.
    if (CausticField && Resident) Resident->Advance(Grid,0,0,GetWaterOutput());
    return true;
}

void AOpenWaterDomain::ReleaseView()
{
    if (UnderwaterPass) UnderwaterPass->DestroyComponent();
    UnderwaterPass=nullptr;
    UnderwaterMID=nullptr;
}

void AOpenWaterDomain::UpdateViewTransform()
{
    if (ViewTransform.Equals(GetActorTransform())) return;
    ViewTransform=GetActorTransform();
    if (UnderwaterMID) BindViewTransform(UnderwaterMID);
    for (auto& Binding : SubmergedMeshes)
        if (Binding.Layer) BindViewTransform(Binding.Layer);
}

void AOpenWaterDomain::BindViewTransform(UMaterialInstanceDynamic* Instance) const
{
    const FDFVector3 Origin(GetActorLocation());
    const FVector Forward=GetActorForwardVector();
    Instance->SetVectorParameterValue(TEXT("DomainOrigin"),FLinearColor(Origin.High.X,Origin.High.Y,Origin.High.Z));
    Instance->SetVectorParameterValue(TEXT("DomainOriginLow"),FLinearColor(Origin.Low.X,Origin.Low.Y,Origin.Low.Z));
    Instance->SetVectorParameterValue(TEXT("DomainX"),FLinearColor(Forward.X,Forward.Y,0));
}

bool AOpenWaterDomain::SetUnderwaterBed(UTexture2D* Texture,float TileMetres,float Brightness)
{
    if (!(TileMetres>=.01f && TileMetres<=1000 && Brightness>=0 && Brightness<=4)) return false;
    if (Texture && (!Texture->SRGB || Texture->IsCurrentlyVirtualTextured() ||
        Texture->GetTextureAddressX()!=TA_Wrap || Texture->GetTextureAddressY()!=TA_Wrap)) return false;
    UnderwaterBed=Texture;
    BedTileMetres=TileMetres;
    BedBrightness=Brightness;
    if (UnderwaterMID)
    {
        UnderwaterMID->SetTextureParameterValue(TEXT("BedAlbedo"),Texture);
        UnderwaterMID->SetScalarParameterValue(TEXT("BedTileMetres"),Texture ? TileMetres : 0.f);
        UnderwaterMID->SetScalarParameterValue(TEXT("BedBrightness"),Brightness);
    }
    return true;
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
    if (UnderwaterBed && !SetUnderwaterBed(UnderwaterBed,BedTileMetres,BedBrightness))
        UE_LOG(LogTemp,Warning,TEXT("Invalid OpenWater bed texture or scale. Using ambient reflection."));
    BindViewTransform(UnderwaterMID);
    SetWaterOptics(Absorption,Scattering);
    SetWindWaves(WindHeightMetres);
    BindCaustics();

    // Do the vertical and horizontal bounds tests against the live height
    // field on the GPU. No camera probe, CPU wait or project configuration.
    UnderwaterPass=NewObject<UPostProcessComponent>(this,NAME_None,RF_Transient);
    UnderwaterPass->SetupAttachment(GetRootComponent());
    UnderwaterPass->bUnbound=true;
    UnderwaterPass->AddOrUpdateBlendable(UnderwaterMID.Get());
    UnderwaterPass->RegisterComponent();
    return true;
}
