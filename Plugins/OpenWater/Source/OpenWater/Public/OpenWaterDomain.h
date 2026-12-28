#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PixelFormat.h"
#include "OpenWaterGrid.h"
#include "OpenWaterFoam.h"
#include "OpenWaterTranslucency.h"
#include "OpenWaterDomain.generated.h"

class UOpenWaterSurfaceComponent;
struct FWaterOutput;

/** Read-only CPU water mesh. Valid on the game thread until the next grid update. */
struct FOpenWaterPortableSurface
{
    TConstArrayView<FVector> Positions,Normals;
    TConstArrayView<FVector2D> UV;
    TConstArrayView<FColor> Colors;
    UMaterialInterface* Material=nullptr;
};

UENUM(BlueprintType)
enum class EOpenWaterPreset : uint8 { Sink, Drain, Breach, Beach, River, Lake, Dam, Custom };

UENUM(BlueprintType)
enum class EOpenWaterProbeState : uint8 { Unavailable, Pending, Ready };

/** A finite segment in world centimetres. Both directions can hit the free surface. */
USTRUCT(BlueprintType)
struct OPENWATER_API FOpenWaterSegment
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere,BlueprintReadWrite, Category="OpenWater")
    FVector StartCm=FVector::ZeroVector;
    UPROPERTY(EditAnywhere,BlueprintReadWrite, Category="OpenWater")
    FVector EndCm=FVector::ZeroVector;
};

/** What natural water carries. Napierian coefficients per metre. */
USTRUCT(BlueprintType)
struct OPENWATER_API FOpenWaterConstituents
{
    GENERATED_BODY()
    /** Dissolved organic absorption at 440 nm. About 0.3 in a clear stream, 1.5 in a forest stream, 10 in dark tannin. */
    UPROPERTY(EditAnywhere,BlueprintReadWrite, Category="OpenWater|Optics",meta=(ClampMin="0",ClampMax="50"))
    float Cdom440=.3f;
    /** Total particle scattering at 550 nm, in all directions. */
    UPROPERTY(EditAnywhere,BlueprintReadWrite, Category="OpenWater|Optics",meta=(ClampMin="0",ClampMax="200"))
    float Particle550=.3f;
    /** Mineral absorption at 440 nm. */
    UPROPERTY(EditAnywhere,BlueprintReadWrite, Category="OpenWater|Optics",meta=(ClampMin="0",ClampMax="50"))
    float Sediment440=0;
    /** Fall of dissolved organic absorption per nanometre. */
    UPROPERTY(EditAnywhere,BlueprintReadWrite,AdvancedDisplay, Category="OpenWater|Optics",meta=(ClampMin="0.005",ClampMax="0.03"))
    float CdomSlope=.017f;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,AdvancedDisplay, Category="OpenWater|Optics",meta=(ClampMin="-1",ClampMax="4"))
    float ParticleExponent=.7f;
    /** Share of particle scattering that turns back. */
    UPROPERTY(EditAnywhere,BlueprintReadWrite,AdvancedDisplay, Category="OpenWater|Optics",meta=(ClampMin="0",ClampMax="0.5"))
    float BackscatterRatio=.0183f;
};

/** First wet crossing along the segment. Fluid velocity uses world axes and SI units. */
USTRUCT(BlueprintType)
struct OPENWATER_API FOpenWaterHit
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="OpenWater")
    bool bHit=false;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater")
    double Fraction=-1;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater")
    FVector PositionCm=FVector::ZeroVector;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater")
    FVector2D SurfaceUV=FVector2D::ZeroVector;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater")
    FVector Normal=FVector::ZeroVector;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater")
    double DepthMetres=0;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater")
    FVector VelocityMetresPerSecond=FVector::ZeroVector;
};

USTRUCT(BlueprintType)
struct OPENWATER_API FOpenWaterStats
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly, Category="OpenWater")
    double Seconds = 0;
    /** Requested clock for the resident surface. Seconds is the latest completed sample. */
    UPROPERTY(BlueprintReadOnly, Category="OpenWater")
    double ScheduledSeconds = 0;
    /** Dispatch budget, including any unused substep slots, for the latest resident batch. */
    UPROPERTY(BlueprintReadOnly, Category="OpenWater")
    int32 SubstepSlots = 0;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater")
    double Litres = 0;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater")
    double AddedLitres = 0;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater")
    double RemovedLitres = 0;
    /** Received water below the next representable depth. Already included in Litres. */
    UPROPERTY(BlueprintReadOnly, Category="OpenWater|Outlet")
    double OutletReserveLitres = 0;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater")
    double ErrorLitres = 0;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater|Ocean")
    bool bOpenOcean = false;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater|Solver")
    bool bReconstructSurface = false;
    /** Prescribed exterior stage at the completed clock, in local metres. */
    UPROPERTY(BlueprintReadOnly, Category="OpenWater|Ocean")
    double SeaLevelMetres = 0;
    /** Includes only water launched by breaking fronts. Already included in Litres. */
    UPROPERTY(BlueprintReadOnly, Category="OpenWater|Breakers")
    double BreakerLitres = 0;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater|Breakers")
    int32 FlyingParcels = 0;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater|Breakers")
    bool bBreakingWaves = false;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater|Breakers")
    bool bBreakerSprayActive = false;
    /** The active or most recently completed pressure track. */
    UPROPERTY(BlueprintReadOnly, Category="OpenWater|Wake")
    bool bWakeActive = false;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater|Wake")
    float WakeProgress = 0;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater|Wake")
    FVector2D WakeUV = FVector2D::ZeroVector;
    /** Finite source volumes at Seconds. Landed water already contributes to AddedLitres. */
    UPROPERTY(BlueprintReadOnly, Category="OpenWater|Pour")
    double PourStoredLitres = 0;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater|Pour")
    double PourAirborneLitres = 0;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater|Pour")
    double PourLandedLitres = 0;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater|Pour")
    double PourFirstImpactSeconds = 0;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater|Pour")
    FVector2D PourImpactUV = FVector2D::ZeroVector;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater")
    bool bBroken = false;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater")
    bool bGPUActive = false;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater")
    bool bResident = false;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater")
    bool bRayTracingSurface = false;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater")
    bool bWaterSidesActive = false;
    UPROPERTY(BlueprintReadOnly, Category="OpenWater")
    bool bSamplesStale = false;
};

/** A local XY height field. Simulation distances are metres, mesh distances are centimetres. */
UCLASS(Blueprintable)
class OPENWATER_API AOpenWaterDomain : public AActor
{
    GENERATED_BODY()
public:
    static constexpr int32 MinResolution = 32;
    static constexpr int32 MinRows = OpenWater::Grid::DefaultHeight(MinResolution);
    static constexpr int32 MaxResolution = OpenWater::Grid::MaxExtent;
    static constexpr int32 MaxTerrainTraces = 256*192;
    static bool IsValidResolution(int32 Width,int32 Rows=0)
    {
        return Width>=MinResolution && Width<=MaxResolution && (Rows==0 || (Rows>=MinRows && Rows<=MaxResolution));
    }

    AOpenWaterDomain();
    static constexpr int32 MaxProbeCount=64;
    /** Batched physics interaction. Idle until a rigid body is registered. */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="OpenWater")
    TObjectPtr<class UOpenWaterBuoyancyComponent> Buoyancy;
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void Tick(float DeltaSeconds) override;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenWater")
    EOpenWaterPreset Preset = EOpenWaterPreset::Breach;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenWater", meta=(ClampMin="32",ClampMax="1024"))
    int32 Resolution = 64;
    /** Number of rows along local Y. Zero keeps the original floor(3*Resolution/4). */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenWater", meta=(ClampMin="0",ClampMax="1024"))
    int32 ResolutionRows = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenWater")
    bool bRunning = true;
    /** Use asynchronous compute batches during play on supported SM5+ devices. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenWater")
    bool bUseGPU = false;
    /** Keep solver buffers on the GPU and displace a fixed mesh with Single Layer Water. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenWater")
    bool bResidentSurface = false;
    /** Render the wetted perimeter of a resident or portable surface, for open-sided tanks. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenWater|Optics")
    bool bWaterSides = false;
    UFUNCTION(BlueprintCallable, Category="OpenWater|Optics")
    bool SetWaterSides(bool Enabled);
    /** Shade CPU vertices with the lightweight water material. A custom surface material takes precedence. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenWater")
    bool bPortableSurface = false;
    /** Select the CPU renderer. Enabling it reads back an active resident domain once. */
    UFUNCTION(BlueprintCallable, Category="OpenWater")
    bool SetPortableSurface(bool Enabled);
    UFUNCTION(BlueprintPure, Category="OpenWater")
    bool IsPortableSurfaceActive() const { return PortableMID!=nullptr; }
    /** Add ripple distortion when mobile HDR uses simplified water. Reuses the surface geometry for a second draw. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenWater|Optics")
    bool bMobileDistortion = false;
    UFUNCTION(BlueprintCallable, Category="OpenWater|Optics")
    void SetMobileDistortion(bool Enabled);
    /** True only when rendering the optional distortion layer. Full water already has refraction. */
    UFUNCTION(BlueprintPure, Category="OpenWater|Optics")
    bool IsMobileDistortionActive() const { return BendMID!=nullptr; }
    /** Single Layer Water extinction inputs in inverse centimetres. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenWater|Optics",meta=(HideAlphaChannel))
    FLinearColor Absorption = FLinearColor(.008f,.0037f,.0047f);
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenWater|Optics",meta=(HideAlphaChannel))
    FLinearColor Scattering = FLinearColor(.00028f,.00082f,.00072f);
    /** Absorb along the refracted view ray. The engine's unbent ray overstates the water at a low camera. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenWater|Optics")
    bool bRefractedPath = false;
    /** Set raw coefficients along the engine's path to the bed. */
    UFUNCTION(BlueprintCallable, Category="OpenWater|Optics")
    bool SetWaterOptics(FLinearColor InAbsorption, FLinearColor InScattering);
    /** Derive Absorption and Scattering from what the water carries, along the refracted path. Match the light over PathMetres, about twice the usual depth. */
    UFUNCTION(BlueprintCallable, Category="OpenWater|Optics")
    bool SetWaterConstituents(const FOpenWaterConstituents& Water, float PathMetres=2.f);
    /** Visual displacement only. The combined short-wave height is bounded by this many metres. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenWater|Optics",meta=(ClampMin="0",ClampMax="0.12"))
    float WindHeightMetres = 0;
    UFUNCTION(BlueprintCallable, Category="OpenWater|Optics")
    bool SetWindWaves(float MaxHeightMetres);
    /** Optical rain rings. No mass or motion is added to the simulation. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenWater|Weather",meta=(ClampMin="0",ClampMax="500"))
    float RainMmPerHour = 0;
    UFUNCTION(BlueprintCallable, Category="OpenWater|Weather")
    bool SetRainRipples(float MillimetresPerHour);
    /** Direction sunlight travels in world space, e.g. a directional light's forward vector. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenWater|Optics")
    FVector SunTravel=FVector(0,0,-1);
    /** Zero uses the inexpensive artistic pattern. A positive value enables GPU light projection. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenWater|Optics",meta=(ClampMin="0",ClampMax="1"))
    float CausticStrength=0;
    UFUNCTION(BlueprintCallable, Category="OpenWater|Optics")
    bool SetWaterCaustics(FVector LightDirection,float Strength);
    /** Twice the grid resolution. RGBA16F = relative power, surface Z, bed Z, contribution weight. */
    UPROPERTY(Transient, BlueprintReadOnly, Category="OpenWater|Optics")
    TObjectPtr<class UTextureRenderTarget2D> CausticField;
    /** Enable the waterline post process for views inside resident or portable water. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenWater|Optics")
    bool bUnderwaterView = false;
    UFUNCTION(BlueprintCallable, Category="OpenWater|Optics")
    bool SetUnderwaterView(bool Enabled);
    UFUNCTION(BlueprintPure, Category="OpenWater|Optics")
    bool IsUnderwaterViewActive() const { return UnderwaterMID!=nullptr; }
    /** Assign a translucent RGBA card to this domain. Tint.A is opacity, Texture is optional sRGB.
     *  UVScale > 1 leaves room on the card to refract the image. The resident pass is game-only. */
    UFUNCTION(BlueprintCallable, Category="OpenWater|Optics")
    bool SetSubmergedMesh(UMeshComponent* Component,int32 Slot,FLinearColor Tint,UTexture2D* Texture=nullptr,float UVScale=1.f);
    /** Restore the material override if the slot still belongs to this domain. */
    UFUNCTION(BlueprintCallable, Category="OpenWater|Optics")
    bool RemoveSubmergedMesh(UMeshComponent* Component,int32 Slot=0);
    UFUNCTION(BlueprintPure, Category="OpenWater|Optics")
    bool HasSubmergedMesh(UMeshComponent* Component,int32 Slot=0,bool ActiveOnly=false) const;
    const TArray<FOpenWaterSubmergedMesh>& GetSubmergedMeshes() const { return SubmergedMeshes; }
    /** Optional repeating sRGB bottom color for reflections outside the screen. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenWater|Optics")
    TObjectPtr<class UTexture2D> UnderwaterBed;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenWater|Optics", meta=(ClampMin=".01",ClampMax="1000"))
    float BedTileMetres=1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenWater|Optics", meta=(ClampMin="0",ClampMax="4"))
    float BedBrightness=1;
    /** Pass a null texture to restore the ambient offscreen fallback. */
    UFUNCTION(BlueprintCallable, Category="OpenWater|Optics")
    bool SetUnderwaterBed(UTexture2D* Texture, float TileMetres=1.f, float Brightness=1.f);
    /** Check the active RHI for compute, filtered texture and UAV support. */
    UFUNCTION(BlueprintPure, Category="OpenWater")
    static bool SupportsResidentSurface();
    /** Check the world feature level as well. For a resident field also require a water material. */
    UFUNCTION(BlueprintPure, Category="OpenWater")
    bool CanUseGPU(bool bRequireResidentSurface = false) const;
    /** Enabling starts the resident field. Disabling synchronizes the CPU copy once. */
    UFUNCTION(BlueprintCallable, Category="OpenWater")
    bool SetResidentSurface(bool Enabled);
    /** Opt in after the resident surface starts. Builds a displaced static mesh once.
     *  Disable to restore procedural geometry. Resetting or leaving resident mode clears it. */
    UFUNCTION(BlueprintCallable, Category="OpenWater|Rendering")
    bool SetRayTracingSurface(bool Enabled);
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenWater",meta=(ClampMin="1",ClampMax="64"))
    int32 MaxResidentSteps = 16;
    /** RGBA = depth, velocity X, velocity Y, bed. SI units. */
    UPROPERTY(Transient,BlueprintReadOnly, Category="OpenWater")
    TObjectPtr<class UTextureRenderTarget2D> WaterField;
    /** RGBA16F = advected foam, wetness, recent local high water in metres, internal time offset. */
    UPROPERTY(Transient,BlueprintReadOnly, Category="OpenWater")
    TObjectPtr<class UTextureRenderTarget2D> SurfaceHistory;
    /** RG16F = coarse and fine bubbles still under water, in layers of packed bubbles. They rise into SurfaceHistory's foam. */
    UPROPERTY(Transient,BlueprintReadOnly, Category="OpenWater")
    TObjectPtr<class UTextureRenderTarget2D> EntrainedAir;
    /** Resident target with two RGBA32F texels per visible jet. Local position (m) and age (s), then velocity (m/s) and seed.
     *  Positive age marks a live record. Draw order can change every frame. */
    UPROPERTY(Transient,BlueprintReadOnly, Category="OpenWater|Breakers")
    TObjectPtr<UTextureRenderTarget2D> BreakField;
    /** Sample 1-64 normalized UVs on CPU or resident GPU. CPU results are ready immediately. Zero means unavailable or busy. */
    UFUNCTION(BlueprintCallable, Category="OpenWater|Probes")
    int32 RequestWaterProbes(const TArray<FVector2D>& Points);
    /** Poll without waiting. Ready consumes the ticket and returns depth, X/Y velocity, bed in SI units. */
    UFUNCTION(BlueprintCallable, Category="OpenWater|Probes")
    EOpenWaterProbeState PollWaterProbes(int32 Ticket, TArray<FVector4>& Samples, double& Seconds);
    /** Discard a queued result. Reset and a backend change also cancel outstanding probes. */
    UFUNCTION(BlueprintCallable, Category="OpenWater|Probes")
    void CancelWaterProbes();
    /** Queue 1-64 world segments. Zero rejects a busy domain or invalid batch. */
    UFUNCTION(BlueprintCallable, Category="OpenWater|Traces")
    int32 RequestWaterTraces(const TArray<FOpenWaterSegment>& Segments);
    /** Ready consumes the ticket. Results use the submission pose and sampled solver time. */
    UFUNCTION(BlueprintCallable, Category="OpenWater|Traces")
    EOpenWaterProbeState PollWaterTraces(int32 Ticket,TArray<FOpenWaterHit>& Hits,double& Seconds);
    UFUNCTION(BlueprintCallable, Category="OpenWater|Traces")
    void CancelWaterTraces();
    /** Explicit blocking handoff for occasional CPU queries. Never call per frame. */
    UFUNCTION(BlueprintCallable, Category="OpenWater")
    bool SyncWaterSnapshot();
    /** Save the completed fluid state for a host SaveGame. Blocks on resident readback.
     *  Pause and retry on another tick if an asynchronous compute batch is pending. */
    UFUNCTION(BlueprintCallable, Category="OpenWater|State")
    bool CaptureWaterCheckpoint(TArray<uint8>& Bytes);
    /** Load trusted checkpoint bytes. Keeps the receiving pose, appearance, backend and play state.
     *  Invalid data leaves this domain untouched. Visual history restarts. */
    UFUNCTION(BlueprintCallable, Category="OpenWater|State")
    bool RestoreWaterCheckpoint(const TArray<uint8>& Bytes);
    /** Advance the GPU surface by a requested interval, even when paused. */
    UFUNCTION(BlueprintCallable, Category="OpenWater")
    bool AdvanceResident(float Seconds);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenWater", meta=(ClampMin="0", ClampMax="4"))
    float TimeScale = 1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenWater")
    FLinearColor LiquidTint = FLinearColor(0.008f,0.18f,0.32f);
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenWater")
    TObjectPtr<UMaterialInterface> SurfaceMaterial;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenWater")
    TObjectPtr<UMaterialInterface> BedMaterial;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenWater")
    bool bShowBed = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenWater|Terrain", meta=(ClampMin="0.01",ClampMax="10"))
    float CellMetres = 0.25f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenWater|Terrain")
    float WaterLevelMetres = 0;
    /** In local metres, row-major from the negative X,Y corner. */
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="OpenWater|Terrain")
    TArray<float> BedMetres;

    /** Import Width times Rows elevations. Omit Rows for the original 4:3 footprint. */
    UFUNCTION(BlueprintCallable, Category="OpenWater|Terrain")
    bool LoadTerrain(int32 Width, float Spacing, float Level, const TArray<float>& Elevations, int32 Rows=0);
    /** Sample first visibility collision along local Z, ignoring this actor. Requires complete coverage. */
    UFUNCTION(BlueprintCallable, Category="OpenWater|Terrain")
    bool SampleTerrain(float HalfRangeMetres = 20);
    /** Carry the local bed, water and active sources to a new upright pose.
     *  Set Continuous for animated steps to retain rendering velocity. */
    UFUNCTION(BlueprintCallable, Category="OpenWater|Terrain")
    bool SetWaterPose(FVector WorldCm,double YawDegrees,bool Continuous=false);

    /** Hold inertial inputs for future steps. Acceleration in actor-local m/s^2,
     *  positive yaw turns X to Y. Zero inputs resume free motion. Does not move the actor. */
    UFUNCTION(BlueprintCallable, Category="OpenWater|Motion")
    bool SetContainerMotion(FVector2D LocalAcceleration,float YawRateRadians=0.f,float YawAccelerationRadians=0.f);

    /** Bake one floor per cell within a local Z interval. Skip explicit overhead actors. */
    UFUNCTION(BlueprintCallable, Category="OpenWater|Terrain", meta=(AutoCreateRefTerm="IgnoredActors"))
    bool SampleTerrainLayer(float BottomMetres,float TopMetres,const TArray<AActor*>& IgnoredActors);

    UFUNCTION(BlueprintCallable, Category="OpenWater")
    void Configure(EOpenWaterPreset Scenario, int32 Width = 64, int32 Rows = 0);
    /** Live columns and rows, including the resolved automatic height. */
    UFUNCTION(BlueprintPure, Category="OpenWater")
    FIntPoint GetWaterResolution() const { return FIntPoint(Grid.width,Grid.height); }
    UFUNCTION(BlueprintCallable, CallInEditor, Category="OpenWater")
    void ResetWater();
    UFUNCTION(BlueprintCallable, Category="OpenWater")
    void SetLiquidTint(FLinearColor Tint);
    UFUNCTION(BlueprintCallable, CallInEditor, Category="OpenWater")
    void BreakSink();
    /** Returns simulated seconds. Large requests can be limited by the work budget. */
    UFUNCTION(BlueprintCallable, Category="OpenWater")
    double AdvanceWater(double Seconds);
    /** Add a uniform batch of vertical rainfall (0..100 mm) without advancing time or changing flow brushes. */
    UFUNCTION(BlueprintCallable, Category="OpenWater|Weather")
    bool AddRainfall(float Millimetres);
    /** Push wet cells outwards (negative inwards) without adding liquid. Speed in [-4,4] m/s. */
    UFUNCTION(BlueprintCallable, Category="OpenWater")
    bool AddWaterImpulse(float U, float V, float RadiusMetres, float SpeedMetresPerSecond);
    /** Push at the first wet crossing, directly on the active backend. True means accepted. A miss changes no water. */
    UFUNCTION(BlueprintCallable, Category="OpenWater|Traces")
    bool AddWaterImpulseAlongSegment(const FOpenWaterSegment& Segment,float RadiusMetres,float SpeedMetresPerSecond);
    /** Replace the negative X wall by a reservoir. Level is local Z. Amplitude is half the tidal range. */
    UFUNCTION(BlueprintCallable, Category="OpenWater|Ocean")
    bool SetOceanEdge(bool Open, float MeanMetres=0, float AmplitudeMetres=0, float PeriodSeconds=12);
    /** Drive a strip along the negative X edge. Acceleration in m/s², phase lag in radians across Y. Zero acceleration stops it. */
    UFUNCTION(BlueprintCallable, Category="OpenWater")
    bool SetWaveMaker(float PeakAcceleration, float PeriodSeconds=4.4f, float BandMetres=4.5f, float PhaseLag=0);
    /** Limit changes in free-surface elevation across wet cells. Preserves longer waves on coarse grids. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenWater|Solver")
    bool bReconstructSurface=false;
    /** Set the scheme for future substeps. Existing depth, flow and the clock stay in place. */
    UFUNCTION(BlueprintCallable, Category="OpenWater|Solver")
    void SetSurfaceReconstruction(bool Enabled);
    /** Separate water from steep, advancing wave fronts and return it on impact. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenWater|Breakers")
    bool bBreakingWaves=false;
    /** Show the airborne crest on resident or portable surfaces. The exchange still runs when hidden. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="OpenWater|Breakers")
    bool bShowBreakerSpray=true;
    /** DrawSpray controls visibility when enabling. Turning off launches lets airborne water land. */
    UFUNCTION(BlueprintCallable, Category="OpenWater|Breakers")
    bool SetBreakingWaves(bool Enabled,bool DrawSpray=true);
    /** Add view-facing droplets on fast resident wakes. This leaves foam transport and physics unchanged. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="OpenWater|Wake")
    bool bWakeSpray=true;
    /** Move an elliptical pressure load between UV endpoints. Body dimensions and peak pressure head are in metres. */
    UFUNCTION(BlueprintCallable, Category="OpenWater|Wake")
    bool StartWaterWake(float StartU, float StartV, float EndU, float EndV, float DurationSeconds,
        float LengthMetres, float BeamMetres, float HeadMetres);
    /** Emit a finite horizontal sheet along local +X. UV specifies the lip. Drop ends at a fixed receiving plane. */
    UFUNCTION(BlueprintCallable, Category="OpenWater|Pour")
    bool StartWaterPour(float U, float V, float DropMetres, float SpeedMetresPerSecond,
        float WidthMetres, float LitresPerSecond, float DurationSeconds, float ReceivingPlaneMetres = 0);
    /** Set a disk source in normalized XY. Negative metres per second drain the disk. */
    UFUNCTION(BlueprintCallable, Category="OpenWater")
    bool SetFlow(float U, float V, float Radius, float MetresPerSecond);
    /** Overwrite a disk with a total signed flow in L/s. UV is normalized.
     *  Radius is in metres. Negative drains, zero clears intersected cells.
     *  Fails without changes if any depth rate would exceed 2 m/s. */
    UFUNCTION(BlueprintCallable, Category="OpenWater")
    bool SetWaterDischarge(float U, float V, float RadiusMetres, float LitresPerSecond);
    /** Apply a one-way outlet for one interval. By default neither clock advances.
     *  The sill uses local Z in the sending domain. Both domains must be CPU or both resident.
     *  For resident pairs only, 1..16 AdvanceSlices interleave transfer and solver steps on both
     *  domains. Drive paused actors to avoid double stepping. Zero coefficient then closes the valve.
     *  True means accepted, including a dry opening. Compare both ledgers after synchronization. */
    UFUNCTION(BlueprintCallable, Category="OpenWater|Outlet")
    bool DrainWaterTo(AOpenWaterDomain* Receiver,FVector2D InletUV,FVector2D ExitUV,float Seconds,
        float SillMetres,float DiameterMetres=.04f,float DischargeCoefficient=.61f,int32 AdvanceSlices=0);
    /** Depth, X velocity, Y velocity and bed height in SI units. */
    UFUNCTION(BlueprintPure, Category="OpenWater")
    FVector4 SampleWater(float U, float V) const;
    UFUNCTION(BlueprintPure, Category="OpenWater")
    FOpenWaterStats GetWaterStats() const;

    /** Empty if the portable surface is inactive. Local positions are in cm. */
    FOpenWaterPortableSurface GetPortableSurface() const;
    const OpenWater::Grid& GetGrid() const { return Grid; }
    void RestoreFlowRates(const std::vector<float>& Rates);
private:
    UPROPERTY(VisibleAnywhere, Category="OpenWater")
    TObjectPtr<UOpenWaterSurfaceComponent> Mesh;
    UPROPERTY(Transient,DuplicateTransient)
    TObjectPtr<class UStaticMeshComponent> RaySurface;
    UPROPERTY(Transient,DuplicateTransient)
    TArray<TObjectPtr<UStaticMeshComponent>> RaySections;
    void ReleaseRaySurface();
    bool RefreshRaySection(int32 Index);
    void ShowSection(int32 Index,bool bVisible);
    void CreateResidentSection();
    UPROPERTY()
    TObjectPtr<UMaterialInterface> PreviewMaterial;
    /** A different shape can have the same cell count. Older assets used only 4:3. */
    UPROPERTY()
    int32 BedWidth = 0;
    OpenWater::Grid Grid;
    OpenWater::PortableFoam FoamHistory;
    TSharedPtr<struct FWaterGPUJob,ESPMode::ThreadSafe> Pending;
    bool CollectPendingBatch();
    void CommitFlowEdit();
    void ApplyOptics();
    friend class UOpenWaterBuoyancyComponent;
    int32 ProbeCell(float U,float V) const;
    TSharedPtr<struct FWaterProbeJob,ESPMode::ThreadSafe> QueueWaterProbes(const TArray<FVector2D>& Points);
    int32 TraceSerial = 0;
    TSharedPtr<struct FOpenWaterTraceBatch> Traces;
    int32 ProbeSerial = 0;
    TSharedPtr<struct FWaterProbeJob,ESPMode::ThreadSafe> Probe;
    TSharedPtr<struct FWaterResident,ESPMode::ThreadSafe> Resident;
    UPROPERTY(Transient)
    TObjectPtr<class UMaterialInstanceDynamic> WaterMID;
    UPROPERTY()
    TObjectPtr<UMaterialInterface> WaterMaterial;
    UPROPERTY()
    TObjectPtr<UMaterialInterface> SideMaterial;
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> SideMID;
    UPROPERTY(Transient)
    TObjectPtr<UTexture2D> PortableSideField;
    void UploadPortableSides();
    bool ClearWaterSides();
    bool RebuildWaterSides();
    UPROPERTY()
    TObjectPtr<UMaterialInterface> PortableMaterial;
    UPROPERTY(Transient,DuplicateTransient)
    TObjectPtr<class UOpenWaterMobileSurface> MobileSurface;
    UPROPERTY(Transient)
    TObjectPtr<class UMaterialInstanceDynamic> PortableMID;
    UPROPERTY()
    TObjectPtr<UMaterialInterface> BendMaterial;
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> BendMID;
    UPROPERTY(Transient)
    TObjectPtr<UTexture2D> PortableField;
    float PortableViewOrigin=0;
    void UpdateMobileDistortion(bool Rebuild);
    void UpdatePortableView(bool Rebuild);
    void RegisterWaterView();
    UPROPERTY()
    TObjectPtr<UMaterialInterface> PortableViewMaterial;
    UPROPERTY()
    TObjectPtr<UMaterialInterface> UnderwaterMaterial;
    UPROPERTY(Transient)
    TObjectPtr<class UPostProcessComponent> UnderwaterPass;
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> UnderwaterMID;
    UPROPERTY()
    TObjectPtr<UMaterialInterface> SubmergedMaterial;
    UPROPERTY()
    TArray<FOpenWaterSubmergedMesh> SubmergedMeshes;
    UPROPERTY(Transient,DuplicateTransient)
    TObjectPtr<UTextureRenderTarget2D> SubmergedDepth;
    bool ApplySubmergedMesh(FOpenWaterSubmergedMesh& Binding);
    void ReleaseSubmergedMeshes();
    void RetireSubmergedMeshes();
    void ReleaseSubmergedDepth();
    void BindViewTransform(UMaterialInstanceDynamic* Instance) const;
    void BindOptics(UMaterialInstanceDynamic* Instance) const;
    FTransform ViewTransform=FTransform::Identity;
    void UpdateViewTransform();
    void ReleaseView();
    FWaterOutput GetWaterOutput();
    bool CanAdvanceResident() const;
    void AdvanceResidentSlice(float Seconds,float SurfaceSeconds);
    void BindCaustics();
    class UTextureRenderTarget2D* MakeWaterTarget(EPixelFormat Format,int32 Scale=1);
    UTextureRenderTarget2D* MakeWaterTarget(EPixelFormat Format,FIntPoint Size);
    void ReleaseSurface();
    UPROPERTY()
    TObjectPtr<UMaterialInterface> BreakerMaterial;
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> BreakerMID;
    UPROPERTY(Transient)
    TObjectPtr<UTexture2D> PortableBreakField;
    int32 PortableBreakerRows=0;
    double StopBreakingAt=0;
    void RebuildBreakerMesh();
    void UploadPortableBreakers();
    void RetireBreakers();
    UPROPERTY()
    TObjectPtr<UMaterialInterface> SheetMaterial;
    UPROPERTY()
    TObjectPtr<UMaterialInterface> SprayMaterial;
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> SheetMID;
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> SprayMID;
    UPROPERTY()
    TObjectPtr<UMaterialInterface> WakeSprayMaterial;
    UPROPERTY(Transient)
    TObjectPtr<UMaterialInstanceDynamic> WakeSprayMID;
    void UpdateWakeSpray(bool bNewTrack=false);
    float PourPlaneMetres=0;
    void RebuildPourMesh();
    void UpdatePourMesh(double Clock);
    void UpdatePourTint();
    FOpenWaterStats Latest;
    bool LeaveResident(bool bRefresh=true);
    double Backlog = 0;
    TArray<FVector> Vertices, Normals;
    TArray<FVector2D> UVs;
    TArray<FColor> Colors;
    TArray<int32> Indices;
    void Refresh(bool Rebuild);
};
