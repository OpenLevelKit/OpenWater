#include "OpenWaterDomain.h"
#include "OpenWaterCheckpoint.h"
#include "Components/StaticMeshComponent.h"

bool AOpenWaterDomain::CaptureWaterCheckpoint(TArray<uint8>& Bytes)
{
    Bytes.Reset();
    if (!CollectPendingBatch() || !SyncWaterSnapshot()) return false;
    const auto Packet=OpenWater::Checkpoint::Encode(Grid,{
        Preset==EOpenWaterPreset::Custom ? WaterLevelMetres : 0.f,
        Grid.pour.source.flow>0 ? PourPlaneMetres : 0.f});
    if (Packet.empty()) return false;
    Bytes.Append(Packet.data(),int32(Packet.size()));
    return true;
}

bool AOpenWaterDomain::RestoreWaterCheckpoint(const TArray<uint8>& Bytes)
{
    OpenWater::Grid Restored;
    OpenWater::Checkpoint::Levels Levels;
    if (!OpenWater::Checkpoint::Decode({Bytes.GetData(),size_t(Bytes.Num())},Restored,Levels,MaxResolution) ||
        !IsValidResolution(Restored.width,Restored.height) || (Restored.scene==OpenWater::Scene::Custom && Restored.dx<.01f))
        return false;

    // No readback of the old field. Drop its outstanding tickets, meter and
    // scheduling debt together, then start the chosen backend at the saved time.
    const bool bRebuildRayMesh=RaySurface!=nullptr;
    ReleaseSurface();
    Pending.Reset();
    Backlog=0;
    Grid=MoveTemp(Restored);
    Preset=static_cast<EOpenWaterPreset>(Grid.scene);
    Resolution=Grid.width;
    ResolutionRows=Grid.height==OpenWater::Grid::DefaultHeight(Grid.width) ? 0 : Grid.height;
    bReconstructSurface=Grid.reconstructSurface;
    bBreakingWaves=Grid.breakers.emitting;
    PourPlaneMetres=Levels.receiver;
    if (Preset==EOpenWaterPreset::Custom)
    {
        CellMetres=Grid.dx;
        BedWidth=Grid.width;
        WaterLevelMetres=Levels.still;
        BedMetres.SetNumUninitialized(int32(Grid.cells.size()));
        for (int32 I=0;I<BedMetres.Num();++I) BedMetres[I]=Grid.cells[I].bed;
    }
    if (!AdvanceResident(0)) Refresh(true);
    else if (bRebuildRayMesh) SetRayTracingSurface(true);
    return true;
}
