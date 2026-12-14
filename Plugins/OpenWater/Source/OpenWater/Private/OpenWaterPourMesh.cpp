#include "OpenWaterDomain.h"
#include "OpenWaterGPU.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "OpenWaterSurfaceComponent.h"

namespace
{
constexpr int32 SheetSection=2, SpraySection=3, WakeSection=4, BreakerSection=5;

struct FWaterGeometry
{
    TArray<FVector> Positions,Normals;
    TArray<FVector2D> UVs,FieldUVs;
    const FVector2D InverseExtent;
    explicit FWaterGeometry(const OpenWater::Grid& Grid) : InverseExtent(1./(Grid.width*Grid.dx),1./(Grid.height*Grid.dx)) {}
    TArray<FColor> Colors;
    TArray<FProcMeshTangent> Tangents;
    TArray<int32> Triangles;

    FVector2D FieldUV(FVector Position) const
    {
        return FVector2D(Position)*InverseExtent+FVector2D(.5,.5);
    }

    void Add(FVector Position,FVector Normal,FVector2D UV,FProcMeshTangent Tangent,FColor Color=FColor::White)
    {
        Positions.Add(Position*100);
        Normals.Add(Normal);
        UVs.Add(UV);
        FieldUVs.Add(FieldUV(Position));
        Tangents.Add(Tangent);
        Colors.Add(Color);
    }

    void Billboard(FVector Anchor,FColor Seed,FVector2D Record)
    {
        const int32 I=Positions.Num();
        for (int32 Corner=0;Corner<4;++Corner)
        {
            const int32 U=Corner&1,V=Corner>>1;
            Add(Anchor+FVector(U-.5,V-.5,0)*.0001,FVector::UpVector,FVector2D(U,V),
                FProcMeshTangent(FVector::ForwardVector,false),Seed);
            FieldUVs.Last()=Record;
        }
        Triangles.Append({I,I+2,I+1,I+1,I+2,I+3});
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
    FWaterGeometry Sheet(Grid);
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
    const OpenWater::Grid& Grid,int32 Section,int32 Count,FVector Center,FVector2D Size)
{
    FRandomStream Noise(40241);
    FWaterGeometry Spray(Grid);
    // Seed each quad once. Its local tangent basis is the domain's XYZ axes.
    // The material supplies the entire trajectory and billboard orientation.
    // Reuse the impact draw call for airborne spray at taller falls.
    // Alpha tells the material which trajectory to use. Keep the wake
    // and the impact seeds identical regardless of the extra count.
    const float Drop=Grid.pour.source.drop;
    const int32 Extra=Section==SpraySection ?
        FMath::Min(6400,FMath::RoundToInt(Count*FMath::Clamp(Drop-.5f,0.f,2.f))) : 0;
    for (int32 Index=0;Index<Count+Extra;++Index)
    {
        const bool bAir=Index>=Count;
        FVector P=Center;
        if (!bAir) P.X+=Noise.FRandRange(-.5f,.5f)*Size.X;
        P.Y+=Noise.FRandRange(-.5f,.5f)*Size.Y;
        const bool bMist=bAir ? (Index-Count)%9==0 : Index%7==0;
        const FColor Seed(Noise.RandRange(0,255),Noise.RandRange(0,255),bMist ? 255 : 0,bAir ? 0 : 255);
        Spray.Billboard(P,Seed,Spray.FieldUV(P));
    }
    Spray.Commit(Mesh,Section,Material);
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
    if (S.flow<=0 || !SheetMaterial || !SprayMaterial || !CanUseGPU())
    {
        RefreshRaySection(SheetSection);
        RefreshRaySection(SpraySection);
        return;
    }
    const FVector Lip((S.u-.5)*Grid.width*Grid.dx,(S.v-.5)*Grid.height*Grid.dx,PourPlaneMetres+S.drop);
    const FVector Landing=Lip+FVector(Pour.flight*S.speed,0,-S.drop);
    SheetMID=UMaterialInstanceDynamic::Create(SheetMaterial,this);
    SprayMID=UMaterialInstanceDynamic::Create(SprayMaterial,this);
    UpdatePourTint();
    for (auto* MID : {SheetMID.Get(),SprayMID.Get()})
    {
        MID->SetVectorParameterValue(TEXT("SheetDimensions"),FLinearColor(S.width,float(Pour.flight),S.flow/(S.width*S.speed),S.speed));
        MID->SetScalarParameterValue(TEXT("PourDuration"),S.seconds);
        MID->SetScalarParameterValue(TEXT("ReceiverZ"),PourPlaneMetres);
        if (Resident)
        {
            MID->SetTextureParameterValue(TEXT("SurfaceHistory"),SurfaceHistory);
            MID->SetTextureParameterValue(TEXT("WaterField"),WaterField);
        }
    }
    CreateSheet(*Mesh,SheetMID,Grid,Lip);
    const int32 Count=FMath::Clamp(FMath::RoundToInt(1500*FMath::Sqrt(S.flow)),32,3600);
    CreateSpray(*Mesh,SprayMID,Grid,SpraySection,Count,Landing+FVector(0,0,.01),FVector2D((Pour.x1-Pour.x0)*Grid.dx,S.width));
    RefreshRaySection(SheetSection);
    RefreshRaySection(SpraySection);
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
        ShowSection(SheetSection,false);
        ShowSection(SpraySection,false);
        Mesh->SetMaterial(SheetSection,nullptr);
        Mesh->SetMaterial(SpraySection,nullptr);
        SheetMID=nullptr;
        SprayMID=nullptr;
    }
}

void AOpenWaterDomain::UpdateWakeSpray(bool bNewTrack)
{
    // The first passage seeds the section. Further passages only change
    // material parameters until the domain topology or backend changes.
    const auto& Wake=Grid.wake;
    const auto& S=Wake.source;
    if (WakeSprayMID && (!Resident || !Mesh->GetProcMeshSection(WakeSection)))
    {
        Mesh->SetMaterial(WakeSection,nullptr);
        WakeSprayMID=nullptr;
        RefreshRaySection(WakeSection);
    }
    if (!Resident || !WakeSprayMaterial || !bWakeSpray || S.head<=0 || Latest.Seconds>Wake.End()+.65)
    {
        if (WakeSprayMID && Mesh->IsMeshSectionVisible(WakeSection))
            ShowSection(WakeSection,false);
        return;
    }
    if (!WakeSprayMID)
    {
        WakeSprayMID=UMaterialInstanceDynamic::Create(WakeSprayMaterial,this);
        CreateSpray(*Mesh,WakeSprayMID,Grid,WakeSection,2048,FVector::ZeroVector,FVector2D::ZeroVector);
        RefreshRaySection(WakeSection);
        bNewTrack=true;
    }
    if (!Mesh->IsMeshSectionVisible(WakeSection))
    {
        ShowSection(WakeSection,true);
        bNewTrack=true;
    }
    if (bNewTrack)
    {
        WakeSprayMID->SetTextureParameterValue(TEXT("WaterField"),WaterField);
        WakeSprayMID->SetTextureParameterValue(TEXT("SurfaceHistory"),SurfaceHistory);
        WakeSprayMID->SetScalarParameterValue(TEXT("CellMetres"),Grid.dx);
        WakeSprayMID->SetScalarParameterValue(TEXT("WakeDuration"),S.seconds);
        WakeSprayMID->SetVectorParameterValue(TEXT("WakeTrack"),FLinearColor(S.u0,S.v0,Wake.tx,Wake.ty));
        WakeSprayMID->SetVectorParameterValue(TEXT("WakeShape"),FLinearColor(S.length,S.beam,S.head,Wake.speed));
    }
    WakeSprayMID->SetScalarParameterValue(TEXT("WakeAge"),float(Resident->Scheduled-Wake.start));
}

void AOpenWaterDomain::RebuildBreakerMesh()
{
    if (!Resident || !BreakerMaterial || !bShowBreakerSpray || Grid.breakers.slots.empty())
    {
        if (Mesh->GetProcMeshSection(BreakerSection))
        {
            Mesh->ClearMeshSection(BreakerSection);
            Mesh->SetMaterial(BreakerSection,nullptr);
        }
        RefreshRaySection(BreakerSection);
        BreakField=nullptr;
        BreakerMID=nullptr;
        return;
    }
    if (BreakerMID && Mesh->GetProcMeshSection(BreakerSection)) return;

    // Pack two texels per visible parcel. The GPU appends only live
    // particles, so this draw call has a bounded cost on large grids.
    constexpr int32 Columns=128;
    const int32 Rows=FMath::Min(64,FMath::DivideAndRoundUp(int32(Grid.breakers.slots.size()),Columns));
    BreakField=MakeWaterTarget(PF_A32B32G32R32F,FIntPoint(2*Columns,Rows));
    BreakerMID=UMaterialInstanceDynamic::Create(BreakerMaterial,this);
    BreakerMID->SetTextureParameterValue(TEXT("BreakField"),BreakField);
    BreakerMID->SetScalarParameterValue(TEXT("CellMetres"),Grid.dx);
    FWaterGeometry Particles(Grid);
    for (int32 J=0;J<Rows*Columns;++J)
    {
        const FVector2D Record((J%Columns+.25)/Columns,(J/Columns+.5)/Rows);
        Particles.Billboard(FVector::ZeroVector,FColor::White,Record);
    }
    Particles.Commit(*Mesh,BreakerSection,BreakerMID);
    RefreshRaySection(BreakerSection);
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterSprayTest,"OpenWater.Simulation.SprayAnchors",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWaterSprayTest::RunTest(const FString&)
{
    OpenWater::Grid Grid;
    Grid.Reset(OpenWater::Scene::Custom,64);
    Grid.dx=.25f;
    Grid.pour.source.drop=3.f;
    auto* Mesh=NewObject<UProceduralMeshComponent>();
    CreateSpray(*Mesh,nullptr,Grid,SpraySection,32,FVector(3,-2,.1),FVector2D(1,2));
    const auto* Section=Mesh->GetProcMeshSection(SpraySection);
    if (!TestNotNull(TEXT("Spray geometry"),Section)) return false;
    const auto& Vertices=Section->ProcVertexBuffer;
    if (!TestEqual(TEXT("Impact and airborne quads"),Vertices.Num(),3*32*4)) return false;
    for (int32 I=0;I<Vertices.Num();I+=4)
    {
        const auto& Corner=Vertices[I];
        const FVector Center=(Corner.Position+Vertices[I+3].Position)*.5;
        const FVector2D UV(.5+Center.X/1600,.5+Center.Y/1200);
        if (!TestTrue(TEXT("Only the first 32 launch from the pool"),(Corner.Color.A>0)==(I<32*4)))
            return false;
        for (int32 J=0;J<4;++J)
            if (!TestTrue(TEXT("All corners sample the pool at the launch site"),
                Vertices[I+J].UV1.Equals(UV,1.e-6))) return false;
    }
    Grid.pour.source.drop=.2f;
    CreateSpray(*Mesh,nullptr,Grid,SpraySection,32,FVector(3,-2,.1),FVector2D(1,2));
    return TestEqual(TEXT("No airborne mist on a short pour"),
        Mesh->GetProcMeshSection(SpraySection)->ProcVertexBuffer.Num(),32*4);
}
#endif
