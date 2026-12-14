#include "WaterLabScene.h"
#include "OpenWaterDomain.h"
#include "OpenWaterRayMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
// Increasing spacing keeps the triangles small at the join while reaching the horizon.
double OuterDistance(int32 I, double First, double Ratio)
{
    return First*(FMath::Pow(Ratio,I)-1)/(Ratio-1);
}
}

UMaterialInstanceDynamic* FWaterLabScene::AddOffshore()
{
    // Optical extension only. All exchanges, wetting and probes stay in the
    // simulated region. The first row of vertices coincides with column 0.
    const auto& Grid=Domain->GetGrid();
    const double Pitch=Grid.dx*100;
    constexpr int32 Rows=164,Side=108;
    const int32 Stride=Grid.height+2*Side;
    TArray<FVector> Vertices,Normals;
    TArray<FVector2D> UV;
    TArray<int32> Indices;
    Vertices.Reserve(Rows*Stride);
    Normals.Init(FVector::UpVector,Rows*Stride);
    UV.Reserve(Rows*Stride);
    Indices.Reserve((Rows-1)*(Stride-1)*6);
    for (int32 I=0;I<Rows;++I)
    {
        const double X=(.5-Grid.width*.5)*Pitch-OuterDistance(I,5,1.048);
        for (int32 J=-Side;J<Grid.height+Side;++J)
        {
            const int32 K=FMath::Clamp(J,0,Grid.height-1);
            const double Y=(K+.5-Grid.height*.5)*Pitch+FMath::Sign(J-K)*OuterDistance(FMath::Abs(J-K),8,1.075);
            const int32 V=Vertices.Emplace(X,Y,0);
            UV.Emplace(.5+X/(Grid.width*Pitch),.5+Y/(Grid.height*Pitch));
            if (I+1<Rows && J+1<Grid.height+Side)
                Indices.Append({V,V+Stride,V+1,V+1,V+Stride,V+Stride+1});
        }
    }
    auto* Sea=NewObject<UProceduralMeshComponent>(Domain);
    Sea->SetupAttachment(Domain->GetRootComponent());
    Sea->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Sea->SetCastShadow(false);
    const bool bTrace=Domain->GetWaterStats().bRayTracingSurface;
    auto* Surface=UMaterialInstanceDynamic::Create(Material(TEXT("Offshore")),Domain);
    Surface->SetTextureParameterValue(TEXT("WaterField"),Domain->WaterField);
    Surface->SetScalarParameterValue(TEXT("CellMetres"),Grid.dx);
    if (bTrace)
    {
        const double Start=FPlatformTime::Seconds();
        // The same hardware displacement mode on both sides of the seam.
        auto* Rays=OpenWater::CreateRaySurface(*Domain,*Surface,Vertices,UV,Indices,Grid.width*Pitch);
        if (Rays)
        {
            UE_LOG(LogTemp,Display,TEXT("WaterLab: Displaced offshore mesh created in %.3f ms"),1000*(FPlatformTime::Seconds()-Start));
        }
        else
        {
            UE_LOG(LogTemp,Error,TEXT("Could not build the offshore ray mesh"));
        }
    }
    else
    {
        Sea->CreateMeshSection(0,Vertices,Indices,Normals,UV,{},{},false);
        Sea->SetMaterial(0,Surface);
    }
    // A receding seabed gives Single Layer Water an opaque transmission depth.
    for (int32 V=0;V<Vertices.Num();++V)
    {
        FVector& P=Vertices[V];
        const int32 J=FMath::Clamp(V%Stride-Side,0,Grid.height-1);
        const float EdgeZ=Grid.cells[J*Grid.width].bed*100;
        P.Z=EdgeZ-FMath::Clamp((Vertices[0].X-P.X)*.55,0.,3200.);
        UV[V]=FVector2D(P.X/190,P.Y/190);
    }
    Sea->CreateMeshSection(1,Vertices,Indices,Normals,UV,{},{},false);
    Sea->SetMaterial(1,Domain->BedMaterial);
    if (bTrace)
    {
        if (!OpenWater::CreateRaySection(*Sea,1))
            UE_LOG(LogTemp,Error,TEXT("Could not build the offshore bed mesh"));
    }
    else Sea->RegisterComponent();
    return Surface;
}
