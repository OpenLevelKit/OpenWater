#include "WaterLabScene.h"
#include "OpenWaterDomain.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"

namespace
{
double Channel(double X)
{
    return 60*FMath::Sin(X*0.004)+24*FMath::Cos(X*0.009);
}
double CreekBed(double U,double V)
{
    return -54+6*FMath::Sin(U*.024+V*.047)+5*FMath::Cos(V*.045);
}
struct FIsland { double X,Y,Radius,Height; };
}

void FWaterLabScene::BuildCreek(bool bFalls)
{
    FIsland Islands[]={
        {-560,-45,82,80},{-442,-94,54,56},{-235,160,106,100},{110,-185,96,72},
        {410,118,86,60},{-790,87,86,85},{-944,-98,81,96},{-70,-46,38,59},
        {590,-132,47,47},{-355,80,40,45}
    };
    if (bFalls)
    {
        RockA=Material(TEXT("FallsRock01"));
        RockB=Material(TEXT("FallsRock02"));
        Islands[0]={-565,-213,89,108};
        Islands[1]={-398,-154,61,68};
        Islands[5]={-780,170,91,96};
    }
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
        // Keep the seeded sequence. Seat loose stones in the gravel and
        // follow the average slope over each footprint, below the islands.
        const float Tall=Rand(6,38);
        const float Radius=Rand(8,37);
        const float Height=FMath::Min(Tall,Radius*.86f);
        const float Z=FMath::Min(Rand(-56,-35),float(CreekBed(X,Y)+Height*.35f));
        const double R=Radius;
        const FVector Normal=FVector(CreekBed(X-R,Y)-CreekBed(X+R,Y),
                                     CreekBed(X,Y-R)-CreekBed(X,Y+R),2*R).GetSafeNormal();
        const FQuat Tilt=FQuat::FindBetweenNormals(FVector::UpVector,Normal);
        Stone(FVector(X,Y,Z),Radius,Height,FBox2D(ForceInit),0,Tilt);
    }
    for (int32 I=0;I<12;++I) Stone(FVector(-1260+Rand(-80,50),-480+I*85,4),Rand(72,142),Rand(75,187));
    auto* Wood=SceneAsset<UStaticMesh>(TEXT("/Game/WaterLab/Scans/SM_dead_tree_trunk_02_0"));
    auto* WoodMat=Material(TEXT("dead_tree_trunk_02"));
    Place(Wood,WoodMat,bFalls ? FVector(-533,343,117) : FVector(-663,76,86),FRotator(17,78,18),FVector(1.62,1.15,1.15),EGroup::WetProp);
    Place(Wood,WoodMat,FVector(164,246,33),FRotator(-10,13,107),FVector(.89,.64,.64),EGroup::WetProp);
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
        Place(Trees[Species],Bark,FVector(X,Y,Height*.5+Rand(-100,60)),
            FRotator(Rand(-8,8),Rand(0,360),Rand(-8,8)),FVector(Scale*.80,Scale*.80,Scale),EGroup::Pine,Tips);
    }
    // A second tier of pines breaks up the skyline beyond the headwater pool.
    for (int32 I=0;I<24;++I)
    {
        const float Height=Rand(840,2080);
        const float Scale=Height/130;
        Place(Trees[0],Bark,FVector(Rand(-3100,-2000),Rand(-1900,1900),Height*.5-260),
            FRotator(0,Rand(0,360),0),FVector(Scale*.72,Scale*.72,Scale),EGroup::Pine,Tips);
    }
    const int32 W=GridWidth(bFalls ? 288 : 192,bFalls ? 96 : 64);
    int32 Rows=0;
    if (!bFalls) FParse::Value(FCommandLine::Get(),TEXT("WaterRows="),Rows);
    if (!AOpenWaterDomain::IsValidResolution(W,Rows))
    {
        UE_LOG(LogTemp,Error,TEXT("Invalid creek grid %d x %d"),W,Rows);
        return;
    }
    const int32 H=Rows ? Rows : OpenWater::Grid::DefaultHeight(W);
    const float Dx=24.f/W;
    TArray<float> Bed;
    Bed.Reserve(W*H);
    for (int32 Y=0;Y<H;++Y)
    for (int32 X=0;X<W;++X)
    {
        const double U=(X+.5-W*.5)*Dx*100,V=(Y+.5-H*.5)*Dx*100;
        double Z=CreekBed(U,V);
        Z+=FMath::Clamp((FMath::Abs(V-Channel(U))-178)*.86,0.,165.);
        for (const auto& I : Islands)
        {
            const double R=FMath::Square((U-I.X)/I.Radius)+FMath::Square((V-I.Y)/I.Radius);
            Z+=I.Height*FMath::Max(0.,1.-R);
        }
        if (bFalls && U<-758) Z=FMath::Max(Z,FMath::Min(110.,(-758-U)*1.8));
        Bed.Add(Z*.01);
    }
    Domain->BedMaterial=Material(TEXT("river_small_rocks"));
    if (!Domain->LoadTerrain(W,Dx,0,Bed,Rows))
    {
        UE_LOG(LogTemp,Error,TEXT("Could not load creek terrain"));
        return;
    }
    if (bFalls) AddFalls();
    else
    {
        // Preserve the 192-cell creek's total supply at every resolution.
        constexpr float Litres=1750;
        if (!Domain->SetWaterDischarge(.945f,.50f,1.2f,-Litres) ||
            !Domain->SetWaterDischarge(.055f,.50f,1.2f,Litres))
            UE_LOG(LogTemp,Error,TEXT("Could not configure the creek source and drain"));
        const auto Flow=MeasureFlow();
        UE_LOG(LogTemp,Display,TEXT("WaterLab: Creek supply=%.9f demand=%.9f"),Flow.Supply,Flow.Demand);
    }
}

void FWaterLabScene::AddFalls()
{
    Random.Initialize(4785);
    // Build the gorge behind the lip, leaving the centre of the plunge pool clear.
    for (int32 I=-5;I<=5;++I)
    {
        const float Y=I*118.f;
        Stone(FVector(Rand(-1120,-1010),Y,125),Rand(172,235),Rand(248,377));
        Stone(FVector(Rand(-1230,-1080),Y,335),Rand(120,179),Rand(125,192));
    }
    for (int32 Side : {-1,1})
    {
        for (int32 I=0;I<8;++I)
        {
            const float X=-877+I*62;
            const float Y=Side*Rand(243,349);
            const float Height=271-17*I;
            Stone(FVector(X,Y,113),Rand(89,164),Height);
            Stone(FVector(X-61,Y*1.42,216),Rand(117,232),Height*1.08f);
        }
    }
    Stone(FVector(-876,-16,111),157,195);
    Stone(FVector(-822,84,74),108,150);
    Stone(FVector(-844,-131,115),103,161);

    // Projecting stones at the lip and several lower shelves break up the face.
    Stone(FVector(-781,-154,271),112,126);
    Stone(FVector(-751,166,246),104,137);
    Stone(FVector(-785,9,249),91,72);
    Stone(FVector(-732,176,217),69,63);
    Stone(FVector(-685,-132,217),61,67);
    // Keep the edge of this shelf behind the falling sheet even from above.
    Stone(FVector(-709,168,96),87,75);
    Stone(FVector(-710,-152,106),94,83);
    Stone(FVector(-572,143,3),61,58);
    Stone(FVector(-608,-124,27),64,73);
    Stone(FVector(-818,227,358),117,86);
    Stone(FVector(-887,-203,407),86,104);
    Stone(FVector(-903,-12,164),137,149);

    auto* Fronds=Material(TEXT("fern_02"));
    UStaticMesh* Ferns[4];
    for (int32 I=0;I<4;++I)
        Ferns[I]=SceneAsset<UStaticMesh>(FString::Printf(TEXT("/Game/WaterLab/Scans/SM_fern_02_%d"),I));
    const FVector Pockets[]={
        {-691,-154,331},{-671,165,329},{-655,-116,267},{-627,167,166},
        {-605,-132,142},{-579,144,48},{-485,-209,72},{-460,194,115},
        {-743,191,396},{-744,-195,390},{-589,-196,231},{-505,210,217},
        {-364,-179,55},{-296,242,81},{-439,182,19},{-692,224,243}};
    for (const FVector& Pocket : Pockets)
    {
        Stone(Pocket-FVector(17,0,26),54,38);
        for (int32 I=0;I<6;++I)
        {
            const FVector Offset(Rand(-24,15),Rand(-30,30),Rand(-17,7));
            Place(Ferns[I%4],Fronds,Pocket+Offset,FRotator(Rand(-33,12),Rand(0,360),Rand(-18,26)),
                FVector(Rand(1.12f,2.43f)));
        }
    }

    // Keep the original 288-cell discharge when changing grid resolution.
    // Actual outflow still depends on available water at the downstream end.
    constexpr float Litres=1755.556f;
    if (!Domain->SetWaterDischarge(.945f,.50f,1.2f,-Litres))
        UE_LOG(LogTemp,Error,TEXT("Could not configure the waterfall drain"));
    float Duration=1800;
    FParse::Value(FCommandLine::Get(),TEXT("WaterPourSeconds="),Duration);
    if (!Domain->StartWaterPour(.1875f,.505f,3.42f,2.45f,2.14f,Litres,Duration))
        UE_LOG(LogTemp,Error,TEXT("Could not configure the waterfall source"));
    const auto Stats=Domain->GetWaterStats();
    UE_LOG(LogTemp,Display,TEXT("WaterLab: Falls flow=%.5f duration=%.4f first=%.7f impact=%.6f,%.6f"),
        Litres,Duration,Stats.PourFirstImpactSeconds,Stats.PourImpactUV.X,Stats.PourImpactUV.Y);
}
