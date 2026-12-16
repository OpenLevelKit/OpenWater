#include "WaterLabMode.h"
#include "WaterLabPaintedMesh.h"
#include "WaterLabStroke.h"
#include "OpenWaterDomain.h"

namespace
{
using namespace WaterLab;
using namespace WaterLab::Slide;

const FFinish Bronze{{192,117,62},.259f,.78f};
const FFinish Brass{{229,183,119},.242f,.83f};
const FFinish Red{{171,38,22},.23f};
const FFinish Graphite{{61,74,83},.33f,.61f};
constexpr double ValveZ=37.8;

// Revolve a machined profile around a local axis. A profile point on the
// axis caps the end. Use smooth radial normals on the painted handwheel.
struct FPlumbing : FPaintedMesh
{
    void Ring(FVector Center,FVector Axis,double R0,double H0,double R1,double H1,
              FFinish Finish,double Bend0=0,double Bend1=0)
    {
        FVector X,Y;
        Axis.FindBestAxisVectors(X,Y);
        FVector Prior=X;
        constexpr int Count=48;
        for (int I=1;I<=Count;++I)
        {
            const double T=UE_TWO_PI*I/Count;
            const FVector N=X*FMath::Cos(T)+Y*FMath::Sin(T);
            const FVector A=Center+Prior*R0+Axis*H0,B=Center+N*R0+Axis*H0;
            const FVector C=Center+N*R1+Axis*H1,D=Center+Prior*R1+Axis*H1;
            auto Direction=[&](FVector Radial,double Bend)
            {
                return (Bend0==Bend1) ? (Radial*(H1-H0)-Axis*(R1-R0)).GetSafeNormal() :
                    Radial*FMath::Cos(Bend)+Axis*FMath::Sin(Bend);
            };
            Panel(A,B,C,D,Direction(N,(Bend0+Bend1)*.5),Finish);
            for (int K=0;K<4;++K)
            {
                const auto& Point=Points.Last(K);
                Normals.Last(K)=Direction((Point==A || Point==D) ? Prior : N,
                    (Point==A || Point==B) ? Bend0 : Bend1);
            }
            Prior=N;
        }
    }

    void Collar(double Low,double High,double R,FFinish Metal)
    {
        const FVector Axis=FVector::UpVector,O(Pipe::X,Pipe::Y,0);
        Ring(O,Axis,5.18,Low,R-.24,Low,Metal);
        Ring(O,Axis,R-.24,Low,R,Low+.21,Metal);
        Ring(O,Axis,R,Low+.21,R,High-.21,Metal);
        Ring(O,Axis,R,High-.21,R-.24,High,Metal);
        Ring(O,Axis,R-.24,High,5.18,High,Metal);
    }

    void Frame()
    {
        // Feet sit on the cedar table. The two cross rails carry the
        // matching slides above, leaving both measuring windows clear.
        for (int S:{-1,1})
        {
            const double Y=21.*S;
            Rod({-63,Y,Pipe::LiftCm-25.65},{63,Y,Pipe::LiftCm-25.65},1.95,Steel);
            Box({0,Y,Pipe::LiftCm-29.35},{62.9,3.4,1.81},Keel);
            for (int J:{-1,1})
            {
                const double X=60.*J;
                Box({X,Y,10},{3.1,3.1,37.65},Keel);
                Box({X,Y,-26.77},{4.1,4.1,1.27},Graphite);
                Box({X,Y,-24.69},{3.3,3.3,.81},Brass);
                Box({X,Y,45.85},{3.26,3.26,.58},Brass);
                Box({X,Y,50.05},{3.59,3.62,2.61},Graphite);
                Rod({X,Y-4,50},{X,Y+4,50},.71,Steel);
                Rod({X,Y+S*2.75,50},{X,Y+S*3.88,50},.94,Brass);
            }
        }
        const FVector Axis=FVector::UpVector,O(Pipe::X,Pipe::Y,0);
        Ring(O,Axis,5.2,-10,5.2,Pipe::LiftCm-17.6,Bronze);
        Collar(-10.6,-9.35,5.63,Brass);
        Collar(52.8,54.4,5.63,Brass);
        Collar(55.4,57.5,7.8,Graphite);
        Collar(ValveZ-4,ValveZ+4,7.2,Bronze);
        for (int S:{-1,1})
        {
            const double Z=ValveZ+S*6.8;
            Collar(Z-1.15,Z+1.15,7.92,Brass);
            Collar(Z-.27,Z+.27,8.03,Rubber);
            for (int K=0;K<8;++K)
            {
                const double Angle=K*UE_PI/4;
                const FVector Bolt=O+FVector(6.72*FMath::Cos(Angle),6.72*FMath::Sin(Angle),Z);
                Rod(Bolt-Axis*1.54,Bolt+Axis*1.54,.55,Steel);
            }
        }
        const FVector Stem(Pipe::X,0,ValveZ),Out(0,-1,0);
        Ring(Stem,Out,4.3,-5,4.3,7,Bronze);
        Ring(Stem,Out,4.3,7,2.2,9,Brass);
        Ring(Stem,Out,2.2,9,2.2,35,Graphite);
        Ring(Stem,Out,2.2,35,3.5,36,Brass);
        Ring(Stem,Out,3.5,36,3.5,40,Bronze);
        Ring(Stem,Out,3.5,40,.05,40,Brass);
        Rod(Stem+Out*39,Stem+Out*46,1.44,Steel);
    }

    void Wheel()
    {
        constexpr double WheelRadius=10.6,Tube=1.27;
        const FVector O(0),Out(0,-1,0);
        for (int I=0;I<16;++I)
        {
            const double A=UE_TWO_PI*I/16,B=UE_TWO_PI*(I+1)/16;
            Ring(O,Out,WheelRadius+Tube*FMath::Cos(A),Tube*FMath::Sin(A),
                 WheelRadius+Tube*FMath::Cos(B),Tube*FMath::Sin(B),Red,A,B);
        }
        for (int I=0;I<5;++I)
        {
            const double T=UE_TWO_PI*I/5;
            const FVector Arm(FMath::Sin(T),0,FMath::Cos(T));
            Rod(Out*.6,Arm*10.6,.83,Red);
        }
        Ring(O,Out,2.36,-1.5,2.36,1.48,Red);
        Ring(O,Out,2.36,1.48,1.16,1.84,Red);
        Rod(Out,Out*2.55,1.22,Brass);
        Ring(O,Out,1.22,2.55,.01,2.55,Brass);
        // White witness mark rotates with the handle.
        Box({0,-1.26,10.6},{.46,.063,1.01},Cream);
    }
};
}

UMeshComponent* AWaterLabHUD::BuildOutlet(UMaterialInterface* Paint,bool bTrace)
{
    FPlumbing Stand,Handwheel;
    Stand.Frame();
    Stand.Attach(CatchTank,Paint,bTrace);
    Handwheel.Wheel();
    auto* Handle=Handwheel.Attach(CatchTank,Paint,bTrace);
    Handle->SetRelativeLocation({Pipe::X,-45,ValveZ});
    return Handle;
}

void AWaterLabHUD::StepOutlet(float Seconds)
{
    if (!(Seconds>0)) return;
    const double Start=Tank->GetWaterStats().ScheduledSeconds;
    const bool Open=!bValveClosed && Start+.5*Seconds>=Pipe::OpenAfter;
    const float Previous=ValveTravel;
    ValveTravel=FMath::Clamp(Previous+(Open ? Seconds : -Seconds)/Pipe::TurnSeconds,0.f,1.f);
    if (Previous!=ValveTravel)
        ValveWheel->SetRelativeRotation(FRotator(-225*FMath::SmoothStep(0.f,1.f,ValveTravel),0,0));
    const float Position=FMath::SmoothStep(0.f,1.f,.5f*(Previous+ValveTravel));
    // A full frame's discharge taken at once can fold the refracted
    // image of the grate. Interleave at 120 Hz, light the final surface.
    const int Parts=FMath::Clamp(FMath::CeilToInt(Seconds*120.f-.00001f),1,16);
    const FVector2D P(Pipe::U,Pipe::V);
    if (bPortable)
    {
        // CPU transfers leave the clocks to the caller. Keep advancing both
        // basins when the valve is shut so waves can settle independently.
        const float Dt=Seconds/Parts;
        for (int I=0;I<Parts;++I)
        {
            if (Position>0 && !Tank->DrainWaterTo(CatchTank,P,P,Dt,Pipe::Sill,Pipe::Diameter,.61f*Position))
            {
                UE_LOG(LogTemp,Error,TEXT("WaterLab portable outlet transfer failed at %.8f s"),Start);
                return;
            }
            Tank->AdvanceWater(Dt);
            CatchTank->AdvanceWater(Dt);
        }
    }
    else if (!Tank->DrainWaterTo(CatchTank,P,P,Seconds,Pipe::Sill,Pipe::Diameter,.61f*Position,Parts))
        UE_LOG(LogTemp,Error,TEXT("WaterLab outlet advance failed at %.8f s"),Start);
}

void AWaterLabHUD::ResetOutlet()
{
    for (auto* Pool:{Tank.Get(),CatchTank.Get()})
    {
        const bool bTrace=Pool->GetWaterStats().bRayTracingSurface;
        Pool->ResetWater();
        if (!(bPortable ? Pool->IsPortableSurfaceActive() : Pool->SetResidentSurface(true)) ||
            (bTrace && !Pool->SetRayTracingSurface(true)))
            UE_LOG(LogTemp,Error,TEXT("WaterLab outlet reset failed"));
    }
    ValveTravel=0;
    ValveWheel->SetRelativeRotation(FRotator::ZeroRotator);
}

void AWaterLabHUD::ReportOutlet()
{
    if (!Tank->SyncWaterSnapshot() || !CatchTank->SyncWaterSnapshot())
    {
        UE_LOG(LogTemp,Error,TEXT("WaterLab outlet snapshot failed"));
        return;
    }
    const auto A=Tank->GetWaterStats(),B=CatchTank->GetWaterStats();
    if (FMath::Abs(A.Seconds-A.ScheduledSeconds)>.0001 || FMath::Abs(B.Seconds-A.Seconds)>.0001)
        UE_LOG(LogTemp,Error,TEXT("WaterLab outlet clocks disagree"));
    auto ReadHeight=[](AOpenWaterDomain* Pool)
    {
        const FVector4 Cell=Pool->SampleWater(.5f,0);
        return 100*(Cell.W+Cell.X);
    };
    UE_LOG(LogTemp,Display,TEXT("WaterLab: Outlet seconds=%.7f travel=%.4f upper=%.7f lower=%.7f out=%.7f in=%.7f upperCm=%.7f lowerCm=%.7f balance=%.8f stale=%d"),
        A.Seconds,ValveTravel,A.Litres,B.Litres,A.RemovedLitres,B.AddedLitres,ReadHeight(Tank),ReadHeight(CatchTank),
        A.Litres+B.Litres-1000*(Tank->GetGrid().initial+CatchTank->GetGrid().initial),
        A.bSamplesStale || B.bSamplesStale);
}
