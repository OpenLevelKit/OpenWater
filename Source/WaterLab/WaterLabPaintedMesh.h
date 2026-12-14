#pragma once

#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"
#include "OpenWaterRayMesh.h"
#include "Components/StaticMeshComponent.h"

namespace WaterLab
{
// Geometry in cm. Tint is linear vertex color. Roughness and metal use UV0.
struct FFinish
{
    FColor Color;
    float Roughness,Metal=0;
};
inline const FFinish Enamel{{226,72,22},.29f};
inline const FFinish Cream{{204,211,199},.36f};
inline const FFinish Rubber{{28,34,38},.69f};
inline const FFinish Steel{{161,176,181},.25f,.86f};
inline const FFinish Glass{{32,64,81},.095f,.3f};
inline const FFinish Keel{{18,49,65},.29f};

struct FPaintedMesh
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
            UE_LOG(LogTemp,Error,TEXT("Could not build a ray mesh for a painted object"));
        }
        Mesh->RegisterComponent();
        return Mesh;
    }
};
}
