#pragma once

#include "CoreMinimal.h"
#include "OpenWaterTrace.h"
#include "RHIGPUReadback.h"
#include "RenderGraphResources.h"

struct FWaterGPUJob : public TSharedFromThis<FWaterGPUJob,ESPMode::ThreadSafe>
{
    FRHIGPUBufferReadback Readback{TEXT("OpenWater.State")};
    TAtomic<bool> PollQueued{false};
    TAtomic<bool> Ready{false};
    TArray<OpenWater::Cell> Result;
    double AddedDepth = 0, RemovedDepth = 0;
    float Elapsed = 0;
    int32 Count = 0;

    static bool Supported();
    static TSharedPtr<FWaterGPUJob,ESPMode::ThreadSafe> Dispatch(const OpenWater::Grid& Grid, float Duration, int32 Steps);
    bool Collect(OpenWater::Grid& Grid);
};

struct FWaterMeterSample
{
    double Seconds,Depth,AddedDepth,RemovedDepth;
    double BreakDepth=0;
    int32 FlyingParcels=0;
    float ReserveDepth=0;
};

// Capture the destinations together when submitting a batch. Empty output
// advances only the numerical state, e.g. for probes and reference tests.
struct FWaterOutput
{
    class FTextureRenderTargetResource* Field=nullptr;
    class FTextureRenderTargetResource* History=nullptr;
    class FTextureRenderTargetResource* Air=nullptr;
    class FTextureRenderTargetResource* Caustics=nullptr;
    FVector3f SunTravel=FVector3f(0,0,-1);
    float WindHeight=0;
    // Time represented by the visible update after one or more solver slices.
    float SurfaceSeconds=-1;

    class FTextureRenderTargetResource* BreakField=nullptr;

    void AdvanceBreakers(FRDGBuilder& Graph,FRDGBufferRef Water,FRDGBufferRef Parcels,FRDGBufferRef Clock,
        FIntPoint Size,int32 Units,bool bEmit,float Pitch) const;
    void ProjectLight(FRDGBuilder& Graph,FRDGTextureRef Water,FRDGTextureRef Detail,FRDGTextureRef Bubbles,float Pitch,float Clock) const;
};

// The render thread owns State and the telemetry readback. No per-frame
// field transfer. The game thread explicitly requests a snapshot on handoff.
struct FWaterResident : public TSharedFromThis<FWaterResident,ESPMode::ThreadSafe>
{
    TRefCountPtr<FRDGPooledBuffer> State, BreakState, OutletReserve;
    FRHIGPUBufferReadback Meter{TEXT("OpenWater.Meter")};
    bool bReading = false, bReadingBreakers = false, bReadingReserve = false;
    double MeterTime = 0;
    FVector2d IntegratedDepth{0,0}; // Render thread only. Cleared intervals from completed readbacks.
    bool CollectMeter();
    FRDGBufferRef ReserveBuffer(FRDGBuilder& Graph,float Depth=0);

    // Submission serial, including edits that do not advance the clock.
    uint64 Revision = 0;
    double Scheduled = 0, Confirmed = 0;
    double AddedBase = 0, RemovedBase = 0;
    double NextMeter = 0;
    bool bDirty = false;
    bool bInitialized = false, bBreakersInitialized = false;
    TQueue<FWaterMeterSample,EQueueMode::Spsc> Reports;

    void Advance(const OpenWater::Grid& Grid, float Seconds, int32 Steps, FWaterOutput Output={},
        FVector4f Impulse=FVector4f(0,0,0,0),const OpenWater::SurfacePath& Path={},float RainDepth=0);
    bool Snapshot(OpenWater::Grid& Grid);
};

// Only the render thread polls the fence. Result and Seconds become readable
// on the game thread once Ready is published. One in-flight batch per actor.
struct FWaterProbeJob : public TSharedFromThis<FWaterProbeJob,ESPMode::ThreadSafe>
{
    // A completed CPU batch has no RHI resources.
    TOptional<FRHIGPUBufferReadback> Readback;
    TAtomic<bool> PollQueued{false};
    TAtomic<bool> Ready{false};
    TArray<FVector4> Result;
    double Seconds=0;
    int32 Count=0;

    void Dispatch(TSharedPtr<FWaterResident,ESPMode::ThreadSafe> Owner,TArray<uint32> Indices);
    void DispatchTraces(TSharedPtr<FWaterResident,ESPMode::ThreadSafe> Owner,TConstArrayView<OpenWater::SurfacePath> Paths,
        FIntPoint GridSize,float Pitch);
    bool Collect();
};
