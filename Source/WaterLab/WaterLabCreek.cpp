#include "WaterLabScene.h"
#include "OpenWaterDomain.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

namespace
{
double Channel(double X)
{
    return 60*FMath::Sin(X*0.004)+24*FMath::Cos(X*0.009);
}
struct FIsland { double X,Y,Radius,Height; };
const FIsland Islands[]={
    {-560,-45,82,80},{-442,-94,54,56},{-235,160,106,100},{110,-185,96,72},
    {410,118,86,60},{-790,87,86,85},{-944,-98,81,96},{-70,-46,38,59},
    {590,-132,47,47},{-355,80,40,45}
};
}

void FWaterLabScene::BuildCreek()
{
    LightScene(TEXT("/Game/WaterLab/Scans/monbachtal_riverbank"),FRotator(-38,34,0),1.25f,6.2f,FLinearColor(1,.84f,.64f));
    TArray<UStaticMesh*> Fern;
    for (int32 I=0;I<4;++I) Fern.Add(SceneAsset<UStaticMesh>(FString::Printf(TEXT("/Game/WaterLab/Scans/SM_fern_02_%d"),I)));
    auto* Plant=Material(TEXT("fern_02"));
    for (const auto& I : Islands) Stone(FVector(I.X,I.Y,-19),I.Radius*1.16,I.Height*0.87);
    for (int32 Side : {-1,1})
    {
        for (int32 I=0;I<32;++I)
        {
            const float X=-1730+I*98+Rand(-26,26);
            const float Y=Channel(X)+Side*Rand(315,420);
            Stone(FVector(X,Y,18),Rand(65,166),Rand(63,145));
            Stone(FVector(X,Y-Side*82,-14),Rand(26,71),Rand(24,52));
            for (int32 J=0;J<4;++J)
                Place(Fern[Random.RandRange(0,3)],Plant,FVector(X+Rand(-80,80),Y+Side*Rand(-34,106),Rand(59,118)),
                    FRotator(Rand(-22,22),Rand(0,360),Rand(-16,16)),FVector(Rand(.8f,2.2f)));
        }
        for (int32 I=0;I<16;++I)
            Stone(FVector(-1890+I*228,Side*Rand(565,755),Rand(24,128)),Rand(150,270),Rand(145,315));
    }
    for (int32 I=0;I<185;++I)
    {
        const float X=Rand(-1170,1170);
        const float Y=Channel(X)+Rand(-238,238);
        Stone(FVector(X,Y,Rand(-56,-35)),Rand(8,37),Rand(6,38));
    }
    for (int32 I=0;I<12;++I) Stone(FVector(-1260+Rand(-80,50),-480+I*85,4),Rand(72,142),Rand(75,187));
    auto* Wood=SceneAsset<UStaticMesh>(TEXT("/Game/WaterLab/Scans/SM_dead_tree_trunk_02_0"));
    auto* WoodMat=Material(TEXT("dead_tree_trunk_02"));
    Place(Wood,WoodMat,FVector(-663,76,86),FRotator(17,78,18),FVector(1.62,1.15,1.15),true);
    Place(Wood,WoodMat,FVector(164,246,33),FRotator(-10,13,107),FVector(.89,.64,.64),true);
    UStaticMesh* Trees[]={
        SceneAsset<UStaticMesh>(TEXT("/Game/WaterLab/Scans/SM_pine_sapling_small_0")),
        SceneAsset<UStaticMesh>(TEXT("/Game/WaterLab/Scans/SM_pine_sapling_small_1"))};
    auto* Bark=Material(TEXT("pine_sapling_small_bark"));
    auto* Tips=Material(TEXT("pine_sapling_small_twig"));
    for (int32 I=0;I<68;++I)
    {
        const bool Far=I>=50;
        const float X=Far ? Rand(-2440,-1450) : Rand(-1600,1350);
        const float Y=Far ? Rand(-1300,1300) : (I%2 ? -1 : 1)*Rand(446,935);
        const int32 Species=Random.RandRange(0,1);
        const float Height=Far ? Rand(590,1800) : Rand(415,1250);
        const float Scale=Height/(Species ? 105 : 130);
        auto* Tree=Place(Trees[Species],Bark,FVector(X,Y,Height*.5+Rand(-100,60)),
            FRotator(Rand(-8,8),Rand(0,360),Rand(-8,8)),FVector(Scale*.80,Scale*.80,Scale));
        Tree->SetMaterial(1,Tips);
    }
    // A second tier of pines breaks up the skyline beyond the headwater pool.
    for (int32 I=0;I<24;++I)
    {
        const float Height=Rand(840,2080);
        const float Scale=Height/130;
        auto* Tree=Place(Trees[0],Bark,FVector(Rand(-3100,-2000),Rand(-1900,1900),Height*.5-260),
            FRotator(0,Rand(0,360),0),FVector(Scale*.72,Scale*.72,Scale));
        Tree->SetMaterial(1,Tips);
    }
    const int32 W=GridWidth(192),H=W*3/4;
    const float Dx=24.f/W;
    TArray<float> Bed;
    for (int32 Y=0;Y<H;++Y)
    for (int32 X=0;X<W;++X)
    {
        const double U=(X+.5-W*.5)*Dx*100,V=(Y+.5-H*.5)*Dx*100;
        double Z=-54+6*FMath::Sin(U*.024+V*.047)+5*FMath::Cos(V*.045);
        Z+=FMath::Clamp((FMath::Abs(V-Channel(U))-178)*.86,0.,165.);
        for (const auto& I : Islands)
        {
            const double R=FMath::Square((U-I.X)/I.Radius)+FMath::Square((V-I.Y)/I.Radius);
            Z+=I.Height*FMath::Max(0.,1.-R);
        }
        Bed.Add(Z*.01);
    }
    Domain->BedMaterial=Material(TEXT("river_small_rocks"));
    Domain->LoadTerrain(W,Dx,0,Bed);
    Domain->SetFlow(.055f,.50f,.057f,.40f);
    Domain->SetFlow(.945f,.50f,.057f,-.40f);
}
