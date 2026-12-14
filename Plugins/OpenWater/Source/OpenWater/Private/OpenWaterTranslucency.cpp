#include "OpenWaterTranslucency.h"
#include "OpenWaterDomain.h"
#include "OpenWaterDepth.h"
#include "OpenWaterGPU.h"
#include "Components/MeshComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

bool FOpenWaterSubmergedMesh::OwnsSlot() const
{
    const UMeshComponent* Target=Component.Get();
    return Target && Layer && Target->OverrideMaterials.IsValidIndex(Slot) && Target->OverrideMaterials[Slot]==Layer;
}

void FOpenWaterSubmergedMesh::Restore()
{
    // Restore the override (possibly null) so later asset edits still propagate.
    if (OwnsSlot()) Component->SetMaterial(Slot,Original);
    Original=nullptr;
    Layer=nullptr;
}

bool AOpenWaterDomain::HasSubmergedMesh(UMeshComponent* Component,int32 Slot,bool ActiveOnly) const
{
    if (!IsValid(Component)) return false;
    for (const auto& Binding : SubmergedMeshes)
        if (Binding.Component==Component && Binding.Slot==Slot) return !ActiveOnly || Binding.OwnsSlot();
    return false;
}

bool AOpenWaterDomain::SetSubmergedMesh(UMeshComponent* Component,int32 Slot,FLinearColor Tint,UTexture2D* Texture,float UVScale)
{
    if (!IsValid(Component) || Component->GetWorld()!=GetWorld() || Component->GetOwner()==this ||
        Slot<0 || Slot>=Component->GetNumMaterials() || !(UVScale>=1 && UVScale<=8) ||
        !(Tint.R>=0 && Tint.G>=0 && Tint.B>=0 && Tint.A>=0 && Tint.A<=1) || !FMath::IsFinite(Tint.GetMax()) ||
        (Texture && (!IsValid(Texture) || !Texture->SRGB || Texture->IsCurrentlyVirtualTextured()))) return false;
    RetireSubmergedMeshes();
    auto* Found=SubmergedMeshes.FindByPredicate([&](const auto& Item)
    {
        return Item.Component==Component && Item.Slot==Slot;
    });
    // Never stack a second domain's temporary material over the first.
    if (!Found && SubmergedMaterial)
    {
        const auto* Current=Component->GetMaterial(Slot);
        if (Current && Current->GetMaterial()==SubmergedMaterial->GetMaterial()) return false;
    }
    FOpenWaterSubmergedMesh& Binding=Found ? *Found : SubmergedMeshes.AddDefaulted_GetRef();
    Binding.Component=Component;
    Binding.Slot=Slot;
    Binding.Tint=Tint;
    Binding.Texture=Texture;
    Binding.UVScale=UVScale;
    if (!Resident || !GetWorld()->IsGameWorld() || ApplySubmergedMesh(Binding)) return true;
    if (!Found) SubmergedMeshes.Pop();
    RetireSubmergedMeshes();
    return false;
}

bool AOpenWaterDomain::ApplySubmergedMesh(FOpenWaterSubmergedMesh& Binding)
{
    auto* Target=Binding.Component.Get();
    if (!SubmergedMaterial || !Target || Target->GetWorld()!=GetWorld() ||
        Binding.Slot<0 || Binding.Slot>=Target->GetNumMaterials()) return false;
    if (!Binding.Layer)
    {
        auto* Current=Target->GetMaterial(Binding.Slot);
        if (Current && Current->GetMaterial()==SubmergedMaterial->GetMaterial()) return false;
        if (!SubmergedDepth)
        {
            auto* Depth=GetWorld()->GetSubsystem<UOpenWaterDepth>();
            if (!Depth || !(SubmergedDepth=Depth->Acquire())) return false;
        }
        if (Target->OverrideMaterials.IsValidIndex(Binding.Slot)) Binding.Original=Target->OverrideMaterials[Binding.Slot];
        Binding.Layer=UMaterialInstanceDynamic::Create(SubmergedMaterial,this);
        Binding.Layer->SetTextureParameterValue(TEXT("WaterField"),WaterField);
        Binding.Layer->SetTextureParameterValue(TEXT("BeforeWater"),SubmergedDepth);
        Binding.Layer->SetScalarParameterValue(TEXT("CellMetres"),Grid.dx);
        Binding.Layer->SetScalarParameterValue(TEXT("WaterTime"),float(Resident->Scheduled));
        Binding.Layer->SetScalarParameterValue(TEXT("WindHeightMetres"),WindHeightMetres);
        BindViewTransform(Binding.Layer);
        BindOptics(Binding.Layer);
        Target->SetMaterial(Binding.Slot,Binding.Layer);
        if (!Binding.OwnsSlot())
        {
            Binding.Restore();
            return false;
        }
    }
    Binding.Layer->SetVectorParameterValue(TEXT("LayerTint"),Binding.Tint);
    Binding.Layer->SetScalarParameterValue(TEXT("LayerOpacity"),Binding.Tint.A);
    Binding.Layer->SetTextureParameterValue(TEXT("LayerTexture"),Binding.Texture);
    Binding.Layer->SetScalarParameterValue(TEXT("LayerUVScale"),Binding.UVScale);
    return true;
}

bool AOpenWaterDomain::RemoveSubmergedMesh(UMeshComponent* Component,int32 Slot)
{
    if (!IsValid(Component)) return false;
    const int32 Removed=SubmergedMeshes.RemoveAllSwap([&](auto& Binding)
    {
        if (Binding.Component!=Component || Binding.Slot!=Slot) return false;
        Binding.Restore();
        return true;
    });
    if (Removed) RetireSubmergedMeshes();
    return Removed>0;
}

void AOpenWaterDomain::ReleaseSubmergedDepth()
{
    if (!SubmergedDepth) return;
    if (auto* Depth=GetWorld()->GetSubsystem<UOpenWaterDepth>()) Depth->Release();
    SubmergedDepth=nullptr;
}

void AOpenWaterDomain::RetireSubmergedMeshes()
{
    // The game can replace an override or destroy a component at any time.
    // Forget the assignment too, so a later reset cannot resurrect it.
    SubmergedMeshes.RemoveAllSwap([](const auto& Binding)
    {
        return !Binding.Component.IsValid() || (Binding.Layer && !Binding.OwnsSlot());
    });
    if (SubmergedDepth && !SubmergedMeshes.ContainsByPredicate([](const auto& Item){ return Item.Layer!=nullptr; }))
        ReleaseSubmergedDepth();
}

void AOpenWaterDomain::ReleaseSubmergedMeshes()
{
    if (!SubmergedDepth) return;
    RetireSubmergedMeshes();
    for (auto& Binding : SubmergedMeshes) Binding.Restore();
    ReleaseSubmergedDepth();
}
