#include "WaterLabMode.h"
#include "OpenWaterDomain.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace
{
constexpr float ChannelX=-7.3f, HalfRun=5.5f, TripSeconds=2.75f, TripInterval=5.f;
constexpr float HullLength=2.44f, HullBeam=1.f, PressureHead=.235f;

// Small autonomous survey boat. Local X is forward and dimensions are cm.
// Each panel has flat normals, a linear tint and roughness/metal in UV0.
struct FFinish
{
    FColor Color;
    float Roughness,Metal=0;
};
const FFinish Enamel{{226,72,22},.29f};
const FFinish Cream{{221,224,205},.36f};
const FFinish Rubber{{28,34,38},.69f};
const FFinish Steel{{161,176,181},.25f,.86f};
const FFinish Glass{{28,56,64},.13f,.35f};
const FFinish Keel{{18,49,65},.29f};

struct FLaunchMesh
{
    TArray<FVector> Points,Normals;
    TArray<FVector2D> UV;
    TArray<int32> Indices;
    TArray<FLinearColor> Colors;

    void Panel(FVector A,FVector B,FVector C,FVector D,FVector Outside,FFinish Paint)
    {
        FVector N=FVector::CrossProduct(B-A,C-A).GetSafeNormal();
        if (FVector::DotProduct(N,Outside)<0) { Swap(B,D); N=-N; }
        const int32 I=Points.Num();
        Points.Append({A,B,C,D});
        Indices.Append({I,I+2,I+1,I,I+3,I+2});
        for (int32 K=0;K<4;++K)
        {
            Normals.Add(N);
            Colors.Add(FLinearColor::FromSRGBColor(Paint.Color));
            UV.Emplace(Paint.Roughness,Paint.Metal);
        }
    }

    void Box(FVector Center,FVector Radius,FFinish Paint)
    {
        for (int32 I=0;I<3;++I)
        for (int32 Side : {-1,1})
        {
            FVector A(0),B(0),N(0);
            A[(I+1)%3]=Radius[(I+1)%3];
            B[(I+2)%3]=Radius[(I+2)%3];
            N[I]=Side*Radius[I];
            const FVector P=Center+N;
            Panel(P-A-B,P+A-B,P+A+B,P-A+B,N,Paint);
        }
    }

    void Rod(FVector A,FVector B,double Radius,FFinish Paint)
    {
        FVector X,Y;
        (B-A).GetSafeNormal().FindBestAxisVectors(X,Y);
        FVector Prior=Radius*X;
        for (int32 I=1;I<=10;++I)
        {
            const double Angle=UE_TWO_PI*I/10.;
            const FVector Edge=Radius*(FMath::Cos(Angle)*X+FMath::Sin(Angle)*Y);
            Panel(A+Prior,B+Prior,B+Edge,A+Edge,Edge+Prior,Paint);
            Prior=Edge;
        }
    }

    void Build()
    {
        // Continuous chine, boot stripe, orange topsides and rubber fender.
        constexpr int32 Stations=24;
        const FFinish Bands[]={Keel,Keel,Cream,Enamel,Rubber,Cream};
        for (int32 S : {-1,1})
        {
            FVector Prior[7];
            for (int32 I=0;I<=Stations;++I)
            {
                const double T=I/double(Stations);
                const double X=-119+244*T;
                const double W=S*(.3+51*(1-.18*FMath::Pow(1-T,3.))*FMath::Pow(1-FMath::Pow(T,3.1),.8));
                const double R=FMath::Pow(T,4.);
                const double Z=25+15*R;
                const FVector P[]={{X,0,-24+43*R},{X,.78*W,-11+34*R},{X,.91*W,1+28*R},
                    {X,.94*W,5+26*R},{X,W,Z-5},{X,W*1.012,Z-1},{X,.97*W,Z}};
                for (int32 J=0;J<6;++J)
                {
                    if (I>0)
                        Panel(Prior[J],P[J],P[J+1],Prior[J+1],FVector(0,S,J==0 ? -1 : 0),Bands[J]);
                    else
                        Panel(P[J],P[J+1],FVector(X,0,P[J+1].Z),FVector(X,0,P[J].Z),FVector(-1,0,0),Bands[J]);
                }
                if (I>0)
                {
                    const FVector Start(Prior[6].X,0,Prior[6].Z),End(X,0,Z);
                    Panel(Start,End,P[6],Prior[6],FVector::UpVector,Cream);
                    Rod(Prior[5],P[5],2.3,Rubber);
                }
                for (int32 J=0;J<7;++J) Prior[J]=P[J];
            }
            // Side handrail with a raised forward section.
            const FVector A(-88,34*S,26),B(-87,34*S,39),C(31,37*S,41),D(67,26*S,47);
            Rod(A,B,1.1,Steel);
            Rod(B,C,1.1,Steel);
            Rod(C,D,1.1,Steel);
            Rod(D,FVector(72,24*S,31),1.1,Steel);
            Rod(FVector(-25,36*S,25),FVector(-25,36*S,40),1,Steel);
            Box(FVector(-81,17*S,27),FVector(17,10,2),Rubber);
        }
        // Weatherproof instrument housing with dark optical ports.
        Box({-14,0,32},{49,29,6},Rubber);
        Box({-11,0,41},{43,26,6},Cream);
        Box({-9,0,51},{38,24,6},Glass);
        Box({-8,0,59},{41,27,2},Enamel);
        for (int32 S : {-1,1})
        {
            for (int32 X : {-46,-9,28})
                Box(FVector(X,S*24,51),{1.5,1,6},Rubber);
            Box(FVector(-11,S*27,41),{27,.7,2},Enamel);
        }
        for (int32 I=0;I<6;++I) Box(FVector(-34+I*4,0,61.5),{1.4,13,.5},Rubber);
        Box({9,0,63},{10,10,2},Rubber);
        Rod({9,0,65},{9,0,73},8,Cream);
        Box({9,0,73},{6,6,.7},Cream);
        Rod({-27,16,61},{-30,16,98},1,Rubber);
        Box({-30,16,98},{1.5,1.5,2},Enamel);
        // A low stern drive and tow fittings.
        Box({-122,0,14},{10,13,19},Rubber);
        Box({-122,0,27},{11,14,6},Keel);
        Box({-122,0,35},{10,13,2},Rubber);
        Rod({89,0,32},{89,0,42},1.8,Steel);
        Rod({89,-7,42},{89,7,42},1.8,Steel);
    }
};
}

void AWaterLabHUD::BuildLaunch()
{
    auto* Paint=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/WaterLab/Materials/M_Launch"));
    if (!Paint || !Domain->WaterField || !Domain->SurfaceHistory)
    {
        UE_LOG(LogTemp,Error,TEXT("WaterLab: Survey requires the launch material and resident textures"));
        return;
    }
    LaunchMID=UMaterialInstanceDynamic::Create(Paint,this);
    LaunchMID->SetTextureParameterValue(TEXT("WaterField"),Domain->WaterField);
    LaunchMID->SetTextureParameterValue(TEXT("SurfaceHistory"),Domain->SurfaceHistory);
    Launch=NewObject<UProceduralMeshComponent>(Domain);
    Launch->SetupAttachment(Domain->GetRootComponent());
    Launch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Launch->SetCanEverAffectNavigation(false);
    Launch->SetBoundsScale(1.5f);
    FLaunchMesh Hull;
    Hull.Build();
    Launch->CreateMeshSection_LinearColor(0,Hull.Points,Hull.Indices,Hull.Normals,Hull.UV,Hull.Colors,{},false);
    Launch->SetMaterial(0,LaunchMID);
    Launch->RegisterComponent();
    UE_LOG(LogTemp,Display,TEXT("WaterLab: Launch load=%d length=%.3f beam=%.3f head=%.3f speed=%.3f"),
        !bNoLoad,HullLength,HullBeam,PressureHead,2*HalfRun/TripSeconds);
}

void AWaterLabHUD::UpdateLaunch()
{
    if (!Launch) return;
    const double Time=Domain->GetWaterStats().ScheduledSeconds;
    if (Time+1.e-6>=Departure+(Passage<0 ? 0 : TripInterval))
    {
        const float From=(Passage+1)%2 ? HalfRun : -HalfRun;
        const float U=.5f+ChannelX/24;
        if (bNoLoad || Domain->StartWaterWake(U,.5f+From/18,U,.5f-From/18,TripSeconds,HullLength,HullBeam,PressureHead))
        {
            ++Passage;
            Departure=Time;
        }
    }
    const float Age=float(Time-Departure);
    const float Sign=Passage>0 && Passage%2 ? -1.f : 1.f;
    const float Y=Sign*HalfRun*(2*FMath::Clamp(Age/TripSeconds,0.f,1.f)-1);
    const float Turn=FMath::SmoothStep(TripSeconds+.1f,TripInterval-.1f,Age);
    const FRotator Rot(0,90*Sign+180*Turn,0);
    const FVector Direction=Rot.Vector();
    Launch->SetRelativeLocationAndRotation(FVector(100*ChannelX,100*Y,0),Rot);
    LaunchMID->SetVectorParameterValue(TEXT("Pose"),FLinearColor(100*ChannelX,100*Y,Direction.X,Direction.Y));
    LaunchMID->SetVectorParameterValue(TEXT("Track"),FLinearColor(Age,TripSeconds,2*HalfRun/TripSeconds,0));
}

void AWaterLabHUD::CheckWake()
{
    // Read back only for the regression. The moving model uses vertex samples.
    if (Frames==15 || Frames==45 || Frames==69 || Frames==90 || Frames==114 || Frames==144)
    {
        if (!Launch || !Domain->SyncWaterSnapshot())
        {
            UE_LOG(LogTemp,Error,TEXT("WaterLab: Cannot read survey wake"));
            FPlatformMisc::RequestExit(false);
            return;
        }
        const auto Info=Domain->GetWaterStats();
        const auto& Grid=Domain->GetGrid();
        const double Y=Launch->GetRelativeLocation().Y*.01;
        double Peak=0,Trail=0;
        for (size_t I=0;I<Grid.cells.size();++I)
        {
            const auto& C=Grid.cells[I];
            if (C.bed>-.1f || C.h<.01f) continue;
            const double Elevation=FMath::Abs(double(C.h)+C.bed);
            Peak=FMath::Max(Peak,Elevation);
            if ((I/Grid.width+.5)*Grid.dx-9<Y-1.6) Trail=FMath::Max(Trail,Elevation);
        }
        UE_LOG(LogTemp,Display,TEXT("WaterLab: Wake frame=%d time=%.8f y=%.8f progress=%.8f active=%d peak=%.8f trail=%.8f pool=%.8f added=%.8f removed=%.8f error=%.8g"),
            Frames,Info.Seconds,Y,Info.WakeProgress,Info.bWakeActive,Peak,Trail,Info.Litres,
            Info.AddedLitres,Info.RemovedLitres,Info.ErrorLitres);
        const FString Series=bNoLoad ? TEXT("SurveyControl") : TEXT("SurveySeries");
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/Series/
            FString::Printf(TEXT("Frame%04d.png"),Frames),false,false);
    }
    if (Frames>155 && !FScreenshotRequest::IsScreenshotRequested()) FPlatformMisc::RequestExit(false);
}
