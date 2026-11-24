#include "RiverfrontUnit.h"

#include "Components/SceneComponent.h"
#include "RiverfrontEnvironment.h"

void ARiverfrontUnit::BuildHumvee()
{
    using Shape = ERiverShape;
    const FRotator Upright = FRotator::ZeroRotator;
    const FRotator Axle(0, 0, 90);

    Part(Shape::Box, "Dark", {-0.04, 0, 0.69}, {4.34, 1.70, 0.23});
    Part(Shape::Box, "Olive", {-0.04, 0, 1.08}, {4.38, 1.90, 0.52});
    Part(Shape::Box, "OliveLight", {1.43, 0, 1.38}, {1.66, 1.75, 0.19}, FRotator(-7, 0, 0));
    Part(Shape::Box, "Olive", {1.41, 0, 1.48}, {1.12, 0.94, 0.055}, FRotator(-7, 0, 0));
    Part(Shape::Box, "Dark", {2.23, 0, 1.13}, {0.05, 1.12, 0.29});
    Part(Shape::Box, "Dark", {2.29, 0, 0.75}, {0.22, 1.95, 0.16});
    Part(Shape::Box, "Dark", {-2.26, 0, 0.74}, {0.19, 1.93, 0.15});
    for (int32 Slat = -3; Slat <= 3; ++Slat)
    {
        Part(Shape::Box, "Olive", {2.26, Slat * 0.151, 1.13}, {0.043, 0.046, 0.27});
    }

    Part(Shape::Box, "Olive", {0.60, 0, 1.80}, {0.76, 1.88, 0.09}, FRotator(-57, 0, 0));
    Part(Shape::Box, "OliveLight", {-0.44, 0, 2.13}, {1.68, 1.92, 0.13});
    Part(Shape::Box, "Olive", {-1.72, 0, 1.82}, {1.07, 1.86, 0.12}, FRotator(30, 0, 0));
    Part(Shape::Box, "Olive", {-2.12, 0, 1.39}, {0.19, 1.85, 0.32});

    for (const double SideSign : {-1.0, 1.0})
    {
        Part(Shape::Box, "Glass", {0.633, SideSign * 0.455, 1.825}, {0.63, 0.85, 0.024}, FRotator(-57, 0, 0));
        Part(Shape::Box, "Dark", {-0.40, SideSign * 0.936, 1.70}, {1.70, 0.051, 0.76});
        for (const double DoorX : {-0.81, 0.02})
        {
            Part(Shape::Box, "Olive", {DoorX, SideSign * 0.972, 1.46}, {0.80, 0.058, 0.42});
            Part(Shape::Box, "Glass", {DoorX, SideSign * 0.962, 1.87}, {0.71, 0.036, 0.34});
            Part(Shape::Box, "Dark", {DoorX - 0.27, SideSign * 1.01, 1.57}, {0.14, 0.037, 0.045});
        }
        Part(Shape::Box, "Olive", {-1.70, SideSign * 0.91, 1.56}, {0.86, 0.11, 0.21});
        Part(Shape::Box, "Dark", {-0.42, SideSign * 1.04, 0.86}, {1.68, 0.25, 0.085});
        Part(Shape::Box, "Dark", {0.53, SideSign * 1.05, 1.73}, {0.045, 0.29, 0.045});
        Part(Shape::Box, "Dark", {0.54, SideSign * 1.185, 1.77}, {0.07, 0.19, 0.15});
        Part(Shape::Box, "Glass", {0.50, SideSign * 1.185, 1.77}, {0.018, 0.15, 0.12});
        Part(Shape::Cylinder, "Dark", {2.22, SideSign * 0.76, 1.18}, {0.28, 0.28, 0.07}, FRotator(90, 0, 0));
        Part(Shape::Cylinder, "Light", {2.265, SideSign * 0.76, 1.18}, {0.20, 0.20, 0.026}, FRotator(90, 0, 0));
        Part(Shape::Box, "Rust", {-2.23, SideSign * 0.75, 1.15}, {0.04, 0.20, 0.12});

        for (const double WheelX : {-1.57, 1.44})
        {
            Part(Shape::Box, "Olive", {WheelX, SideSign * 1.01, 1.14}, {1.19, 0.47, 0.13});
            USceneComponent* Wheel = Pivot(GetRootComponent(), {WheelX, SideSign * 1.05, 0.51});
            HumveeWheels.Add(Wheel);
            Part(Shape::Cylinder, "Dark", {0, 0, 0}, {0.99, 0.99, 0.34}, Axle, Wheel);
            Part(Shape::Cylinder, "Dark", {0, SideSign * 0.14, 0}, {0.90, 0.90, 0.13}, Axle, Wheel);
            Part(Shape::Cylinder, "Steel", {0, SideSign * 0.207, 0}, {0.52, 0.52, 0.029}, Axle, Wheel);
            Part(Shape::Cylinder, "Dark", {0, SideSign * 0.229, 0}, {0.22, 0.22, 0.046}, Axle, Wheel);
            for (int32 Index = 0; Index < 12; ++Index)
            {
                const double Angle = Index * UE_DOUBLE_PI / 6.0;
                Part(Shape::Box, "Dark", {0.49 * FMath::Cos(Angle), 0, 0.49 * FMath::Sin(Angle)},
                    {0.044, 0.34, 0.105}, FRotator(FMath::RadiansToDegrees(Angle), 0, 0), Wheel);
            }
            for (int32 Index = 0; Index < 6; ++Index)
            {
                const double Angle = Index * UE_DOUBLE_PI / 3.0;
                Part(Shape::Cylinder, "OliveLight", {0.17 * FMath::Cos(Angle), SideSign * 0.228, 0.17 * FMath::Sin(Angle)},
                    {0.045, 0.045, 0.035}, Axle, Wheel);
            }
        }
    }
    Part(Shape::Cylinder, "Dark", {-1.97, -0.79, 2.07}, {0.023, 0.023, 1.07}, FRotator(-8, 0, 0));

    Turret = Pivot(GetRootComponent(), {-0.39, 0, 2.57});
    BarrelSlide = Pivot(Turret, FVector::ZeroVector);
    Part(Shape::Cylinder, "Dark", {0, 0, -0.33}, {0.94, 0.94, 0.13}, Upright, Turret);
    Part(Shape::Cylinder, "Steel", {0.19, 0, -0.18}, {0.11, 0.11, 0.32}, Upright, Turret);
    for (const double SideSign : {-1.0, 1.0})
    {
        Part(Shape::Box, "Olive", {0.18, SideSign * 0.35, -0.018},
            {0.52, 0.065, 0.38}, FRotator(0, SideSign * -19.0, 0), Turret);
    }
    Part(Shape::Box, "Dark", {0.03, 0, 0}, {0.46, 0.19, 0.17}, Upright, BarrelSlide);
    Part(Shape::Box, "Steel", {0.075, 0, 0.093}, {0.32, 0.16, 0.036}, Upright, BarrelSlide);
    Part(Shape::Box, "OliveLight", {-0.01, -0.21, -0.09}, {0.29, 0.25, 0.22}, Upright, Turret);
    Part(Shape::Cylinder, "Steel", {0.43, 0, 0}, {0.081, 0.081, 0.40}, FRotator(90, 0, 0), BarrelSlide);
    Part(Shape::Cylinder, "Dark", {0.587, 0, 0}, {0.105, 0.105, 0.07}, FRotator(90, 0, 0), BarrelSlide);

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
