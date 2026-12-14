#include "WaterLabScene.h"
#include "WaterLabMode.h"
#include "OpenWaterDomain.h"
#include "OpenWaterRayMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/Texture2D.h"
#include "Math/Float16Color.h"
#include "RHITypes.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "ProfilingDebugging/CsvProfiler.h"

CSV_DEFINE_CATEGORY(WaterLab,true);

namespace
{
// Increasing spacing keeps the triangles small at the join while reaching the horizon.
double OuterDistance(int32 I, double First, double Ratio)
{
    return First*(FMath::Pow(Ratio,I)-1)/(Ratio-1);
}
// Both paths share the bed and vertex locations. Only the desktop
// material needs a simulation texture. Coordinates extend past UV 0.
struct FSeawardGrid
{
    const OpenWater::Grid& Field;
    int32 Side,Stride;
    TArray<FVector> Vertices,Normals;
    TArray<FVector2D> UV;
    TArray<int32> Indices;

    FSeawardGrid(const OpenWater::Grid& Grid,int32 Rows,int32 Sides,FVector2D First,FVector2D Ratio)
        : Field(Grid),Side(Sides),Stride(Grid.height+2*Sides)
    {
        const double Pitch=Grid.dx*100;
        Vertices.Reserve(Rows*Stride);
        Normals.Init(FVector::UpVector,Rows*Stride);
        UV.Reserve(Rows*Stride);
        Indices.Reserve((Rows-1)*(Stride-1)*6);
        for (int32 I=0;I<Rows;++I)
        {
            const double X=(.5-Grid.width*.5)*Pitch-OuterDistance(I,First.X,Ratio.X);
            for (int32 J=-Side;J<Grid.height+Side;++J)
            {
                const int32 K=FMath::Clamp(J,0,Grid.height-1);
                const double Y=(K+.5-Grid.height*.5)*Pitch+FMath::Sign(J-K)*OuterDistance(FMath::Abs(J-K),First.Y,Ratio.Y);
                const int32 V=Vertices.Emplace(X,Y,0);
                UV.Emplace(.5+X/(Grid.width*Pitch),.5+Y/(Grid.height*Pitch));
                if (I+1<Rows && J+1<Grid.height+Side)
                    Indices.Append({V,V+Stride,V+1,V+1,V+Stride,V+Stride+1});
            }
        }
    }

    void AddBed(UProceduralMeshComponent& Sea,UMaterialInterface* Material)
    {
        // Single Layer Water needs opaque geometry behind the surface.
        for (int32 V=0;V<Vertices.Num();++V)
        {
            FVector& P=Vertices[V];
            const int32 J=FMath::Clamp(V%Stride-Side,0,Field.height-1);
            const float EdgeZ=Field.cells[J*Field.width].bed*100;
            P.Z=EdgeZ-FMath::Clamp((Vertices[0].X-P.X)*.55,0.,3200.);
            UV[V]=FVector2D(P.X/190,P.Y/190);
        }
        Sea.CreateMeshSection(1,Vertices,Indices,Normals,UV,{},{},false);
        Sea.SetMaterial(1,Material);
    }
};

UProceduralMeshComponent* NewSea(AOpenWaterDomain& Domain)
{
    auto* Sea=NewObject<UProceduralMeshComponent>(&Domain);
    Sea->SetupAttachment(Domain.GetRootComponent());
    Sea->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Sea->SetCastShadow(false);
    return Sea;
}

constexpr int32 PortableSide=44,JoinRow=10;
const FColor DeepWater(255,128,128,127);
}

UMaterialInstanceDynamic* FWaterLabScene::AddOffshore()
{
    // Optical extension only. All exchanges, wetting and probes stay in the
    // simulated region. The first row of vertices coincides with column 0.
    const auto& Grid=Domain->GetGrid();
    const double Pitch=Grid.dx*100;
    FSeawardGrid Data(Grid,164,108,{5,8},{1.048,1.075});
    auto* Sea=NewSea(*Domain);
    const bool bTrace=Domain->GetWaterStats().bRayTracingSurface;
    auto* Surface=UMaterialInstanceDynamic::Create(Material(TEXT("Offshore")),Domain);
    Surface->SetTextureParameterValue(TEXT("WaterField"),Domain->WaterField);
    Surface->SetScalarParameterValue(TEXT("CellMetres"),Grid.dx);
    if (bTrace)
    {
        const double Start=FPlatformTime::Seconds();
        // The same hardware displacement mode on both sides of the seam.
        auto* Rays=OpenWater::CreateRaySurface(*Domain,*Surface,Data.Vertices,Data.UV,Data.Indices,Grid.width*Pitch);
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
        Sea->CreateMeshSection(0,Data.Vertices,Data.Indices,Data.Normals,Data.UV,{},{},false);
        Sea->SetMaterial(0,Surface);
    }
    Data.AddBed(*Sea,Domain->BedMaterial);
    if (bTrace)
    {
        if (!OpenWater::CreateRaySection(*Sea,1))
            UE_LOG(LogTemp,Error,TEXT("Could not build the offshore bed mesh"));
    }
    else Sea->RegisterComponent();
    return Surface;
}

void AWaterLabHUD::BuildPortableSea()
{
    // Reuse the surface material, including time, optics and wind. The
    // nearest ten spans follow the live grid. The far section stays static.
    auto* TankMesh=Cast<UProceduralMeshComponent>(Domain->GetRootComponent());
    auto* Surface=TankMesh ? TankMesh->GetMaterial(1) : nullptr;
    if (!Surface || !Domain->IsPortableSurfaceActive())
    {
        UE_LOG(LogTemp,Error,TEXT("Portable sea requires the CPU water mesh"));
        return;
    }
    FSeawardGrid Data(Domain->GetGrid(),48,PortableSide,{25,25},{1.17,1.19});
    PortableSea=NewSea(*Domain);
    const int32 Edge=JoinRow*Data.Stride;
    TArray<FVector> Far;
    TArray<FVector2D> Coord;
    TArray<FColor> Colors;
    TArray<int32> Triangles;
    Far.Append(Data.Vertices.GetData()+Edge,Data.Vertices.Num()-Edge);
    Coord.Append(Data.UV.GetData()+Edge,Far.Num());
    Colors.Init(DeepWater,Far.Num());
    const int32 Span=JoinRow*(Data.Stride-1)*6;
    for (int32 I=Span;I<Data.Indices.Num();++I) Triangles.Add(Data.Indices[I]-Edge);
    TArray<FVector> Up;
    Up.Init(FVector::UpVector,Far.Num());
    PortableSea->CreateMeshSection(2,Far,Triangles,Up,Coord,Colors,{},false);
    PortableSea->SetMaterial(2,Surface);

    const int32 Count=Edge+Data.Stride;
    SeaStrip.Append(Data.Vertices.GetData(),Count);
    SeaNormals.Init(FVector::UpVector,Count);
    SeaColors.Init(DeepWater,Count);
    Coord.Reset();
    Coord.Append(Data.UV.GetData(),Count);
    Triangles.Reset();
    Triangles.Append(Data.Indices.GetData(),Span);
    PortableSea->CreateMeshSection(0,SeaStrip,Triangles,SeaNormals,Coord,SeaColors,{},false);
    PortableSea->SetMaterial(0,Surface);
    Data.AddBed(*PortableSea,Domain->BedMaterial);
    UpdatePortableSea();
    PortableSea->RegisterComponent();
}

void AWaterLabHUD::UpdatePortableSea()
{
    CSV_SCOPED_TIMING_STAT(WaterLab,Coast);
    const auto& Grid=Domain->GetGrid();
    const auto* Water=CastChecked<UProceduralMeshComponent>(Domain->GetRootComponent())->GetProcMeshSection(1);
    const int32 Stride=Grid.height+2*PortableSide;
    if (!Water || Water->ProcVertexBuffer.Num()!=Grid.width*Grid.height || SeaStrip.Num()!=(JoinRow+1)*Stride) return;
    for (int32 I=0;I<JoinRow;++I)
    {
        const float Mix=FMath::SmoothStep(0.f,float(JoinRow),float(I));
        for (int32 J=-JoinRow+1;J<Grid.height+JoinRow-1;++J)
        {
            const int32 K=FMath::Clamp(J,0,Grid.height-1);
            const auto& V=Water->ProcVertexBuffer[K*Grid.width];
            const int32 Index=I*Stride+J+PortableSide;
            const float Weight=(1-Mix)*(1-FMath::SmoothStep(0.f,float(JoinRow),float(FMath::Abs(J-K))));
            SeaStrip[Index].Z=V.Position.Z*Weight;
            SeaNormals[Index]=FMath::Lerp(FVector::UpVector,V.Normal,Weight).GetSafeNormal();
            auto Blend=[Weight](int32 A,int32 B){return uint8(FMath::RoundToInt(A+Weight*(B-A)));};
            SeaColors[Index]=FColor(Blend(255,V.Color.R),Blend(128,V.Color.G),Blend(128,V.Color.B),Blend(DeepWater.A,V.Color.A));
        }
    }
    PortableSea->UpdateMeshSection(0,SeaStrip,SeaNormals,{},SeaColors,{});
    UpdatePortableBed();
}

void AWaterLabHUD::ReportPortableSea() const
{
    if (!PortableSea) return;
    const auto& Grid=Domain->GetGrid();
    const auto* Water=CastChecked<UProceduralMeshComponent>(Domain->GetRootComponent())->GetProcMeshSection(1);
    const auto* Strip=PortableSea->GetProcMeshSection(0);
    int32 Matched=0;
    if (Water && Strip)
    {
        for (int32 J=0;J<Grid.height;++J)
        {
            const auto& A=Water->ProcVertexBuffer[J*Grid.width];
            const auto& B=Strip->ProcVertexBuffer[J+PortableSide];
            Matched+=A.Position.Equals(B.Position,.00001) && A.Normal.Equals(B.Normal,.00001) &&
                A.UV0.Equals(B.UV0,.00001) && A.Color==B.Color;
        }
    }
    if (PortableBed)
    {
        int32 Wet=0,Damp=0;
        for (int32 I=0;I<BedMarks.Num();++I)
        {
            Wet+=Grid.cells[I].h>.009f;
            Damp+=Grid.cells[I].h<.0003f && BedMarks[I].X>.02f;
        }
        UE_LOG(LogTemp,Display,TEXT("WaterLab: Portable bed wet=%d damp=%d cells=%d seconds=%.6f receivers=%d"),
            Wet,Damp,BedMarks.Num(),BedTime,ShallowReceivers.Num());
    }
    UE_LOG(LogTemp,Display,TEXT("WaterLab: Portable horizon matched=%d/%d vertices=%d"),Matched,Grid.height,SeaStrip.Num());
}

// Sand and rocks only need four channels of the resident textures.
// Feed both material parameters from one small, clamp-filtered texture.
void AWaterLabHUD::CreatePortableBed()
{
    const auto& Grid=Domain->GetGrid();
    if (!GPixelFormats[PF_FloatRGBA].Supported) return;
    PortableBed=UTexture2D::CreateTransient(Grid.width,Grid.height,PF_FloatRGBA);
    if (!PortableBed) return;
    PortableBed->SRGB=false;
    PortableBed->NeverStream=true;
    PortableBed->Filter=TF_Bilinear;
    PortableBed->AddressX=TA_Clamp;
    PortableBed->AddressY=TA_Clamp;
    PortableBed->UpdateResource();
    BedMarks.SetNumZeroed(Grid.width*Grid.height);
}

void AWaterLabHUD::UpdatePortableBed()
{
    const auto& Grid=Domain->GetGrid();
    if (!PortableBed || BedTime==Grid.time || BedMarks.Num()!=int32(Grid.cells.size())) return;
    const float Dt=float(FMath::Max(0.,Grid.time-BedTime));
    if (Grid.time<BedTime) FMemory::Memzero(BedMarks.GetData(),BedMarks.Num()*sizeof(FVector2f));
    BedTime=Grid.time;

    if (!ShallowReceivers.IsEmpty())
    {
        const FVector Sun=Lighting.SunTravel();
        const FLinearColor Data(Sun.X,Sun.Y,Sun.Z,float(FMath::Fmod(BedTime,32.)));
        for (auto& Material : ShallowReceivers)
            Material->SetVectorParameterValue(TEXT("ShallowSunTime"),Data);
    }

    // Both pointers passed to the render thread must outlive this frame.
    struct FBedFrame
    {
        FUpdateTextureRegion2D Region;
        TArray<FFloat16Color> Data;
    };
    const auto Frame=MakeShared<FBedFrame,ESPMode::ThreadSafe>();
    Frame->Region=FUpdateTextureRegion2D(0,0,0,0,Grid.width,Grid.height);
    Frame->Data.Reserve(BedMarks.Num());
    for (int32 I=0;I<BedMarks.Num();++I)
    {
        const auto& Cell=Grid.cells[I];
        auto& Mark=BedMarks[I];
        const float Z=Cell.bed+Cell.h;
        // Match SurfaceMemory in OpenWater.usf. Retain the history in
        // float so the slow retreat of a high-water mark survives rounding.
        Mark.Y=Mark.X>0 ? Mark.Y-.018f*Dt : Z;
        if (Cell.h>.0003f) Mark.Y=FMath::Max(Mark.Y,Z);
        Mark.X=FMath::Max(FMath::SmoothStep(.0003f,.009f,Cell.h),Mark.X-.14f*Dt);
        Frame->Data.Emplace(FLinearColor(Cell.h,Mark.X,Mark.Y,Cell.bed));
    }
    PortableBed->UpdateTextureRegions(0,1,&Frame->Region,Grid.width*sizeof(FFloat16Color),
        sizeof(FFloat16Color),reinterpret_cast<uint8*>(Frame->Data.GetData()),
        [Frame](uint8*,const FUpdateTextureRegion2D*){});
}
