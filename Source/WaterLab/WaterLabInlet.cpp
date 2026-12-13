#include "WaterLabScene.h"
#include "OpenWaterDomain.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

namespace
{
// Scene geometry uses centimetres. Negative X faces the open sea.
double Channel(double X)
{
    return 89*FMath::Sin(.0064*X+.68)+27*FMath::Sin(.011*X-1.3);
}

double HalfWidth(double X)
{
    return 122+FMath::Max(0.,685-X)*.22;
}

double ChannelBed(double X,double Y)
{
    const double D=FMath::Abs(Y-Channel(X));
    const double Grain=1.7*FMath::Sin(.018*Y+.026*X)+1.4*FMath::Sin(.041*Y-.033*X);
    const double Beach=FMath::Max(-171.,.19*(X+132)+14*FMath::Cos(.014*Y)+8*FMath::Sin(.024*X-.01*Y));
    const double Trough=FMath::Max(-176.,.148*(X-521)-26)+4*FMath::Sin(.039*X);
    const double Bank=FMath::SmoothStep(.68,1.48,D/HalfWidth(X));
    const double Ledge=FMath::SmoothStep(620.,990.,FMath::Abs(Y))*112;
    // A sand bar splits the discharge where the channel meets the shore.
    const double Bar=FMath::Exp(-FMath::Square((X-202)/146.)-FMath::Square((Y-53)/68.))*83;
    return FMath::Lerp(Trough,Beach,Bank)+Ledge+Grain+Bar;
}

struct FOutcrop { double X,Y,R,H; };
constexpr FOutcrop Outcrops[]={
    {1059,37,58,64},{885,-93,45,73},{734,-169,48,64},{653,-56,54,78},
    {503,-122,74,88},{402,122,65,86},{343,-185,91,124},{214,57,83,96},
    {148,52,54,78},{-42,226,84,141},{-126,-234,88,138},{-355,163,66,139},
    {-281,-318,102,166},{-448,-395,70,131},{-631,371,104,175},{-708,275,72,136}};
}

void FWaterLabScene::BuildInlet()
{
    Random.Initialize(9147);
    RockA=Material(TEXT("FallsRock01"));
    RockB=Material(TEXT("FallsRock02"));
    for (const auto& R : Outcrops)
        Stone(FVector(R.X,R.Y,ChannelBed(R.X,R.Y)+R.H*.19),R.R,R.H);

    // Pockets of rock and cover along the high-water contour.
    auto* Green=Material(TEXT("fern_02"));
    UStaticMesh* Ferns[4];
    for (int32 I=0;I<4;++I)
        Ferns[I]=SceneAsset<UStaticMesh>(FString::Printf(TEXT("/Game/WaterLab/Scans/SM_fern_02_%d"),I));
    for (int32 Side : {-1,1})
    {
        for (int32 I=0;I<20;++I)
        {
            const double X=62+I*61+Rand(-32,32);
            const double Y=Channel(X)+Side*(HalfWidth(X)+Rand(40,184));
            const double Z=ChannelBed(X,Y);
            Stone(FVector(X,Y,Z-25),Rand(51,123),Rand(52,123));
            Stone(FVector(X-26,Y+Side*93,Z-11),Rand(34,89),Rand(26,76));
            for (int32 J=0;J<4;++J)
            {
                const double S=Rand(-49,49);
                const double U=X+S,V=Y+Side*Rand(-36,65);
                Place(Ferns[J],Green,FVector(U,V,ChannelBed(U,V)+Rand(19,63)),
                    FRotator(Rand(-30,30),Rand(0,360),Rand(-20,20)),FVector(Rand(1.4f,3.2f)));
            }
        }
        for (int32 I=0;I<26;++I)
        {
            const double X=-1347+I*114;
            Stone(FVector(X,Side*Rand(820,971),Rand(-25,121)),Rand(98,221),Rand(140,306));
            Stone(FVector(X,Side*Rand(1124,1609),Rand(-95,162)),Rand(205,460),Rand(245,512));
        }
    }
    for (int32 I=0;I<16;++I)
        Stone(FVector(Rand(-15500,-11900),I*551-1343,Rand(-186,-50)),Rand(350,1140),Rand(178,582));
    for (int32 I=0;I<20;++I)
        Stone(FVector(Rand(1275,1515),I*97-936,209),Rand(126,218),Rand(191,405));
    for (int32 I=0;I<204;++I)
    {
        const double X=Rand(-470,1130);
        const double Y=Channel(X)+(I%2 ? -1 : 1)*Rand(.43f,1.7f)*HalfWidth(X);
        const double R=Rand(3,22);
        Stone(FVector(X,Y,ChannelBed(X,Y)-R*.13),R,R*Rand(.42f,1.12f));
    }
    // Fallen timber at the high-water mark.
    auto* Wood=SceneAsset<UStaticMesh>(TEXT("/Game/WaterLab/Scans/SM_dead_tree_trunk_02_0"));
    auto* WoodMat=Material(TEXT("dead_tree_trunk_02"));
    Place(Wood,WoodMat,FVector(93,336,41),FRotator(19,10,18),FVector(.95,.68,.68),EGroup::WetProp);
    Place(Wood,WoodMat,FVector(-61,-377,26),FRotator(-12,25,131),FVector(.74,.59,.59),EGroup::WetProp);
    auto* Tree=SceneAsset<UStaticMesh>(TEXT("/Game/WaterLab/Scans/SM_pine_sapling_small_0"));
    auto* Bark=Material(TEXT("pine_sapling_small_bark"));
    auto* Tips=Material(TEXT("pine_sapling_small_twig"));
    for (int32 I=0;I<94;++I)
    {
        const bool Ridge=I>=72;
        const double X=Ridge ? Rand(1520,2480) : Rand(240,1970);
        const double Y=Ridge ? Rand(-780,780) : (I%2 ? 1 : -1)*Rand(610,1430);
        const double H=Rand(470,1280),S=H/130;
        auto* Trunk=Place(Tree,Bark,FVector(X,Y,H*.5+(Ridge ? 219 : Rand(23,126))),
            FRotator(Rand(-9,9),Rand(0,360),Rand(-6,6)),FVector(.82*S,.82*S,S),EGroup::Pine);
        Trunk->SetMaterial(1,Tips);
    }

    const int32 W=GridWidth(384),H=W*3/4;
    const float Dx=24.f/W;
    TArray<float> Bed;
    Bed.Reserve(W*H);
    for (int32 J=0;J<H;++J)
    for (int32 I=0;I<W;++I)
    {
        const double X=(I+.5-W*.5)*Dx*100,Y=(J+.5-H*.5)*Dx*100;
        double Rise=0;
        for (const auto& R : Outcrops)
        {
            const double D=FMath::Square((X-R.X)/R.R)+FMath::Square((Y-R.Y)/R.R);
            Rise=FMath::Max(Rise,R.H*.64*(1-D*2.97));
        }
        Bed.Add(.01*(ChannelBed(X,Y)+Rise));
    }
    SetSand(W,Dx,Bed);
    const float V=.5f+float(Channel(1080)/1800);
    if (!Domain->SetFlow(.95f,V,.037f,1.55f) || !Domain->SetOceanEdge(true,0,.16f,18))
        UE_LOG(LogTemp,Error,TEXT("Could not set river supply and tidal stage"));
    double Supply=0;
    for (float Rate : Domain->GetGrid().rates) Supply+=double(Rate)*Dx*Dx;
    UE_LOG(LogTemp,Display,TEXT("WaterLab: Inlet supply=%.9f initial=%.7f amplitude=%.3f period=%.3f"),
        Supply,Domain->GetGrid().initial,Domain->GetGrid().ocean.amplitude,Domain->GetGrid().ocean.period);
}
