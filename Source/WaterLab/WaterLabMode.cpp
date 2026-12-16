#include "WaterLabMode.h"
#include "OpenWaterDomain.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "TimerManager.h"
#include "UnrealClient.h"
#if PLATFORM_WASM
#include <emscripten/console.h>
#endif

AWaterLabMode::AWaterLabMode()
{
    HUDClass=AWaterLabHUD::StaticClass();
    DefaultPawnClass=nullptr;
}

void AWaterLabHUD::BeginPlay()
{
    Super::BeginPlay();
#if WITH_EDITOR
    // The editor can submit another viewport draw after StartGameInstance
    // while startup delegates are still being registered. Keep the procedural
    // meshes out of those views. DrawHUD already waits for a valid domain.
    if (!GIsRunning && FApp::IsUnattended())
    {
        GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this,[this]
        {
            UE_LOG(LogTemp,Display,TEXT("WaterLab: Scene start on game tick running=%d"),int32(GIsRunning));
            StartWaterLab();
        }));
        return;
    }
#endif
    StartWaterLab();
}

void AWaterLabHUD::StartWaterLab()
{
    for (TActorIterator<AOpenWaterDomain> It(GetWorld());It;++It) { Domain=*It; break; }
    if (!Domain)
    {
        Domain=GetWorld()->SpawnActor<AOpenWaterDomain>();
        if (!Domain->CanUseGPU()) Domain->Resolution=AOpenWaterDomain::MinResolution;
    }
    View=GetWorld()->SpawnActor<ACameraActor>();
    View->GetCameraComponent()->FieldOfView=46;
    View->GetCameraComponent()->bConstrainAspectRatio=false;
    PlayerOwner->bAutoManageActiveCameraTarget=false;
    PlayerOwner->SetViewTarget(View);
    const TCHAR* Args=FCommandLine::Get();
#if PLATFORM_WASM
    bCheckBrowser=FParse::Param(Args,TEXT("WaterWebCheck"));
    Domain->Resolution=96;
#endif
    if (FParse::Param(Args,TEXT("WaterFloatTest")))
    {
        StartFloatTest(FParse::Param(Args,TEXT("WaterGPU")));
        return;
    }
    if (FParse::Param(Args,TEXT("WaterSurvey"))) Showcase=EShowcase::Survey;
    else if (FParse::Param(Args,TEXT("WaterInlet"))) Showcase=EShowcase::Inlet;
    else if (FParse::Param(Args,TEXT("WaterShore"))) Showcase=EShowcase::Shore;
    else if (FParse::Param(Args,TEXT("WaterFalls"))) Showcase=EShowcase::Falls;
    else if (FParse::Param(Args,TEXT("WaterShowcase"))) Showcase=EShowcase::Creek;
    int32 Scene=int32(Domain->Preset);
    if (Showcase!=EShowcase::Lab)
    {
        bPortable=FParse::Param(Args,TEXT("WaterPortable")) || !Domain->CanUseGPU(true);
        SelectPlayback();
        BuildShowcase();
        return;
    }
    FParse::Value(FCommandLine::Get(),TEXT("WaterScene="),Scene);
    if (FParse::Param(FCommandLine::Get(),TEXT("WaterGPU"))) Domain->bUseGPU=true;
    Select(FMath::Clamp(Scene,0,7));
    bCapture=FParse::Param(FCommandLine::Get(),TEXT("WaterCapture"));
    bFilm=FParse::Param(FCommandLine::Get(),TEXT("WaterFilm"));
    if (bFilm)
    {
        Domain->bRunning=false;
        Domain->bUseGPU=false;
        Domain->Configure(EOpenWaterPreset::Sink,96);
        Select(0);
        return;
    }
    if (bCapture && !Domain->bUseGPU)
    {
        Domain->bRunning=false;
        float Seconds=0.9f;
        FParse::Value(FCommandLine::Get(),TEXT("WaterTime="),Seconds);
        for (int32 I=0;I<FMath::Clamp(FMath::RoundToInt(Seconds*30),0,300);++I)
            Domain->AdvanceWater(1./30.);
    }
}

void AWaterLabHUD::Select(int32 Index)
{
    PreviousRates.clear();
    Domain->Configure(EOpenWaterPreset(Index),Domain->Resolution);
    const double Span=100*Domain->GetGrid().dx*Domain->Resolution;
    const FVector Target=Domain->GetActorLocation()+FVector(0,0,Span*0.05);
    const FVector Offset=FVector(0,-1.10,1.71)*Span;
    View->SetActorLocationAndRotation(Target+Offset,(-Offset).Rotation());
}

#if PLATFORM_WASM
// Only the opt-in browser test reads this line. No console access, URL,
// persistent identifiers or network reporting are needed in Shipping.
void AWaterLabHUD::ReportBrowserState()
{
    ++BrowserFrames;
    const double Now=FPlatformTime::Seconds();
    if (Now<NextBrowserSample) return;
    NextBrowserSample=Now+.5;
    const auto* Pool=Tank ? Tank.Get() : Domain.Get();
    const auto A=Pool->GetWaterStats();
    const auto B=CatchTank ? CatchTank->GetWaterStats() : FOpenWaterStats{};
    const auto Line=FString::Printf(
        TEXT("WATERLAB scene=%s preset=%d frame=%d time=%.5f paused=%d camera=%d optics=%d underwater=%d ")
        TEXT("portable=%d distortion=%d tank=%d sides=%d outlet=%d closed=%d launch=%d buoy=%d breakers=%d ")
        TEXT("broken=%d litres=%.5f removed=%.5f received=%.5f error=%.5f"),
        ShowcaseName(),int32(Domain->Preset),BrowserFrames,A.ScheduledSeconds,
        int32(Showcase==EShowcase::Lab ? !Domain->bRunning : bFrozen),Shot,Optics,int32(bDive),
        int32(Pool->IsPortableSurfaceActive()),int32(Pool->IsMobileDistortionActive()),int32(Tank!=nullptr),
        int32(A.bWaterSidesActive && (!CatchTank || B.bWaterSidesActive)),int32(CatchTank!=nullptr),
        int32(bValveClosed),int32(Launch!=nullptr),int32(FloatingBody!=nullptr),int32(A.bBreakingWaves),
        int32(A.bBroken),A.Litres,A.RemovedLitres,B.AddedLitres,FMath::Abs(A.ErrorLitres)+FMath::Abs(B.ErrorLitres));
    emscripten_console_log(TCHAR_TO_UTF8(*Line));
}
#endif

void AWaterLabHUD::DrawHUD()
{
    Super::DrawHUD();
    if (!IsValid(Domain) || !Canvas) return;
#if PLATFORM_WASM
    if (bCheckBrowser) ReportBrowserState();
#endif
    if (bFloatTest) { ++Frames; RecordFloat(); return; }
    if (Showcase!=EShowcase::Lab) { TickShowcase(); return; }
    static const FKey Keys[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six,EKeys::Seven};
    for (int32 I=0;I<7;++I)
        if (PlayerOwner->WasInputKeyJustPressed(Keys[I])) Select(I);
    if (PlayerOwner->WasInputKeyJustPressed(EKeys::R))
    {
        PreviousRates.clear();
        Domain->ResetWater();
    }
    if (PlayerOwner->WasInputKeyJustPressed(EKeys::B)) Domain->BreakSink();
    if (PlayerOwner->WasInputKeyJustPressed(EKeys::SpaceBar)) Domain->bRunning=!Domain->bRunning;
    if (PlayerOwner->WasInputKeyJustPressed(EKeys::G) && Domain->CanUseGPU()) Domain->bUseGPU=!Domain->bUseGPU;
    if (PlayerOwner->WasInputKeyJustPressed(EKeys::C))
    {
        Domain->SetLiquidTint(Domain->LiquidTint.R<0.05f ? FLinearColor(0.16f,0.038f,0.006f) :
            FLinearColor(0.008f,0.18f,0.32f));
    }
    if (PlayerOwner->WasInputKeyJustPressed(EKeys::F))
    {
        PreviousRates=Domain->GetGrid().rates;
        Domain->SetFlow(0.36f,0.5f,0.06f,0.22f);
    }
    if (PlayerOwner->WasInputKeyJustReleased(EKeys::F) && !PreviousRates.empty())
    {
        Domain->RestoreFlowRates(PreviousRates);
        PreviousRates.clear();
    }

    const FOpenWaterStats Info=Domain->GetWaterStats();
    const float W=Canvas->SizeX,H=Canvas->SizeY,S=FMath::Min(W/1280.f,H/720.f);
    const FLinearColor Ink(0.018f,0.036f,0.057f), White(0.86f,0.95f,1), Aqua(0.13f,0.88f,0.78f);
    auto Label=[&](FString Text,float X,float Y,FLinearColor Color,float Scale=1.f)
    {
        DrawText(Text,Color,X,Y,GEngine->GetMediumFont(),S*Scale);
    };
    DrawRect(Ink,0,0,W,74*S);
    DrawRect(Aqua,0,0,6*S,74*S);
    Label(TEXT("OPENWATER"),30*S,14*S,Aqua,1.45f);
    Label(TEXT("WATER LAB    /    UE 5.9"),30*S,44*S,White,0.9f);
    const FString Name=FString(UTF8_TO_TCHAR(OpenWater::Names[int32(Domain->Preset)])).ToUpper();
    Label(FString::Printf(TEXT("0%d    %s"),int32(Domain->Preset)+1,*Name),295*S,16*S,White,1.25f);
    Label(FString::Printf(TEXT("%d x %d    /    %s    /    %s"),Domain->Resolution,Domain->GetGrid().height,
        Info.bGPUActive?TEXT("GPU"):TEXT("CPU"),bFilm?TEXT("REPLAY"):(Domain->bRunning?TEXT("LIVE"):TEXT("PAUSED"))),295*S,44*S,Aqua,0.9f);
    Label(TEXT("SIM TIME"),W-500*S,16*S,White,0.85f);
    Label(TEXT("IN DOMAIN"),W-355*S,16*S,White,0.85f);
    Label(TEXT("DRAINED"),W-158*S,16*S,White,0.85f);
    Label(FString::Printf(TEXT("%.2f s"),Info.Seconds),W-500*S,36*S,White,1.2f);
    Label(FString::Printf(TEXT("%.2f L"),Info.Litres),W-355*S,36*S,Aqua,1.2f);
    Label(FString::Printf(TEXT("%.2f L"),Info.RemovedLitres),W-158*S,36*S,White,1.2f);
    DrawRect(Ink,0,H-72*S,W,72*S);
    Label(TEXT("1  Sink       2  Drain       3  Breach       4  Beach       5  River       6  Lake       7  Dam"),30*S,H-59*S,White,1.05f);
    Label(Domain->CanUseGPU()
        ? TEXT("SPACE  Pause / resume       R  Reset       B  Break sink       F  Hold to fill       G  Toggle GPU       C  Water / coffee tint")
        : TEXT("SPACE  Pause / resume       R  Reset       B  Break sink       F  Hold to fill       C  Water / coffee tint"),30*S,H-32*S,Aqua);
    if (bFilm)
    {
        if (++Frames<=30 || FScreenshotRequest::IsScreenshotRequested()) return;
        if (FilmFrame>=630)
        {
            FPlatformMisc::RequestExit(false);
            return;
        }
        FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() /
            FString::Printf(TEXT("Film/Frame%04d.png"),FilmFrame),false,false);
        ++FilmFrame;
        if (FilmFrame==45) Select(1);
        else if (FilmFrame==165) Select(2);
        else if (FilmFrame==270) Select(3);
        else if (FilmFrame==510) Select(4);
        else Domain->AdvanceWater(1./30.);
    }
    else if (bCapture)
    {
        if (++Frames==45)
        {
            UE_LOG(LogTemp,Display,TEXT("WaterLab: Lab %s %dx%d gpu=%d resident=%d seconds=%.6f litres=%.6f error=%.8f broken=%d"),
                *Name,Domain->Resolution,Domain->GetGrid().height,Info.bGPUActive,Info.bResident,Info.Seconds,
                Info.Litres,Info.ErrorLitres,Info.bBroken);
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("Lab.png"),false,false);
        }
        if (Frames>55 && !FScreenshotRequest::IsScreenshotRequested()) FPlatformMisc::RequestExit(false);
    }
}
