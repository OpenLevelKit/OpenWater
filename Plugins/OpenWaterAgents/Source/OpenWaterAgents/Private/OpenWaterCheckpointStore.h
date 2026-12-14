#pragma once

#include "OpenWaterCheckpoint.h"
#include "OpenWaterDomain.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

// MCP accepts slot names only. The game runtime has no file or agent dependency.
namespace OpenWater::Slots
{
inline FString Directory()
{
    return FPaths::ProjectSavedDir()/TEXT("OpenWater/Checkpoints");
}

inline FString File(const FString& Slot)
{
    if (Slot.IsEmpty() || Slot.Len()>48) return {};
    for (TCHAR C:Slot)
        if (!((C>='a' && C<='z') || (C>='0' && C<='9') || C=='_' || C=='-')) return {};
    return Directory()/(TEXT("ow-")+Slot+TEXT(".owcp"));
}

inline TArray<FString> List()
{
    TArray<FString> Files,Result;
    IFileManager::Get().FindFiles(Files,*(Directory()/TEXT("ow-*.owcp")),true,false);
    for (const auto& Name:Files)
    {
        const FString Slot=FPaths::GetBaseFilename(Name).RightChop(3);
        if (!File(Slot).IsEmpty()) Result.Add(Slot);
    }
    Result.Sort();
    return Result;
}

inline bool Write(const FString& Path,const TArray<uint8>& Bytes,bool Replace)
{
    IFileManager& Files=IFileManager::Get();
    if (!Files.MakeDirectory(*Directory(),true)) return false;
    const FString Temp=Path+TEXT(".")+FGuid::NewGuid().ToString()+TEXT(".tmp");
    if (FFileHelper::SaveArrayToFile(Bytes,*Temp,&Files,FILEWRITE_NoReplaceExisting) &&
        Files.Move(*Path,*Temp,Replace,false,false,true)) return true;
    Files.Delete(*Temp,false,false,true);
    return false;
}

inline bool Read(const FString& Path,TArray<uint8>& Bytes)
{
    TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*Path,FILEREAD_Silent));
    if (!Reader) return false;
    const int64 Size=Reader->TotalSize();
    if (Size<=0 || Size>int64(Checkpoint::MaximumBytes(AOpenWaterDomain::MaxResolution))) return false;
    Bytes.SetNumUninitialized(int32(Size));
    Reader->Serialize(Bytes.GetData(),Size);
    return Reader->Close() && !Reader->IsError() && !Reader->IsCriticalError();
}
}
