#include "WaterLabMode.h"
#include "WaterLabPaintedMesh.h"
#include "WaterLabStroke.h"
#include "OpenWaterDomain.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"

namespace
{
using namespace WaterLab;

using namespace WaterLab::Slide;
const FTransform Bench(FRotator(0,90,0),FVector(234,0,84));
const FFinish Porcelain{{179,193,190},.25f};
const FFinish Teal{{17,78,85},.24f,.05f};
const FFinish Brass{{218,157,88},.255f,.83f};
const FFinish DarkSteel{{64,71,77},.31f,.68f};

struct FBasinMesh : FPaintedMesh
{
    // Sweep a profile round a rectangle with quarter-circle returns.
    void Band(double R0,double Z0,double R1,double Z1,FFinish Paint)
    {
        constexpr int Segments=20;
        FVector LastN(0),A(0),B(0);
        for (int I=0;I<=4*(Segments+1);++I)
        {
            const int Corner=I/(Segments+1);
            const double Theta=(Corner+double(I%(Segments+1))/Segments)*.5*UE_DOUBLE_PI;
            const FVector N(FMath::Cos(Theta),FMath::Sin(Theta),0);
            const FVector Center(Corner%4==1 || Corner%4==2 ? -HalfX : HalfX,Corner%4>=2 ? -HalfY : HalfY,0);
            const FVector C=Center+N*R0+FVector(0,0,Z0);
            const FVector D=Center+N*R1+FVector(0,0,Z1);
            // Leave the flat -Y wall open at the measuring window.
            const bool Window=I==3*(Segments+1) && FMath::Min(Z0,Z1)<17.8 && FMath::Max(Z0,Z1)>-13.5;
            if (I && !Window)
            {
                Panel(A,C,D,B,(LastN+N)*(Z1-Z0)+FVector(0,0,2*(R0-R1)),Paint);
                const double Slope=Z1-Z0;
                for (int K=0;K<4;++K)
                {
                    const auto& P=Points.Last(K);
                    const FVector Dir=(P==A || P==B) ? LastN : N;
                    Normals.Last(K)=(Dir*Slope+FVector(0,0,R0-R1)).GetSafeNormal();
                }
            }
            A=C;
            B=D;
            LastN=N;
        }
    }

    void Disc(FVector Center,double R,FFinish Paint)
    {
        // A fan of quads sharing the centre, with no degenerate triangles.
        for (int I=0;I<20;++I)
        {
            auto At=[&](int K)
            {
                double Theta=(2*I+K)*UE_DOUBLE_PI/20;
                return Center+FVector(R*FMath::Cos(Theta),R*FMath::Sin(Theta),0);
            };
            Panel(Center,At(0),At(1),At(2),FVector::UpVector,Paint);
        }
    }

    void Bolt(double X,double Z)
    {
        // The screw heads face the viewer. Keep the slots at different angles.
        const FVector Center(X,-41.26,Z);
        const FVector Out(0,-1,0);
        for (int K=0;K<12;++K)
        {
            auto At=[](double I) { return FVector(FMath::Cos(I*UE_DOUBLE_PI/6),0,FMath::Sin(I*UE_DOUBLE_PI/6)); };
            const FVector A=At(K),B=At(K+1);
            Panel(Center+.52*A,Center+.52*B,Center+.41*B+Out*.22,Center+.41*A+Out*.22,A+B+Out,Steel);
            if (K%2==0)
            {
                const FVector Tip=Center+Out*.22;
                Panel(Tip,Tip+.41*A,Tip+.41*B,Tip+.41*At(K+2),Out,Steel);
            }
        }
        const double T=3.7*X+.46*Z;
        const FVector A(.32*FMath::Cos(T),0,.32*FMath::Sin(T));
        const FVector B=FVector::CrossProduct(A,Out)*.2;
        const FVector P=Center+.238*Out;
        Panel(P-A-B,P-A+B,P+A+B,P+A-B,Out,Rubber);
    }

    void Plug(bool Raised)
    {
        const FVector P(Pipe::X,Pipe::Y,Raised ? 100.*Pipe::Sill : -17.11),Up=FVector::UpVector;
        if (Raised)
        {
            Rod(P,FVector(P.X,P.Y,-17.2),5.18,Steel);
            Rod(P-Up*.4,P-Up*.7,5.22,Brass);
            Rod(P-Up*5,FVector(P.X,P.Y,-17.2),5.5,DarkSteel);
        }
        Disc(P,5.2,DarkSteel);
        Disc(P+Up*.06,5.04,Steel);
        Disc(P+Up*.11,4.33,Brass);
        Disc(P+Up*.15,4.06,Rubber);
        Disc(P+Up*.19,3.72,Steel);
        for (int J=0;J<10;++J)
        {
            const double Angle=J*UE_DOUBLE_PI/5;
            Disc(P+FVector(2.65*FMath::Cos(Angle),2.65*FMath::Sin(Angle),.23),.38,DarkSteel);
        }
        Disc(P+Up*.23,1.29,DarkSteel);
        Disc(P+Up*.29,1.17,Steel);
        Box(P+Up*.31,{.72,.09,.022},Rubber);
    }

    void Build(bool Raised)
    {
        // Exterior, rolled lip and inset enamel. The last wet cells run
        // just inside this wall, hiding the one-cell wet/dry interpolation.
        Band(13,-18.7,15,-15,DarkSteel);
        Band(15,-15,15.2,9.1,Teal);
        Band(15.2,9.1,15.2,9.65,Brass);
        Band(15.2,9.65,15.35,17.8,Teal);
        Band(15.35,17.8,15.5,18.2,DarkSteel);
        Band(15.5,18.2,15.6,19.4,Steel);
        Band(15.6,19.4,15,20.1,Steel);
        Band(15,20.1,14,20.45,Porcelain);
        Band(14,20.45,12.35,20.2,Porcelain);
        Band(12.35,20.2,11.8,19.55,Porcelain);
        Band(11.8,19.55,11.8,-13.5,Porcelain);
        Band(11.8,-13.5,11.3,-15,Porcelain);
        Band(11.3,-15,10.25,-16.2,Porcelain);
        Band(10.25,-16.2,8.6,-17.2,Porcelain);
        Band(8.6,-17.2,.1,-17.2,Porcelain);
        Box({0,0,-18},{37.6,25.1,.8},Porcelain);
        Band(.1,-18.7,13,-18.7,DarkSteel);
        // An opaque gasket hides the cut ends of the shell.
        for (int S : {-1,1})
        {
            const double Z=S>0 ? 17.35 : -13.75;
            Box({0,-38.8,Z},{37.55,2.14,1.43},DarkSteel);
            Box({0,-41.,Z},{36.85,.26,.82},Brass);
            Box({S*35.85,-38.8,1.8},{1.75,2.16,14.6},DarkSteel);
            Box({S*35.85,-41.,1.8},{1.16,.26,15.1},Brass);
            for (int J=-3;J<=3;++J)
                Bolt(J*10.,Z);
            for (int J=-2;J<=3;++J)
                Bolt(S*35.85,J*5.);
        }
        Plug(Raised);
        for (int S : {-1,1})
        {
            // Inset rear datum, dark against the enamel above and below water.
            for (int J=-12;J<=18;++J)
            {
                const double Length=(J%5==0) ? 2.95 : 1.38;
                const double X=S*(32-Length*.5);
                Box({X,36.67,double(J)},{Length*.5,.057,J%5==0 ? .14 : .081},J==0 ? Enamel : Keel);
            }
            Box({S*32.16,36.67,3},{.091,.057,15},Keel);
            // Folded bail with hard rubber grip at the short end.
            for (int F : {-1,1})
            {
                Box({S*52.72,F*13.,9},{.64,1.62,2.25},DarkSteel);
                Rod({S*52.5,F*13.,9},{S*58.5,F*13.,13},.77,Steel);
                Rod({S*58.5,F*13.,13},{S*59.5,F*11.,13},.8,Steel);
            }
            Rod({S*59.5,-11,13},{S*59.5,11,13},.77,Steel);
            Rod({S*59.5,-9,13},{S*59.5,9,13},1.32,Rubber);
            // Powder-coated cradle running on two rails.
            Box({0,S*21.,-19.4},{48,4.1,1.4},DarkSteel);
            for (int End : {-1,1})
            {
                Box({End*35.,S*21.,-22.4},{10,4.5,1.6},Rubber);
                Box({End*35.,S*21.,-23.3},{10.2,4.55,.26},Steel);
            }
        }
    }
};

// A fixed workbench. The brass stops stay in place as the carriage travels.
void BuildBench(UWorld* World,UMaterialInterface* Paint,UMaterialInterface* Cedar,bool bTrace)
{
    AActor* Stand=World->SpawnActor<AActor>();
    auto* Root=NewObject<USceneComponent>(Stand);
    Stand->SetRootComponent(Root);
    Root->RegisterComponent();
    Stand->SetActorTransform(Bench);
    FPaintedMesh Boards,Iron;
    FRandomStream Seed(3872);
    for (int I=-8;I<=8;++I)
    {
        const double X=14.*I;
        const int32 Shade=Seed.RandRange(-13,8);
        const FFinish Oak{FColor(153+Shade,108+Shade,74+Shade),.54f};
        Boards.Box({X,0,-31.6},{6.84,63,2.3},Oak);
        Boards.Box({X,0,-29.2},{6.62,62.85,.11},Oak);
        for (int S : {-1,1})
        {
            const FVector A(X+S*6.84,-63,-29.3),B(X+S*6.62,-62.85,-29.09);
            Boards.Panel(A,B,B+FVector(0,125.7,0),A+FVector(0,126,0),FVector::UpVector,Oak);
            for (int R : {-1,1})
            {
                const FVector Bolt(X+3.2*R,54*S,-29.3);
                Iron.Rod(Bolt,Bolt+FVector(0,0,.26),.41,DarkSteel);
            }
        }
    }
    for (int S : {-1,1})
    {
        Iron.Box({0,S*54.,-38},{118.6,5,4.3},Keel);
        Iron.Box({0,S*21.,-28.41},{88,4.5,.79},DarkSteel);
        Iron.Rod({-88,S*21.,-25.65},{88,S*21.,-25.65},1.95,Steel);
        for (int End : {-1,1})
        {
            Iron.Box({End*86.5,S*21.,-25.09},{2.84,5.5,4.1},Brass);
            Iron.Box({End*83.4,S*21.,-23.78},{.59,4.45,2.7},Rubber);
            Iron.Box({End*104.,S*54.,-96},{5,5,54},Keel);
            Iron.Rod({End*104.,S*54.,-65},{End*80.,S*54.,-38},2.51,DarkSteel);
        }
    }
    Boards.Attach(Stand,Cedar,bTrace);
    Iron.Attach(Stand,Paint,bTrace);
}

FVector CenterAt(double Seconds)
{
    return Bench.TransformPosition(FVector(100*FStroke(Seconds).Position,0,0));
}
}

bool AWaterLabHUD::BuildTank()
{
    using namespace WaterLab::Slide;
    auto* Paint=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/WaterLab/Materials/M_Buoy"));
    auto* GlassMaterial=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/WaterLab/Materials/M_BasinWindow"));
    auto* Cedar=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/WaterLab/Materials/M_Cedar"));
    if (!Paint || !Cedar || !GlassMaterial) return false;
    bNoSlosh=FParse::Param(FCommandLine::Get(),TEXT("WaterNoSlosh"));
    const bool bTrace=Domain->GetWaterStats().bRayTracingSurface;
    BuildBench(GetWorld(),Paint,Cedar,bTrace);

    const bool bPipe=FParse::Param(FCommandLine::Get(),TEXT("WaterOutlet"));
    bValveClosed=FParse::Param(FCommandLine::Get(),TEXT("WaterValveClosed"));
    TArray<float> Bed;
    for (int I=0;I<Width*Height;++I)
        Bed.Add(Distance(I%Width,I/Width)<Radius ? -Fill : Rim);
    FPaintedMesh Pane;
    Pane.Panel({-34.32,-37.4,-12.64},{34.32,-37.4,-12.64},{34.32,-37.4,16.14},{-34.32,-37.4,16.14},
        FVector(0,-1,0),Glass);
    for (int I=0;I<4;++I) Pane.UV[I]=FVector2D(-Pane.Points[I].X,Pane.Points[I].Z);
    auto Basin=[&](FVector Position,float Level,bool Raised) -> AOpenWaterDomain*
    {
        auto* Pool=GetWorld()->SpawnActor<AOpenWaterDomain>();
        if (!Pool) return nullptr;
        Pool->bRunning=false;
        Pool->bShowBed=false;
        // Paired basins split each 30 Hz interval into four shorter calls.
        Pool->MaxResidentSteps=bPipe ? 8 : 32;
        if (!Pool->LoadTerrain(Width,Pitch,Level,Bed) || !Pool->SetWaterPose(Position,90) ||
            !(bPortable ? Pool->SetPortableSurface(true) : Pool->SetResidentSurface(true)) ||
            !Pool->SetWaterSides(true) ||
            (bTrace && !Pool->SetRayTracingSurface(true)) ||
            !Pool->SetWaterCaustics(Lighting.SunTravel(),Domain->CausticStrength>0 ? .82f : .42f)) return nullptr;
        FBasinMesh Shell;
        Shell.Build(Raised);
        Shell.Attach(Pool,Paint,bTrace);
        Pane.Attach(Pool,GlassMaterial,bTrace)->SetCastShadow(false);
        return Pool;
    };
    const auto Lower=Bench.GetLocation();
    Tank=Basin(bPipe ? Lower+FVector(0,0,Pipe::LiftCm) : CenterAt(0),0,bPipe);
    if (!Tank) return false;
    if (bPipe)
    {
        CatchTank=Basin(Lower,Pipe::StartLevel,false);
        if (!CatchTank) return false;
        ValveWheel=BuildOutlet(Paint,bTrace);
        if (!ValveWheel) return false;
        UE_LOG(LogTemp,Display,TEXT("WaterLab: Paired basins %d x %d closed=%d sides=%d ray=%d"),
            Width,Height,bValveClosed,Tank->GetWaterStats().bWaterSidesActive && CatchTank->GetWaterStats().bWaterSidesActive,bTrace);
        return true;
    }
    UE_LOG(LogTemp,Display,TEXT("WaterLab: Tank %d x %d drive=%d sides=%d ray=%d"),
        Width,Height,!bNoSlosh,Tank->GetWaterStats().bWaterSidesActive,Tank->GetWaterStats().bRayTracingSurface);
    return true;
}

void AWaterLabHUD::StepTank(float Seconds)
{
    if (CatchTank) { StepOutlet(Seconds); return; }
    const double Start=Tank->GetWaterStats().ScheduledSeconds;
    const double Accel=bNoSlosh ? 0 : WaterLab::Slide::FStroke(Start+.5*Seconds).Acceleration;
    if (!Tank->SetContainerMotion(FVector2D(Accel,0)))
    {
        UE_LOG(LogTemp,Error,TEXT("WaterLab tank forcing failed at %.8f s"),Start);
    }
    else if (bPortable)
    {
        // Follow the time the CPU solver actually integrated if its step budget ran out.
        const double Advanced=Tank->AdvanceWater(Seconds);
        if (!Tank->SetWaterPose(CenterAt(Start+Advanced),90,true))
            UE_LOG(LogTemp,Error,TEXT("WaterLab portable tank pose failed at %.8f s"),Start);
    }
    else if (!Tank->SetWaterPose(CenterAt(Start+Seconds),90,true))
    {
        UE_LOG(LogTemp,Error,TEXT("WaterLab tank pose failed at %.8f s"),Start);
    }
    else if (!Tank->AdvanceResident(Seconds))
    {
        UE_LOG(LogTemp,Error,TEXT("WaterLab tank advance failed at %.8f s"),Start);
    }
}

void AWaterLabHUD::FrameTank()
{
    // The side-on lens is calibrated for measuring the free surface.
    // The other shots drift with the carriage or reveal the entire bench.
    struct FShot { FVector Eye,Target,Travel; float Fov,Follow; };
    static const FShot Shots[]={
        {{-86,-219,97},{0,1,-2},{52,22,-37},49,.64f},
        {{0,-180,0},{0,-37,0},{0,8,0},36,1},
        {{30,-77,139},{-10,6,-7},{-46,-9,-45},46,1},
        {{129,-152,77},{-4,0,0},{-58,33,-33},48,.91f}};
    static const FShot Paired[]={
        {{-146,-325,117},{-3,0,37},{81,36,-44},49,0},
        {{0,-304,38},{0,-37,38},{0,7,0},48,0},
        {{52,-100,218},{-15,4,67},{-70,21,-32},43,0},
        {{101,-235,55},{-10,0,36},{-92,59,-33},43,0}};
    Shot=FMath::Clamp(Shot,0,3);
    const FShot& Camera=CatchTank ? Paired[Shot] : Shots[Shot];
    const double T=UsesFilmTimeline() ? FMath::SmoothStep(0.,1.,(Frames%150-30)/119.) : 0;
    const FVector Center=FMath::Lerp(Bench.GetLocation(),Tank->GetActorLocation(),double(Camera.Follow));
    const FVector Eye=Center+Bench.TransformVector(Camera.Eye+T*Camera.Travel);
    const FVector Target=Center+Bench.TransformVector(Camera.Target);
    View->GetCameraComponent()->FieldOfView=Camera.Fov;
    View->SetActorLocationAndRotation(Eye,(Target-Eye).Rotation());
}

void AWaterLabHUD::ReportTank()
{
    // Block only for a still or after the timed profile interval.
    if (CatchTank) { ReportOutlet(); return; }
    if (!Tank->SyncWaterSnapshot())
    {
        UE_LOG(LogTemp,Error,TEXT("WaterLab tank snapshot failed"));
        return;
    }
    const auto Stats=Tank->GetWaterStats();
    if (FMath::Abs(Stats.Seconds-Stats.ScheduledSeconds)>.0001)
        UE_LOG(LogTemp,Error,TEXT("WaterLab tank is behind the carriage"));
    const auto& G=Tank->GetGrid();
    float Low=MAX_flt,High=0;
    for (const auto& Cell:G.cells)
    {
        if (Cell.bed>=0) continue;
        Low=FMath::Min(Low,Cell.h);
        High=FMath::Max(High,Cell.h);
    }
    const auto Position=Bench.InverseTransformPosition(Tank->GetActorLocation());
    UE_LOG(LogTemp,Display,TEXT("WaterLab: Stroke seconds=%.7f x=%.5f min=%.7f max=%.7f edge22=%.7f edge77=%.7f litres=%.7f error=%.8f stale=%d"),
        Stats.Seconds,Position.X,Low,High,G.cells[22].h,G.cells[77].h,Stats.Litres,Stats.ErrorLitres,Stats.bSamplesStale);
}
