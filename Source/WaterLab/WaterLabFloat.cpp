#include "WaterLabMode.h"
#include "OpenWaterDomain.h"
#include "OpenWaterBuoyancyComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

// The box supplies mass and inertia. Hydrodynamic support comes only
// from the spheres, with no blocking contact against the water mesh.
bool AWaterLabHUD::SpawnFloat(FVector LocalCm,FVector HalfSizeCm,const TArray<FOpenWaterSphere>& Supports)
{
    auto* Body=GetWorld()->SpawnActor<AActor>();
    auto* Box=NewObject<UBoxComponent>(Body);
    Body->SetRootComponent(Box);
    Box->SetBoxExtent(HalfSizeCm);
    Box->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
    Box->SetCollisionResponseToAllChannels(ECR_Ignore);
    Box->SetCanEverAffectNavigation(false);
    Box->RegisterComponent();
    Body->SetActorLocation(Domain->GetActorTransform().TransformPosition(LocalCm));
    double Litres=0;
    for (const auto& S:Supports) Litres+=1000*(4*UE_DOUBLE_PI/3)*FMath::Cube(double(S.RadiusMetres));
    Box->SetSimulatePhysics(true);
    Box->SetMassOverrideInKg(NAME_None,float(.5*Litres));
    Box->SetLinearDamping(0);
    Box->SetAngularDamping(.8f);
    if (!Box->IsSimulatingPhysics() || !Domain->Buoyancy->SetBuoyantBody(Body,Supports))
    {
        UE_LOG(LogTemp,Error,TEXT("WaterLab: Could not float rigid body"));
        Body->Destroy();
        return false;
    }
    FloatingBody=Body;
    UE_LOG(LogTemp,Display,TEXT("WaterLab: Flotation mass=%.6f litres=%.6f points=%d gravity=%.6f resident=%d"),
        Box->GetMass(),Litres,Supports.Num(),-.01*GetWorld()->GetGravityZ(),int32(Domain->GetWaterStats().bResident));
    return true;
}

void AWaterLabHUD::StartFloatTest(bool GPU)
{
    bFloatTest=true;
    Domain->bRunning=false;
    Domain->SetActorLocationAndRotation(FVector(370,-210,470),FRotator(0,37,0));
    TArray<float> Bed;
    Bed.Init(-1,64*48);
    // A dry strip at the positive X edge.
    for (int32 I=0;I<Bed.Num();++I) if (I%64>=52) Bed[I]=.3f;
    FOpenWaterSphere Sphere;
    if (!Domain->LoadTerrain(64,.08f,0,Bed) || (GPU && !Domain->SetResidentSurface(true)) ||
        !SpawnFloat(FVector(0,0,50),FVector(20),{Sphere}))
    {
        UE_LOG(LogTemp,Error,TEXT("WaterLab: Failed float test setup"));
        FPlatformMisc::RequestExit(false);
        return;
    }
    // Keep one public request active while the body issues its own reads.
    if (GPU) FloatTicket=Domain->RequestWaterProbes({FVector2D(.5,.5)});
}

void AWaterLabHUD::RecordFloat()
{
    if (bFloatFilm && Frames>180)
    {
        if (!FScreenshotRequest::IsScreenshotRequested()) FPlatformMisc::RequestExit(false);
        return;
    }
    if (!IsValid(FloatingBody))
    {
        UE_LOG(LogTemp,Error,TEXT("WaterLab: Missing float body"));
        FPlatformMisc::RequestExit(false);
        return;
    }
    const auto S=Domain->Buoyancy->GetBuoyancyState(FloatingBody);
    const auto P=Domain->GetActorTransform().InverseTransformPosition(FloatingBody->GetActorLocation())*.01;
    const double Tilt=FMath::RadiansToDegrees(FMath::Acos(FloatingBody->GetActorUpVector().Z));
    UE_LOG(LogTemp,Display,TEXT("WaterLab: Float frame=%d x=%.6f y=%.6f z=%.6f tilt=%.6f seconds=%.6f age=%d sampled=%d wet=%d litres=%.6f fz=%.6f"),
        Frames,P.X,P.Y,P.Z,Tilt,S.WaterSeconds,S.FramesOld,S.Sampled,S.Wet,S.ImmersedLitres,S.ForceNewtons.Z);
    if (!bFloatTest)
    {
        if (bFloatFilm)
            FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("BuoyFilm")/
                FString::Printf(TEXT("Frame%04d.png"),Frames),false,false);
        else if (Frames>=180) FPlatformMisc::RequestExit(false);
        return;
    }
    if (FloatTicket>0 && Frames>=30)
    {
        TArray<FVector4> Values;
        double Time=0;
        if (Domain->PollWaterProbes(FloatTicket,Values,Time)==EOpenWaterProbeState::Ready && Values.Num()==1)
        {
            UE_LOG(LogTemp,Display,TEXT("WaterLab: Concurrent probe depth=%.6f"),Values[0].X);
            FloatTicket=0;
        }
    }
    if (Frames==240 || Frames==255)
    {
        // Move onto dry cells, then outside the domain. No force may follow.
        const FVector Target(Frames==240 ? 200 : 400,0,0);
        FloatingBody->SetActorLocation(Domain->GetActorTransform().TransformPosition(Target),
            false,nullptr,ETeleportType::TeleportPhysics);
        CastChecked<UPrimitiveComponent>(FloatingBody->GetRootComponent())->SetPhysicsLinearVelocity(FVector::ZeroVector);
    }
    if (Frames>=270) FPlatformMisc::RequestExit(false);
}
