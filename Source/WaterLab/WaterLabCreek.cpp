#include "WaterLabMode.h"
#include "OpenWaterDomain.h"
#include "PrimitiveSceneProxy.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureCube.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace
{
template<class T>
T* SceneAsset(const FString& Name)
{
    auto* Obj=LoadObject<T>(nullptr,*Name);
    if (!Obj) UE_LOG(LogTemp,Error,TEXT("Missing WaterLab asset %s"),*Name);
    return Obj;
}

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

void AWaterLabHUD::BuildCreek()
{
    UWorld* World=GetWorld();
    bFallback=FParse::Param(FCommandLine::Get(),TEXT("WaterFallback"));
    FRandomStream Random(3176);
    auto Rand=[&](float A,float B){return Random.FRandRange(A,B);};
    auto Material=[](const FString& Name){return SceneAsset<UMaterialInterface>(TEXT("/Game/WaterLab/Materials/M_")+Name);};
    auto Place=[&](UStaticMesh* Shape, UMaterialInterface* Mat,FVector Location,FRotator Rot,FVector Scale,bool Rock=false)
    {
        auto* Obj=World->SpawnActor<AStaticMeshActor>(Location,Rot);
        auto* C=Obj->GetStaticMeshComponent();
        C->SetMobility(EComponentMobility::Movable);
        C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        C->SetStaticMesh(Shape);
        C->SetMaterial(0,Mat);
        C->SetWorldScale3D(Scale);
        if (Rock)
        {
            C->SetForceDisableNanite(bFallback);
            Rocks.Add(C);
        }
        return C;
    };
    auto* Air=World->SpawnActor<ASkyAtmosphere>()->GetComponent();
    Air->SetSkyLuminanceFactor(FLinearColor(4.6f,4.8f,5.f));
    auto* Sky=World->SpawnActor<ASkyLight>()->GetLightComponent();
    Sky->SetMobility(EComponentMobility::Movable);
    Sky->SourceType=SLS_SpecifiedCubemap;
    Sky->SetCubemap(SceneAsset<UTextureCube>(TEXT("/Game/WaterLab/Scans/monbachtal_riverbank")));
    Sky->SetIntensity(1.25f);
    Sky->RecaptureSky();
    auto* Sun=World->SpawnActor<ADirectionalLight>(FVector(0,0,1400),FRotator(-38,34,0));
    auto* Light=CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
    Light->SetMobility(EComponentMobility::Movable);
    Light->SetIntensity(6.2f);
    Light->SetAtmosphereSunLight(true);
    Light->SetLightColor(FLinearColor(1,.84f,.64f));
    Light->SetLightSourceAngle(1.6f);
    auto* Fog=World->SpawnActor<AExponentialHeightFog>()->GetComponent();
    Fog->SetFogDensity(0.024f);
    Fog->SetFogHeightFalloff(0.16f);
    Fog->SetFogInscatteringColor(FLinearColor(.33f,.49f,.58f));
    TArray<UStaticMesh*> Boulder,Fern;
    for (int32 Set=1;Set<=2;++Set)
        for (int32 I=0;I<5+Set;++I)
            Boulder.Add(SceneAsset<UStaticMesh>(FString::Printf(TEXT("/Game/WaterLab/Scans/SM_rock_moss_set_0%d_%d"),Set,I)));
    for (int32 I=0;I<4;++I) Fern.Add(SceneAsset<UStaticMesh>(FString::Printf(TEXT("/Game/WaterLab/Scans/SM_fern_02_%d"),I)));
    auto* RockA=Material(TEXT("rock_moss_set_01"));
    auto* RockB=Material(TEXT("rock_moss_set_02"));
    auto* Plant=Material(TEXT("fern_02"));
    auto Stone=[&](FVector P,float Radius,float Height)
    {
        const int32 I=Random.RandRange(0,Boulder.Num()-1);
        auto* Shape=Boulder[I];
        if (!Shape) return;
        const FVector E=Shape->GetBounds().BoxExtent;
        FVector Scale(Radius/E.X,Radius*Rand(.78f,1.35f)/E.Y,Height/E.Z);
        Place(Shape,I<6 ? RockA : RockB,P,FRotator(Rand(-16,16),Rand(0,360),Rand(-14,14)),Scale,true);
    };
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
    int32 W=192;
    FParse::Value(FCommandLine::Get(),TEXT("WaterWidth="),W);
    W=FMath::Clamp(W,AOpenWaterDomain::MinResolution,AOpenWaterDomain::MaxResolution);
    const int32 H=W*3/4;
    const float Dx=24.f/W;
    UE_LOG(LogTemp,Display,TEXT("WaterLab: Grid %d x %d, cell %.6f m"),W,H,Dx);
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
    Domain->bUseGPU=true;
    Domain->bResidentSurface=true;
    Domain->bRunning=false;
    Domain->BedMaterial=Material(TEXT("river_small_rocks"));
    Domain->LoadTerrain(W,Dx,0,Bed);
    Domain->SetFlow(.055f,.50f,.057f,.40f);
    Domain->SetFlow(.945f,.50f,.057f,-.40f);
    if (!Domain->AdvanceResident(0))
        UE_LOG(LogTemp,Error,TEXT("Forest Creek needs the resident water surface and a compute-capable GPU"));
    if (Domain->SurfaceHistory)
    {
        TMap<UMaterialInterface*,UMaterialInstanceDynamic*> WetMaterials;
        for (UStaticMeshComponent* Rock : Rocks)
        {
            UMaterialInterface* Parent=Rock->GetMaterial(0);
            if (!Parent) continue;
            UMaterialInstanceDynamic*& Instance=WetMaterials.FindOrAdd(Parent);
            if (!Instance)
            {
                Instance=UMaterialInstanceDynamic::Create(Parent,this);
                Instance->SetTextureParameterValue(TEXT("SurfaceHistory"),Domain->SurfaceHistory);
            }
            Rock->SetMaterial(0,Instance);
        }
    }
    bProfile=FParse::Param(FCommandLine::Get(),TEXT("WaterProfile"));
    FParse::Value(FCommandLine::Get(),TEXT("WaterOptics="),Optics);
    SelectOptics(Optics);
    FParse::Value(FCommandLine::Get(),TEXT("WaterCamera="),Shot);
    bReel=FParse::Param(FCommandLine::Get(),TEXT("WaterReel"));
    bRipple=FParse::Param(FCommandLine::Get(),TEXT("WaterRipple"));
    if (!(bReel || bCapture || bProfile))
    {
        PlayerOwner->bShowMouseCursor=true;
        FInputModeGameAndUI Input;
        Input.SetHideCursorDuringCapture(false);
        PlayerOwner->SetInputMode(Input);
    }
    FrameCreek();
}

void AWaterLabHUD::FrameCreek()
{
    const FVector Eyes[]={{834,-46,96},{342,48,32},{505,-155,212},{35,109,54}};
    const FVector Targets[]={{-320,10,-17},{-180,-50,5},{-38,33,-40},{-480,-100,-8}};
    Shot=FMath::Clamp(Shot,0,3);
    View->GetCameraComponent()->FieldOfView=Shot==2 ? 66 : 73;
    const float T=FMath::Clamp((Frames%150-30)/119.f,0.f,1.f);
    const FVector Travel[]={{-136,26,-34},{-57,-54,18},{-113,138,-49},{-79,-51,-15}};
    const FVector Eye=Eyes[Shot]+(bReel ? T : 0.f)*Travel[Shot];
    View->SetActorLocationAndRotation(Eye,(Targets[Shot]-Eye).Rotation());
}

void AWaterLabHUD::SelectOptics(int32 Index)
{
    Optics=FMath::Clamp(Index,0,2);
    const FLinearColor Absorption[]={{.008f,.0037f,.0047f},{.004f,.013f,.033f},{.052f,.13f,.21f}};
    const FLinearColor Scattering[]={{.00028f,.00082f,.00072f},{.002f,.001f,.0006f},{.0038f,.0018f,.0008f}};
    Domain->SetWaterOptics(Absorption[Optics],Scattering[Optics]);
}

void AWaterLabHUD::TickCreek()
{
    auto Notify=[](const TCHAR* Message)
    {
        if (GEngine) GEngine->AddOnScreenDebugMessage(728,2.f,FColor::White,Message);
    };
    if (PlayerOwner->WasInputKeyJustPressed(EKeys::O))
    {
        SelectOptics((Optics+1)%3);
        Notify(Optics==0 ? TEXT("Clear creek") : Optics==1 ? TEXT("Tannin-stained water") : TEXT("Coffee"));
    }
    if (PlayerOwner->WasInputKeyJustPressed(EKeys::L))
    {
        if (auto* Setting=IConsoleManager::Get().FindConsoleVariable(TEXT("r.Water.SingleLayer.Reflection")))
        {
            const int32 Next=Setting->GetInt()==1 ? 3 : Setting->GetInt()==3 ? 0 : 1;
            Setting->Set(Next,ECVF_SetByConsole);
            Notify(Next==1 ? TEXT("Water reflections  /  Project default (Lumen)") :
                Next==3 ? TEXT("Water reflections  /  Screen space") : TEXT("Water reflections  /  Off"));
        }
    }
    if (PlayerOwner->WasInputKeyJustPressed(EKeys::N))
    {
        bFallback=!bFallback;
        for (UStaticMeshComponent* Component : Rocks) Component->SetForceDisableNanite(bFallback);
        Notify(bFallback ? TEXT("Rocks and wood  /  Fallback mesh") : TEXT("Rocks and wood  /  Nanite"));
    }
    if (PlayerOwner->WasInputKeyJustPressed(EKeys::SpaceBar)) bFrozen=!bFrozen;
    if (PlayerOwner->WasInputKeyJustPressed(EKeys::C))
    {
        Shot=(Shot+1)%4;
        FrameCreek();
    }
    if (bReel)
    {
        constexpr int32 Sequence[]={0,2,1,3};
        Shot=Sequence[FMath::Min(Frames/150,3)];
        FrameCreek();
    }
    if (PlayerOwner->WasInputKeyJustPressed(EKeys::LeftMouseButton))
    {
        FVector Origin,Direction;
        if (PlayerOwner->DeprojectMousePositionToWorld(Origin,Direction))
        {
            const FTransform& Transform=Domain->GetActorTransform();
            const FVector A=Transform.InverseTransformPosition(Origin);
            const FVector D=Transform.InverseTransformVector(Direction);
            if (D.Z<-.001 && A.Z>=0)
            {
                // Intersect the initial level, with no readback or physics collision.
                const FVector P=A-D*(A.Z/D.Z);
                Domain->AddWaterImpulse(.5f+P.X/2400,.5f+P.Y/1800,.86f,1.5f);
            }
        }
    }
    if (PlayerOwner->WasInputKeyJustPressed(EKeys::P) || (bRipple && Frames==(bReel ? 71 : 127)))
        Domain->AddWaterImpulse(.727f,.48f,1.02f,2.45f);
    if (bRipple && bReel && Frames==217)
        Domain->AddWaterImpulse(.516f,.511f,1.16f,2.15f);
    if (!bFrozen)
        Domain->AdvanceResident((bCapture || bReel || bProfile) ? 1.f/30 : FMath::Min(GetWorld()->GetDeltaSeconds(),.05f));
    if (++Frames==90)
    {
        for (const TCHAR* CVar : {TEXT("r.DynamicGlobalIlluminationMethod"),TEXT("r.ReflectionMethod"),
            TEXT("r.Lumen.Reflections.Allow"),TEXT("r.Lumen.DiffuseIndirect.Allow"),TEXT("r.Water.SingleLayer.Reflection"),TEXT("r.Nanite")})
        {
            if (auto* Setting=IConsoleManager::Get().FindConsoleVariable(CVar))
                UE_LOG(LogTemp,Display,TEXT("WaterLab: %s=%s"),CVar,*Setting->GetString());
        }
        int32 Count=0;
        for (UStaticMeshComponent* Component : Rocks) if (Component->GetSceneProxy() && Component->GetSceneProxy()->IsNaniteMesh()) ++Count;
        UE_LOG(LogTemp,Display,TEXT("WaterLab: Nanite proxies %d/%d, resident=%d, time=%.4f, volume=%.4f"),
            Count,Rocks.Num(),Domain->GetWaterStats().bResident,Domain->GetWaterStats().Seconds,Domain->GetWaterStats().Litres);
    }
    if (bReel)
    {
        if (Frames<=600 && (Frames-1)%150>=30)
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() /
                FString::Printf(TEXT("CreekFilm/Frame%04d.png"),FilmFrame++),false,false);
        if (Frames>610 && !FScreenshotRequest::IsScreenshotRequested()) FPlatformMisc::RequestExit(false);
    }
    else if (bProfile)
    {
        if (Frames>390) FPlatformMisc::RequestExit(false);
    }
    else if (bCapture)
    {
        if (Frames==135) FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Creek.png"),false,false);
        if (Frames>145 && !FScreenshotRequest::IsScreenshotRequested()) FPlatformMisc::RequestExit(false);
    }
}
