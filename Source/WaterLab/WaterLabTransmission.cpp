#include "WaterLabMode.h"
#include "OpenWaterDomain.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
// A straight-alpha, unlit disc with a known silhouette. No file or editor dependencies.
UTexture2D* MarkerTexture()
{
    constexpr int32 Size=256;
    TArray64<uint8> Pixels;
    Pixels.Init(255,4*Size*Size);
    for (int32 Y=0;Y<Size;++Y)
        for (int32 X=0;X<Size;++X)
        {
            const float Radius=FVector2f((X+.5f)/Size-.5f,(Y+.5f)/Size-.5f).Size();
            Pixels[4*(Y*Size+X)+3]=uint8(255*FMath::Clamp((.47f-Radius)*125,0.f,1.f));
        }
    auto* Texture=UTexture2D::CreateTransient(Size,Size,PF_B8G8R8A8,NAME_None,Pixels);
    Texture->SRGB=true;
    Texture->UpdateResource();
    return Texture;
}
}

bool AWaterLabHUD::BuildTransmission(const FString& Mode)
{
    const bool Posed=Mode.StartsWith(TEXT("Posed"));
    const bool Solid=Mode.EndsWith(TEXT("Solid"));
    const bool Faint=Mode==TEXT("Faint");
    const bool Active=Faint || Mode.EndsWith(TEXT("Layer"));
    const bool Restore=Mode==TEXT("Restored");
    const bool Replace=Mode==TEXT("Replaced");
    const bool Empty=Mode==TEXT("Empty");
    if (!Solid && !Active && !Restore && !Replace && !Empty && Mode!=TEXT("Standard")) return false;

    auto* Box=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Plane=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Plane.Plane"));
    auto* Air=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/WaterLab/Materials/M_TransmissionStandard"));
    auto* Opaque=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/WaterLab/Materials/M_TransmissionSolid"));
    if (!Box || !Plane || !Air || !Opaque) return false;

    auto* Group=GetWorld()->SpawnActor<AActor>();
    auto Place=[&](UStaticMesh* Geometry,FVector P,FVector Scale,UMaterialInterface* Mat)
    {
        auto* Piece=NewObject<UStaticMeshComponent>(Group);
        Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Piece->SetCastShadow(false);
        Piece->SetStaticMesh(Geometry);
        Piece->SetupAttachment(Domain->GetRootComponent());
        Piece->SetRelativeLocation(P);
        Piece->SetRelativeScale3D(Scale);
        if (Mat) Piece->SetMaterial(0,Mat);
        Piece->RegisterComponent();
        return Piece;
    };
    auto* Image=MarkerTexture();
    auto Reference=[&](UMaterialInterface* Material,float Scale)
    {
        auto* Instance=UMaterialInstanceDynamic::Create(Material,Group);
        Instance->SetScalarParameterValue(TEXT("LayerUVScale"),Scale);
        Instance->SetTextureParameterValue(TEXT("LayerTexture"),Image);
        return Instance;
    };
    Place(Box,FVector(-580,-12,-43),FVector(.34,1.8,.43),nullptr);
    auto* Top=Place(Plane,FVector(-477,-85,32),FVector(.59,.51,1),Reference(Air,1));
    const FLinearColor Tint(1,.018f,.05f,.68f);
    if (Active && !Domain->SetSubmergedMesh(Top,0,Tint,Image)) return false;
    if (!Empty)
    {
        constexpr float Scale=1.8f;
        auto* Standard=Reference(Air,Scale);
        auto* Disc=Place(Plane,FVector(-580,15,-58),FVector(2.8*Scale,2.2*Scale,1),Solid ? Reference(Opaque,Scale) : Standard);
        if (Active || Restore || Replace)
        {
            if (!Domain->SetSubmergedMesh(Disc,0,Tint,Image,Scale) || !Domain->HasSubmergedMesh(Disc,0,true)) return false;
            if (Faint && !Domain->SetSubmergedMesh(Disc,0,FLinearColor(1,.018f,.05f,.16f),Image,Scale)) return false;
            if (Restore || Replace)
            {
                auto* Expected=Replace ? Reference(Opaque,Scale) : Standard;
                if (Replace) Disc->SetMaterial(0,Expected);
                if (!Domain->RemoveSubmergedMesh(Disc) || Domain->HasSubmergedMesh(Disc) ||
                    Disc->GetMaterial(0)!=Expected) return false;
            }
        }
    }
    // Move the entire fixture after binding to exercise split-world coordinates and yaw.
    if (Posed && !Domain->SetWaterPose(FVector(5000000.125,-11000000.25,12500000.375),71)) return false;
    UE_LOG(LogTemp,Display,TEXT("WaterLab: Transmission %s active=%d"),*Mode,Active);
    return true;
}
