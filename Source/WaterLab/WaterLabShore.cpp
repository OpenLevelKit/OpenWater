#include "WaterLabScene.h"
#include "OpenWaterDomain.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include <initializer_list>

namespace
{
// Centimetres in the host. Each main rock also raises the solver bed.
struct FReef
{
    double X,Y,Radius,Height;
    float FaceScale=1,Turn=0,FootScale=1;
};
constexpr FReef WestLedge={-286,-145,108,195,.70f,-55};
constexpr FReef EastLedge={-148,-116,68,158,.62f,147,.76f};
constexpr FReef Reef[]={
    {128,228,90,162},{186,146,46,77},{249,261,42,74},{65,305,61,94},
    WestLedge,EastLedge,{-235,-252,42,112},
    {415,-455,55,66},{508,-515,26,35},{405,483,85,133},
    {371,584,75,131},{-395,573,83,177,.69f,-17,.77f}
};
constexpr const FReef& NorthPoint=Reef[UE_ARRAY_COUNT(Reef)-1];

double Beach(double X,double Y)
{
    const double Bend=48*FMath::Sin(.008*Y)+24*FMath::Sin(.013*Y+.7);
    const double Ripples=1.5*FMath::Sin(.022*X+.014*Y)+.8*FMath::Cos(.054*Y-.033*X)
        +.36*FMath::Sin(.095*X+.082*Y);
    const double Bank=FMath::Max(0.,FMath::Abs(Y)-665.);
    // Shallow shoals slow parts of the incoming front before it reaches the rocks.
    const double Shelf=FMath::Exp(-FMath::Square((X+574)/310.));
    // Lower relief in the shelter of the headland keeps the sand from forming a steep bank.
    const double Exposure=1-.6*FMath::SmoothStep(160.,360.,Y);
    const double Relief=29*FMath::Sin(Y*.015+X*.005)+18*FMath::Sin(Y*.027-X*.008);
    const double Shoal=Shelf*(36+Exposure*Relief);
    return FMath::Max(-165.,.17*(X-480+Bend))+Ripples+Bank*Bank*.0016+Shoal;
}
}

void FWaterLabScene::BuildShore(const FBox2D& Channel)
{
    Random.Initialize(3621);
    RockA=Material(TEXT("ReefRock01"));
    RockB=Material(TEXT("ReefRock02"));
    for (const auto& R : Reef)
    {
        // Thin the exposed slabs and seat them over the raised bed. The
        // visible footprint can vary without changing the solver radius.
        const double Height=R.Height*1.04;
        const double Z=Beach(R.X,R.Y)+(1-R.FaceScale)*Height;
        Stone(FVector(R.X,R.Y,Z),R.Radius*1.17*R.FootScale,Height*R.FaceScale,FBox2D(ForceInit),R.Turn);
    }

    // Frame the bay with a headland, then scatter smaller beach cobbles.
    for (int32 Side : {-1,1})
    {
        for (int32 I=0;I<18;++I)
        {
            const float X=-1360+I*158+Rand(-72,72);
            const float Y=Side*Rand(865,1045);
            const double Hill=FMath::Clamp((X+1200)/1700.,0.,1.);
            Stone(FVector(X,Y,Rand(-82,12)),Rand(131,220),Rand(108,166)+90*Hill,Channel);
            Stone(FVector(X,Y*.88,Rand(-73,8)),Rand(38,123),Rand(41,112),Channel);
            Stone(FVector(X,Y*1.55,Rand(-90,0)),Rand(270,460),Rand(185,292)+215*Hill,Channel);
        }
    }
    for (int32 I=0;I<14;++I)
        Stone(FVector(-13750+Rand(-700,700),I*415+4180,-85),Rand(460,1250),Rand(122,752));
    // X/Y offsets, radius and height in cm, relative to a main rock.
    auto Deposit=[&](const FReef& Ledge,const FVector4& Block)
    {
        const double X=Ledge.X+Block.X,Y=Ledge.Y+Block.Y;
        Stone(FVector(X,Y,Beach(X,Y)),Block.Z,Block.W);
    };
    // Reuse six pebbles for the stepped base of the north point.
    const FVector4 NorthBlocks[]={
        FVector4(17,-56,66,66),FVector4(-68,-45,31,24),FVector4(-36,-83,40,36),
        FVector4(65,-57,24,36),FVector4(-71,24,37,56),FVector4(-95,-25,17,14)};
    for (int32 I=0;I<170;++I)
    {
        const auto& R=Reef[I%UE_ARRAY_COUNT(Reef)];
        const int32 Row=I/UE_ARRAY_COUNT(Reef);
        const double X=R.X+Rand(-185,185),Y=R.Y+Rand(-130,130);
        const float Size=Rand(4,23);
        const float Height=Size*Rand(.4f,.85f);
        // Keep the random stream stable for the remainder of the beach.
        if (I==9) Stone(FVector(439,459,5),61,69);
        else if (&R==&NorthPoint && Row<UE_ARRAY_COUNT(NorthBlocks))
            Deposit(R,NorthBlocks[Row]);
        else Stone(FVector(X,Y,Beach(X,Y)-Size*.19),Size,Height);
    }
    for (int32 I=0;I<75;++I)
    {
        const double X=Rand(370,1050),Y=Rand(-675,675);
        const float Size=Rand(1.4f,5);
        Stone(FVector(X,Y,Beach(X,Y)),Size,Size*Rand(.26f,.59f));
    }

    // Sparse tree cover on the headland leaves the open horizon visible.
    auto* Pine=SceneAsset<UStaticMesh>(TEXT("/Game/WaterLab/Scans/SM_pine_sapling_small_0"));
    auto* Bark=Material(TEXT("pine_sapling_small_bark"));
    auto* Tips=Material(TEXT("pine_sapling_small_twig"));
    auto* Fern=Material(TEXT("fern_02"));
    auto* FernMesh=SceneAsset<UStaticMesh>(TEXT("/Game/WaterLab/Scans/SM_fern_02_0"));
    for (int32 I=0;I<30;++I)
    {
        const float X=Rand(-660,1330);
        const float Height=Rand(287,660)*FMath::Clamp((X+1300)/1350,.72f,1.7f);
        const float Scale=Height/130;
        Place(Pine,Bark,FVector(X,Rand(1090,1630),Height*.5+Rand(74,191)),
            FRotator(Rand(-7,7),Rand(0,360),Rand(-7,7)),FVector(.83*Scale,.83*Scale,Scale),EGroup::Pine,Tips);
    }
    for (int32 I=0;I<65;++I)
    {
        const float X=Rand(-471,1160),Y=Rand(793,952);
        Place(FernMesh,Fern,FVector(X,Y,Rand(62,124)),FRotator(Rand(-22,25),Rand(0,360),Rand(-30,30)),
            FVector(Rand(1.35f,3.4f)));
    }
    // Separate seeds keep the rest of the beach stable as ledges change.
    auto Talus=[&](const FReef& Ledge,int32 Seed,std::initializer_list<FVector4> Blocks)
    {
        Random.Initialize(Seed);
        for (const auto& Block : Blocks) Deposit(Ledge,Block);
    };
    Talus(WestLedge,6507,{
        FVector4(-22,49,63,85),FVector4(32,60,41,65),FVector4(51,63,36,42),
        FVector4(46,94,23,35),FVector4(-71,65,44,65),FVector4(-46,82,29,33)});
    // Leave channels of open sand between the ledge and the lower rubble.
    Talus(EastLedge,2257,{
        FVector4(31,93,32,29),FVector4(63,-48,20,28),FVector4(75,66,14,18),
        FVector4(12,105,21,17),FVector4(138,18,17,12)});

    const int32 W=GridWidth(384),H=W*3/4;
    const float Dx=24.f/W;
    TArray<float> Bed;
    Bed.Reserve(W*H);
    for (int32 J=0;J<H;++J)
    for (int32 I=0;I<W;++I)
    {
        const double X=(I+.5-W*.5)*Dx*100,Y=(J+.5-H*.5)*Dx*100;
        double Rise=0;
        for (const auto& R : Reef)
        {
            const double D=FMath::Square((X-R.X)/R.Radius)+FMath::Square((Y-R.Y)/R.Radius);
            Rise=FMath::Max(Rise,R.Height*.68*(1-D*3.15));
        }
        Bed.Add(.01*(Beach(X,Y)+Rise));
    }
    SetSand(W,Dx,Bed);
}

void FWaterLabScene::SetSand(int32 Width,float Spacing,const TArray<float>& Bed)
{
    Domain->SetWindWaves(.093f);
    if (!FParse::Param(FCommandLine::Get(),TEXT("WaterNoBed")))
    {
        auto* Sand=SceneAsset<UTexture2D>(TEXT("/Game/WaterLab/Scans/coast_sand_01_D"));
        if (!Sand || !Domain->SetUnderwaterBed(Sand,1.54f,.86f))
            UE_LOG(LogTemp,Error,TEXT("Missing or incompatible underwater sand"));
    }
    Domain->BedMaterial=UMaterialInstanceDynamic::Create(Material(TEXT("Sand")),Domain);
    if (!Domain->LoadTerrain(Width,Spacing,0,Bed))
        UE_LOG(LogTemp,Error,TEXT("Could not configure the shore wave tank"));
}
