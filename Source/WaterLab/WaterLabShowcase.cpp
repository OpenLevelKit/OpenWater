#include "WaterLabMode.h"
#include "WaterLabScene.h"
#include "OpenWaterDomain.h"
#include "PrimitiveSceneProxy.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

void AWaterLabHUD::BuildShowcase()
{
    bFallback=FParse::Param(FCommandLine::Get(),TEXT("WaterFallback"));
    FWaterLabScene Scene(GetWorld(),Domain,Rocks,bFallback);
    Scene.BuildCreek();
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
    FrameShowcase();
}

void AWaterLabHUD::FrameShowcase()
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

void AWaterLabHUD::TickShowcase()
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
        FrameShowcase();
    }
    if (bReel)
    {
        constexpr int32 Sequence[]={0,2,1,3};
        Shot=Sequence[FMath::Min(Frames/150,3)];
        FrameShowcase();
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
