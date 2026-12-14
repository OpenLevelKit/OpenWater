#include "OpenWaterRayMesh.h"
#include "OpenWaterDomain.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "RenderUtils.h"
#if RHI_RAYTRACING
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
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
    // UProceduralMeshComponent feeds its original vertex buffer to ray tracing.
    // A conventional static mesh can evaluate WPO against the resident textures.
    FMeshDescription GridMesh;
    FStaticMeshAttributes Attributes(GridMesh);
    Attributes.Register();
    GridMesh.SetNumUVChannels(1);
    const auto Group=GridMesh.CreatePolygonGroup();
    const FName Slot(TEXT("Water"));
    Attributes.GetPolygonGroupMaterialSlotNames()[Group]=Slot;

    const int32 Count=Vertices.Num();
    const int32 Triangles=Indices.Num()/3;
    GridMesh.ReserveNewVertices(Count);
    GridMesh.ReserveNewVertexInstances(Count);
    GridMesh.ReserveNewEdges(Count*3);
    GridMesh.ReserveNewTriangles(Triangles);
    GridMesh.ReserveNewPolygons(Triangles);
    auto Points=Attributes.GetVertexPositions();
    auto Up=Attributes.GetVertexInstanceNormals();
    auto U=Attributes.GetVertexInstanceTangents();
    auto Signs=Attributes.GetVertexInstanceBinormalSigns();
    auto Coords=Attributes.GetVertexInstanceUVs();
    Coords.SetNumChannels(1);
    for (int32 I=0;I<Count;++I)
    {
        const auto V=GridMesh.CreateVertex();
        Points[V]=FVector3f(Vertices[I]);
        const auto Corner=GridMesh.CreateVertexInstance(V);
        Up[Corner]=FVector3f::UpVector;
        U[Corner]=FVector3f::ForwardVector;
        Signs[Corner]=1;
        Coords.Set(Corner,0,FVector2f(UVs[I]));
    }
    // One vertex instance per point. Newly created IDs follow insertion order.
    GridMesh.SuspendPolygonGroupIndexing();
    for (int32 I=0;I<Indices.Num();I+=3)
    {
        const FVertexInstanceID Corners[]={FVertexInstanceID(Indices[I]),FVertexInstanceID(Indices[I+1]),FVertexInstanceID(Indices[I+2])};
        GridMesh.CreateTriangle(Group,Corners);
    }
    GridMesh.ResumePolygonGroupIndexing();
    auto* Geometry=NewObject<UStaticMesh>(&Owner,NAME_None,RF_Transient);
    Geometry->bSupportRayTracing=true;
    Geometry->GetStaticMaterials().Add(FStaticMaterial(&Material,Slot));
    UStaticMesh::FBuildMeshDescriptionsParams Params;
    Params.bFastBuild=true;
    Params.bCommitMeshDescription=false;
    Params.bMarkPackageDirty=false;
    Params.PerLODOverrides.AddDefaulted_GetRef().bUseFullPrecisionUVs=true;
    if (!Geometry->BuildFromMeshDescriptions({&GridMesh},Params)) return nullptr;
    Geometry->SetPositiveBoundsExtension(FVector(0,0,HeightMarginCm));
    Geometry->SetNegativeBoundsExtension(FVector(0,0,HeightMarginCm));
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
