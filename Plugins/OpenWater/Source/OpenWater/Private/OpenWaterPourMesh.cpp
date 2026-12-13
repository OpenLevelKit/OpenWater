#include "OpenWaterDomain.h"
#include "OpenWaterGPU.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
constexpr int32 SheetSection=2, SpraySection=3;

struct FPourGeometry
{
    TArray<FVector> Positions,Normals;
    TArray<FVector2D> UVs,FieldUVs;
    const FVector2D InverseExtent;
    explicit FPourGeometry(const OpenWater::Grid& Grid) : InverseExtent(1./(Grid.width*Grid.dx),1./(Grid.height*Grid.dx)) {}
    TArray<FColor> Colors;
    TArray<FProcMeshTangent> Tangents;
    TArray<int32> Triangles;

    void Add(FVector Position,FVector Normal,FVector2D UV,FProcMeshTangent Tangent,FColor Color=FColor::White)
    {
        Positions.Add(Position*100);
        Normals.Add(Normal);
        UVs.Add(UV);
        FieldUVs.Add(FVector2D(Position)*InverseExtent+FVector2D(.5,.5));
        Tangents.Add(Tangent);
        Colors.Add(Color);
    }

    void Commit(UProceduralMeshComponent& Mesh,int32 Section,UMaterialInstanceDynamic* Material)
    {
        Mesh.CreateMeshSection(Section,Positions,Triangles,Normals,UVs,FieldUVs,{},{},Colors,Tangents,false);
        Mesh.SetMaterial(Section,Material);
    }
};

void CreateSheet(UProceduralMeshComponent& Mesh,UMaterialInstanceDynamic* Material,
    const OpenWater::Grid& Grid,FVector Lip)
{
    const auto& Pour=Grid.pour;
    const auto& S=Pour.source;
    const int32 Columns=FMath::Clamp(FMath::CeilToInt(S.width*42),12,160);
    const int32 Rows=FMath::Clamp(FMath::CeilToInt(34*(S.drop+float(S.speed*Pour.flight))),24,160);
    FPourGeometry Sheet(Grid);
    for (int32 Row=0;Row<=Rows;++Row)
    {
        const double V=double(Row)/Rows, T=V*Pour.flight;
        const FVector Center=Lip+FVector(S.speed*T,0,-.5*OpenWater::Gravity*T*T);
        const FVector Normal=FVector(OpenWater::Gravity*T,0,S.speed).GetSafeNormal();
        for (int32 Column=0;Column<=Columns;++Column)
        {
            const double U=double(Column)/Columns;
            const int32 I=Sheet.Positions.Num();
            Sheet.Add(Center+FVector(0,(U-.5)*S.width,0),Normal,FVector2D(U,V),
                FProcMeshTangent(FVector::RightVector,true));
            if (Row<Rows && Column<Columns)
            {
                const int32 Next=I+Columns+1;
                Sheet.Triangles.Append({I,I+1,Next,Next,I+1,Next+1});
            }
        }
    }
    Sheet.Commit(Mesh,SheetSection,Material);
}

void CreateSpray(UProceduralMeshComponent& Mesh,UMaterialInstanceDynamic* Material,
    const OpenWater::Grid& Grid,FVector Landing)
{
    const auto& Pour=Grid.pour;
    FRandomStream Noise(40241);
    const auto& S=Pour.source;
    const int32 Count=FMath::Clamp(FMath::RoundToInt(1500*FMath::Sqrt(S.flow)),32,3600);
    FPourGeometry Spray(Grid);
    // Seed each quad once. Its local tangent basis is the domain's XYZ axes.
    // The material supplies the entire trajectory and billboard orientation.
    for (int32 Index=0;Index<Count;++Index)
    {
        FVector P=Landing;
        P.X+=Noise.FRandRange(-.5f,.5f)*(Pour.x1-Pour.x0)*Grid.dx;
        P.Y+=Noise.FRandRange(-.5f,.5f)*S.width;
        P.Z+=.01;
        const FColor Seed(Noise.RandRange(0,255),Noise.RandRange(0,255),Index%7==0 ? 255 : 0);
        const int32 I=Spray.Positions.Num();
        for (int32 Corner=0;Corner<4;++Corner)
        {
            const int32 U=Corner&1,V=Corner>>1;
            Spray.Add(P+FVector(U-.5,V-.5,0)*.0001,FVector::UpVector,FVector2D(U,V),
                FProcMeshTangent(FVector::ForwardVector,false),Seed);
        }
        Spray.Triangles.Append({I,I+2,I+1,I+1,I+2,I+3});
    }
    Spray.Commit(Mesh,SpraySection,Material);
}
}

void AOpenWaterDomain::UpdatePourTint()
{
    if (!SheetMID) return;
    // Approximate the transmitted color over a short optical path in cm.
    auto Channel=[](float K) { return .014f+.24f*FMath::Exp(-210*K); };
    SheetMID->SetVectorParameterValue(TEXT("SheetTint"),
        FLinearColor(Channel(Absorption.R),Channel(Absorption.G),Channel(Absorption.B)));
}

void AOpenWaterDomain::RebuildPourMesh()
{
    if (SheetMID || SprayMID)
    {
        Mesh->SetMaterial(SheetSection,nullptr);
        Mesh->SetMaterial(SpraySection,nullptr);
        SheetMID=nullptr;
        SprayMID=nullptr;
    }
    const auto& Pour=Grid.pour;
    const auto& S=Pour.source;
    if (S.flow<=0 || !SheetMaterial || !SprayMaterial || !CanUseGPU()) return;
    const FVector Lip((S.u-.5)*Grid.width*Grid.dx,(S.v-.5)*Grid.height*Grid.dx,PourPlaneMetres+S.drop);
    const FVector Landing=Lip+FVector(Pour.flight*S.speed,0,-S.drop);
    SheetMID=UMaterialInstanceDynamic::Create(SheetMaterial,this);
    SprayMID=UMaterialInstanceDynamic::Create(SprayMaterial,this);
    UpdatePourTint();
    for (auto* MID : {SheetMID.Get(),SprayMID.Get()})
    {
        MID->SetVectorParameterValue(TEXT("SheetDimensions"),FLinearColor(S.width,float(Pour.flight),S.flow/(S.width*S.speed),1));
        MID->SetScalarParameterValue(TEXT("PourDuration"),S.seconds);
        MID->SetScalarParameterValue(TEXT("ReceiverZ"),PourPlaneMetres);
        if (Resident)
        {
            MID->SetTextureParameterValue(TEXT("SurfaceHistory"),SurfaceHistory);
            MID->SetTextureParameterValue(TEXT("WaterField"),WaterField);
        }
    }
    CreateSheet(*Mesh,SheetMID,Grid,Lip);
    CreateSpray(*Mesh,SprayMID,Grid,Landing);
    UpdatePourMesh(Resident ? Resident->Scheduled : Grid.time);
}

void AOpenWaterDomain::UpdatePourMesh(double Clock)
{
    if (!SheetMID) return;
    const float Age=float(Clock-Grid.pour.start);
    SheetMID->SetScalarParameterValue(TEXT("PourAge"),Age);
    SprayMID->SetScalarParameterValue(TEXT("PourAge"),Age);
    const double Completed=Resident ? Latest.Seconds : Grid.time;
    if (Completed>Grid.pour.LastImpact()+1.)
    {
        Mesh->SetMeshSectionVisible(SheetSection,false);
        Mesh->SetMeshSectionVisible(SpraySection,false);
        Mesh->SetMaterial(SheetSection,nullptr);
        Mesh->SetMaterial(SpraySection,nullptr);
        SheetMID=nullptr;
        SprayMID=nullptr;
    }
}
