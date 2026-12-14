#include "OpenWaterDomain.h"
#include "OpenWaterGPU.h"
#include "Math/DoubleFloat.h"
#include "Components/PostProcessComponent.h"
#include "OpenWaterPortableFrame.h"
#include "Engine/World.h"
#include "Math/Float16Color.h"
#include "Misc/App.h"
#include "RenderUtils.h"
#include "RHIGlobals.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
// Only the view needs linear filtering. Prefer half storage on mobile, where
// a sampleable RGBA32F texture may only support point reads.
EPixelFormat PortableViewFormat(bool Mobile)
{
    auto Usable=[](EPixelFormat Format)
    {
        using Cap=EPixelFormatCapabilities;
        const auto& Info=GPixelFormats[Format];
        return Info.Supported && EnumHasAllFlags(Info.Capabilities,
            Cap::Texture2D | Cap::TextureSample | Cap::TextureFilterable);
    };
    if (Mobile && Usable(PF_FloatRGBA)) return PF_FloatRGBA;
    if (Usable(PF_A32B32G32R32F)) return PF_A32B32G32R32F;
    return Usable(PF_FloatRGBA) ? PF_FloatRGBA : PF_Unknown;
}

// Store height relative to a local datum. Adding a quantized depth and
// bed elevation in the shader would move the waterline on level lakes.
template<typename Pixel>
void PackPortableView(OpenWater::Portable::TFrame<Pixel>& Frame,const OpenWater::Grid& Grid,float Origin)
{
    Frame.Region=FUpdateTextureRegion2D(0,0,0,0,Grid.width,Grid.height);
    Frame.Texels.Reserve(Grid.width*Grid.height);
    for (const auto& C : Grid.cells)
    {
        const float Inv=C.h>OpenWater::Dry ? 1.f/C.h : 0;
        const float Height=C.bed+(C.h>OpenWater::SurfaceDepth ? C.h : -.001f);
        Frame.Texels.Emplace(FLinearColor(C.h,C.qx*Inv,C.qy*Inv,Height-Origin));
    }
}

template<typename Pixel>
void UploadPortableView(UTexture2D* Field,const OpenWater::Grid& Grid,float Origin)
{
    const auto Frame=MakeShared<OpenWater::Portable::TFrame<Pixel>,ESPMode::ThreadSafe>();
    PackPortableView(*Frame,Grid,Origin);
    OpenWater::Portable::Upload(Field,Frame);
}
}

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
    FVector Position=GetActorLocation();
    if (Instance==UnderwaterMID && !Resident) Position.Z+=100.*PortableViewOrigin;
    const FDFVector3 Origin(Position);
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
    if (Enabled && (PortableMID && !Resident ? !PortableViewMaterial : !UnderwaterMaterial)) return false;
    const bool Previous=bUnderwaterView;
    bUnderwaterView=Enabled;
    if (!Enabled)
    {
        ReleaseView();
        PortableField=nullptr;
        return true;
    }
    if (UnderwaterMID) return true;
    if (Resident) RegisterWaterView();
    else if (PortableMID) UpdatePortableView(false);
    // A diagnostic mesh can keep the preference for a later backend switch.
    if (!PortableMID || UnderwaterMID) return true;
    bUnderwaterView=Previous;
    return false;
}

void AOpenWaterDomain::UpdatePortableView(bool Rebuild)
{
    const UWorld* World=GetWorld();
    const bool Mobile=World && World->GetFeatureLevel()<ERHIFeatureLevel::SM5;
    const bool Enabled=PortableMID && bUnderwaterView && PortableViewMaterial && World &&
        FApp::CanEverRender() && (!Mobile || IsMobileHDR());
    const EPixelFormat Format=Enabled ? PortableViewFormat(Mobile) : PF_Unknown;
    if (Format==PF_Unknown) PortableField=nullptr;
    else if (!PortableField || PortableField->GetSizeX()!=Grid.width || PortableField->GetSizeY()!=Grid.height ||
        PortableField->GetPixelFormat()!=Format)
    {
        PortableField=OpenWater::Portable::MakeField(Grid.width,Grid.height,Format,TF_Bilinear);
        Rebuild=true;
    }
    if (!Resident && UnderwaterMID && (Rebuild || !PortableField)) ReleaseView();
    if (!PortableField) return;
    if (!UnderwaterMID)
    {
        const auto& Centre=Grid.cells[(Grid.height/2)*Grid.width+Grid.width/2];
        PortableViewOrigin=Centre.bed+Centre.h;
    }

    if (Format==PF_FloatRGBA) UploadPortableView<FFloat16Color>(PortableField,Grid,PortableViewOrigin);
    else UploadPortableView<FLinearColor>(PortableField,Grid,PortableViewOrigin);
    if (!UnderwaterMID) RegisterWaterView();
    UnderwaterMID->SetScalarParameterValue(TEXT("WaterTime"),float(FMath::Fmod(Grid.time,32.)));
}

void AOpenWaterDomain::RegisterWaterView()
{
    check(!UnderwaterMID && (Resident || PortableField));
    UnderwaterMID=UMaterialInstanceDynamic::Create(Resident ? UnderwaterMaterial.Get() : PortableViewMaterial.Get(),this);
    if (Resident)
    {
        UnderwaterMID->SetTextureParameterValue(TEXT("WaterField"),WaterField);
        UnderwaterMID->SetTextureParameterValue(TEXT("SurfaceHistory"),SurfaceHistory);
        UnderwaterMID->SetScalarParameterValue(TEXT("WaterTime"),float(Resident->Scheduled));
        BindCaustics();
    }
    else UnderwaterMID->SetTextureParameterValue(TEXT("WaterField"),PortableField);
    UnderwaterMID->SetScalarParameterValue(TEXT("CellMetres"),Grid.dx);
    if (UnderwaterBed && !SetUnderwaterBed(UnderwaterBed,BedTileMetres,BedBrightness))
        UE_LOG(LogTemp,Warning,TEXT("Invalid OpenWater bed texture or scale. Using ambient reflection."));
    BindViewTransform(UnderwaterMID);
    BindOptics(UnderwaterMID);
    UnderwaterMID->SetScalarParameterValue(TEXT("WindHeightMetres"),WindHeightMetres);

    // Do the vertical and horizontal bounds tests against the live height
    // field on the GPU. No camera probe, CPU wait or project configuration.
    UnderwaterPass=NewObject<UPostProcessComponent>(this,NAME_None,RF_Transient);
    UnderwaterPass->SetupAttachment(GetRootComponent());
    UnderwaterPass->bUnbound=true;
    UnderwaterPass->AddOrUpdateBlendable(UnderwaterMID.Get());
    UnderwaterPass->RegisterComponent();
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPortableOpticsFrameTest,"OpenWater.Simulation.PortableOpticsFrame",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPortableOpticsFrameTest::RunTest(const FString&)
{
    // Odd width, depths beyond the vertex color range, signed flow,
    // dry cells and a high local datum.
    OpenWater::Grid Grid;
    Grid.Reset(OpenWater::Scene::Custom,65);
    const int32 N=Grid.width*Grid.height;
    for (int32 I=0;I<N;++I)
    {
        auto& C=Grid.cells[I];
        C.h=I%5*.375f;
        C.qx=C.h*1.25f;
        C.qy=C.h*(-2.5f);
        C.bed=500.25f-I*.125f;
    }
    OpenWater::Portable::TFrame<FLinearColor> Frame;
    PackPortableView(Frame,Grid,500.f);
    if (!TestTrue(TEXT("Full rectangle"),Frame.Region.Width==65 && Frame.Region.Height==48 && Frame.Texels.Num()==N))
        return false;
    for (int32 I=0;I<N;++I)
    {
        const auto& C=Grid.cells[I];
        const FLinearColor T=Frame.Texels[I];
        if (!TestTrue(TEXT("Depth and local elevation"),T.R==C.h && FMath::IsNearlyEqual(T.A+500.f,C.bed+(C.h>0 ? C.h : -.001f),.00005f)) ||
            !TestTrue(TEXT("Water current"),FMath::IsNearlyEqual(T.G,C.h>0 ? 1.25f : 0.f) &&
                FMath::IsNearlyEqual(T.B,C.h>0 ? -2.5f : 0.f))) return false;
    }
    // Wave-free water above a sloping floor must still meet a camera a
    // few millimetres above the lake, including at high local elevation.
    for (int32 I=0;I<N;++I)
    {
        auto& C=Grid.cells[I];
        C.bed=500.25f-.0009f*I;
        C.h=500.75f-C.bed;
    }
    Grid.cells[1].h+=.00375f;
    OpenWater::Portable::TFrame<FFloat16Color> Mobile;
    PackPortableView(Mobile,Grid,500.75f);
    for (int32 I=0;I<N;++I)
    {
        const float Relative=Mobile.Texels[I].A.GetFloat();
        if (!TestTrue(TEXT("Half height above local datum"),
            FMath::IsNearlyEqual(Relative,I==1 ? .00375f : 0.f,.00004f))) return false;
    }
    return true;
}
#endif
