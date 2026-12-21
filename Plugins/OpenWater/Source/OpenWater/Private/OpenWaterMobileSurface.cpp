#include "OpenWaterMobileSurface.h"
#include "OpenWaterDomain.h"
#include "DynamicMeshBuilder.h"
#include "GlobalRenderResources.h"
#include "LocalVertexFactory.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "RenderUtils.h"
#include "MeshElementCollector.h"
#include "PrimitiveSceneProxy.h"
#include "PrimitiveUniformShaderParametersBuilder.h"
#include "SceneInterface.h"
#include "SceneManagement.h"
#include "SceneView.h"
#include "StaticMeshResources.h"

namespace
{
// Along a ray through a height field, both horizontal coordinates are
// monotone. Visit rows from each edge toward the eye, then do the same
// for columns within a row. Cells on opposite sides cannot occlude each
// other. Crossing a cell boundary changes the order only on that axis.
template<typename Index>
void WriteGrid(Index* Out,FIntPoint Size,FVector2D Eye)
{
    const int32 W=Size.X;
    const int32 CutX=FMath::FloorToInt(FMath::Clamp(Eye.X,0.,double(W-1)));
    const int32 CutY=FMath::FloorToInt(FMath::Clamp(Eye.Y,0.,double(Size.Y-1)));
    for (int32 Row=0;Row<Size.Y-1;++Row)
    {
        const int32 Y=Row<CutY ? Row : Size.Y-2-(Row-CutY);
        for (int32 Col=0;Col<W-1;++Col)
        {
            const int32 X=Col<CutX ? Col : W-2-(Col-CutX);
            const int32 I=Y*W+X;
            // Same diagonal and winding as the depth-tested surface.
            *Out++=Index(I);   *Out++=Index(I+W); *Out++=Index(I+1);
            *Out++=Index(I+1); *Out++=Index(I+W); *Out++=Index(I+W+1);
        }
    }
}

struct FMobileSample
{
    float Z;
    FVector3f Normal;
    FColor Color;
};

class FMobileWaterProxy final : public FPrimitiveSceneProxy
{
    FStaticMeshVertexBuffers Buffers;
    FLocalVertexFactory Factory;
    FMaterialRelevance Relevance;
    const FMaterialRenderProxy* Material;
    const FMaterialRenderProxy* Distortion=nullptr;
    FIntPoint Size;
    double Pitch;

public:
    FMobileWaterProxy(UOpenWaterMobileSurface* Water,const FOpenWaterPortableSurface& Mesh,const OpenWater::Grid& Grid)
        : FPrimitiveSceneProxy(Water)
        , Factory(GetScene().GetFeatureLevel(),"OpenWaterMobile")
        , Relevance(Water->GetMaterialRelevance(GetScene().GetShaderPlatform()))
        , Material(Mesh.Material->GetRenderProxy())
        , Size(Grid.width,Grid.height)
        , Pitch(Grid.dx*100.)
    {
        if (const auto* Layer=Water->GetMaterial(1)) Distortion=Layer->GetRenderProxy();
        TArray<FDynamicMeshVertex> Points;
        Points.Reserve(Mesh.Positions.Num());
        for (int32 I=0;I<Mesh.Positions.Num();++I)
            Points.Emplace(FVector3f(Mesh.Positions[I]),FVector3f::ForwardVector,FVector3f(Mesh.Normals[I]),
                FVector2f(Mesh.UV[I]),Mesh.Colors[I]);
        Buffers.InitFromDynamicVertex(&Factory,Points);
    }

    virtual ~FMobileWaterProxy() override
    {
        Factory.ReleaseResource();
        Buffers.ColorVertexBuffer.ReleaseResource();
        Buffers.StaticMeshVertexBuffer.ReleaseResource();
        Buffers.PositionVertexBuffer.ReleaseResource();
    }

    void Update(FRHICommandListBase& Cmd,TConstArrayView<FMobileSample> Points)
    {
        auto& P=Buffers.PositionVertexBuffer;
        auto& T=Buffers.StaticMeshVertexBuffer;
        auto& C=Buffers.ColorVertexBuffer;
        check(Points.Num()==int32(P.GetNumVertices()));
        for (int32 I=0;I<Points.Num();++I)
        {
            P.VertexPosition(I).Z=Points[I].Z;
            T.SetVertexTangents(I,FVector3f::ForwardVector,FVector3f::RightVector,Points[I].Normal);
            C.VertexColor(I)=Points[I].Color;
        }
        // The UV stream is immutable. Leave it in place between frames.
        auto Stream=[&Cmd](FVertexBuffer& Buffer,const void* Data,uint32 Bytes)
        {
            auto* Dest=Cmd.LockBuffer(Buffer.VertexBufferRHI,0,Bytes,RLM_WriteOnly);
            FMemory::Memcpy(Dest,Data,Bytes);
            Cmd.UnlockBuffer(Buffer.VertexBufferRHI);
        };
        Stream(P,P.GetVertexData(),P.GetStride()*P.GetNumVertices());
        Stream(T.TangentsVertexBuffer,T.GetTangentData(),T.GetTangentSize());
        Stream(C,C.GetVertexData(),C.GetStride()*C.GetNumVertices());
    }

    virtual void GetDynamicMeshElements(const TArray<const FSceneView*>& Views,const FSceneViewFamily&,
        uint32 Visible,FMeshElementCollector& Collector) const override
    {
        const uint32 Count=6*(Size.X-1)*(Size.Y-1);
        const uint32 Max=Size.X*Size.Y-1;
        const FMatrix ToGrid=GetLocalToWorld().Inverse();
        for (int32 I=0;I<Views.Num();++I)
        {
            if (!(Visible & (1u<<I))) continue;
            const auto& View=*Views[I];
            FVector2D Eye;
            if (View.IsPerspectiveProjection())
            {
                const FVector P=ToGrid.TransformPosition(View.ViewMatrices.GetViewOrigin());
                Eye=FVector2D(P.X/Pitch+.5*(Size.X-1),P.Y/Pitch+.5*(Size.Y-1));
            }
            else
            {
                const FVector D=ToGrid.TransformVector(View.GetViewDirection());
                Eye=FVector2D(D.X>0 ? 0 : Size.X,D.Y>0 ? 0 : Size.Y);
            }
            auto Order=Collector.GetDynamicIndexBuffer().Allocate(Count,Max<=MAX_uint16 ? 2 : 4);
            if (!Order.IsValid()) continue;
            if (Max<=MAX_uint16) WriteGrid(reinterpret_cast<uint16*>(Order.Buffer),Size,Eye);
            else WriteGrid(reinterpret_cast<uint32*>(Order.Buffer),Size,Eye);

            auto& Parameters=Collector.AllocateOneFrameResource<FDynamicPrimitiveUniformBuffer>();
            FPrimitiveUniformShaderParametersBuilder Builder;
            BuildUniformShaderParameters(Builder);
            Parameters.Set(Collector.GetRHICommandList(),Builder);

            // The optional refraction draw reuses the geometry, order and bounds.
            auto Submit=[&](const FMaterialRenderProxy* Pass)
            {
                auto& Draw=Collector.AllocateMesh();
                Draw.MaterialRenderProxy=Pass;
                Draw.VertexFactory=&Factory;
                Draw.Type=PT_TriangleList;
                Draw.ReverseCulling=IsLocalToWorldDeterminantNegative();
                Draw.DepthPriorityGroup=SDPG_World;
                Draw.bCanApplyViewModeOverrides=false;
                auto& Batch=Draw.Elements[0];
                Batch.IndexBuffer=Order.IndexBuffer;
                Batch.FirstIndex=Order.FirstIndex;
                Batch.MaxVertexIndex=Max;
                Batch.NumPrimitives=Count/3;
                Batch.PrimitiveUniformBufferResource=&Parameters.UniformBuffer;
                Collector.AddMesh(I,Draw);
            };
            Submit(Material);
            if (Distortion) Submit(Distortion);
        }
    }

    virtual FPrimitiveViewRelevance GetViewRelevance(const FSceneView* View) const override
    {
        FPrimitiveViewRelevance Result;
        Relevance.SetPrimitiveViewRelevance(Result);
        Result.bDynamicRelevance=true;
        Result.bDrawRelevance=IsShown(View);
        Result.bRenderInMainPass=ShouldRenderInMainPass();
        return Result;
    }

    virtual SIZE_T GetTypeHash() const override
    {
        static char Id;
        return reinterpret_cast<SIZE_T>(&Id);
    }

    virtual uint32 GetMemoryFootprint() const override
    {
        return sizeof(*this)+GetAllocatedSize()+Size.X*Size.Y*
            (Buffers.PositionVertexBuffer.GetStride()+Buffers.ColorVertexBuffer.GetStride())+
            Buffers.StaticMeshVertexBuffer.GetTangentSize()+Buffers.StaticMeshVertexBuffer.GetTexCoordSize();
    }
};
}

FPrimitiveSceneProxy* UOpenWaterMobileSurface::CreateSceneProxy()
{
    const auto* Domain=CastChecked<AOpenWaterDomain>(GetOwner());
    auto Surface=Domain->GetPortableSurface();
    return Surface.Material ? new FMobileWaterProxy(this,Surface,Domain->GetGrid()) : nullptr;
}

void UOpenWaterMobileSurface::UpdateGrid(const FOpenWaterPortableSurface& Surface)
{
    LocalBounds=FBoxSphereBounds(FBox(Surface.Positions.GetData(),Surface.Positions.Num()));
    UpdateBounds();
    MarkRenderTransformDirty();
    if (!SceneProxy || IsRenderStateDirty()) return;
    TArray<FMobileSample> Frame;
    Frame.SetNumUninitialized(Surface.Positions.Num());
    for (int32 I=0;I<Frame.Num();++I)
        Frame[I]={float(Surface.Positions[I].Z),FVector3f(Surface.Normals[I]),Surface.Colors[I]};

    auto* Proxy=static_cast<FMobileWaterProxy*>(SceneProxy);
    ENQUEUE_RENDER_COMMAND(OpenWaterMobileUpload)(
        [Proxy,Frame=MoveTemp(Frame)](FRHICommandListImmediate& Cmd) { Proxy->Update(Cmd,Frame); });
}

void AOpenWaterDomain::SetMobileDistortion(bool Enabled)
{
    if (bMobileDistortion==Enabled) return;
    bMobileDistortion=Enabled;
    if (PortableMID) UpdateMobileDistortion(false);
}

static bool SupportsMobileDistortion(const UWorld* World)
{
    if (!World) return false;
    const auto Platform=GetFeatureLevelShaderPlatform(World->GetFeatureLevel());
    if (!IsMobilePlatform(Platform) || !IsMobileHDR() || !IsUsingSingleLayerWaterFallback(Platform))
        return false;
    // Read the current scalability state. A second pass before translucency
    // does not have the composited fallback water to distort.
    static auto* Quality=IConsoleManager::Get().FindConsoleVariable(TEXT("r.RefractionQuality"));
    static auto* Disabled=IConsoleManager::Get().FindConsoleVariable(TEXT("r.DisableDistortion"));
    static auto* Before=IConsoleManager::Get().FindConsoleVariable(TEXT("r.Mobile.Distortion.BeforeTranslucency"));
    return Quality && Quality->GetInt()>0 && Disabled && !Disabled->GetBool() && Before && !Before->GetBool();
}

void AOpenWaterDomain::UpdateMobileDistortion(bool Rebuild)
{
    if (!MobileSurface || !bMobileDistortion || !BendMaterial || !SupportsMobileDistortion(GetWorld()))
    {
        if (MobileSurface && BendMID) MobileSurface->SetMaterial(1,nullptr);
        BendMID=nullptr;
        return;
    }
    if (Rebuild || !BendMID)
    {
        if (!BendMID) BendMID=UMaterialInstanceDynamic::Create(BendMaterial,this);
        BendMID->SetVectorParameterValue(TEXT("ExtentMetres"),FLinearColor(Grid.width*Grid.dx,Grid.height*Grid.dx,0));
        BendMID->SetScalarParameterValue(TEXT("WindHeightMetres"),WindHeightMetres);
        BendMID->SetScalarParameterValue(TEXT("RainMmPerHour"),RainMmPerHour);
        MobileSurface->SetMaterial(1,BendMID);
    }
    BendMID->SetScalarParameterValue(TEXT("WaterTime"),float(FMath::Fmod(Grid.time,32.)));
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterGridOrderTest,"OpenWater.Simulation.MobileGridOrder",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWaterGridOrderTest::RunTest(const FString&)
{
    // The old row-major mesh put the far crest in front at sunset.
    // Exercise the reverse direction, both sides of a diagonal and both
    // index sizes. A winding or coverage error opens a hole at the split.
    auto Check=[this](FIntPoint Size,FVector2D Eye,auto Tag)
    {
        TArray<decltype(Tag)> Indices;
        const int32 W=Size.X,H=Size.Y;
        Indices.SetNumUninitialized(6*(W-1)*(H-1));
        WriteGrid(Indices.GetData(),Size,Eye);
        TArray<int32> Rank;
        Rank.Init(-1,W*H);
        for (int32 I=0;I<Indices.Num();I+=6)
        {
            const int32 A=Indices[I];
            if (A%W>=W-1 || A/W>=H-1 || Rank[A]!=-1 ||
                Indices[I+1]!=A+W || Indices[I+2]!=A+1 || Indices[I+3]!=A+1 ||
                Indices[I+4]!=A+W || Indices[I+5]!=A+W+1)
            {
                AddError(TEXT("Missing, repeated or inverted mobile water triangle"));
                return;
            }
            Rank[A]=I;
        }
        for (int32 Y=0;Y<H-1;++Y)
        for (int32 X=0;X<W-1;++X)
        {
            const int32 I=Y*W+X;
            // Across each shared edge, draw the cell on the eye side last.
            if ((X<W-2 && (Rank[I]>Rank[I+1])!=(Eye.X<X+1)) ||
                (Y<H-2 && (Rank[I]>Rank[I+W])!=(Eye.Y<Y+1)))
            {
                AddError(TEXT("A distant mobile cell can cover a nearer wave"));
                return;
            }
        }
    };
    for (const auto Eye : {FVector2D(-1,-1),FVector2D(62,55),FVector2D(1.1,3.2),
        FVector2D(32.7,-10),FVector2D(-50,12.3),FVector2D(4,6)})
        Check({65,48},Eye,uint16{});
    Check({96,72},{34.94,39.05},uint16{});
    Check({256,256},{254,112},uint16{});
    Check({384,288},{177.2,112.5},uint32{});
    return !HasAnyErrors();
}
#endif
