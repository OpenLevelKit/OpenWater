#include "OpenWaterRayMesh.h"
#include "OpenWaterDomain.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "RenderUtils.h"
#if RHI_RAYTRACING
#include "StaticMeshResources.h"
#endif

bool OpenWater::CanTraceWaves()
{
#if RHI_RAYTRACING
    const auto* WPO=IConsoleManager::Get().FindConsoleVariable(TEXT("r.RayTracing.Geometry.StaticMeshes.WPO"));
    return IsRayTracingEnabled() && WPO && WPO->GetInt()==1;
#else
    return false;
#endif
}

UStaticMeshComponent* OpenWater::CreateRaySurface(AActor& Owner,UMaterialInterface& Material,
    TConstArrayView<FVector> Vertices,TConstArrayView<FVector2D> UVs,
    TConstArrayView<int32> Indices,double HeightMarginCm)
{
#if RHI_RAYTRACING
    if (!CanTraceWaves() || !Owner.GetRootComponent() || Vertices.IsEmpty() || Vertices.Num()!=UVs.Num()
        || Indices.IsEmpty() || Indices.Num()%3 || !FMath::IsFinite(HeightMarginCm) || HeightMarginCm<0) return nullptr;
    for (int32 I=0;I<Indices.Num();I+=3)
    {
        const int32 A=Indices[I],B=Indices[I+1],C=Indices[I+2];
        if (!Vertices.IsValidIndex(A) || !Vertices.IsValidIndex(B) || !Vertices.IsValidIndex(C)
            || A==B || B==C || C==A) return nullptr;
    }
    // A water grid already has shared indices and a complete tangent basis.
    // Fill one LOD directly. No adjacency, normals or UVs need to be generated.
    auto Data=MakeUnique<FStaticMeshRenderData>();
    Data->AllocateLODResources(1);
    Data->ScreenSize[0].Default=1.f;
    Data->Bounds=FBoxSphereBounds(FBox(Vertices.GetData(),Vertices.Num()));
    auto& LOD=Data->LODResources[0];
    LOD.SourceMeshBounds=Data->Bounds;
    auto& Points=LOD.VertexBuffers.PositionVertexBuffer;
    auto& Tangents=LOD.VertexBuffers.StaticMeshVertexBuffer;
    const int32 Count=Vertices.Num();
    Points.Init(Count,WITH_EDITOR!=0);
    Tangents.SetUseFullPrecisionUVs(true);
    Tangents.Init(Count,1,WITH_EDITOR!=0);
    for (int32 I=0;I<Count;++I)
    {
        if (Vertices[I].ContainsNaN() || UVs[I].ContainsNaN()) return nullptr;
        Points.VertexPosition(I)=FVector3f(Vertices[I]);
        Tangents.SetVertexTangents(I,FVector3f::ForwardVector,FVector3f::RightVector,FVector3f::UpVector);
        Tangents.SetVertexUV(I,0,FVector2f(UVs[I]));
    }
    TArray<uint32> Order;
    Order.Reserve(Indices.Num());
    for (int32 I : Indices) Order.Add(uint32(I));
    LOD.IndexBuffer.SetIndices(Order,EIndexBufferStride::AutoDetect);
    auto& Section=LOD.Sections.AddDefaulted_GetRef();
    Section.NumTriangles=Order.Num()/3;
    Section.MaxVertexIndex=Count-1;
    Section.bEnableCollision=false;
    Section.bCastShadow=false;
    Data->InitializeRayTracingRepresentationFromRenderingLODs();

    auto* Geometry=NewObject<UStaticMesh>(&Owner,NAME_None,RF_Transient);
    Geometry->bSupportRayTracing=true;
    Geometry->NeverStream=true;
    Geometry->bDoFastBuild=true;
    Geometry->SetLightMapCoordinateIndex(0);
    FStaticMaterial Slot(&Material,TEXT("Water"));
    Slot.UVChannelData=FMeshUVChannelInfo(1.f);
    Geometry->GetStaticMaterials().Add(Slot);
    Geometry->SetRenderData(MoveTemp(Data));
    Geometry->InitResources();
    Geometry->CreateBodySetup();
    Geometry->SetPositiveBoundsExtension(FVector(0,0,HeightMarginCm));
    Geometry->SetNegativeBoundsExtension(FVector(0,0,HeightMarginCm));
    // Bounds extension setters alone leave raster culling with an empty box.
    Geometry->CalculateExtendedBounds();
    auto* Instance=NewObject<UStaticMeshComponent>(&Owner,NAME_None,RF_Transient);
    Instance->SetStaticMesh(Geometry);
    Instance->SetupAttachment(Owner.GetRootComponent());
    Instance->SetMobility(EComponentMobility::Movable);
    Instance->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Instance->SetCanEverAffectNavigation(false);
    Instance->SetCastShadow(false);
    // UE 5.9's setter returns early before a scene proxy exists.
    Instance->bEvaluateWorldPositionOffset=true;
    Instance->bEvaluateWorldPositionOffsetInRayTracing=true;
    Instance->RegisterComponent();
    return Instance;
#else
    return nullptr;
#endif
}

bool AOpenWaterDomain::SetRayTracingSurface(bool Enabled)
{
    if (!Enabled)
    {
        if (RaySurface)
        {
            ReleaseRaySurface();
            CreateResidentSection();
        }
        return true;
    }
    if (!WaterMID || !Resident || !OpenWater::CanTraceWaves()) return false;
    if (RaySurface) return true;
    double Margin=Grid.width*Grid.dx;
    for (const auto& Cell : Grid.cells)
        Margin=FMath::Max(Margin,double(FMath::Max(FMath::Abs(Cell.bed),FMath::Abs(Cell.bed+Cell.h)))+.12);
    RaySurface=OpenWater::CreateRaySurface(*this,*WaterMID,Vertices,UVs,Indices,Margin*100);
    if (!RaySurface) return false;
    Mesh->ClearMeshSection(1);
    return true;
}

void AOpenWaterDomain::ReleaseRaySurface()
{
    if (RaySurface) RaySurface->DestroyComponent();
    RaySurface=nullptr;
}
