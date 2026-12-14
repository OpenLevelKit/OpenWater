#include "OpenWaterRayMesh.h"
#include "OpenWaterDomain.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "OpenWaterSurfaceComponent.h"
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

#if RHI_RAYTRACING
namespace
{
// Shared vertex data is already triangulated with normals, tangents and UVs.
// Build a single LOD without generating adjacency or duplicate index buffers.
UStaticMeshComponent* BuildMesh(AActor& Owner,UMaterialInterface& Material,int32 Count,
    const TArray<uint32>& Order,const FBox& Bounds,FVector Margin,bool bShadow,bool bDisplace,
    TFunctionRef<void(FStaticMeshVertexBuffers&)> Fill)
{
    if (!Owner.GetRootComponent() || !Count || Order.IsEmpty() || Order.Num()%3 ||
        !Bounds.IsValid || Margin.ContainsNaN() || Margin.GetMin()<0) return nullptr;
    for (int32 I=0;I<Order.Num();I+=3)
    {
        const uint32 A=Order[I],B=Order[I+1],C=Order[I+2];
        if (FMath::Max3(A,B,C)>=uint32(Count) || A==B || B==C || C==A) return nullptr;
    }
    auto Data=MakeUnique<FStaticMeshRenderData>();
    Data->AllocateLODResources(1);
    Data->ScreenSize[0].Default=1.f;
    Data->Bounds=FBoxSphereBounds(Bounds);
    auto& LOD=Data->LODResources[0];
    LOD.SourceMeshBounds=Data->Bounds;
    Fill(LOD.VertexBuffers);
    LOD.bHasColorVertexData=LOD.VertexBuffers.ColorVertexBuffer.GetNumVertices()>0;
    LOD.IndexBuffer.SetIndices(Order,EIndexBufferStride::AutoDetect);
    auto& Section=LOD.Sections.AddDefaulted_GetRef();
    Section.NumTriangles=Order.Num()/3;
    Section.MaxVertexIndex=Count-1;
    Section.bEnableCollision=false;
    Section.bCastShadow=bShadow;
    Data->InitializeRayTracingRepresentationFromRenderingLODs();

    auto* Geometry=NewObject<UStaticMesh>(&Owner,NAME_None,RF_Transient);
    Geometry->bSupportRayTracing=true;
    Geometry->NeverStream=true;
    Geometry->bDoFastBuild=true;
    Geometry->SetLightMapCoordinateIndex(0);
    FStaticMaterial Slot(&Material,TEXT("Water"));
    Slot.UVChannelData=FMeshUVChannelInfo(1.f);
    Geometry->GetStaticMaterials().Add(Slot);
#if WITH_EDITORONLY_DATA
    // In the editor, physics consults the section map instead of the render LOD.
    FMeshSectionInfo Info;
    Info.bEnableCollision=false;
    Info.bCastShadow=bShadow;
    Geometry->GetSectionInfoMap().Set(0,0,Info);
#endif
    Geometry->SetRenderData(MoveTemp(Data));
    Geometry->InitResources();
    Geometry->CreateBodySetup();
    Geometry->SetPositiveBoundsExtension(Margin);
    Geometry->SetNegativeBoundsExtension(Margin);
    // Bounds extension setters alone leave raster culling with an empty box.
    Geometry->CalculateExtendedBounds();
    auto* Instance=NewObject<UStaticMeshComponent>(&Owner,NAME_None,RF_Transient);
    Instance->SetupAttachment(Owner.GetRootComponent());
    Instance->SetMobility(EComponentMobility::Movable);
    Instance->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Instance->SetCanEverAffectNavigation(false);
    Instance->SetCastShadow(bShadow);
    Instance->SetStaticMesh(Geometry);
    // UE 5.9's setter returns early before a scene proxy exists.
    Instance->bEvaluateWorldPositionOffset=true;
    Instance->bEvaluateWorldPositionOffsetInRayTracing=bDisplace;
    Instance->RegisterComponent();
    return Instance;
}
}
#endif

UStaticMeshComponent* OpenWater::CreateRaySurface(AActor& Owner,UMaterialInterface& Material,
    TConstArrayView<FVector> Vertices,TConstArrayView<FVector2D> UVs,
    TConstArrayView<int32> Indices,double HeightMarginCm)
{
#if RHI_RAYTRACING
    if (!CanTraceWaves() || Vertices.IsEmpty() || Vertices.Num()!=UVs.Num()) return nullptr;
    const int32 Count=Vertices.Num();
    FBox Bounds(ForceInit);
    for (int32 I=0;I<Count;++I)
    {
        if (Vertices[I].ContainsNaN() || UVs[I].ContainsNaN()) return nullptr;
        Bounds+=Vertices[I];
    }
    TArray<uint32> Order;
    Order.Reserve(Indices.Num());
    for (int32 I : Indices) Order.Add(uint32(I));
    auto* Component=BuildMesh(Owner,Material,Count,Order,Bounds,FVector(0,0,HeightMarginCm),false,true,
        [&](FStaticMeshVertexBuffers& Buffers)
    {
        auto& Points=Buffers.PositionVertexBuffer;
        auto& Tangents=Buffers.StaticMeshVertexBuffer;
        Points.Init(Count,WITH_EDITOR!=0);
        Tangents.SetUseFullPrecisionUVs(true);
        Tangents.Init(Count,1,WITH_EDITOR!=0);
        for (int32 I=0;I<Count;++I)
        {
            Points.VertexPosition(I)=FVector3f(Vertices[I]);
            Tangents.SetVertexTangents(I,FVector3f::ForwardVector,FVector3f::RightVector,FVector3f::UpVector);
            Tangents.SetVertexUV(I,0,FVector2f(UVs[I]));
        }
    });
    if (Component) Component->ComponentTags.Add(RaySurfaceTag);
    return Component;
#else
    return nullptr;
#endif
}

UStaticMeshComponent* OpenWater::CreateRaySection(UProceduralMeshComponent& Mesh,int32 Index,FVector Margin)
{
#if RHI_RAYTRACING
    if (!CanTraceWaves() || !Mesh.GetOwner() || Index<0 || Index>=Mesh.GetNumSections()) return nullptr;
    auto* Source=Mesh.GetProcMeshSection(Index);
    auto* Material=Mesh.GetMaterial(Index);
    if (!Source || !Material) return nullptr;
    const auto& V=Source->ProcVertexBuffer;
    const int32 Count=V.Num();
    return BuildMesh(*Mesh.GetOwner(),*Material,Count,Source->ProcIndexBuffer,Source->SectionLocalBox,
        Margin,Mesh.CastShadow,!Margin.IsZero(),[&](FStaticMeshVertexBuffers& Buffers)
    {
        auto& P=Buffers.PositionVertexBuffer;
        auto& T=Buffers.StaticMeshVertexBuffer;
        auto& C=Buffers.ColorVertexBuffer;
        P.Init(Count,WITH_EDITOR!=0);
        T.SetUseFullPrecisionUVs(true);
        T.Init(Count,2,WITH_EDITOR!=0);
        C.Init(Count,WITH_EDITOR!=0);
        for (int32 I=0;I<Count;++I)
        {
            const auto& Point=V[I];
            const FVector3f X(Point.Tangent.TangentX),Z(Point.Normal);
            const FVector3f Y=FVector3f::CrossProduct(Z,X)*(Point.Tangent.bFlipTangentY ? -1.f : 1.f);
            P.VertexPosition(I)=FVector3f(Point.Position);
            T.SetVertexTangents(I,X,Y,Z);
            T.SetVertexUV(I,0,FVector2f(Point.UV0));
            T.SetVertexUV(I,1,FVector2f(Point.UV1));
            C.VertexColor(I)=Point.Color;
        }
    });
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
    Mesh->SetSourceOnly(true);
    for (int32 Index=0;Index<Mesh->GetNumSections();++Index)
    {
        if (Index==1 || RefreshRaySection(Index)) continue;
        ReleaseRaySurface();
        return false;
    }
    Mesh->ClearMeshSection(1);
    return true;
}

void AOpenWaterDomain::ReleaseRaySurface()
{
    if (!RaySurface) return;
    RaySurface->DestroyComponent();
    RaySurface=nullptr;
    for (UStaticMeshComponent* Part : RaySections)
        if (Part) Part->DestroyComponent();
    RaySections.Reset();
    Mesh->SetSourceOnly(false);
}

bool AOpenWaterDomain::RefreshRaySection(int32 Index)
{
    if (!RaySurface) return true;
    if (Index>=RaySections.Num()) RaySections.SetNum(Index+1);
    auto& Part=RaySections[Index];
    if (Part) Part->DestroyComponent();
    Part=nullptr;
    auto* Section=Mesh->GetProcMeshSection(Index);
    if (!Section || Section->ProcIndexBuffer.IsEmpty() || !Mesh->GetMaterial(Index)) return true;
    // Spray is seeded at the origin and can travel the full width of the domain.
    const double Reach=FMath::Max(Grid.width,Grid.height)*Grid.dx*100;
    Part=OpenWater::CreateRaySection(*Mesh,Index,Index==0 ? FVector::ZeroVector : FVector(Reach));
    if (!Part)
    {
        UE_LOG(LogTemp,Warning,TEXT("OpenWater: cannot build ray mesh section %d"),Index);
        return false;
    }
    Part->SetVisibility(Section->bSectionVisible);
    return true;
}

void AOpenWaterDomain::ShowSection(int32 Index,bool bVisible)
{
    Mesh->SetMeshSectionVisible(Index,bVisible);
    if (RaySections.IsValidIndex(Index) && RaySections[Index]) RaySections[Index]->SetVisibility(bVisible);
}
