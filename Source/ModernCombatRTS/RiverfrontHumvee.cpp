#include "RiverfrontUnit.h"

#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "RiverfrontEnvironment.h"

void ARiverfrontUnit::BuildHumvee()
{
    auto AddArt = [this](const TCHAR* Name, USceneComponent* Parent, const FTransform& Transform)
    {
        const FString Path = FString::Printf(TEXT("/Game/Riverfront/Humvee/%s.%s"), Name, Name);
        UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path);
        checkf(Mesh, TEXT("Missing Riverfront Humvee mesh %s"), *Path);
        MeshPart(Mesh, nullptr, Transform, Parent);
    };
    AddArt(TEXT("SM_HumveeHull"), GetRootComponent(), FTransform::Identity);

    AddArt(TEXT("SM_HumveeGlass"), GetRootComponent(), FTransform::Identity);

    for (const double SideSign : {-1.0, 1.0})
    {
        const FTransform Facing(FRotator(0, SideSign < 0 ? 180.0 : 0.0, 0));
        for (const double WheelX : {-1.58, 1.47})
        {
            USceneComponent* Wheel = Pivot(GetRootComponent(), {WheelX, SideSign * 0.981, 0.506});
            HumveeWheels.Add(Wheel);
            AddArt(TEXT("SM_HumveeWheel"), Wheel, Facing);
        }
    }

    Turret = Pivot(GetRootComponent(), {-0.39, 0, 2.485});
    USceneComponent* LauncherMount = Pivot(Turret, {0.19, 0, 0.163});
    BarrelSlide = Pivot(LauncherMount, FVector::ZeroVector);
    AddArt(TEXT("SM_HumveeCupola"), Turret, FTransform::Identity);
    AddArt(TEXT("SM_HumveeCupolaGlass"), Turret, FTransform::Identity);
    AddArt(TEXT("SM_HumveeMK19"), BarrelSlide, FTransform::Identity);

    UMaterialInterface* Uniform = Environment->GetSurface("InfantryPaint");
    USceneComponent* Gunner = Pivot(Turret, {-0.37, 0, -0.42});
    MeshPart(Environment->GetInfantryMesh("Torso"), Uniform, FTransform::Identity, Gunner);
    USceneComponent* Head = Pivot(Gunner, {0.018, 0, 0.57});
    MeshPart(Environment->GetInfantryMesh("Head"), Uniform, FTransform::Identity, Head);
    for (const double SideSign : {-1.0, 1.0})
    {
        USceneComponent* Sleeve = Pivot(Gunner, {0.025, SideSign * 0.215, 0.40});
        Sleeve->SetRelativeRotation(FRotator(47, 0, SideSign * 10));
        MeshPart(Environment->GetInfantryMesh("Sleeve"), Uniform, FTransform::Identity, Sleeve);
        USceneComponent* Forearm = Pivot(Gunner, {0.20, SideSign * 0.19, 0.24});
        Forearm->SetRelativeRotation(FRotator(112, 0, 0));
        MeshPart(Environment->GetInfantryMesh("Forearm"), Uniform, FTransform::Identity, Forearm);
    }
}
