#pragma once

#include "EditorSubsystem.h"
#include "ToolsetCore/ToolsetProvider.h"
#include "OpenWaterDomain.h"
#include "OpenWaterBuoyancyComponent.h"
#include "OpenWaterToolset.generated.h"

USTRUCT()
struct FWaterBodyReport
{
    GENERATED_BODY()
    UPROPERTY() FString ActorPath;
    UPROPERTY() TArray<FOpenWaterSphere> Spheres;
    UPROPERTY() FOpenWaterFloatState State;
};

USTRUCT()
struct FWaterLayerReport
{
    GENERATED_BODY()
    UPROPERTY() FString ActorPath;
    UPROPERTY() FString ComponentName;
    UPROPERTY() int32 Slot=0;
    UPROPERTY() FLinearColor Tint=FLinearColor::White;
    UPROPERTY() FString TexturePath;
    UPROPERTY() float ImageScale=1;
    UPROPERTY() bool Active=false;
};

USTRUCT()
struct FWaterReport
{
    GENERATED_BODY()
    UPROPERTY() FString Error;
    UPROPERTY() FString Id;
    UPROPERTY() FString Scenario;
    UPROPERTY() int32 Width = 0;
    UPROPERTY() int32 Height = 0;
    UPROPERTY() bool Running = false;
    UPROPERTY() FVector WorldCm=FVector::ZeroVector;
    UPROPERTY() double YawDegrees=0;
    UPROPERTY() float SpacingMetres=0;
    UPROPERTY() FOpenWaterStats Stats;
    UPROPERTY() TArray<FWaterBodyReport> Buoyancy;
    UPROPERTY() TArray<FWaterLayerReport> SubmergedMeshes;
    UPROPERTY() bool UnderwaterEnabled = false;
    UPROPERTY() bool UnderwaterActive = false;
    UPROPERTY() FString UnderwaterBedPath;
    UPROPERTY() float BedTileMetres = 1;
    UPROPERTY() float BedBrightness = 1;
    UPROPERTY() bool PortableActive = false;
    UPROPERTY() bool MobileDistortionEnabled = false;
    UPROPERTY() bool MobileDistortionActive = false;
    UPROPERTY() float WindHeightMetres = 0;
    UPROPERTY() float RainMmPerHour = 0;
    UPROPERTY() float CausticStrength = 0;
    UPROPERTY() bool CausticsActive = false;
    UPROPERTY() FVector SunTravel = FVector::DownVector;
    UPROPERTY() float OceanMeanMetres = 0;
    UPROPERTY() float OceanAmplitudeMetres = 0;
    UPROPERTY() float OceanPeriodSeconds = 0;
    UPROPERTY() float AccelerationX = 0;
    UPROPERTY() float AccelerationY = 0;
    UPROPERTY() float YawRateRadians = 0;
    UPROPERTY() float YawAccelerationRadians = 0;
    UPROPERTY() float WaveAcceleration = 0;
    UPROPERTY() float WavePeriodSeconds = 0;
    UPROPERTY() float WaveBandMetres = 0;
    UPROPERTY() float WavePhaseLag = 0;
    UPROPERTY() double DepthMetres = 0;
    UPROPERTY() double VelocityX = 0;
    UPROPERTY() double VelocityY = 0;
    UPROPERTY() double BedMetres = 0;
    UPROPERTY() FLinearColor Absorption = FLinearColor::Black;
    UPROPERTY() FLinearColor Scattering = FLinearColor::Black;
};

USTRUCT()
struct FWaterProbeReport
{
    GENERATED_BODY()
    UPROPERTY() FString Error;
    UPROPERTY() int32 Ticket=0;
    UPROPERTY() bool Ready=false;
    UPROPERTY() double Seconds=0;
    UPROPERTY() double DepthMetres=0;
    UPROPERTY() double VelocityX=0;
    UPROPERTY() double VelocityY=0;
    UPROPERTY() double BedMetres=0;
};

USTRUCT()
struct FWaterTraceReport
{
    GENERATED_BODY()
    UPROPERTY() FString Error;
    UPROPERTY() int32 Ticket=0;
    UPROPERTY() bool Ready=false;
    UPROPERTY() double Seconds=0;
    UPROPERTY() TArray<FOpenWaterHit> Hits;
};

/** OpenWater depth simulation, level editing and measurement. Uses PIE when active. */
UCLASS()
class UOpenWaterToolset : public UEditorSubsystem, public IToolsetProvider
{
    GENERATED_BODY()
public:
    void Initialize(FSubsystemCollectionBase& Collection) override;
    void Deinitialize() override;

    /** List OpenWater actors in the active world. Use returned Id for all other calls. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Read"),Category="OpenWater")
    static TArray<FWaterReport> ListWater();

    /** Create a paused sink, drain, breach, beach, river, lake or dam at world centimetres. Width 32–1024, Rows 24–1024 or 0 for 4:3. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport CreateWater(const FString& Scenario, int32 Width=64, float X=0, float Y=0, float Z=0, int32 Rows=0);

    /** Carry a unit-scale domain to world centimetres with an upright yaw. Retains water, bed, clock and local sources. Enable Continuous during animation. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport MoveWaterDomain(const FString& Id,FVector WorldCm,double YawDegrees,bool Continuous=false);

    /** Expose the outer edges of a tank. Stats.bWaterSidesActive is true while the resident renderer draws them. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport SetWaterSides(const FString& Id,bool Enabled);

    /** Hold local acceleration in m/s^2 and yaw derivatives (rad/s and rad/s^2) for the next steps. All zeros to release. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport SetContainerMotion(const FString& Id,float AccelerationX=0.f,float AccelerationY=0.f,
        float YawRateRadians=0.f,float YawAccelerationRadians=0.f);

    /** Reset to a preset with Width 32–1024 and Rows 24–1024 or 0 for 4:3. Clears runtime edits. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport ConfigureWater(const FString& Id, const FString& Scenario, int32 Width=64, int32 Rows=0);

    /** Inspect litres, mass error and one point at normalized coordinates. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Read"),Category="OpenWater")
    static FWaterReport InspectWater(const FString& Id, float U=0.5f, float V=0.5f);

    /** With ticket=0 request a CPU or resident GPU sample at normalized U,V. Poll the returned ticket until ready. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Read"),Category="OpenWater")
    static FWaterProbeReport ProbeWater(const FString& Id, int32 Ticket=0, float U=0.5f, float V=0.5f);

    /** Trace 1-64 world segments in cm against wet solver triangles. If not ready, poll with empty Segments and the returned Ticket. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Read"),Category="OpenWater")
    static FWaterTraceReport TraceWater(const FString& Id,const TArray<FOpenWaterSegment>& Segments,int32 Ticket=0);

    /** Set raw absorption and scattering in RGB inverse centimetres. For natural water use SetWaterConstituents. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport SetWaterOptics(const FString& Id, float AbsorbRed, float AbsorbGreen, float AbsorbBlue,
        float ScatterRed, float ScatterGreen, float ScatterBlue);

    /** Set natural water colour from what it carries, per metre. Cdom440 / Particle550 / Sediment440: clear stream 0.3/0.3/0, forest stream 1.5/0.5/0, tannin river 10/1/0, turbid river 2/20/1.6. Replaces raw optics. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport SetWaterConstituents(const FString& Id, float Cdom440, float Particle550, float Sediment440=0.f,
        float CdomSlope=.017f, float ParticleExponent=.7f, float BackscatterRatio=.0183f, float PathMetres=2.f);

    /** Project refracted sunlight onto the simulated bed. Use a world-space downward direction of travel. Strength 0 releases the map. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport SetWaterCaustics(const FString& Id, float SunX, float SunY, float SunZ, float Strength);

    /** Enable underwater optics on resident or portable water. Check UnderwaterActive for the live pass. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport SetUnderwaterView(const FString& Id, bool Enabled);

    /** Supply a tiled sRGB Texture2D asset path for hidden underwater reflections. Pass an empty path to clear it. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport SetUnderwaterBed(const FString& Id, const FString& TexturePath, float TileMetres=1.f, float Brightness=1.f);

    /** Register an RGBA layer on an actor's mesh. In game, resident water replaces the slot until disabled.
     *  Leave ComponentName empty for the mesh root. ImageScale > 1 pads the edges. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport SetWaterTranslucency(const FString& Id,const FString& ActorPath,bool Enabled,int32 Slot=0,
        const FString& ComponentName=TEXT(""),const FString& TexturePath=TEXT(""),
        float Red=1.f,float Green=1.f,float Blue=1.f,float Opacity=.5f,float ImageScale=1.f);

    /** Bind a physics actor using its full object path in this world. Sphere offsets use cm, radii use metres. Pass [] to release. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport SetWaterBuoyancy(const FString& Id,const FString& ActorPath,const TArray<FOpenWaterSphere>& Spheres);

    /** List local project checkpoint slot names. Loading validates the contents. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Read"),Category="OpenWater")
    static TArray<FString> ListWaterCheckpoints();

    /** Save completed solver state to Saved/OpenWater/Checkpoints. Blocking. Slot takes 1-48 lowercase ASCII letters,
     *  digits, hyphens or underscores. Only set Replace to overwrite this specific slot. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport SaveWaterCheckpoint(const FString& Id,const FString& Slot,bool Replace=false);

    /** Replace a domain's simulation from a trusted local slot. Keeps pose, appearance, backend and play state. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport LoadWaterCheckpoint(const FString& Id,const FString& Slot);

    /** Apply step (CPU), resident (enable compute surface), ray_mesh (opt into hardware ray tracing), procedural (restore resident mesh), gpu_step, sync (blocking snapshot), portable (CPU with water material), diagnostic (preview colors), cancel_probe, cancel_trace, break, reset, pause or play. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport ControlWater(const FString& Id, const FString& Action, float Seconds=0.033333f);

    /** Apply an outward (negative inward) radial velocity pulse to wet cells without adding water. Speed up to 4 m/s. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport ImpulseWater(const FString& Id, float U, float V, float RadiusMetres, float SpeedMetresPerSecond);

    /** Apply a radial velocity pulse to the first wet crossing of a world segment in centimetres. A miss is a no-op. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport ImpulseWaterAlongSegment(const FString& Id,const FOpenWaterSegment& Segment,
        float RadiusMetres,float SpeedMetresPerSecond);

    /** Move a pressure footprint in a straight line from StartUV to EndUV. Length and beam are full axes in metres, beam >= 4 cells. Head sets peak pressure in metres of water. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport StartWaterWake(const FString& Id, float StartU, float StartV, float EndU, float EndV,
        float DurationSeconds, float LengthMetres, float BeamMetres, float HeadMetres);

    /** Start one finite sheet from the specified UV towards +X. Set drop to the receiving plane, speed in m/s, width in m, discharge in L/s and finite duration in s. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport PourWater(const FString& Id, float U, float V, float DropMetres, float SpeedMetresPerSecond,
        float WidthMetres, float LitresPerSecond, float DurationSeconds, float ReceivingPlaneMetres=0);

    /** Request extra ripple distortion for mobile HDR with simplified water. Check mobileDistortionActive. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport SetMobileDistortion(const FString& Id, bool Enabled);

    /** Set visual wind waves in metres, 0 to 0.12. Zero disables the effect. Probes still read the simulated depth. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport SetWindWaves(const FString& Id, float MaxHeightMetres);

    /** Set visible rain rings from 0 to 500 mm/h. Does not change water volume. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport SetRainRipples(const FString& Id, float MillimetresPerHour);

    /** Deposit 0 to 100 mm of uniform rain once. This adds volume. Sync resident samples to inspect the ledger. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport AddRainfall(const FString& Id, float Millimetres);

    /** Open the negative X wall to a quiescent reservoir. Local mean Z and tidal amplitude in metres. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport SetOceanEdge(const FString& Id, bool Enabled, float MeanMetres=0,
        float AmplitudeMetres=0, float PeriodSeconds=12);

    /** Enable limited surface reconstruction for subsequent CPU and GPU steps. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport SetSurfaceReconstruction(const FString& Id,bool Enabled);

    /** Enable free flight on steep fronts. DrawSpray controls resident and portable surfaces. Disable to stop new launches while existing parcels land. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport SetBreakingWaves(const FString& Id, bool Enabled, bool DrawSpray=true);

    /** Periodic wave tank at negative X. Acceleration in m/s² (0 stops), band in metres, phase lag in radians across Y. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport SetWaveMaker(const FString& Id, float PeakAcceleration, float PeriodSeconds=4.4f,
        float BandMetres=4.5f, float PhaseLag=0);

    /** Paint a disk of depth rate in normalized XY. Negative drains, zero clears. Range -2 to 2 metres/s. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport PaintFlow(const FString& Id, float U, float V, float Radius, float MetresPerSecond);

    /** Paint total flow in litres/s over a disk in metres. Normalized UV. Negative drains,
     *  zero clears. Rejects edits above 2 m/s in any cell. Overwrites intersected cells. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport SetWaterDischarge(const FString& Id, float U, float V, float RadiusMetres, float LitresPerSecond);

    /** Drain from Id into ReceiverId for one interval on two CPU or two resident fields.
     *  Leave AdvanceSlices at 0 for transfer only. Set 1..16 to step both resident solvers in equal slices.
     *  Use paused actors for manual stepping. Zero coefficient closes the valve in this mode.
     *  InletUV and ExitUV are normalized. SillMetres uses local Z in the sender. Returns the sender's report. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport DrainWaterTo(const FString& Id,const FString& ReceiverId,FVector2D InletUV,FVector2D ExitUV,
        float Seconds,float SillMetres,float DiameterMetres=.04f,float DischargeCoefficient=.61f,int32 AdvanceSlices=0);

    /** Set the play backend and preview tint. Unsupported GPU targets fall back to CPU. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport SetWaterPreview(const FString& Id, bool UseGPU, float Red, float Green, float Blue);

    /** Reset to row-major bed elevations, indexed y*Width+x. Spacing, Level and Elevations are local metres. Rows=0 uses floor(3*Width/4). */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport LoadWaterTerrain(const FString& Id, int32 Width, float Spacing, float Level,
        const TArray<float>& Elevations, int32 Rows=0);

    /** Bake complete visibility collision for up to 49152 cells into a custom preset. Units are local metres. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write"),Category="OpenWater")
    static FWaterReport BakeWaterTerrain(const FString& Id, float Spacing, float Level, float HalfRange=20);

    /** Bake a floor between two local Z limits in metres. Ignore bridge actors with their scene references. Resets water on success. */
    UFUNCTION(meta=(AICallable,AIAccessMode="Write",AutoCreateRefTerm="IgnoredActors"),Category="OpenWater")
    static FWaterReport BakeWaterLayer(const FString& Id,float Spacing,float Level,
        float BottomMetres,float TopMetres,const TArray<AActor*>& IgnoredActors);
};
