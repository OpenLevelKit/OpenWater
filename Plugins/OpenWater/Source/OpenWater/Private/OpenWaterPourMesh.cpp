#include "OpenWaterDomain.h"
#include "OpenWaterGPU.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "OpenWaterSurfaceComponent.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "RenderUtils.h"
#include "RHIGlobals.h"
#include "RHITypes.h"
#include "Misc/App.h"

namespace
{
constexpr int32 SheetSection=2, SpraySection=3, WakeSection=4, BreakerSection=5, SideSection=6, BendSection=7;

// One upload per field. Keep both pointers alive until the RHI is
// through with the frame, even if the domain changes backend in between.
struct FPortableFrame
{
    TArray<FLinearColor> Texels;
    FUpdateTextureRegion2D Region;
};

UTexture2D* MakePortableField(int32 Width,int32 Height)
{
    auto* Field=UTexture2D::CreateTransient(Width,Height,PF_A32B32G32R32F);
    if (!Field) return nullptr;
    Field->SRGB=false;
    Field->NeverStream=true;
    Field->Filter=TF_Nearest;
    Field->AddressX=TA_Clamp;
    Field->AddressY=TA_Clamp;
    Field->UpdateResource();
    return Field;
}

void UploadPortableFrame(UTexture2D* Field,const TSharedRef<FPortableFrame,ESPMode::ThreadSafe>& Frame)
{
    if (Frame->Texels.IsEmpty()) return;
    Field->UpdateTextureRegions(0,1,&Frame->Region,Frame->Region.Width*sizeof(FLinearColor),
        sizeof(FLinearColor),reinterpret_cast<uint8*>(Frame->Texels.GetData()),
        [Frame](uint8*,const FUpdateTextureRegion2D*){});
}

// The distortion pass needs only height and three vertex color channels.
// Keep the same 8-bit depth and current as the lit mesh, including dry cells.
struct FPortableBendFrame : FPortableFrame
{
    void Pack(int32 Width,const TArray<FVector>& Vertices,const TArray<FColor>& Colors,float OriginCM)
    {
        check(Width>0 && Vertices.Num()==Colors.Num() && Vertices.Num()%Width==0);
        Region=FUpdateTextureRegion2D(0,0,0,0,Width,Vertices.Num()/Width);
        Texels.Reserve(Vertices.Num());
        constexpr float K=1.f/255.f;
        for (int32 I=0;I<Vertices.Num();++I)
        {
            const FColor C=Colors[I];
            Texels.Emplace(C.R*K,C.G*K,C.B*K,float(Vertices[I].Z)-OriginCM);
        }
    }
};

// Same compact pairs as FlightCS. Keep positions in float even on the
// portable path, since a local surface may be far above the vertical origin.
struct FPortableBreakerFrame : FPortableFrame
{
    int32 Pack(const OpenWater::Grid& Grid,int32 Width,int32 Rows,int32 PreviousRows)
    {
        const auto& Jets=Grid.breakers;
        Texels.Reserve(PreviousRows*Width);
        for (int32 Slot=0;Slot<int32(Jets.slots.size()) && Texels.Num()<Width*Rows;++Slot)
        {
            const auto& P=Jets.slots[Slot];
            if (P.age<=0) continue;
            const int32 I=Jets.Site(Slot,Grid.width);
            const float VX=P.mx/Jets.units,VY=P.my/Jets.units;
            const float Rise=Jets.Rise(FMath::Sqrt(VX*VX+VY*VY));
            const float X=(I%Grid.width+.5f-.5f*Grid.width)*Grid.dx+VX*P.age;
            const float Y=(I/Grid.width+.5f-.5f*Grid.height)*Grid.dx+VY*P.age;
            Texels.Emplace(X,Y,P.level+P.age*(Rise-.5f*OpenWater::Gravity*P.age),P.age);
            Texels.Emplace(VX,VY,Rise-OpenWater::Gravity*P.age,FMath::Frac(Slot*.61803399f));
        }
        // Clear every previously occupied record that has landed. Idle
        // frames then have no dirty region and need no render command.
        const int32 Active=FMath::DivideAndRoundUp(Texels.Num(),Width);
        const int32 Dirty=FMath::Max(Active,PreviousRows);
        Texels.SetNumZeroed(Width*Dirty);
        Region=FUpdateTextureRegion2D(0,0,0,0,Width,Dirty);
        return Active;
    }
};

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
        AddCm(Position*100,Normal,UV,FieldUV(Position),Tangent,Color);
    }

    void AddCm(FVector Position,FVector Normal,FVector2D UV,FVector2D Field,FProcMeshTangent Tangent,FColor Color=FColor::White)
    {
        Positions.Add(Position);
        Normals.Add(Normal);
        UVs.Add(UV);
        FieldUVs.Add(Field);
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

void CreateWaterSides(UProceduralMeshComponent& Mesh,UMaterialInstanceDynamic* Material,
    const OpenWater::Grid& Grid,TConstArrayView<FVector> Vertices,TConstArrayView<FVector2D> UVs)
{
    // Share the surface's exact texel centres and horizontal coordinates.
    // Each corner gets two normals. UV0 stores (top fraction, rest height)
    // and UV1 addresses the resident field. No per-frame mesh upload.
    const int32 W=Grid.width,H=Grid.height;
    FWaterGeometry Wall(Grid);
    auto Edge=[&](int32 First,int32 Stride,int32 Count,FVector Tangent)
    {
        const FVector Normal(Tangent.Y,-Tangent.X,0);
        for (int32 J=0;J<Count;++J)
        {
            const int32 I=First+J*Stride;
            const int32 K=Wall.Positions.Num();
            for (int32 Top : {0,1})
            {
                const float Z=Top ? 0.f : FMath::Min(-.01f,Grid.cells[I].bed);
                Wall.AddCm(FVector(Vertices[I].X,Vertices[I].Y,100.*Z),Normal,
                    FVector2D(Top,Z),UVs[I],FProcMeshTangent(Tangent,false));
            }
            if (J) Wall.Triangles.Append({K-2,K+1,K,K-2,K-1,K+1});
        }
    };
    Edge(0,1,W,FVector::ForwardVector);
    Edge(W-1,W,H,FVector::RightVector);
    Edge(W*H-1,-1,W,-FVector::ForwardVector);
    Edge(W*(H-1),-W,H,-FVector::RightVector);
    Wall.Commit(Mesh,SideSection,Material);
}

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
    if (S.flow<=0 || !SheetMaterial || !SprayMaterial || (!PortableMID && !CanUseGPU()))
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
    if (!Resident)
    {
        // CPU domains have no resident field. Send the local current and
        // rise at three points across the landing strip to both materials.
        // The alpha values specify UV center and inverse lateral spacing.
        const auto& Pour=Grid.pour;
        const float U=.5f*(Pour.x0+Pour.x1)/Grid.width;
        const float V=Pour.source.v;
        const float Offset=.375f*(Pour.y1-Pour.y0)/Grid.height;
        auto Contact=[&](FName Name,float Y,float Scale)
        {
            const auto C=SampleWater(U,Y);
            const auto Pool=C.X>.001 ?
                FLinearColor(C.Y,C.Z,FMath::Max(0.,C.X+C.W-PourPlaneMetres),Scale) :
                FLinearColor(0,0,0,Scale);
            SheetMID->SetVectorParameterValue(Name,Pool);
            SprayMID->SetVectorParameterValue(Name,Pool);
        };
        Contact(TEXT("PoolLeft"),V-Offset,V);
        // A jet narrower than a cell cannot resolve subcell changes.
        // Bound the reciprocal before it reaches a half-precision shader.
        Contact(TEXT("PoolMid"),V,FMath::Min(1.f/Offset,2.f*Grid.height));
        Contact(TEXT("PoolRight"),V+Offset,0);
    }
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

bool AOpenWaterDomain::SetWaterSides(bool Enabled)
{
    if (Enabled && !SideMaterial) return false;
    if (Enabled==bWaterSides && bool(SideMID)==(Enabled && Resident)) return true;
    bWaterSides=Enabled;
    if (WaterMID) BindOptics(WaterMID);
    for (auto& Binding : SubmergedMeshes)
        if (Binding.Layer) BindOptics(Binding.Layer);
    return RebuildWaterSides();
}

bool AOpenWaterDomain::RebuildWaterSides()
{
    if (!Resident || !bWaterSides || !SideMaterial)
    {
        if (!SideMID) return true;
        SideMID=nullptr;
        Mesh->ClearMeshSection(SideSection);
        Mesh->SetMaterial(SideSection,nullptr);
        return RefreshRaySection(SideSection);
    }

    SideMID=UMaterialInstanceDynamic::Create(SideMaterial,this);
    SideMID->SetTextureParameterValue(TEXT("WaterField"),WaterField);
    SideMID->SetScalarParameterValue(TEXT("CellMetres"),Grid.dx);
    SideMID->SetScalarParameterValue(TEXT("WaterTime"),float(Resident->Scheduled));
    SideMID->SetScalarParameterValue(TEXT("WindHeightMetres"),WindHeightMetres);
    BindOptics(SideMID);
    CreateWaterSides(*Mesh,SideMID,Grid,Vertices,UVs);
    if (RefreshRaySection(SideSection)) return true;
    SetWaterSides(false);
    return false;
}

void AOpenWaterDomain::SetMobileDistortion(bool Enabled)
{
    if (bMobileDistortion==Enabled) return;
    bMobileDistortion=Enabled;
    if (PortableMID) UpdateMobileDistortion(true);
}

static bool SupportsMobileDistortion(const UWorld* World)
{
    if (!World || !FApp::CanEverRender() || !GPixelFormats[PF_A32B32G32R32F].Supported) return false;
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
    if (!bMobileDistortion || !PortableMID || !BendMaterial || !SupportsMobileDistortion(GetWorld()))
    {
        if (BendMID)
        {
            if (Mesh->GetProcMeshSection(BendSection)) Mesh->ClearMeshSection(BendSection);
            Mesh->SetMaterial(BendSection,nullptr);
            BendMID=nullptr;
            BendField=nullptr;
        }
        return;
    }
    // The moving opaque mesh already supplies the bounds. Build a flat
    // companion once and move its vertices with a single point sample.
    if (Rebuild || !BendMID)
    {
        if (!BendField || BendField->GetSizeX()!=Grid.width || BendField->GetSizeY()!=Grid.height)
            BendField=MakePortableField(Grid.width,Grid.height);
        if (!BendField)
        {
            if (BendMID) Mesh->SetMaterial(BendSection,nullptr);
            BendMID=nullptr;
            return;
        }
        if (!BendMID) BendMID=UMaterialInstanceDynamic::Create(BendMaterial,this);
        BendMID->SetVectorParameterValue(TEXT("ExtentMetres"),FLinearColor(Grid.width*Grid.dx,Grid.height*Grid.dx,0));
        BendMID->SetScalarParameterValue(TEXT("WindHeightMetres"),WindHeightMetres);
        BendMID->SetTextureParameterValue(TEXT("BendField"),BendField);
        TArray<FVector> Plane=Vertices;
        BendOriginCM=float(Vertices[(Grid.height/2)*Grid.width+Grid.width/2].Z);
        for (auto& P : Plane) P.Z=BendOriginCM;
        Mesh->CreateMeshSection(BendSection,Plane,Indices,{},UVs,{},{},false);
        Mesh->SetMaterial(BendSection,BendMID);
    }
    const auto Frame=MakeShared<FPortableBendFrame,ESPMode::ThreadSafe>();
    Frame->Pack(Grid.width,Vertices,Colors,BendOriginCM);
    UploadPortableFrame(BendField,Frame);
    BendMID->SetScalarParameterValue(TEXT("WaterTime"),float(FMath::Fmod(Grid.time,32.)));
}

void AOpenWaterDomain::UploadPortableBreakers()
{
    const int32 Width=PortableBreakField->GetSizeX();
    const auto Frame=MakeShared<FPortableBreakerFrame,ESPMode::ThreadSafe>();
    PortableBreakerRows=Frame->Pack(Grid,Width,PortableBreakField->GetSizeY(),PortableBreakerRows);
    if (Mesh->IsMeshSectionVisible(BreakerSection)!=(PortableBreakerRows>0))
        ShowSection(BreakerSection,PortableBreakerRows>0);
    UploadPortableFrame(PortableBreakField,Frame);
}

void AOpenWaterDomain::RebuildBreakerMesh()
{
    const bool Portable=PortableMID && FApp::CanEverRender() && GPixelFormats[PF_A32B32G32R32F].Supported;
    if ((!Resident && !Portable) || !BreakerMaterial || !bShowBreakerSpray || Grid.breakers.slots.empty())
    {
        if (Mesh->GetProcMeshSection(BreakerSection)) Mesh->ClearMeshSection(BreakerSection);
        // ClearAllMeshSections leaves material overrides alive on a backend switch.
        if (Mesh->GetMaterial(BreakerSection)) Mesh->SetMaterial(BreakerSection,nullptr);
        RefreshRaySection(BreakerSection);
        BreakField=nullptr;
        PortableBreakField=nullptr;
        BreakerMID=nullptr;
        return;
    }
    if (BreakerMID && Mesh->GetProcMeshSection(BreakerSection)) return;

    // Two texels per visible parcel. Both paths append only live
    // particles, with a bounded draw call even on large grids.
    constexpr int32 Columns=128;
    const int32 Rows=FMath::Min(64,FMath::DivideAndRoundUp(int32(Grid.breakers.slots.size()),Columns));
    BreakField=nullptr;
    PortableBreakField=nullptr;
    if (Resident)
        BreakField=MakeWaterTarget(PF_A32B32G32R32F,FIntPoint(2*Columns,Rows));
    else
    {
        PortableBreakField=MakePortableField(2*Columns,Rows);
        if (!PortableBreakField) { BreakerMID=nullptr; return; }
        PortableBreakerRows=Rows; // Initialize the entire texture once.
    }
    BreakerMID=UMaterialInstanceDynamic::Create(BreakerMaterial,this);
    UTexture* Field=BreakField ? static_cast<UTexture*>(BreakField.Get()) : PortableBreakField.Get();
    BreakerMID->SetTextureParameterValue(TEXT("BreakField"),Field);
    BreakerMID->SetScalarParameterValue(TEXT("CellMetres"),Grid.dx);
    FWaterGeometry Particles(Grid);
    for (int32 J=0;J<Rows*Columns;++J)
    {
        const FVector2D Record((J%Columns+.25)/Columns,(J/Columns+.5)/Rows);
        Particles.Billboard(FVector::ZeroVector,FColor::White,Record);
    }
    Particles.Commit(*Mesh,BreakerSection,BreakerMID);
    if (PortableBreakField) UploadPortableBreakers();
    RefreshRaySection(BreakerSection);
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPortableBendFrameTest,"OpenWater.Simulation.PortableBendFrame",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPortableBendFrameTest::RunTest(const FString&)
{
    // A non-square grid catches a row pitch or UV transposition. The two
    // surfaces must meet even at a high local datum and an oblique current.
    const TArray<FVector> V={{0,0,50025},{1,0,50060.25},{2,0,50024.5},
                            {0,1,50040},{1,1,50037},{2,1,50005}};
    const TArray<FColor> C={{0,128,128,0},{255,65,213,245},{0,128,128,0},
                            {100,186,189,171},{81,25,219,127},{192,255,1,201}};
    FPortableBendFrame F;
    F.Pack(3,V,C,50037);
    if (!TestTrue(TEXT("Full rectangle"),F.Region.Width==3 && F.Region.Height==2 && F.Texels.Num()==6))
        return false;
    for (int32 I=0;I<V.Num();++I)
    {
        const FLinearColor T=F.Texels[I];
        if (!TestTrue(TEXT("Vertex position"),50037+T.A==float(V[I].Z)) ||
            !TestTrue(TEXT("Depth and both currents"),FMath::RoundToInt(T.R*255)==C[I].R &&
                FMath::RoundToInt(T.G*255)==C[I].G && FMath::RoundToInt(T.B*255)==C[I].B)) return false;
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPortableBreakerFrameTest,"OpenWater.Simulation.PortableBreakerFrame",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPortableBreakerFrameTest::RunTest(const FString&)
{
    OpenWater::Grid Grid;
    Grid.Reset(OpenWater::Scene::Custom,65);
    Grid.dx=.25f;
    auto& Jets=Grid.breakers;
    Jets.Enable(Grid.width,Grid.height,Grid.dx,true);
    // Deliberate gaps in slot order, on an odd-width grid.
    for (int32 Slot : {0,4,11,19,32})
        Jets.slots[Slot]={768,-1536,500.25f,.125f};
    FPortableBreakerFrame Full;
    TestEqual(TEXT("Four draw slots span two rows"),Full.Pack(Grid,4,2,0),2);
    TestEqual(TEXT("Draw limit leaves physics intact"),Jets.Count(),5);
    if (!TestEqual(TEXT("Two texels per visible record"),Full.Texels.Num(),8)) return false;
    const float Rise=.46f*FMath::Sqrt(5.f);
    TestTrue(TEXT("Cell centre, signed drift and full elevation"),Full.Texels[0].Equals(
        FLinearColor(-8.f+.125f,-5.875f-.25f,500.25f+.125f*(Rise-4.905f*.125f),.125f),1.e-5f));
    TestTrue(TEXT("Ballistic velocity and site seed"),Full.Texels[1].Equals(
        FLinearColor(1,-2,Rise-9.81f*.125f,0),1.e-5f));
    for (int32 Slot : {0,4,19,32}) Jets.slots[Slot]={};
    FPortableBreakerFrame Sparse;
    TestEqual(TEXT("Last flight fits in one row"),Sparse.Pack(Grid,4,2,2),1);
    if (!TestEqual(TEXT("Also upload the vacated row"),Sparse.Texels.Num(),8)) return false;
    TestEqual(TEXT("Compaction keeps the site seed"),Sparse.Texels[1].A,Full.Texels[5].A);
    for (int32 I=2;I<8;++I)
        TestTrue(TEXT("Landed slots cleared"),Sparse.Texels[I]==FLinearColor::Transparent);
    Jets.slots[11]={};
    FPortableBreakerFrame Last,Idle;
    TestTrue(TEXT("Clear final row once"),Last.Pack(Grid,4,2,1)==0 && Last.Texels.Num()==4);
    TestTrue(TEXT("Skip idle upload"),Idle.Pack(Grid,4,2,0)==0 && Idle.Texels.IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWaterSidesTest,"OpenWater.Simulation.TankSides",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FWaterSidesTest::RunTest(const FString&)
{
    OpenWater::Grid Grid;
    Grid.Reset(OpenWater::Scene::Custom,65);
    const int32 W=Grid.width,H=Grid.height;
    TArray<FVector> Surface;
    TArray<FVector2D> UVs;
    for (int32 I=0;I<W*H;++I)
    {
        Surface.Emplace(I%W,I/W,0);
        UVs.Emplace((I%W+.5)/W,(I/W+.5)/H);
        Grid.cells[I].bed=(I%7-4)*.1f;
    }
    auto* Mesh=NewObject<UProceduralMeshComponent>();
    CreateWaterSides(*Mesh,nullptr,Grid,Surface,UVs);
    const auto* Section=Mesh->GetProcMeshSection(SideSection);
    if (!TestNotNull(TEXT("Wetted geometry"),Section)) return false;
    const auto& V=Section->ProcVertexBuffer;
    const auto& T=Section->ProcIndexBuffer;
    if (!TestEqual(TEXT("Distinct corner normals"),V.Num(),4*(W+H)) ||
        !TestEqual(TEXT("Two triangles per cell interval"),T.Num(),12*(W+H-2))) return false;
    for (int32 I=0;I<V.Num();++I)
    {
        const auto& P=V[I];
        const int32 X=int32(P.Position.X),Y=int32(P.Position.Y);
        if (!(X==0 || Y==0 || X==W-1 || Y==H-1) || !UVs.IsValidIndex(Y*W+X)) return false;
        if (!TestTrue(TEXT("Same top texel and matched height offset"),P.UV1==UVs[Y*W+X] &&
            P.UV0.X==I%2 && FMath::IsNearlyEqual(P.Position.Z,100.*P.UV0.Y,1.e-5))) return false;
    }
    for (int32 I=0;I<T.Num();I+=3)
    {
        const auto& A=V[T[I]];
        const FVector Face=FVector::CrossProduct(V[T[I+2]].Position-A.Position,V[T[I+1]].Position-A.Position);
        if (!TestTrue(TEXT("Outward winding on all four walls"),Face.GetSafeNormal().Equals(A.Normal,1.e-5) &&
            FVector::DotProduct(A.Position-FVector(W*.5,H*.5,0),A.Normal)>0)) return false;
    }
    return true;
}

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
