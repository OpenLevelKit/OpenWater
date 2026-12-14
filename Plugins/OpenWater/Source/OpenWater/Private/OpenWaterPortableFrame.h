#pragma once

#include "Engine/Texture2D.h"
#include "RHITypes.h"

namespace OpenWater::Portable
{
// One upload per field. Keep both pointers alive until the RHI is
// through with the frame, even if the domain changes backend in between.
template<typename Pixel>
struct TFrame
{
    TArray<Pixel> Texels;
    FUpdateTextureRegion2D Region;
};

inline UTexture2D* MakeField(int32 Width,int32 Height,EPixelFormat Format,TextureFilter Filter)
{
    auto* Field=UTexture2D::CreateTransient(Width,Height,Format);
    if (!Field) return nullptr;
    Field->SRGB=false;
    Field->NeverStream=true;
    Field->Filter=Filter;
    Field->AddressX=TA_Clamp;
    Field->AddressY=TA_Clamp;
    Field->UpdateResource();
    return Field;
}

template<typename FrameType>
void Upload(UTexture2D* Field,const TSharedRef<FrameType,ESPMode::ThreadSafe>& Frame)
{
    if (Frame->Texels.IsEmpty()) return;
    constexpr uint32 Bytes=sizeof(Frame->Texels[0]);
    Field->UpdateTextureRegions(0,1,&Frame->Region,Frame->Region.Width*Bytes,
        Bytes,reinterpret_cast<uint8*>(Frame->Texels.GetData()),
        [Frame](uint8*,const FUpdateTextureRegion2D*){});
}
}
