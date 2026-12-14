#include "WaterLabMode.h"
#include "OpenWaterDomain.h"
#include "OpenWaterBuoyancyComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "OpenWaterRayMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Misc/Paths.h"
#include "Misc/Crc.h"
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
const FFinish Cream{{204,211,199},.36f};
const FFinish Rubber{{28,34,38},.69f};
const FFinish Steel{{161,176,181},.25f,.86f};
const FFinish Glass{{32,64,81},.095f,.3f};
const FFinish Keel{{18,49,65},.29f};

struct FMarineMesh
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

    UMeshComponent* Attach(AActor* Owner,UMaterialInterface* Material,bool bTrace,double Margin=0) const
    {
        auto* Mesh=NewObject<UProceduralMeshComponent>(Owner);
        Mesh->SetupAttachment(Owner->GetRootComponent());
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->CreateMeshSection_LinearColor(0,Points,Indices,Normals,UV,Colors,{},false);
        Mesh->SetMaterial(0,Material);
        if (bTrace)
        {
            if (auto* Part=OpenWater::CreateRaySection(*Mesh,0,FVector(Margin))) return Part;
            UE_LOG(LogTemp,Error,TEXT("Could not build a ray mesh for the launch or buoy"));
        }
        Mesh->RegisterComponent();
        return Mesh;
    }
};

struct FBuoyMesh : FMarineMesh
{
    // Turn a cross section around local Z. Increasing height gives an
    // outward-facing side, decreasing radius gives a lid.
    void Band(double Z0,double R0,double Z1,double R1,FFinish Paint)
    {
        const FVector Up=FVector::UpVector;
        FVector A(1,0,0);
        for (int32 I=1;I<=48;++I)
        {
            const double Angle=UE_TWO_PI*I/48.;
            const FVector B(FMath::Cos(Angle),FMath::Sin(Angle),0);
            Panel(A*R0+Up*Z0,B*R0+Up*Z0,B*R1+Up*Z1,A*R1+Up*Z1,A*(Z1-Z0)+Up*(R0-R1),Paint);
            A=B;
        }
    }

    void Build()
    {
        const FFinish Signal{{249,62,14},.33f}, Stripe{{243,233,208},.23f}, Lens{{250,154,25},.16f};
        Band(-32,.1,-32,6,Keel);
        Band(-32,6,-15,11,Keel);
        Band(-15,11,-9,27,Signal);
        Band(-9,27,4,31,Signal);
        Band(4,31,5,32,Rubber);
        Band(5,32,7,32,Rubber);
        Band(7,32,8,31,Rubber);
        Band(8,31,12,29,Signal);
        Band(12,29,14,25,Signal);
        Band(14,25,14,9,Signal);
        Band(14,9,18,7,Steel);
        Band(18,7,26,6,Signal);
        Band(26,6,36,6,Stripe);
        Band(36,6,46,6,Signal);
        Band(46,6,47,7,Rubber);
        Band(47,7,49,7,Rubber);
        Band(49,7,49,4,Lens);
        Band(49,4,55,4,Lens);
        Band(55,4,56,.1,Steel);
        for (int32 I=0;I<8;++I)
        {
            const double Angle=UE_TWO_PI*I/8.;
            const FVector D(FMath::Cos(Angle),FMath::Sin(Angle),0);
            const FVector Z=FVector::UpVector;
            Rod(16*D+14*Z,16*D+15*Z,.8,Steel);
            if (I%2==0) Rod(21*D+14*Z,5*D+26*Z,.65,Steel);
            if (I%2==1) Rod(5.5*D+48*Z,5.5*D+56*Z,.36,Steel);
        }
        Rod({0,0,55},{0,0,77},.42,Rubber);
        Box({0,0,77},{.8,.8,1.5},Signal);
    }
};

struct FLaunchMesh : FMarineMesh
{
    // Horizontal profiles with quarter-circle corners let the windows
    // rake inwards while keeping the sill, seals and roof watertight.
    struct Profile
    {
        double Back,Front,Beam,Z,Radius;
        FVector Sample(int I,int Side) const
        {
            const bool Forward=I>=5;
            const double A=(Forward ? 9-I : I)*UE_PI/8;
            const double W=Radius*(1.-FMath::Cos(A));
            return FVector(Forward ? Front-W : Back+W,Side*(Beam-Radius*(1.-FMath::Sin(A))),Z);
        }
    };

    void Shell(const Profile& Base,const Profile& Top,FFinish Paint,bool bRoof=false)
    {
        for (int Side : {-1,1})
        {
            const int K=Side==1 ? 9 : 0;
            Panel(Base.Sample(K,-1),Base.Sample(K,1),Top.Sample(K,1),Top.Sample(K,-1),FVector(Side,0,0),Paint);
            for (int I=1;I<10;++I)
            {
                const FVector A=Base.Sample(I-1,Side),B=Base.Sample(I,Side);
                const FVector Out=FVector(A.Y-B.Y,B.X-A.X,0)*Side;
                Panel(A,B,Top.Sample(I,Side),Top.Sample(I-1,Side),Out,Paint);
                if (bRoof && Side>0)
                    Panel(Top.Sample(I-1,-1),Top.Sample(I,-1),Top.Sample(I,1),Top.Sample(I-1,1),FVector::UpVector,Paint);
            }
        }
    }

    void Instruments()
    {
        constexpr Profile Foot{-63,35,29,25,7},Sill{-60,33,28,34,7},Lip{-57,32,27,41,6},
            Lower{-57,31,26.5,43,6},Upper{-50,18,22,57,6},Cap{-54,23,25,58,6},Roof{-51,20,23,62,6};
        Shell(Foot,Sill,Rubber);
        Shell(Sill,Lip,Cream);
        Shell(Lip,Lower,Rubber);
        Shell(Lower,Upper,Glass);
        Shell(Upper,Cap,Rubber);
        Shell(Cap,Roof,Enamel,true);
        for (int S : {-1,1})
        {
            for (int X : {-45,-18,12})
                Rod(FVector(X,S*26.7,43),FVector(X-2,S*22.2,57),1.05,Rubber);
            // Reflective port and starboard position lamps.
            const FFinish Lens={S<0 ? FColor(232,45,18) : FColor(9,186,110),.16f};
            Box(FVector(-40,S*24,60),{6,1.8,1.55},Rubber);
            Box(FVector(-40,S*25,60),{4.7,1.6,1.1},Lens);
            Rod(FVector(-43,15*S,63),FVector(9,15*S,63),.85,Steel);
        }
        // Cooling fins, antenna and a stepped circular receiver.
        for (int I=0;I<6;++I) Box(FVector(-37+I*4,0,62.6),{1.25,11,.6},Rubber);
        Shell({-9,12,10,62,8},{-8,11,9,64,8},Rubber,true);
        Shell({-7,10,8.5,64,8},{-7,10,8.5,69,8},Cream);
        Shell({-7,10,8.5,69,8},{-5,8,6.5,72,6},Cream,true);
        Rod({-27,16,62},{-30,16,98},.95,Rubber);
        Box({-30,16,98},{1.4,1.4,2},Enamel);
        Shell({-132,-111,13,-5,5},{-134,-110,14,28,5},Rubber);
        Shell({-134,-110,14,28,5},{-133,-111,13,32,5},Keel);
        Shell({-133,-111,13,32,5},{-130,-114,11,36,4},Rubber,true);
        Rod({89,0,27},{89,0,42},1.8,Steel);
        Rod({89,-7,42},{89,7,42},1.8,Steel);
    }

    void Build()
    {
        // Continuous chine, boot stripe, orange topsides and rubber fender.
        constexpr int32 Stations=48;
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
                    {
                        const bool Stripe=J==3 && (I==6 || I==8);
                        Panel(Prior[J],P[J],P[J+1],Prior[J+1],FVector(0,S,J==0 ? -1 : 0),Stripe ? Cream : Bands[J]);
                    }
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
        Instruments();
    }
};
}

FBox2D AWaterLabHUD::SurveyClearance()
{
    // Both ends need room for the entire hull to swing through 180 degrees.
    const double Radius=.5*FMath::Sqrt(HullLength*HullLength+HullBeam*HullBeam)+.75;
    return FBox2D(100*FVector2D(ChannelX-Radius,-HalfRun-Radius),100*FVector2D(ChannelX+Radius,HalfRun+Radius));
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
    FLaunchMesh Hull;
    Hull.Build();
    Launch=Hull.Attach(Domain,LaunchMID,Domain->GetWaterStats().bRayTracingSurface,100);
    Launch->SetBoundsScale(1.5f);
    UE_LOG(LogTemp,Display,TEXT("WaterLab: Launch load=%d length=%.3f beam=%.3f head=%.3f speed=%.3f spray=%d"),
        !bNoLoad,HullLength,HullBeam,PressureHead,2*HalfRun/TripSeconds,int32(Domain->bWakeSpray && !bNoLoad));
}

void AWaterLabHUD::BuildBuoy()
{
    auto* Paint=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/WaterLab/Materials/M_Buoy"));
    if (!Paint)
    {
        UE_LOG(LogTemp,Error,TEXT("WaterLab: Missing buoy finish"));
        return;
    }
    TArray<FOpenWaterSphere> Supports;
    for (int X:{-1,1})
        for (int Y:{-1,1})
        {
            auto& Sphere=Supports.AddDefaulted_GetRef();
            Sphere.OffsetCm=FVector(13*X,13*Y,0);
            Sphere.RadiusMetres=.12f;
        }
    if (!SpawnFloat(FVector(100*ChannelX+116,25,0),FVector(23,23,18),Supports)) return;
    FBuoyMesh Marker;
    Marker.Build();
    Marker.Attach(FloatingBody,Paint,Domain->GetWaterStats().bRayTracingSurface);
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
        // Compare the entire cell buffer on the same GPU with spray on and off.
        const uint32 FieldCRC=FCrc::MemCrc32(Grid.cells.data(),int32(Grid.cells.size()*sizeof(OpenWater::Cell)));
        UE_LOG(LogTemp,Display,TEXT("WaterLab: Wake frame=%d time=%.8f y=%.8f progress=%.8f active=%d peak=%.8f trail=%.8f pool=%.8f added=%.8f removed=%.8f error=%.8g crc=%u"),
            Frames,Info.Seconds,Y,Info.WakeProgress,Info.bWakeActive,Peak,Trail,Info.Litres,
            Info.AddedLitres,Info.RemovedLitres,Info.ErrorLitres,FieldCRC);
        const FString Series=bNoLoad ? TEXT("SurveyControl") : Domain->bWakeSpray ? TEXT("SurveySeries") : TEXT("SurveyNoSpray");
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/Series/
            FString::Printf(TEXT("Frame%04d.png"),Frames),false,false);
    }
    if (Frames>155 && !FScreenshotRequest::IsScreenshotRequested()) FPlatformMisc::RequestExit(false);
}
