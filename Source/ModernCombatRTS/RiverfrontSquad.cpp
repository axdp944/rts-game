#include "RiverfrontSquad.h"

#include "Components/SceneComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "EngineUtils.h"
#include "RiverfrontEnvironment.h"
#include "RiverfrontUnit.h"
#include "RiverfrontNavigation.h"

namespace
{
constexpr double Cm = 100.0;
const FVector StowedPack(-22.0, 0.0, 33.0);
// M136 AT4 diagonally slung flat across rear of US rucksack (muzzle up-right, venturi down-left)
const FVector StowedAT4Loc(-34.5, 0.0, 38.0);
const FRotator StowedAT4Rot(52.0, 90.0, 0.0);

struct FWeaponArt
{
    const TCHAR* Mesh;
    const TCHAR* Name;
    FVector Muzzle;
    FVector SupportGrip;
};

const FWeaponArt WeaponArt[] = {
    {TEXT("M4A1"), TEXT("M4A1"), {39.4, 0, 0.2}, {10.5, -3.0, -3.0}},
    {TEXT("M249_Art"), TEXT("M249 SAW"), {53.2, 0, 0.9}, {17.0, -2.0, -8.5}},
    {TEXT("M16A1_M203_Art"), TEXT("M16A1 + M203"), {49.0, 0, 1.1}, {17.5, -2.0, -13.6}},
    {TEXT("OPFOR_AK47"), TEXT("AK-47"), {45.4, 0, 0}, {15.0, -2.0, -4.0}},
    {TEXT("OPFOR_PKM"), TEXT("PKM"), {66.3, 0, 0}, {14.5, -2.0, -6.2}},
    {TEXT("OPFOR_SVD"), TEXT("SVD Dragunov"), {72.8, 0, 0}, {16.0, -2.0, -4.5}},
    {TEXT("OPFOR_RPG"), TEXT("RPG"), {67.4, 0, 0}, {4.6, -1.3, -6.2}},
    {TEXT("US_M40"), TEXT("M40A5 Sniper Rifle"), {70.0, 0, 1.2}, {17.0, -2.0, -4.5}},
    {TEXT("US_LeupoldScope"), TEXT("Leupold Mk 4 Spotting Scope"), {22.0, 0, 0}, {9.0, -4.0, -2.0}},
    {TEXT("OPFOR_Binoculars"), TEXT("Military Binoculars"), {10.0, 0, 0}, {4.0, -4.5, -1.5}},
};
static_assert(UE_ARRAY_COUNT(WeaponArt) == static_cast<int32>(ERiverfrontSquadWeapon::Binoculars) + 1);
}

TConstArrayView<FRiverfrontSoldierSpec> ARiverfrontUnit::GetSoldierRoster() const
{
    if (IsMortar())
    {
        return MakeArrayView(RiverfrontMortarRoster);
    }
    if (IsSniperTeam())
    {
        return Side == ERiverfrontSide::Opfor
            ? MakeArrayView(RiverfrontOpforSniperRoster)
            : MakeArrayView(RiverfrontUSSniperRoster);
    }
    if (IsTaskForceCommander())
    {
        return MakeArrayView(RiverfrontTaskForceCommandRoster);
    }
    return IsOpforInfantry() ? MakeArrayView(RiverfrontOpforRoster) : MakeArrayView(RiverfrontSquadRoster);
}

const FRiverfrontSoldierSpec& ARiverfrontUnit::GetSoldierSpec(int32 Index) const
{
    return GetSoldierRoster()[Index];
}

int32 ARiverfrontUnit::GetTeamLeader(ERiverfrontTeam Team) const
{
    if (IsSniperTeam())
    {
        return 0;
    }
    if (IsTaskForceCommander())
    {
        return Team == ERiverfrontTeam::Alpha ? 0 : 4;
    }
    if (IsOpforInfantry())
    {
        return Team == ERiverfrontTeam::Alpha ? 0 : 2;
    }
    return Team == ERiverfrontTeam::Alpha ? RiverfrontAlphaLeader : RiverfrontBravoLeader;
}

void ARiverfrontUnit::BuildSoldier(const FRiverfrontSoldierSpec& Spec, int32 Index)
{
    FRiverfrontSoldierVisual& Soldier = Soldiers.AddDefaulted_GetRef();
    Soldier.Placement = {Spec.X, Spec.Y};
    Soldier.WanderRandom.Initialize(static_cast<int32>(HashCombineFast(GetTypeHash(Callsign), GetTypeHash(Index))));
    Soldier.Phase = Index * 2.39996 + (GetTypeHash(Callsign) % 101) * 0.061;
    Soldier.CoverStance = Index % 4;
    static const ERiverfrontWallIdle WallIdlePattern[] = {
        ERiverfrontWallIdle::RadioCall,
        ERiverfrontWallIdle::BinoScan,
        ERiverfrontWallIdle::EatMRE,
        ERiverfrontWallIdle::CanteenDrink,
        ERiverfrontWallIdle::BackToWallSmoke,
        ERiverfrontWallIdle::CleanRifle,
        ERiverfrontWallIdle::LoadMagazine,
    };
    Soldier.WallIdleActivity = WallIdlePattern[Index % UE_ARRAY_COUNT(WallIdlePattern)];
    Soldier.Root = Pivot(GetRootComponent(), {Spec.X, Spec.Y, 0});
    Soldier.Hips = Pivot(Soldier.Root, {0, 0, 0.92});
    Soldier.Torso = Pivot(Soldier.Hips, FVector::ZeroVector);
    Soldier.Head = Pivot(Soldier.Torso, IsOpforInfantry() ? FVector(-.066, 0, .507) : FVector(.018, 0, .57));
    Soldier.Pack = Pivot(Soldier.Torso, StowedPack / Cm);
    Soldier.Weapon = Pivot(Soldier.Torso, {0.275, 0.135, 0.33});

    for (int32 Limb = 0; Limb < 2; ++Limb)
    {
        const double Lateral = Limb == 0 ? -1.0 : 1.0;
        Soldier.Arms[Limb] = Pivot(Soldier.Torso, {0.03, Lateral * 0.215, 0.40});
        Soldier.Forearms[Limb] = Pivot(Soldier.Torso, FVector::ZeroVector);
        Soldier.Thighs[Limb] = Pivot(Soldier.Hips, {0, Lateral * 0.108, 0});
        Soldier.Shins[Limb] = Pivot(Soldier.Thighs[Limb], {0, 0, -0.43});
    }

    if (Side == ERiverfrontSide::Allied)
    {
        BuildUSInfantryVisual(Soldier, Index);
    }
    else if (IsOpforInfantry())
    {
        const int32 BodyVariant = IsSniperTeam() ? (Index == 0 ? 4 : 1) : Index;
        BuildSkinnedInfantryVisual(Soldier, Environment->GetOpforInfantryBody(BodyVariant), true);
    }
    else
    {
        UMaterialInterface* Uniform = Environment->GetSurface("InfantryOpfor");
        auto Clothing = [this, Uniform](FName Name, USceneComponent* Joint)
        {
            MeshPart(Environment->GetInfantryMesh(Name), Uniform, FTransform::Identity, Joint);
        };
        Clothing("Torso", Soldier.Torso);
        Clothing("Pack", Soldier.Pack);
        Clothing("Head", Soldier.Head);
        Clothing("Pelvis", Soldier.Hips);
        for (int32 Limb = 0; Limb < 2; ++Limb)
        {
            Clothing("Sleeve", Soldier.Arms[Limb]);
            Clothing("Forearm", Soldier.Forearms[Limb]);
            Clothing("Thigh", Soldier.Thighs[Limb]);
            Clothing("Shin", Soldier.Shins[Limb]);
        }
        const FName TeamPatch = Spec.Team == ERiverfrontTeam::Alpha ? FName("Sand") : FName("Steel");
        Part(ERiverShape::Box, TeamPatch, {0, -0.068, -0.075}, {0.066, 0.012, 0.059}, FRotator::ZeroRotator, Soldier.Arms[0]);
    }

    if (IsMortar())
    {
        const int32 CrewRole = Index % 3;
        if (CrewRole == 0)
        {
            // Gunner carries the 60mm cannon tube across his right shoulder when packed/traveling
            if (UStaticMesh* TubeMesh = Environment->GetInfantryMesh("MortarCarryTube"))
            {
                Soldier.MortarCarryPrimaryProp = Pivot(Soldier.Torso, FVector(0.06, 0.21, 0.50));
                Soldier.MortarCarryPrimaryProp->SetRelativeRotation(FRotator(18.0, 2.0, 0.0));
                MeshPart(TubeMesh, nullptr, FTransform::Identity, Soldier.MortarCarryPrimaryProp);
                Soldier.MortarCarryPrimaryProp->SetVisibility(false, true);
            }
        }
        else if (CrewRole == 1)
        {
            // Assistant gunner carries the folded M224 bipod assembly across chest/shoulder
            if (UStaticMesh* BipodMesh = Environment->GetInfantryMesh("MortarCarryBipod"))
            {
                Soldier.MortarCarryPrimaryProp = Pivot(Soldier.Torso, FVector(0.20, 0.12, 0.34));
                Soldier.MortarCarryPrimaryProp->SetRelativeRotation(FRotator(14.0, -34.0, 16.0));
                MeshPart(BipodMesh, nullptr, FTransform::Identity, Soldier.MortarCarryPrimaryProp);
                Soldier.MortarCarryPrimaryProp->SetVisibility(false, true);
            }
        }
        else
        {
            // Ammo bearer carries the steel baseplate strapped on back + 60mm HE ammo box at right hip
            if (UStaticMesh* BaseMesh = Environment->GetInfantryMesh("MortarCarryBaseplate"))
            {
                Soldier.MortarCarryPrimaryProp = Pivot(Soldier.Torso, FVector(-0.24, 0.0, 0.30));
                Soldier.MortarCarryPrimaryProp->SetRelativeRotation(FRotator(84.0, 0.0, 0.0));
                MeshPart(BaseMesh, nullptr, FTransform::Identity, Soldier.MortarCarryPrimaryProp);
                Soldier.MortarCarryPrimaryProp->SetVisibility(false, true);
            }
            if (UStaticMesh* BoxMesh = Environment->GetInfantryMesh("MortarCarryAmmoBox"))
            {
                Soldier.MortarCarrySecondaryProp = Pivot(Soldier.Torso, FVector(0.05, 0.30, 0.00));
                Soldier.MortarCarrySecondaryProp->SetRelativeRotation(FRotator(0.0, 0.0, 0.0));
                MeshPart(BoxMesh, nullptr, FTransform::Identity, Soldier.MortarCarrySecondaryProp);
                Soldier.MortarCarrySecondaryProp->SetVisibility(false, true);
            }
        }
        return;
    }
    const FWeaponArt& Art = WeaponArt[static_cast<int32>(Spec.Weapon)];
    Soldier.MuzzleOffset = Art.Muzzle;
    Soldier.SupportGrip = Art.SupportGrip;
    if (Spec.Weapon == ERiverfrontSquadWeapon::M249SAW)
    {
        Soldier.PrimaryGrip = FVector(-14.0, 0, -12.5);
    }
    else if (Spec.Weapon == ERiverfrontSquadWeapon::M16A1WithM203)
    {
        Soldier.PrimaryGrip = FVector(-13.0, 0, -10.0);
    }
    else if (Spec.Weapon == ERiverfrontSquadWeapon::M40)
    {
        Soldier.PrimaryGrip = FVector(-12.0, 0, -8.5);
    }
    else if (Spec.Weapon == ERiverfrontSquadWeapon::LeupoldScope)
    {
        Soldier.PrimaryGrip = FVector(1.0, 4.0, -2.0);
    }
    else if (Spec.Weapon == ERiverfrontSquadWeapon::Binoculars)
    {
        Soldier.PrimaryGrip = FVector(0.0, 4.5, -1.5);
    }
    if (Spec.Weapon == ERiverfrontSquadWeapon::M4A1)
    {
        const int32 Variant = Side == ERiverfrontSide::Allied ? Index % UE_ARRAY_COUNT(RiverfrontCarbines) : RiverfrontIronCarbine;
        const FRiverfrontCarbineArt& Carbine = RiverfrontCarbines[Variant];
        Soldier.SupportGrip = Carbine.bForegrip ? FVector(12.3, -2.0, -6.6) : Soldier.SupportGrip;
        Soldier.bVerticalGrip = Carbine.bForegrip;
        if (Side == ERiverfrontSide::Allied && Index == 6)
        {
            Soldier.RifleSling = Pivot(Soldier.Torso, FVector::ZeroVector);
            Part(ERiverShape::Box, "Dark", FVector::ZeroVector, {1.0, 0.033, 0.009},
                FRotator::ZeroRotator, Soldier.RifleSling);
            Soldier.RifleSling->SetVisibility(false, true);
        }
        MeshPart(Environment->GetInfantryMesh(Carbine.Mesh), nullptr, FTransform::Identity, Soldier.Weapon);
    }
    else if (Spec.Weapon == ERiverfrontSquadWeapon::RPG)
    {
        // Mount empty launcher tube + separate detachable warhead in muzzle + reload warhead
        MeshPart(Environment->GetInfantryMesh("OPFOR_RPGTube"), nullptr, FTransform::Identity, Soldier.Weapon);
        Soldier.LoadedRocket = Pivot(Soldier.Weapon, {0.351, 0.0, 0.0});
        MeshPart(Environment->GetInfantryMesh("OPFOR_RPGRocket"), nullptr, FTransform::Identity, Soldier.LoadedRocket);
        Soldier.ReloadRocket = Pivot(Soldier.Torso, {0.0, 0.0, 0.30});
        MeshPart(Environment->GetInfantryMesh("OPFOR_RPGRocket"), nullptr, FTransform::Identity, Soldier.ReloadRocket);
        Soldier.ReloadRocket->SetVisibility(false, true);
    }
    else if (Spec.Role == ERiverfrontSquadRole::Spotter)
    {
        // Multi-mode spotter loadout: optics in hand, self-defense M4A1/AK-47 slung on back (or raised <= 55 m),
        // and hidden sniper rifle ready to transfer if the marksman falls.
        const FName CarbineMesh = Side == ERiverfrontSide::Opfor ? FName("OPFOR_AK47") : FName("USM4_ACOG");
        const FName SniperMesh = Side == ERiverfrontSide::Opfor ? FName("OPFOR_SVD") : FName("US_M40");
        Soldier.SpotterOpticsProp = Pivot(Soldier.Weapon, FVector::ZeroVector);
        MeshPart(Environment->GetInfantryMesh(Art.Mesh), nullptr, FTransform::Identity, Soldier.SpotterOpticsProp);
        if (Side == ERiverfrontSide::Allied)
        {
            // Single clean tall matte-black tripod attached as a sibling under Weapon (never affected by SpotterOpticsProp child propagation, no short prone mini-tripod)
            const FVector TripodMount(0.012, 0.0, -0.042);
            Soldier.ScopeTripodProneProp = nullptr;
            Soldier.ScopeTripodKneelProp = Pivot(Soldier.Weapon, TripodMount);
            MeshPart(Environment->GetInfantryMesh("US_ScopeTripodKneel"), nullptr, FTransform::Identity, Soldier.ScopeTripodKneelProp);
            Soldier.ScopeTripodKneelProp->SetVisibility(false, true);
            Soldier.ScopeTripodKneelProp->SetHiddenInGame(true, true);
        }
        Soldier.SpotterCarbineProp = Pivot(Soldier.Weapon, FVector::ZeroVector);
        MeshPart(Environment->GetInfantryMesh(CarbineMesh), nullptr, FTransform::Identity, Soldier.SpotterCarbineProp);
        Soldier.SpotterCarbineProp->SetVisibility(false, true);
        Soldier.SpotterCarbineProp->SetHiddenInGame(true, true);
        Soldier.SpotterSniperRifleProp = Pivot(Soldier.Weapon, FVector::ZeroVector);
        MeshPart(Environment->GetInfantryMesh(SniperMesh), nullptr, FTransform::Identity, Soldier.SpotterSniperRifleProp);
        if (UStaticMeshComponent* Scrim = MeshPart(Environment->GetInfantryMesh("Sniper_RifleScrim"), nullptr, FTransform::Identity, Soldier.SpotterSniperRifleProp))
        {
            Soldier.GhillieMeshes.Add(Scrim);
        }
        const FVector BipodStud = (Side == ERiverfrontSide::Opfor) ? FVector(0.295, 0.0, -0.040) : FVector(0.265, 0.0, -0.048);
        Soldier.BipodFoldedProp = Pivot(Soldier.SpotterSniperRifleProp, BipodStud);
        MeshPart(Environment->GetInfantryMesh("Sniper_BipodFolded"), nullptr, FTransform::Identity, Soldier.BipodFoldedProp);
        Soldier.BipodDeployedProp = Pivot(Soldier.SpotterSniperRifleProp, BipodStud);
        MeshPart(Environment->GetInfantryMesh("Sniper_BipodDeployed"), nullptr, FTransform::Identity, Soldier.BipodDeployedProp);
        Soldier.BipodFoldedProp->SetVisibility(false, true);
        Soldier.BipodFoldedProp->SetHiddenInGame(true, true);
        Soldier.BipodDeployedProp->SetVisibility(false, true);
        Soldier.BipodDeployedProp->SetHiddenInGame(true, true);
        Soldier.SpotterSniperRifleProp->SetVisibility(false, true);
        Soldier.SpotterSniperRifleProp->SetHiddenInGame(true, true);

        const FVector SlungLoc = (Side == ERiverfrontSide::Allied) ? (StowedAT4Loc / Cm) : FVector(-0.24, 0.02, 0.34);
        Soldier.SlungCarbineProp = Pivot(Soldier.Torso, SlungLoc);
        Soldier.SlungCarbineProp->SetRelativeRotation(FRotator(54.0, 90.0, 0.0));
        MeshPart(Environment->GetInfantryMesh(CarbineMesh), nullptr, FTransform::Identity, Soldier.SlungCarbineProp);
    }
    else
    {
        MeshPart(Environment->GetInfantryMesh(Art.Mesh), nullptr, FTransform::Identity, Soldier.Weapon);
        if (IsSniperTeam() && (Spec.Weapon == ERiverfrontSquadWeapon::M40 || Spec.Weapon == ERiverfrontSquadWeapon::SVD))
        {
            if (UStaticMeshComponent* Scrim = MeshPart(Environment->GetInfantryMesh("Sniper_RifleScrim"), nullptr, FTransform::Identity, Soldier.Weapon))
            {
                Soldier.GhillieMeshes.Add(Scrim);
            }
            const FVector BipodStud = (Spec.Weapon == ERiverfrontSquadWeapon::SVD) ? FVector(0.295, 0.0, -0.040) : FVector(0.265, 0.0, -0.048);
            Soldier.BipodFoldedProp = Pivot(Soldier.Weapon, BipodStud);
            MeshPart(Environment->GetInfantryMesh("Sniper_BipodFolded"), nullptr, FTransform::Identity, Soldier.BipodFoldedProp);
            Soldier.BipodDeployedProp = Pivot(Soldier.Weapon, BipodStud);
            MeshPart(Environment->GetInfantryMesh("Sniper_BipodDeployed"), nullptr, FTransform::Identity, Soldier.BipodDeployedProp);
            Soldier.BipodDeployedProp->SetVisibility(false, true);
        }
    }
    if (IsSniperTeam())
    {
        // Sculpted biome-matched ghillie viper-hood & shoulder mantle on both sniper and spotter
        const FTransform HoodXf(IsOpforInfantry() ? FVector(0.0, 0.0, 1.5) : FVector::ZeroVector);
        if (UStaticMeshComponent* Hood = MeshPart(Environment->GetInfantryMesh("Sniper_GhillieHood"), nullptr, HoodXf, Soldier.Head))
        {
            Soldier.GhillieMeshes.Add(Hood);
        }
        if (UStaticMeshComponent* Cape = MeshPart(Environment->GetInfantryMesh("Sniper_GhillieCape"), nullptr, FTransform::Identity, Soldier.Torso))
        {
            Soldier.GhillieMeshes.Add(Cape);
        }
    }
    if (Spec.Weapon == ERiverfrontSquadWeapon::RPG)
    {
        Soldier.PrimaryGrip = FVector(19.4, 0, -6.5);
        MeshPart(Environment->GetInfantryMesh("OPFOR_RPGPack"), nullptr,
            FTransform(FVector(4.0, 0, 2.0)), Soldier.Pack);
    }
    if (!IsOpforInfantry() && (Spec.Role == ERiverfrontSquadRole::SquadLeader || Spec.Role == ERiverfrontSquadRole::TeamLeader))
    {
        if (Side == ERiverfrontSide::Allied)
        {
            Part(ERiverShape::Cylinder, "Dark", {-0.05, 0.075, 0.22}, {0.006, 0.006, 0.28}, FRotator(-8, 0, 0), Soldier.Pack);
        }
        else
        {
            Part(ERiverShape::Box, "Dark", {-0.07, 0.10, 0.26}, {0.038, 0.035, 0.32}, FRotator(-10, 0, 0), Soldier.Pack);
        }
    }

    // --- Applied Casualty Dressings (hidden until medic applies TCCC treatment) ---
    // 1. CAT Tourniquet wrapped around upper right thigh + windlass rod + crimson time-tab
    Soldier.TourniquetProp = Pivot(Soldier.Thighs[1], {0.0, 0.0, -0.15});
    Part(ERiverShape::Cylinder, "Dark", {0.0, 0.0, 0.0}, {0.185, 0.185, 0.058}, FRotator::ZeroRotator, Soldier.TourniquetProp);
    Part(ERiverShape::Box, "Dark", {0.088, 0.015, 0.0}, {0.024, 0.140, 0.024}, FRotator(0, 0, 14), Soldier.TourniquetProp);
    Part(ERiverShape::Box, "Rust", {0.095, -0.028, 0.014}, {0.022, 0.044, 0.022}, FRotator::ZeroRotator, Soldier.TourniquetProp);
    Soldier.TourniquetProp->SetVisibility(false, true);

    // 2. Vented sterile Chest Seal patch adhering flat onto upper chest/vest
    Soldier.ChestSealProp = Pivot(Soldier.Torso, {0.155, 0.01, 0.33});
    Part(ERiverShape::Box, "Marking", {0.0, 0.0, 0.0}, {0.018, 0.165, 0.150}, FRotator::ZeroRotator, Soldier.ChestSealProp);
    Part(ERiverShape::Box, "Glass", {0.006, 0.0, 0.0}, {0.014, 0.112, 0.102}, FRotator::ZeroRotator, Soldier.ChestSealProp);
    Part(ERiverShape::Cylinder, "Rust", {0.014, 0.0, 0.0}, {0.038, 0.038, 0.014}, FRotator(90, 0, 0), Soldier.ChestSealProp);
    Soldier.ChestSealProp->SetVisibility(false, true);

    // 3. Compression Field Bandage wrapped around upper left arm/shoulder
    Soldier.BandageProp = Pivot(Soldier.Arms[0], {0.0, 0.0, -0.13});
    Part(ERiverShape::Cylinder, "Marking", {0.0, 0.0, 0.0}, {0.138, 0.138, 0.120}, FRotator::ZeroRotator, Soldier.BandageProp);
    Part(ERiverShape::Cylinder, "Sand", {0.0, 0.0, 0.0}, {0.145, 0.145, 0.030}, FRotator::ZeroRotator, Soldier.BandageProp);
    Part(ERiverShape::Box, "Rust", {0.062, -0.018, 0.0}, {0.022, 0.052, 0.044}, FRotator::ZeroRotator, Soldier.BandageProp);
    Soldier.BandageProp->SetVisibility(false, true);

    // --- Anatomical Uniform Blood Stains (visible on injured/downed/KIA soldiers; dressings layer cleanly over top) ---
    Soldier.LegBloodStainProp = Pivot(Soldier.Thighs[1], {0.0, 0.0, -0.15});
    Part(ERiverShape::Cylinder, "BloodStain", {0.0, 0.0, -0.020}, {0.174, 0.174, 0.155}, FRotator::ZeroRotator, Soldier.LegBloodStainProp);
    Part(ERiverShape::Cylinder, "BloodStain", {0.012, 0.010, -0.105}, {0.154, 0.154, 0.115}, FRotator::ZeroRotator, Soldier.LegBloodStainProp);
    Part(ERiverShape::Sphere, "BloodPool", {0.072, 0.018, 0.005}, {0.055, 0.088, 0.102}, FRotator::ZeroRotator, Soldier.LegBloodStainProp);
    Soldier.LegBloodStainProp->SetVisibility(false, true);

    Soldier.ChestBloodStainProp = Pivot(Soldier.Torso, {0.145, 0.01, 0.315});
    Part(ERiverShape::Sphere, "BloodStain", {0.0, 0.0, 0.0}, {0.034, 0.225, 0.205}, FRotator::ZeroRotator, Soldier.ChestBloodStainProp);
    Part(ERiverShape::Sphere, "BloodStain", {-0.004, 0.024, -0.095}, {0.030, 0.150, 0.130}, FRotator::ZeroRotator, Soldier.ChestBloodStainProp);
    Part(ERiverShape::Sphere, "BloodPool", {0.008, -0.006, 0.014}, {0.024, 0.102, 0.094}, FRotator::ZeroRotator, Soldier.ChestBloodStainProp);
    Soldier.ChestBloodStainProp->SetVisibility(false, true);

    Soldier.ArmBloodStainProp = Pivot(Soldier.Arms[0], {0.0, 0.0, -0.13});
    Part(ERiverShape::Cylinder, "BloodStain", {0.0, 0.0, -0.020}, {0.132, 0.132, 0.175}, FRotator::ZeroRotator, Soldier.ArmBloodStainProp);
    Part(ERiverShape::Sphere, "BloodStain", {0.012, -0.022, -0.105}, {0.086, 0.086, 0.115}, FRotator::ZeroRotator, Soldier.ArmBloodStainProp);
    Part(ERiverShape::Sphere, "BloodPool", {0.024, -0.044, 0.012}, {0.058, 0.048, 0.082}, FRotator::ZeroRotator, Soldier.ArmBloodStainProp);
    Soldier.ArmBloodStainProp->SetVisibility(false, true);

    // --- Organic Multi-Lobe Ground Blood Pool (world-locked on grass, spreads clearly out from beneath seriously injured / KIA bodies) ---
    Soldier.BloodPoolProp = Pivot(GetRootComponent(), FVector::ZeroVector);
    Part(ERiverShape::Cylinder, "BloodPool", {0.0, 0.0, 0.0025}, {1.12, 0.86, 0.005}, FRotator(0, 14, 0), Soldier.BloodPoolProp);
    Part(ERiverShape::Cylinder, "BloodPool", {0.34, 0.25, 0.0020}, {0.76, 0.58, 0.004}, FRotator(0, -26, 0), Soldier.BloodPoolProp);
    Part(ERiverShape::Cylinder, "BloodPool", {-0.32, -0.22, 0.0020}, {0.68, 0.52, 0.004}, FRotator(0, 34, 0), Soldier.BloodPoolProp);
    Part(ERiverShape::Cylinder, "BloodPool", {0.12, -0.38, 0.0018}, {0.54, 0.38, 0.0035}, FRotator(0, -18, 0), Soldier.BloodPoolProp);
    Part(ERiverShape::Cylinder, "BloodPool", {-0.24, 0.34, 0.0018}, {0.44, 0.32, 0.0035}, FRotator(0, 22, 0), Soldier.BloodPoolProp);
    Part(ERiverShape::Cylinder, "BloodPool", {0.58, -0.14, 0.0016}, {0.18, 0.14, 0.003}, FRotator(0, 15, 0), Soldier.BloodPoolProp);
    Part(ERiverShape::Cylinder, "BloodPool", {-0.52, 0.10, 0.0016}, {0.14, 0.11, 0.003}, FRotator(0, -12, 0), Soldier.BloodPoolProp);
    Part(ERiverShape::Cylinder, "BloodPoolCore", {0.03, 0.02, 0.0038}, {0.66, 0.50, 0.0035}, FRotator(0, 8, 0), Soldier.BloodPoolProp);
    Soldier.BloodPoolProp->SetVisibility(false, true);

    // --- Medic Handheld TCCC Supplies (attached to right palm at Forearms[1] Z = -0.24 m) ---
    Soldier.MedicTourniquetProp = Pivot(Soldier.Forearms[1], {0.02, 0.0, -0.24});
    Part(ERiverShape::Box, "Dark", {0.0, 0.0, 0.0}, {0.055, 0.125, 0.035}, FRotator(10, 0, 0), Soldier.MedicTourniquetProp);
    Part(ERiverShape::Box, "Rust", {0.0, 0.055, 0.012}, {0.035, 0.030, 0.022}, FRotator::ZeroRotator, Soldier.MedicTourniquetProp);
    Soldier.MedicTourniquetProp->SetVisibility(false, true);

    Soldier.MedicChestSealProp = Pivot(Soldier.Forearms[1], {0.02, 0.0, -0.24});
    Part(ERiverShape::Box, "Marking", {0.0, 0.0, 0.0}, {0.016, 0.145, 0.135}, FRotator(15, 0, 0), Soldier.MedicChestSealProp);
    Part(ERiverShape::Box, "Glass", {0.008, 0.0, 0.0}, {0.012, 0.095, 0.090}, FRotator(15, 0, 0), Soldier.MedicChestSealProp);
    Soldier.MedicChestSealProp->SetVisibility(false, true);

    Soldier.MedicBandageProp = Pivot(Soldier.Forearms[1], {0.02, 0.0, -0.24});
    Part(ERiverShape::Cylinder, "Marking", {0.0, 0.0, 0.0}, {0.068, 0.068, 0.092}, FRotator(0, 0, 90), Soldier.MedicBandageProp);
    Part(ERiverShape::Box, "Sand", {0.035, 0.0, -0.025}, {0.075, 0.065, 0.012}, FRotator(20, 0, 0), Soldier.MedicBandageProp);
    Soldier.MedicBandageProp->SetVisibility(false, true);

    // --- Non-Combat Behind-Wall Lull Props (slim horizontal cigarette + subtle ember + smoke wisp, spare mag, cleaning cloth) ---
    Soldier.CigaretteProp = Pivot(Soldier.Forearms[1], {0.015, 0.0, -0.245});
    // Slim 7.5mm x 6.8cm cigarette held horizontally between fingers (pointing outward/forward, NEVER vertical like a candle!)
    Part(ERiverShape::Cylinder, "Marking", {0.032, 0.018, 0.0}, {0.0075, 0.0075, 0.068}, FRotator(90, 28, 0), Soldier.CigaretteProp);
    Part(ERiverShape::Sphere, "Rust", {0.063, 0.035, 0.0}, {0.009, 0.009, 0.009}, FRotator::ZeroRotator, Soldier.CigaretteProp);
    Part(ERiverShape::Sphere, "Light", {0.065, 0.036, 0.0}, {0.006, 0.006, 0.006}, FRotator::ZeroRotator, Soldier.CigaretteProp);
    Soldier.CigaretteProp->SetVisibility(false, true);

    Soldier.SmokePuffProp = Pivot(Soldier.Head, {0.14, 0.01, 0.05});
    Part(ERiverShape::Sphere, "Stone", {0.0, 0.0, 0.0}, {0.038, 0.032, 0.044}, FRotator::ZeroRotator, Soldier.SmokePuffProp);
    Part(ERiverShape::Sphere, "Concrete", {0.045, -0.028, 0.065}, {0.052, 0.042, 0.048}, FRotator::ZeroRotator, Soldier.SmokePuffProp);
    Soldier.SmokePuffProp->SetVisibility(false, true);

    Soldier.SpareMagProp = Pivot(Soldier.Forearms[0], {0.02, 0.02, -0.24});
    Part(ERiverShape::Box, "Dark", {0.0, 0.0, 0.0}, {0.044, 0.082, 0.195}, FRotator(16, 0, -10), Soldier.SpareMagProp);
    Part(ERiverShape::Box, "Sand", {0.0, 0.0, 0.095}, {0.038, 0.062, 0.024}, FRotator(16, 0, -10), Soldier.SpareMagProp);
    Soldier.SpareMagProp->SetVisibility(false, true);

    Soldier.CleanRagProp = Pivot(Soldier.Forearms[1], {0.015, 0.0, -0.24});
    Part(ERiverShape::Box, "Marking", {0.0, 0.0, 0.0}, {0.115, 0.105, 0.032}, FRotator(12, 18, 0), Soldier.CleanRagProp);
    Part(ERiverShape::Box, "Sand", {0.012, 0.01, 0.014}, {0.085, 0.075, 0.018}, FRotator(-8, 12, 0), Soldier.CleanRagProp);
    Soldier.CleanRagProp->SetVisibility(false, true);

    // Olive-drab USGI canteen held in right hand when kneeling for a drink behind cover
    Soldier.CanteenProp = Pivot(Soldier.Forearms[1], {0.02, 0.0, -0.24});
    Part(ERiverShape::Box, "Olive", {0.0, 0.0, 0.0}, {0.078, 0.112, 0.145}, FRotator(12, 0, 0), Soldier.CanteenProp);
    Part(ERiverShape::Box, "OliveLight", {0.0, 0.0, -0.025}, {0.084, 0.116, 0.032}, FRotator(12, 0, 0), Soldier.CanteenProp);
    Part(ERiverShape::Cylinder, "Dark", {0.012, 0.0, 0.088}, {0.036, 0.036, 0.042}, FRotator(12, 0, 0), Soldier.CanteenProp);
    Soldier.CanteenProp->SetVisibility(false, true);

    // Twin-barrel military binoculars mounted to Head eye-line during recon over cover (hands grip barrels in BinoScan)
    const FVector BinoHeadOffset = IsOpforInfantry() ? FVector(0.115, 0.0, 0.115) : FVector(0.115, 0.0, 0.105);
    Soldier.BinocularsProp = Pivot(Soldier.Head, BinoHeadOffset);
    Part(ERiverShape::Cylinder, "Dark", {0.055, -0.038, 0.0}, {0.054, 0.054, 0.148}, FRotator(90, 0, 0), Soldier.BinocularsProp);
    Part(ERiverShape::Cylinder, "Dark", {0.055, +0.038, 0.0}, {0.054, 0.054, 0.148}, FRotator(90, 0, 0), Soldier.BinocularsProp);
    Part(ERiverShape::Box, "Steel", {0.048, 0.0, 0.0}, {0.042, 0.082, 0.028}, FRotator::ZeroRotator, Soldier.BinocularsProp);
    Part(ERiverShape::Cylinder, "Glass", {0.130, -0.038, 0.0}, {0.044, 0.044, 0.014}, FRotator(90, 0, 0), Soldier.BinocularsProp);
    Part(ERiverShape::Cylinder, "Glass", {0.130, +0.038, 0.0}, {0.044, 0.044, 0.014}, FRotator(90, 0, 0), Soldier.BinocularsProp);
    Soldier.BinocularsProp->SetVisibility(false, true);

    // H-250/U tactical radio handset held in left hand against ear/jaw during comms behind cover
    Soldier.RadioHandsetProp = Pivot(Soldier.Forearms[0], {0.01, 0.02, -0.24});
    Part(ERiverShape::Box, "Dark", {0.0, 0.0, 0.0}, {0.040, 0.036, 0.195}, FRotator(14, 0, -10), Soldier.RadioHandsetProp);
    Part(ERiverShape::Box, "Steel", {0.024, 0.010, 0.072}, {0.042, 0.052, 0.054}, FRotator(14, 0, -10), Soldier.RadioHandsetProp);
    Part(ERiverShape::Box, "Steel", {0.024, 0.010, -0.072}, {0.042, 0.048, 0.048}, FRotator(14, 0, -10), Soldier.RadioHandsetProp);
    Soldier.RadioHandsetProp->SetVisibility(false, true);

    // Classic tan USGI MRE retort pouch (left hand) + long brown plastic MRE spoon (right hand)
    Soldier.MrePouchProp = Pivot(Soldier.Forearms[0], {0.03, 0.02, -0.24});
    Part(ERiverShape::Box, "Sand", {0.030, 0.0, 0.0}, {0.185, 0.138, 0.046}, FRotator(-12, 0, 0), Soldier.MrePouchProp);
    Part(ERiverShape::Box, "Marking", {0.032, 0.0, 0.004}, {0.068, 0.104, 0.048}, FRotator(-12, 0, 0), Soldier.MrePouchProp);
    Part(ERiverShape::Box, "Bark", {0.015, 0.0, 0.005}, {0.020, 0.141, 0.049}, FRotator(-12, 0, 0), Soldier.MrePouchProp);
    Part(ERiverShape::Box, "Dark", {0.120, 0.0, -0.020}, {0.018, 0.122, 0.034}, FRotator(-12, 0, 0), Soldier.MrePouchProp);
    Soldier.MrePouchProp->SetVisibility(false, true);

    Soldier.MreSpoonProp = Pivot(Soldier.Forearms[1], {0.012, -0.014, -0.24});
    Part(ERiverShape::Box, "Bark", {0.010, -0.022, -0.056}, {0.012, 0.016, 0.172}, FRotator(14, 0, 18), Soldier.MreSpoonProp);
    Part(ERiverShape::Sphere, "Bark", {0.028, -0.048, -0.142}, {0.022, 0.030, 0.042}, FRotator(14, 0, 18), Soldier.MreSpoonProp);
    Part(ERiverShape::Sphere, "Sand", {0.032, -0.048, -0.144}, {0.018, 0.022, 0.026}, FRotator(14, 0, 18), Soldier.MreSpoonProp);
    Soldier.MreSpoonProp->SetVisibility(false, true);

    // Tactical M67 / RGD-5 handheld fragmentation grenade (held in right hand during pin pull & overhand throw)
    Soldier.HandGrenadeProp = Pivot(Soldier.Forearms[1], {0.01, 0.0, -0.245});
    Part(ERiverShape::Sphere, Side == ERiverfrontSide::Allied ? FName("Olive") : FName("OliveLight"),
        {0.0, 0.0, 0.0}, {0.088, 0.088, Side == ERiverfrontSide::Allied ? 0.094 : 0.118}, FRotator::ZeroRotator, Soldier.HandGrenadeProp);
    Part(ERiverShape::Cylinder, "Steel", {0.0, 0.0, 0.055}, {0.028, 0.028, 0.036}, FRotator::ZeroRotator, Soldier.HandGrenadeProp);
    Part(ERiverShape::Box, "Dark", {0.034, 0.0, 0.025}, {0.014, 0.020, 0.072}, FRotator(18, 0, 0), Soldier.HandGrenadeProp);
    Soldier.HandGrenadeProp->SetVisibility(false, true);

    // Tactical M18 cylindrical smoke grenade canister (olive-drab body + bright yellow identification band + fuze cap)
    Soldier.SmokeGrenadeProp = Pivot(Soldier.Forearms[1], {0.01, 0.0, -0.245});
    Part(ERiverShape::Cylinder, "Olive", {0.0, 0.0, 0.0}, {0.068, 0.068, 0.148}, FRotator::ZeroRotator, Soldier.SmokeGrenadeProp);
    Part(ERiverShape::Cylinder, "SmokeYellow", {0.0, 0.0, 0.036}, {0.074, 0.074, 0.028}, FRotator::ZeroRotator, Soldier.SmokeGrenadeProp);
    Part(ERiverShape::Cylinder, "Steel", {0.0, 0.0, 0.082}, {0.026, 0.026, 0.032}, FRotator::ZeroRotator, Soldier.SmokeGrenadeProp);
    Part(ERiverShape::Box, "Dark", {0.036, 0.0, 0.036}, {0.012, 0.018, 0.086}, FRotator(10, 0, 0), Soldier.SmokeGrenadeProp);
    Soldier.SmokeGrenadeProp->SetVisibility(false, true);

    // Brutal CQC melee props: bold, clearly readable KA-BAR knife, M9/Makarov sidearm, brass knuckles, and fixed rifle bayonet
    // Forearm local -Z points along Elbow -> Hand, so pitch -90 aligns prop +X (blade/barrel) straight along the forearm with +Z (slide top/spine) upward!
    Soldier.MeleeKnifeProp = Pivot(Soldier.Forearms[1], {0.020, 0.0, -0.245});
    Soldier.MeleeKnifeProp->SetRelativeRotation(FRotator(-90.0, 0.0, 0.0));
    Part(ERiverShape::Cylinder, "Bark", {0.0, 0.0, 0.0}, {0.038, 0.042, 0.135}, FRotator(90, 0, 0), Soldier.MeleeKnifeProp);
    Part(ERiverShape::Box, "Dark", {0.072, 0.0, 0.0}, {0.022, 0.028, 0.098}, FRotator::ZeroRotator, Soldier.MeleeKnifeProp);
    Part(ERiverShape::Box, "Marking", {0.225, 0.0, 0.004}, {0.310, 0.018, 0.056}, FRotator::ZeroRotator, Soldier.MeleeKnifeProp);
    Part(ERiverShape::Box, "Steel", {0.210, 0.0, 0.018}, {0.285, 0.020, 0.022}, FRotator::ZeroRotator, Soldier.MeleeKnifeProp);
    Soldier.MeleeKnifeProp->SetVisibility(false, true);

    Soldier.MeleeSidearmProp = Pivot(Soldier.Forearms[1], {0.020, 0.0, -0.245});
    Soldier.MeleeSidearmProp->SetRelativeRotation(FRotator(-90.0, 0.0, 0.0));
    Part(ERiverShape::Box, "Dark", {-0.010, 0.0, -0.055}, {0.058, 0.036, 0.140}, FRotator(16, 0, 0), Soldier.MeleeSidearmProp);
    Part(ERiverShape::Box, "Steel", {0.080, 0.0, 0.024}, {0.255, 0.044, 0.056}, FRotator::ZeroRotator, Soldier.MeleeSidearmProp);
    Part(ERiverShape::Box, "Marking", {0.105, 0.0, 0.046}, {0.215, 0.036, 0.014}, FRotator::ZeroRotator, Soldier.MeleeSidearmProp);
    Part(ERiverShape::Cylinder, "Dark", {0.210, 0.0, 0.026}, {0.024, 0.024, 0.064}, FRotator(90, 0, 0), Soldier.MeleeSidearmProp);
    Soldier.MeleeSidearmProp->SetVisibility(false, true);

    Soldier.MeleeKnucklesProp = Pivot(Soldier.Forearms[1], {0.022, 0.0, -0.248});
    Part(ERiverShape::Box, "SmokeYellow", {0.024, 0.0, 0.0}, {0.024, 0.095, 0.044}, FRotator::ZeroRotator, Soldier.MeleeKnucklesProp);
    Part(ERiverShape::Box, "Sand", {0.036, 0.0, 0.0}, {0.014, 0.088, 0.022}, FRotator::ZeroRotator, Soldier.MeleeKnucklesProp);
    Soldier.MeleeKnucklesProp->SetVisibility(false, true);

    Soldier.MeleeBayonetProp = Pivot(Soldier.Weapon, (Soldier.MuzzleOffset / 100.0) + FVector(-0.045, 0.0, -0.028));
    Part(ERiverShape::Box, "Dark", {0.0, 0.0, 0.0}, {0.095, 0.024, 0.026}, FRotator::ZeroRotator, Soldier.MeleeBayonetProp);
    Part(ERiverShape::Box, "Steel", {0.155, 0.0, 0.0}, {0.225, 0.008, 0.028}, FRotator::ZeroRotator, Soldier.MeleeBayonetProp);
    Part(ERiverShape::Box, "Marking", {0.165, 0.0, -0.010}, {0.205, 0.009, 0.006}, FRotator::ZeroRotator, Soldier.MeleeBayonetProp);
    Soldier.MeleeBayonetProp->SetVisibility(false, true);

    // M136 AT4 (84 mm disposable anti-tank launcher) slung diagonally across back of Alpha Rifleman (Index 3)
    if (Side == ERiverfrontSide::Allied && IsInfantry() && !IsSniperTeam() && !IsTaskForceCommander() && Index == RiverfrontUSAT4CarrierIndex)
    {
        Soldier.bCarriesAT4 = true;
        Soldier.AT4TubeProp = Pivot(Soldier.Torso, StowedAT4Loc / Cm);
        Soldier.AT4TubeProp->SetRelativeRotation(StowedAT4Rot);
        MeshPart(Environment->GetInfantryMesh("US_AT4"), nullptr, FTransform::Identity, Soldier.AT4TubeProp);
        Soldier.SmoothedAT4Loc = StowedAT4Loc;
        Soldier.SmoothedAT4Quat = StowedAT4Rot.Quaternion();
        Soldier.AT4TubeProp->SetVisibility(AT4Count > 0, true);
    }

    // Task Force Commander HQ distinctive soldier gear:
    // - Officer (Index 0): gold command insignia bar on helmet & chest + tactical map case on hip
    // - JTAC (Index 1): AN/PRC-117F manpack tactical radio with tall 1.15 m whip antenna + shoulder handset
    if (IsTaskForceCommander() && Spec.Role == ERiverfrontSquadRole::Officer)
    {
        Part(ERiverShape::Box, "SmokeYellow", {0.118, 0.0, 0.145}, {0.014, 0.056, 0.022}, FRotator(-12, 0, 0), Soldier.Head);
        Part(ERiverShape::Box, "SmokeYellow", {0.148, 0.0, 0.345}, {0.016, 0.068, 0.028}, FRotator::ZeroRotator, Soldier.Torso);
        Part(ERiverShape::Box, "Dark", {0.020, -0.175, 0.050}, {0.155, 0.048, 0.195}, FRotator(8, 0, 0), Soldier.Hips);
        Part(ERiverShape::Box, "Sand", {0.022, -0.182, 0.095}, {0.135, 0.036, 0.045}, FRotator(8, 0, 0), Soldier.Hips);
    }
    else if (IsTaskForceCommander() && Spec.Role == ERiverfrontSquadRole::JTAC)
    {
        Soldier.WallIdleActivity = ERiverfrontWallIdle::RadioCall;
        // Ruggedized AN/PRC-117F tactical satcom/VHF manpack radio on back
        Part(ERiverShape::Box, "Dark", {-0.085, 0.0, 0.065}, {0.145, 0.245, 0.315}, FRotator::ZeroRotator, Soldier.Pack);
        Part(ERiverShape::Box, "Olive", {-0.105, 0.0, 0.075}, {0.125, 0.220, 0.275}, FRotator::ZeroRotator, Soldier.Pack);
        Part(ERiverShape::Box, "Steel", {-0.082, 0.0, 0.225}, {0.095, 0.210, 0.032}, FRotator::ZeroRotator, Soldier.Pack);
        // Tall flexible 1.15 m VHF whip antenna rising clearly above the JTAC's shoulder + bright safety tip
        Part(ERiverShape::Cylinder, "Steel", {-0.090, 0.085, 0.285}, {0.024, 0.024, 0.115}, FRotator(-8, 0, 4), Soldier.Pack);
        Part(ERiverShape::Cylinder, "Dark", {-0.155, 0.115, 0.865}, {0.011, 0.011, 1.120}, FRotator(-8, 0, 4), Soldier.Pack);
        Part(ERiverShape::Sphere, "SmokeYellow", {-0.228, 0.150, 1.415}, {0.026, 0.026, 0.026}, FRotator::ZeroRotator, Soldier.Pack);
        // Shoulder-clipped H-250/U tactical handset on left chest strap
        Part(ERiverShape::Box, "Dark", {0.145, -0.115, 0.425}, {0.038, 0.036, 0.155}, FRotator(16, -12, 8), Soldier.Torso);
    }
}

void ARiverfrontUnit::BuildUSInfantryVisual(FRiverfrontSoldierVisual& Soldier, int32 Index)
{
    static const FName UniformRanks[] = {"SSG", "SGT", "PFC", "SPC", "SPC", "PFC", "SGT", "PFC", "SPC", "SPC", "PFC"};
    static_assert(UE_ARRAY_COUNT(UniformRanks) == RiverfrontSquadSize);
    MeshPart(Environment->GetUSInfantryHead(Index), nullptr, FTransform::Identity, Soldier.Head);
    UPoseableMeshComponent* Body = BuildSkinnedInfantryVisual(Soldier, Environment->GetUSInfantryBody(), false);
    Body->SetMaterialByName(TEXT("Uniform"), Environment->GetSurface(UniformRanks[Index]));
}

UPoseableMeshComponent* ARiverfrontUnit::BuildSkinnedInfantryVisual(FRiverfrontSoldierVisual& Soldier,
    USkeletalMesh* Mesh, bool bOpfor)
{
    UPoseableMeshComponent* Body = NewObject<UPoseableMeshComponent>(this);
    Body->SetupAttachment(Soldier.Root);
    Body->SetSkinnedAssetAndUpdate(Mesh);
    Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    AddInstanceComponent(Body);
    Body->RegisterComponent();
    Body->AddTickPrerequisiteActor(this);
    Soldier.SkinnedBody = Body;

    // The skin's joints are siblings under the rig root. Copy each animated pivot into
    // that space once per frame, then refresh the skinned mesh once per soldier.
    const FName RigName = Body->GetParentBone(TEXT("Pelvis"));
    const int32 Rig = Body->GetBoneIndex(RigName);
    check(Rig != INDEX_NONE && Body->GetParentBone(RigName).IsNone());
    Soldier.BodyRigRoot = Body->GetBoneTransform(Rig, FTransform::Identity);
    auto Bind = [&](FName Name, USceneComponent* Pivot)
    {
        const int32 Bone = Body->GetBoneIndex(Name);
        checkf(Bone != INDEX_NONE && Body->GetParentBone(Name) == RigName, TEXT("Invalid infantry bone %s"), *Name.ToString());
        Soldier.BodyJoints.Add({Pivot, Bone, Body->GetBoneTransform(Bone, FTransform::Identity).GetRotation()});
    };
    Bind("Pelvis", Soldier.Hips);
    Bind("Torso", Soldier.Torso);
    if (bOpfor)
    {
        Bind("Head", Soldier.Head);
    }
    else
    {
        Bind("Ruck", Soldier.Pack);
    }
    Bind("ArmL", Soldier.Arms[0]);
    Bind("ForeL", Soldier.Forearms[0]);
    Bind("ThighL", Soldier.Thighs[0]);
    Bind("ShinL", Soldier.Shins[0]);
    Bind("ArmR", Soldier.Arms[1]);
    Bind("ForeR", Soldier.Forearms[1]);
    Bind("ThighR", Soldier.Thighs[1]);
    Bind("ShinR", Soldier.Shins[1]);
    if (!bOpfor)
    {
        static const TCHAR* Digits[] = {TEXT("Index"), TEXT("Middle"), TEXT("Ring"), TEXT("Little"), TEXT("Thumb")};
        for (int32 Limb = 0; Limb < 2; ++Limb)
        {
            auto& Hand = Soldier.Hands[Limb];
            const FString SideName = Limb == 0 ? TEXT("L") : TEXT("R");
            auto JointIndex = [&](const FString& Name)
            {
                const int32 Bone = Body->GetBoneIndex(FName(*(Name + SideName)));
                checkf(Bone != INDEX_NONE, TEXT("Missing US hand joint %s%s"), *Name, *SideName);
                return Bone;
            };
            Hand.Palm = JointIndex(TEXT("Palm"));
            Hand.Bind = Body->GetBoneTransform(Hand.Palm, FTransform::Identity).GetRotation();
            for (int32 Digit = 0; Digit < 5; ++Digit)
            {
                Hand.Fingers[Digit][0] = JointIndex(Digits[Digit]);
                Hand.Fingers[Digit][1] = JointIndex(FString(Digits[Digit]) + TEXT("Tip"));
            }
        }
    }
    return Body;
}

FVector ARiverfrontUnit::SoldierDisplayPosition(int32 SoldierIndex) const
{
    const FRiverfrontSoldierVisual& Soldier = Soldiers[SoldierIndex];
    return Soldier.Torso->GetComponentTransform().TransformPosition(FVector(3, 0, 29));
}

const TCHAR* ARiverfrontUnit::SoldierWeaponName(int32 SoldierIndex) const
{
    const FRiverfrontSoldierSpec& Spec = GetSoldierSpec(SoldierIndex);
    if (IsSniperTeam() && Spec.Role == ERiverfrontSquadRole::Spotter)
    {
        if (bSpotterPickedUpSniperRifle)
        {
            return Side == ERiverfrontSide::Opfor ? TEXT("SVD Dragunov (Recovered)") : TEXT("M40A5 Sniper Rifle (Recovered)");
        }
        if (bSpotterCloseSupportActive)
        {
            return Side == ERiverfrontSide::Opfor ? TEXT("AK-47 (Close Support)") : TEXT("M4A1 / ACOG (Close Support)");
        }
        return Side == ERiverfrontSide::Opfor ? TEXT("Binoculars + AK-47") : TEXT("Leupold Scope + M4A1");
    }
    if (IsTaskForceCommander())
    {
        if (Spec.Role == ERiverfrontSquadRole::Officer) return TEXT("M4A1 (TF Officer)");
        if (Spec.Role == ERiverfrontSquadRole::JTAC) return TEXT("M4A1 + AN/PRC-117F JTAC Radio");
        return TEXT("M4A1 (HQ Security)");
    }
    const ERiverfrontSquadWeapon Weapon = GetSoldierActiveWeapon(SoldierIndex);
    if (Weapon == ERiverfrontSquadWeapon::M4A1 && Side == ERiverfrontSide::Allied)
    {
        if (IsInfantry() && SoldierIndex == RiverfrontUSAT4CarrierIndex && AT4Count > 0)
        {
            return TEXT("M4A1 + M136 AT4");
        }
        return RiverfrontCarbines[SoldierIndex % UE_ARRAY_COUNT(RiverfrontCarbines)].Label;
    }
    return WeaponArt[static_cast<int32>(Weapon)].Name;
}

// Local receiver origins vary between props. Rotate about the rubber butt pad
// in the shoulder pocket, including during recoil and transitions to low ready.
static FTransform ShoulderRifle(ERiverfrontSquadWeapon Weapon, const FQuat& Torso,
    double Yaw, double Pitch, double Prone, double Ready, double Recoil)
{
    FVector Butt(-38.0, 0, -1.7);
    if (Weapon == ERiverfrontSquadWeapon::M249SAW) Butt = FVector(-40.2, 0, -2.1);
    if (Weapon == ERiverfrontSquadWeapon::M16A1WithM203) Butt = FVector(-40.9, 0, -2.7);
    if (Weapon == ERiverfrontSquadWeapon::M40) Butt = FVector(-44.0, 0, -1.8);
    const FVector PronePocket = (Weapon == ERiverfrontSquadWeapon::M40)
        ? FVector(-4.0, 10.5, 50.0)
        : FVector(-2.0, 10.5, 49.0);
    const FVector Pocket = FMath::Lerp(FVector(9.0, 10.5 + 6.5 * Ready, 52.0 - 10.0 * Ready),
        PronePocket, Prone);
    const FQuat Sight = Torso.Inverse() * FRotator(Pitch + 3.0 * Recoil, Yaw, 0).Quaternion();
    const FQuat Rotation = FQuat::Slerp(Sight, FRotator(-28, -46, -5).Quaternion(), Ready);
    return FTransform(Rotation, Pocket - Rotation.RotateVector(Butt + FVector(1.4 * Recoil, 0, 0)));
}

// The US head is a rigid mesh on a neck pivot. Move the right eye onto
// the optic axis without pulling the neck forward with the receiver.
static void AlignSight(FRiverfrontSoldierVisual& Soldier, ERiverfrontSquadWeapon Weapon, double Blend)
{
    if (Blend <= 0.0) return;
    const double Height = Weapon == ERiverfrontSquadWeapon::M249SAW ? 11.0
        : (Weapon == ERiverfrontSquadWeapon::M40 ? 10.5 : 8.0);
    const FTransform Rifle = Soldier.Weapon->GetRelativeTransform();
    const FVector Eye = Soldier.Head->GetRelativeTransform().TransformPosition(FVector(11.5, 3.2, 10.0));
    const FVector Axis = Rifle.GetRotation().GetForwardVector();
    const FVector ToSight = Rifle.TransformPosition(FVector(0, 0, Height)) - Eye;
    const FVector Offset = (ToSight - Axis * FVector::DotProduct(Axis, ToSight)).GetClampedToMaxSize(6.0);
    Soldier.Head->SetRelativeLocation(FVector(1.8, 0, 57) + Offset * Blend);
}

static FVector WristTarget(const FRiverfrontSoldierVisual& Soldier, int32 Limb)
{
    FVector Anchor = Limb == 0 ? Soldier.SupportGrip : Soldier.PrimaryGrip;
    if (Soldier.Hands[Limb].Palm != INDEX_NONE)
    {
        // Solve to the wrist, leaving room for the palm between sleeve and grip.
        if (Limb == 1) Anchor += FVector(-5.3, 3.0, 0.0);
        else if (Soldier.bVerticalGrip) Anchor += FVector(-5.3, -1.0, 0.0);
        else Anchor += FVector(0.0, -3.6, -1.7);
    }
    return Soldier.Weapon->GetRelativeTransform().TransformPosition(Anchor);
}

void ARiverfrontUnit::PoseSoldierArm(FRiverfrontSoldierVisual& Soldier, int32 Limb, const FRotator& RestPose, double GripBlend, double Prone)
{
    const FVector Down(0.0, 0.0, -1.0);
    constexpr double Length = 25.5;
    USceneComponent& Upper = *Soldier.Arms[Limb];
    USceneComponent& Forearm = *Soldier.Forearms[Limb];
    const FVector Shoulder = Upper.GetRelativeLocation();
    const FQuat Rest = RestPose.Quaternion();
    const FVector RestElbow = Shoulder + Rest.RotateVector(Down * Length);
    const FQuat RestForearm = Rest * FRotator(38, 0, 0).Quaternion();
    Soldier.Hands[Limb].Target = GripBlend;
    const FVector Grip = WristTarget(Soldier, Limb);
    const FVector Direction = (Grip - Shoulder).GetSafeNormal();
    // The US palm pivot is 23.2 cm below the elbow in the source rig.
    const double WristLength = Soldier.Hands[Limb].Palm != INDEX_NONE ? 23.2 : Length;
    const double Reach = FMath::Clamp(FVector::Distance(Grip, Shoulder), Length - WristLength + 2.0, Length + WristLength - 0.3);
    const double Along = (Length * Length - WristLength * WristLength + Reach * Reach) / (2.0 * Reach);
    const double BendSide = Limb == 0 ? -1.0 : 1.0;
    const FVector StandingBend(-0.32, BendSide * 0.64, -1.0);
    const FVector FloorBend = Soldier.Torso->GetRelativeRotation().UnrotateVector(FVector(0, BendSide * 0.64, -1.0));
    const FVector Bend = FMath::Lerp(StandingBend, FloorBend, Prone);
    const FVector CrossArm = (Bend - Direction * FVector::DotProduct(Bend, Direction)).GetSafeNormal();
    const FVector Elbow = Shoulder + Direction * Along + CrossArm * FMath::Sqrt(FMath::Max(0.0, Length * Length - Along * Along));
    const FQuat AimedUpper = FQuat::FindBetweenNormals(Down, (Elbow - Shoulder).GetSafeNormal());
    const FQuat AimedForearm = FQuat::FindBetweenNormals(Down, (Shoulder + Direction * Reach - Elbow).GetSafeNormal());
    Upper.SetRelativeRotation(FQuat::Slerp(Rest, AimedUpper, GripBlend));
    Forearm.SetRelativeLocation(FMath::Lerp(RestElbow, Elbow, GripBlend));
    Forearm.SetRelativeRotation(FQuat::Slerp(RestForearm, AimedForearm, GripBlend));
}

namespace
{
void PoseHandToTorsoPoint(FRiverfrontSoldierVisual& Soldier, int32 Limb, const FVector& HandTarget, FVector ElbowHint)
{
    const FVector Down(0.0, 0.0, -1.0);
    constexpr double Length = 25.5;
    USceneComponent& Upper = *Soldier.Arms[Limb];
    USceneComponent& Forearm = *Soldier.Forearms[Limb];
    const FVector Shoulder = Upper.GetRelativeLocation();
    const FVector Delta = HandTarget - Shoulder;
    const double Dist = Delta.Size();
    const FVector Direction = Dist > 0.1 ? (Delta / Dist) : Down;
    const double HalfReach = FMath::Clamp(Dist * 0.5, 2.0, Length - 0.25);
    const FVector CrossArm = (ElbowHint - Direction * FVector::DotProduct(ElbowHint, Direction)).GetSafeNormal();
    const FVector Elbow = Shoulder + Direction * HalfReach + CrossArm * FMath::Sqrt(FMath::Max(0.0, Length * Length - HalfReach * HalfReach));
    Upper.SetRelativeRotation(FQuat::FindBetweenNormals(Down, (Elbow - Shoulder).GetSafeNormal()));
    Forearm.SetRelativeLocation(Elbow);
    Forearm.SetRelativeRotation(FQuat::FindBetweenNormals(Down, (Shoulder + Direction * (2.0 * HalfReach) - Elbow).GetSafeNormal()));
}

// Pose offsets only. The formation root and the simulation's random streams stay untouched.
struct FStandingIdle
{
    double HipX = 0, HipY = 0, Drop = 0, Step = 0, Width = 0;
    double Lean = 0, Roll = 0, Twist = 0, Nod = 0;
    double Strap = 0, Tug = 0, Ready = 0;
};

static FStandingIdle StandingIdle(double Blend, double Now, double Phase, double Scan, double IdleAge, bool bFreeHand)
{
    FStandingIdle Pose;
    if (Blend <= 0.0) return Pose;
    const double Style = 0.5 + 0.5 * FMath::Sin(Phase * 1.67);
    const double Cycle = FMath::Fmod(Now + Phase * 7.3, 33.0 + 9.0 * Style);
    auto Pulse = [Cycle](double Start, double Rise, double Hold, double Fall)
    {
        const double T = Cycle - Start;
        return FMath::SmoothStep(0.0, Rise, T) * (1.0 - FMath::SmoothStep(Rise + Hold, Rise + Hold + Fall, T));
    };
    const double Relax = Blend * FMath::SmoothStep(2.0, 6.0, IdleAge);
    Pose.Strap = bFreeHand ? Relax * Pulse(3.0, 0.65, 0.85, 0.75) : 0.0;
    Pose.Tug = bFreeHand ? Relax * Pulse(3.7, 0.28, 0.12, 0.35) : 0.0;
    const double Stretch = Relax * Pulse(21.0, 1.1, 0.7, 1.4);
    const double Shift = Blend * (2.0 * Pulse(9.0, 1.6, 5.0 + 6.0 * Style, 1.9) - 1.0);
    Pose.Ready = Blend * Style;
    // Boots share the shin bone. Keep the trailing ankle close to the hip
    // and let the forward leg take most of the stagger.
    Pose.Step = 5.0 + 6.0 * Style;
    Pose.Width = 6.0 + 4.0 * Style;
    Pose.HipX = -2.0 * Shift - 5.0 * Blend;
    Pose.HipY = (FMath::Cos(Phase) < 0 ? -1 : 1) * (6.0 - 3.0 * Style) * Shift;
    Pose.Drop = 1.7 * Blend + 2.2 * Pose.Ready - 0.6 * Stretch;
    Pose.Lean = -7.0 * Blend - 11.0 * Pose.Ready + 11.0 * Stretch - 4.0 * Pose.Strap;
    Pose.Roll = -Pose.HipY - 4.0 * Pose.Tug;
    Pose.Twist = 19.0 * Pose.Ready + 0.35 * Scan * Blend - 9.0 * Stretch;
    Pose.Nod = 13.0 * Pose.Ready - 18.0 * Pose.Strap + 5.0 * Stretch;
    return Pose;
}

constexpr uint8 PoseMode_MainIdle = 0;
constexpr uint8 PoseMode_MainMove = 1;
constexpr uint8 PoseMode_MainCover = 2;
constexpr uint8 PoseMode_GettingUp = 3;
constexpr uint8 PoseMode_Down = 4;
constexpr uint8 PoseMode_MedicPhase1 = 5;
constexpr uint8 PoseMode_MedicPhase2A = 6;
constexpr uint8 PoseMode_MedicPhase2B = 7;
constexpr uint8 PoseMode_MedicPhase3 = 8;
constexpr uint8 PoseMode_FragThrow = 9;
constexpr uint8 PoseMode_WallBase = 10;
constexpr uint8 PoseMode_WreckClimb = 22;
constexpr uint8 PoseMode_WreckPerch = 23;
constexpr uint8 PoseMode_WallVault = 24;
constexpr uint8 PoseMode_AT4Deploy = 25;
constexpr uint8 PoseMode_Melee = 26;

bool IsSeatedWallActivity(ERiverfrontWallIdle Act)
{
    return Act == ERiverfrontWallIdle::BackToWallSmoke
        || Act == ERiverfrontWallIdle::EatMRE
        || Act == ERiverfrontWallIdle::LoadMagazine
        || Act == ERiverfrontWallIdle::CleanRifle;
}

double TurnYawSmoothly(double CurrentYaw, double TargetYaw, float DeltaSeconds, double InterpRate, double MaxDegPerSec)
{
    const double Dt = FMath::Clamp(static_cast<double>(DeltaSeconds), 0.0, 0.1);
    const double Delta = FMath::FindDeltaAngleDegrees(CurrentYaw, TargetYaw);
    const double DesiredStep = Delta * (1.0 - FMath::Exp(-InterpRate * Dt));
    const double MaxStep = MaxDegPerSec * Dt;
    return FRotator::NormalizeAxis(CurrentYaw + FMath::Clamp(DesiredStep, -MaxStep, MaxStep));
}

FQuat SafePoseQuat(const FQuat& Q, const FQuat& Fallback)
{
    return (Q.ContainsNaN() || Q.SizeSquared() < 1e-8) ? Fallback : Q.GetNormalized();
}

FVector SafePoseVec(const FVector& V, const FVector& Fallback)
{
    return V.ContainsNaN() ? Fallback : V;
}

FRotator LerpRotator(const FRotator& A, const FRotator& B, double T)
{
    return FRotator(
        FMath::Lerp(A.Pitch, B.Pitch, T),
        A.Yaw + FMath::FindDeltaAngleDegrees(A.Yaw, B.Yaw) * T,
        FMath::Lerp(A.Roll, B.Roll, T));
}

void PoseFingers(FRiverfrontSoldierVisual& Soldier, int32 Limb, double Alpha)
{
    auto& Hand = Soldier.Hands[Limb];
    if (Hand.Palm == INDEX_NONE) return;
    Hand.Grip = FMath::Lerp(Hand.Grip, Hand.Target, Alpha);
    const bool bUnderBarrel = Limb == 0 && !Soldier.bVerticalGrip;
    const double Sign = Limb == 0 ? 1.0 : -1.0;
    // All new joints share the forearm's bind axes. Keep their imported local
    // translations intact and convert model-space hinge axes to bone space.
    auto Rotate = [&](int32 Bone, FQuat Rotation)
    {
        Soldier.SkinnedBody->BoneSpaceTransforms[Bone].SetRotation(
            (Hand.Bind.Inverse() * Rotation * Hand.Bind).GetNormalized());
    };
    const FQuat PalmFrame = bUnderBarrel ? FQuat(FVector::ForwardVector, UE_DOUBLE_HALF_PI)
        : FRotator(90, 0, 0).Quaternion();
    const FQuat Wrist = Soldier.Forearms[Limb]->GetRelativeRotation().Quaternion().Inverse()
        * Soldier.Weapon->GetRelativeTransform().GetRotation() * PalmFrame;
    Rotate(Hand.Palm, FQuat::Slerp(FQuat::Identity, Wrist, Hand.Grip));

    // The mesh already has a slight curl. The index straightens alongside the
    // receiver between shots. The other fingers keep their purchase.
    static constexpr double BaseDegrees[] = {30, 40, 46, 53};
    static constexpr double TipDegrees[] = {33, 42, 48, 51};
    for (int32 Digit = 0; Digit < 4; ++Digit)
    {
        const bool bTrigger = Limb == 1 && Digit == 0;
        const double Scale = bUnderBarrel ? 0.68 : 1.0;
        const double Base = bTrigger ? FMath::Lerp(-6.0, 26.0, Soldier.TriggerCurl) : BaseDegrees[Digit] * Scale;
        const double Tip = bTrigger ? FMath::Lerp(-18.0, 24.0, Soldier.TriggerCurl) : TipDegrees[Digit] * Scale;
        Rotate(Hand.Fingers[Digit][0], FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Sign * FMath::Lerp(3.0 + Digit*2, Base, Hand.Grip))));
        Rotate(Hand.Fingers[Digit][1], FQuat(FVector::ForwardVector, FMath::DegreesToRadians(Sign * FMath::Lerp(4.0, Tip, Hand.Grip))));
    }
    Rotate(Hand.Fingers[4][0], FQuat(FVector::RightVector, FMath::DegreesToRadians(19.0 * Hand.Grip)));
    Rotate(Hand.Fingers[4][1], FQuat(FVector::UpVector, FMath::DegreesToRadians(Sign * 24.0 * Hand.Grip)));
}

void RefreshSoldierSkin(FRiverfrontSoldierVisual& Soldier, double HandAlpha = 1.0)
{
    if (!Soldier.SkinnedBody)
    {
        return;
    }
    const FTransform RigWorld = Soldier.BodyRigRoot * Soldier.Root->GetComponentTransform();
    for (const FRiverfrontSoldierVisual::FBodyJoint& Joint : Soldier.BodyJoints)
    {
        FTransform Pose = Joint.Pivot->GetComponentTransform().GetRelativeTransform(RigWorld);
        Pose.SetRotation(Pose.GetRotation() * Joint.BindRotation);
        Soldier.SkinnedBody->BoneSpaceTransforms[Joint.BoneIndex] = Pose;
    }
    PoseFingers(Soldier, 0, HandAlpha);
    PoseFingers(Soldier, 1, HandAlpha);
    Soldier.SkinnedBody->MarkRefreshTransformDirty();
}

void SyncSoldierPoseFromComponents(FRiverfrontSoldierVisual& Soldier, uint8 PoseMode)
{
    Soldier.SmoothedHipsLoc = SafePoseVec(Soldier.Hips->GetRelativeLocation(), Soldier.SmoothedHipsLoc);
    Soldier.SmoothedHipsQuat = SafePoseQuat(Soldier.Hips->GetRelativeTransform().GetRotation(), FQuat::Identity);
    Soldier.SmoothedTorsoQuat = SafePoseQuat(Soldier.Torso->GetRelativeTransform().GetRotation(), FQuat::Identity);
    Soldier.SmoothedHeadQuat = SafePoseQuat(Soldier.Head->GetRelativeTransform().GetRotation(), FQuat::Identity);
    Soldier.SmoothedPackLoc = SafePoseVec(Soldier.Pack->GetRelativeLocation(), StowedPack);
    Soldier.SmoothedPackQuat = SafePoseQuat(Soldier.Pack->GetRelativeTransform().GetRotation(), FQuat::Identity);
    Soldier.SmoothedWeaponLoc = SafePoseVec(Soldier.Weapon->GetRelativeLocation(), Soldier.SmoothedWeaponLoc);
    Soldier.SmoothedWeaponQuat = SafePoseQuat(Soldier.Weapon->GetRelativeTransform().GetRotation(), FQuat::Identity);
    if (Soldier.AT4TubeProp)
    {
        Soldier.SmoothedAT4Loc = SafePoseVec(Soldier.AT4TubeProp->GetRelativeLocation(), StowedAT4Loc);
        Soldier.SmoothedAT4Quat = SafePoseQuat(Soldier.AT4TubeProp->GetRelativeTransform().GetRotation(), StowedAT4Rot.Quaternion());
    }
    for (int32 Limb = 0; Limb < 2; ++Limb)
    {
        Soldier.SmoothedThighQuat[Limb] = SafePoseQuat(Soldier.Thighs[Limb]->GetRelativeTransform().GetRotation(), FQuat::Identity);
        Soldier.SmoothedShinQuat[Limb] = SafePoseQuat(Soldier.Shins[Limb]->GetRelativeTransform().GetRotation(), FQuat::Identity);
        Soldier.SmoothedArmUpperQuat[Limb] = SafePoseQuat(Soldier.Arms[Limb]->GetRelativeTransform().GetRotation(), FQuat::Identity);
        Soldier.SmoothedForearmQuat[Limb] = SafePoseQuat(Soldier.Forearms[Limb]->GetRelativeTransform().GetRotation(), FQuat::Identity);
    }
    Soldier.ActivePoseMode = PoseMode;
    Soldier.PoseTransitionTimer = 0.0;
    Soldier.bPoseInitialized = true;
    RefreshSoldierSkin(Soldier);
}

void ApplySmoothedPoseAndUpdateSkin(FRiverfrontSoldierVisual& Soldier, float DeltaSeconds, uint8 PoseMode,
    double BaseInterpSpeed, double TransitionInterpSpeed = 8.0, double TransitionDuration = 0.50)
{
    const FVector TargetHipsLoc = SafePoseVec(Soldier.Hips->GetRelativeLocation(), Soldier.SmoothedHipsLoc);
    const FQuat TargetHipsQuat = SafePoseQuat(Soldier.Hips->GetRelativeTransform().GetRotation(), FQuat::Identity);
    const FQuat TargetTorsoQuat = SafePoseQuat(Soldier.Torso->GetRelativeTransform().GetRotation(), FQuat::Identity);
    const FQuat TargetHeadQuat = SafePoseQuat(Soldier.Head->GetRelativeTransform().GetRotation(), FQuat::Identity);
    const FVector TargetPackLoc = SafePoseVec(Soldier.Pack->GetRelativeLocation(), StowedPack);
    const FQuat TargetPackQuat = SafePoseQuat(Soldier.Pack->GetRelativeTransform().GetRotation(), FQuat::Identity);
    const FVector TargetWeaponLoc = SafePoseVec(Soldier.Weapon->GetRelativeLocation(), Soldier.SmoothedWeaponLoc);
    const FQuat TargetWeaponQuat = SafePoseQuat(Soldier.Weapon->GetRelativeTransform().GetRotation(), FQuat::Identity);
    const FVector TargetAT4Loc = Soldier.AT4TubeProp
        ? SafePoseVec(Soldier.AT4TubeProp->GetRelativeLocation(), Soldier.SmoothedAT4Loc) : Soldier.SmoothedAT4Loc;
    const FQuat TargetAT4Quat = Soldier.AT4TubeProp
        ? SafePoseQuat(Soldier.AT4TubeProp->GetRelativeTransform().GetRotation(), StowedAT4Rot.Quaternion()) : Soldier.SmoothedAT4Quat;
    FQuat TargetThighQuat[2];
    FQuat TargetShinQuat[2];
    FQuat TargetArmUpperQuat[2];
    FQuat TargetForearmQuat[2];
    for (int32 Limb = 0; Limb < 2; ++Limb)
    {
        TargetThighQuat[Limb] = SafePoseQuat(Soldier.Thighs[Limb]->GetRelativeTransform().GetRotation(), FQuat::Identity);
        TargetShinQuat[Limb] = SafePoseQuat(Soldier.Shins[Limb]->GetRelativeTransform().GetRotation(), FQuat::Identity);
        TargetArmUpperQuat[Limb] = SafePoseQuat(Soldier.Arms[Limb]->GetRelativeTransform().GetRotation(), FQuat::Identity);
        TargetForearmQuat[Limb] = SafePoseQuat(Soldier.Forearms[Limb]->GetRelativeTransform().GetRotation(), FQuat::Identity);
    }

    if (!Soldier.bPoseInitialized)
    {
        Soldier.SmoothedHipsLoc = TargetHipsLoc;
        Soldier.SmoothedHipsQuat = TargetHipsQuat;
        Soldier.SmoothedTorsoQuat = TargetTorsoQuat;
        Soldier.SmoothedHeadQuat = TargetHeadQuat;
        Soldier.SmoothedPackLoc = TargetPackLoc;
        Soldier.SmoothedPackQuat = TargetPackQuat;
        Soldier.SmoothedWeaponLoc = TargetWeaponLoc;
        Soldier.SmoothedWeaponQuat = TargetWeaponQuat;
        Soldier.SmoothedAT4Loc = TargetAT4Loc;
        Soldier.SmoothedAT4Quat = TargetAT4Quat;
        for (int32 Limb = 0; Limb < 2; ++Limb)
        {
            Soldier.SmoothedThighQuat[Limb] = TargetThighQuat[Limb];
            Soldier.SmoothedShinQuat[Limb] = TargetShinQuat[Limb];
            Soldier.SmoothedArmUpperQuat[Limb] = TargetArmUpperQuat[Limb];
            Soldier.SmoothedForearmQuat[Limb] = TargetForearmQuat[Limb];
        }
        Soldier.ActivePoseMode = PoseMode;
        Soldier.PoseTransitionTimer = 0.0;
        Soldier.bPoseInitialized = true;
    }
    else
    {
        const double Dt = FMath::Clamp(static_cast<double>(DeltaSeconds), 0.0, 0.1);
        if (PoseMode != Soldier.ActivePoseMode)
        {
            Soldier.PoseTransitionTimer = FMath::Max(Soldier.PoseTransitionTimer, TransitionDuration);
            Soldier.ActivePoseMode = PoseMode;
        }
        double EffectiveSpeed = BaseInterpSpeed;
        if (Soldier.PoseTransitionTimer > 0.0)
        {
            const double Blend = FMath::Clamp(Soldier.PoseTransitionTimer / FMath::Max(0.15, TransitionDuration * 0.70), 0.0, 1.0);
            EffectiveSpeed = FMath::Lerp(BaseInterpSpeed, TransitionInterpSpeed, Blend);
            Soldier.PoseTransitionTimer = FMath::Max(0.0, Soldier.PoseTransitionTimer - Dt);
        }
        const double Alpha = 1.0 - FMath::Exp(-EffectiveSpeed * Dt);
        Soldier.SmoothedHipsLoc = FMath::Lerp(Soldier.SmoothedHipsLoc, TargetHipsLoc, Alpha);
        Soldier.SmoothedHipsQuat = FQuat::Slerp(Soldier.SmoothedHipsQuat, TargetHipsQuat, Alpha).GetNormalized();
        Soldier.SmoothedTorsoQuat = FQuat::Slerp(Soldier.SmoothedTorsoQuat, TargetTorsoQuat, Alpha).GetNormalized();
        Soldier.SmoothedHeadQuat = FQuat::Slerp(Soldier.SmoothedHeadQuat, TargetHeadQuat, Alpha).GetNormalized();
        Soldier.SmoothedPackLoc = FMath::Lerp(Soldier.SmoothedPackLoc, TargetPackLoc, Alpha);
        Soldier.SmoothedPackQuat = FQuat::Slerp(Soldier.SmoothedPackQuat, TargetPackQuat, Alpha).GetNormalized();
        Soldier.SmoothedWeaponLoc = FMath::Lerp(Soldier.SmoothedWeaponLoc, TargetWeaponLoc, Alpha);
        Soldier.SmoothedWeaponQuat = FQuat::Slerp(Soldier.SmoothedWeaponQuat, TargetWeaponQuat, Alpha).GetNormalized();
        Soldier.SmoothedAT4Loc = FMath::Lerp(Soldier.SmoothedAT4Loc, TargetAT4Loc, Alpha);
        Soldier.SmoothedAT4Quat = FQuat::Slerp(Soldier.SmoothedAT4Quat, TargetAT4Quat, Alpha).GetNormalized();
        for (int32 Limb = 0; Limb < 2; ++Limb)
        {
            Soldier.SmoothedThighQuat[Limb] = FQuat::Slerp(Soldier.SmoothedThighQuat[Limb], TargetThighQuat[Limb], Alpha).GetNormalized();
            Soldier.SmoothedShinQuat[Limb] = FQuat::Slerp(Soldier.SmoothedShinQuat[Limb], TargetShinQuat[Limb], Alpha).GetNormalized();
            Soldier.SmoothedArmUpperQuat[Limb] = FQuat::Slerp(Soldier.SmoothedArmUpperQuat[Limb], TargetArmUpperQuat[Limb], Alpha).GetNormalized();
            Soldier.SmoothedForearmQuat[Limb] = FQuat::Slerp(Soldier.SmoothedForearmQuat[Limb], TargetForearmQuat[Limb], Alpha).GetNormalized();
        }
    }

    Soldier.Hips->SetRelativeLocation(Soldier.SmoothedHipsLoc);
    Soldier.Hips->SetRelativeRotation(Soldier.SmoothedHipsQuat);
    Soldier.Torso->SetRelativeRotation(Soldier.SmoothedTorsoQuat);
    Soldier.Head->SetRelativeRotation(Soldier.SmoothedHeadQuat);
    Soldier.Pack->SetRelativeLocation(Soldier.SmoothedPackLoc);
    Soldier.Pack->SetRelativeRotation(Soldier.SmoothedPackQuat);
    Soldier.Weapon->SetRelativeLocation(Soldier.SmoothedWeaponLoc);
    Soldier.Weapon->SetRelativeRotation(Soldier.SmoothedWeaponQuat);
    if (Soldier.AT4TubeProp)
    {
        Soldier.AT4TubeProp->SetRelativeLocation(Soldier.SmoothedAT4Loc);
        Soldier.AT4TubeProp->SetRelativeRotation(Soldier.SmoothedAT4Quat);
    }
    constexpr double UpperArmLength = 25.5;
    for (int32 Limb = 0; Limb < 2; ++Limb)
    {
        Soldier.Thighs[Limb]->SetRelativeRotation(Soldier.SmoothedThighQuat[Limb]);
        Soldier.Shins[Limb]->SetRelativeRotation(Soldier.SmoothedShinQuat[Limb]);
        Soldier.Arms[Limb]->SetRelativeRotation(Soldier.SmoothedArmUpperQuat[Limb]);
        const FVector Shoulder = Soldier.Arms[Limb]->GetRelativeLocation();
        Soldier.Forearms[Limb]->SetRelativeLocation(
            Shoulder + Soldier.SmoothedArmUpperQuat[Limb].RotateVector(FVector(0.0, 0.0, -UpperArmLength)));
        Soldier.Forearms[Limb]->SetRelativeRotation(Soldier.SmoothedForearmQuat[Limb]);
    }
    RefreshSoldierSkin(Soldier, 1.0 - FMath::Exp(-18.0 * DeltaSeconds));
}

void AnimateSoldierAT4Deployment(FRiverfrontSoldierVisual& Soldier, ARiverfrontEnvironment* Environment,
    const FQuat& Rotation, const FVector2D& WorldPos, double BaseHeight, double Facing, double ActorYawWorld,
    const FVector2D& AT4TargetWorld, double AT4Phase, bool bBehindWall, bool bAT4TubeDropped, float DeltaSeconds)
{
    Soldier.bWallLullActive = false;
    Soldier.SeatedBlend = FMath::FInterpConstantTo(Soldier.SeatedBlend, 0.0, DeltaSeconds, 3.2);
    Soldier.PackDropBlend = FMath::FInterpConstantTo(Soldier.PackDropBlend, 0.0, DeltaSeconds, 3.6);
    const double StepHeight = Environment->SurfaceZ(WorldPos) - BaseHeight;
    Soldier.Root->SetRelativeLocation(FVector(Soldier.Placement.X, Soldier.Placement.Y, StepHeight) * Cm);
    const FVector2D AimDirW = (AT4TargetWorld - WorldPos).GetSafeNormal();
    const FVector AimDirL = Rotation.UnrotateVector(FVector(AimDirW.X, AimDirW.Y, 0.0));
    const double TargetLocalYaw = !AimDirW.IsNearlyZero()
        ? FMath::RadiansToDegrees(FMath::Atan2(AimDirL.Y, AimDirL.X)) : Facing;
    const double CurYaw = Soldier.Root->GetRelativeRotation().Yaw;
    const double NextAT4Yaw = TurnYawSmoothly(CurYaw, TargetLocalYaw, DeltaSeconds, 12.0, 340.0);
    Soldier.Root->SetRelativeRotation(FRotator(0.0, NextAT4Yaw, 0.0));
    Soldier.WorldPos = WorldPos;
    Soldier.WorldVel = FVector2D::ZeroVector;
    Soldier.MoveTurnBank = 0.0;
    Soldier.WorldYaw = FRotator::NormalizeAxis(ActorYawWorld + NextAT4Yaw);

    // NEVER fire AT4 prone (backblast hazard)!
    // Behind cover: rise smoothly to HipZ = 87.5 cm so shouldered tube sits at ~139 cm, cleanly ABOVE the 120 cm wall crest!
    // In open ground: athletic braced standing/kneeling stance (HipZ = 85 cm, front knee bent forward, rear leg braced back).
    
    const double StanceHipZ = bBehindWall ? 87.5 : 85.0;
    const double StanceHipX = bBehindWall ? -6.0 : 2.0;

    // Key transforms in Torso-local coordinates
    const FVector SlingM4Loc(11.0, -16.5, 13.0);
    const FRotator SlingM4Rot(-46.0, 54.0, 18.0);
    const FVector ReadyM4Loc(26.5, 13.0, 34.0);
    const FRotator ReadyM4Rot(0.0, 0.0, 0.0);

    const FVector ArcMidAT4Loc(-4.0, 26.0, 62.0);
    const FRotator ArcMidAT4Rot(22.0, 34.0, 0.0);
    const FVector ShoulderAT4Loc(10.0, 15.5, 51.5);
    const FRotator ShoulderAT4Rot(0.0, -26.0, 0.0);
    const FVector DiscardAT4Loc(16.0, 32.0, 14.0);
    const FRotator DiscardAT4Rot(-52.0, -10.0, 14.0);

    double RiseT = 1.0;
    FVector CurM4Loc = SlingM4Loc;
    FRotator CurM4Rot = SlingM4Rot;
    FVector CurAT4Loc = ShoulderAT4Loc;
    FQuat CurAT4Quat = ShoulderAT4Rot.Quaternion();
    FRotator AT4Torso(0.0, 26.0, 0.0);
    FRotator AT4Head(2.0, -24.0, -4.0);
    FVector LeftHand(43.6, -0.9, 41.5);
    FVector RightHand(24.8, 8.3, 56.0);
    FVector LeftHint(-0.10, -0.65, -0.90);
    FVector RightHint(-0.15, 0.85, -0.65);
    bool bShowAT4 = true;

    auto ComputeTubeHands = [&](const FVector& TubeLoc, const FQuat& TubeQuat, FVector& OutL, FVector& OutR)
    {
        const FVector TubeFwd = TubeQuat.RotateVector(FVector(1.0, 0.0, 0.0));
        const FVector TubeUp = TubeQuat.RotateVector(FVector(0.0, 0.0, 1.0));
        OutL = TubeLoc + TubeFwd * 37.4 - TubeUp * 10.2;
        OutR = TubeLoc + TubeFwd * 16.5 + TubeUp * 4.8;
    };

    if (AT4Phase < 0.34)
    {
        // Stage 1 (0.00..0.34): Tuck M4A1 across left hip, rise from cover, reach right hand back over shoulder for slung AT4
        const double T = FMath::SmoothStep(0.0, 0.34, AT4Phase);
        RiseT = FMath::Lerp(bBehindWall ? 0.35 : 0.70, 0.85, T);
        CurM4Loc = FMath::Lerp(ReadyM4Loc, SlingM4Loc, T);
        CurM4Rot = FMath::Lerp(ReadyM4Rot, SlingM4Rot, T);
        CurAT4Loc = FMath::Lerp(StowedAT4Loc, FVector(-28.0, 8.0, 46.0), T * 0.55);
        CurAT4Quat = FQuat::Slerp(StowedAT4Rot.Quaternion(), ArcMidAT4Rot.Quaternion(), T * 0.35);
        AT4Torso = FRotator(FMath::Lerp(-6.0, 2.0, T), FMath::Lerp(0.0, 16.0, T), 0.0);
        AT4Head = FRotator(0.0, FMath::Lerp(0.0, -12.0, T), 0.0);
        LeftHand = FMath::Lerp(FVector(34.0, 10.0, 30.0), FVector(18.0, -14.0, 24.0), T);
        RightHand = FMath::Lerp(FVector(18.0, 14.0, 28.0), FVector(-14.0, 22.0, 60.0), T);
        RightHint = FVector(-0.30, 0.85, 0.20);
    }
    else if (AT4Phase < 0.72)
    {
        // Stage 2 (0.34..0.72): Swing AT4 cleanly over right shoulder into level firing mount; bring left hand to folding forward grip
        const double T = FMath::SmoothStep(0.34, 0.72, AT4Phase);
        RiseT = FMath::Lerp(0.85, 1.0, T);
        CurM4Loc = SlingM4Loc;
        CurM4Rot = SlingM4Rot;
        if (T < 0.45)
        {
            const double Sub = T / 0.45;
            CurAT4Loc = FMath::Lerp(FVector(-28.0, 8.0, 46.0), ArcMidAT4Loc, Sub);
            CurAT4Quat = FQuat::Slerp(StowedAT4Rot.Quaternion(), ArcMidAT4Rot.Quaternion(), 0.35 + 0.65 * Sub);
        }
        else
        {
            const double Sub = (T - 0.45) / 0.55;
            CurAT4Loc = FMath::Lerp(ArcMidAT4Loc, ShoulderAT4Loc, Sub);
            CurAT4Quat = FQuat::Slerp(ArcMidAT4Rot.Quaternion(), ShoulderAT4Rot.Quaternion(), Sub);
        }
        AT4Torso = FRotator(FMath::Lerp(2.0, 1.0, T), FMath::Lerp(16.0, 26.0, T), 0.0);
        AT4Head = FRotator(FMath::Lerp(0.0, 2.0, T), FMath::Lerp(-12.0, -24.0, T), FMath::Lerp(0.0, -4.0, T));
        FVector TargetL, TargetR;
        ComputeTubeHands(CurAT4Loc, CurAT4Quat, TargetL, TargetR);
        LeftHand = FMath::Lerp(FVector(18.0, -14.0, 24.0), TargetL, FMath::SmoothStep(0.15, 0.92, T));
        RightHand = FMath::Lerp(FVector(-14.0, 22.0, 60.0), TargetR, FMath::SmoothStep(0.0, 0.85, T));
    }
    else if (AT4Phase < 1.00)
    {
        // Stage 3 (0.72..1.00): Cheek-weld sighting lock-on, steady braced shoulder aim on target!
        const double T = FMath::SmoothStep(0.72, 1.00, AT4Phase);
        const double Breathe = FMath::Sin(T * UE_DOUBLE_PI * 2.0) * 0.35;
        RiseT = 1.0;
        CurM4Loc = SlingM4Loc;
        CurM4Rot = SlingM4Rot;
        CurAT4Loc = ShoulderAT4Loc + FVector(0.0, 0.0, Breathe);
        CurAT4Quat = ShoulderAT4Rot.Quaternion();
        AT4Torso = FRotator(1.0 + Breathe * 0.5, 26.0, 0.0);
        AT4Head = FRotator(2.5, -24.5, -4.5);
        ComputeTubeHands(CurAT4Loc, CurAT4Quat, LeftHand, RightHand);
    }
    else if (AT4Phase < 1.15)
    {
        // Stage 4A (1.00..1.15): Sharp firing blast recoil jolt & immediate settle!
        const double T = (AT4Phase - 1.00) / 0.15;
        const double AT4Kick = FMath::Sin(T * UE_DOUBLE_PI);
        RiseT = 1.0;
        CurM4Loc = SlingM4Loc;
        CurM4Rot = SlingM4Rot;
        const FVector TubeFwd = ShoulderAT4Rot.Quaternion().RotateVector(FVector(1.0, 0.0, 0.0));
        CurAT4Loc = ShoulderAT4Loc - TubeFwd * (5.5 * AT4Kick) + FVector(0.0, 0.0, 1.8 * AT4Kick);
        CurAT4Quat = (ShoulderAT4Rot + FRotator(3.5 * AT4Kick, 0.0, 0.0)).Quaternion();
        AT4Torso = FRotator(1.0 + 4.5 * AT4Kick, 26.0 + 3.0 * AT4Kick, 0.0);
        AT4Head = FRotator(2.5 + 3.0 * AT4Kick, -24.5, -4.5);
        ComputeTubeHands(CurAT4Loc, CurAT4Quat, LeftHand, RightHand);
    }
    else if (AT4Phase < 1.24)
    {
        // Stage 4B (1.15..1.24): Shift expended single-use tube outward-right to release into physical ground drop!
        const double T = FMath::SmoothStep(1.15, 1.24, AT4Phase);
        bShowAT4 = !bAT4TubeDropped;
        RiseT = FMath::Lerp(1.0, bBehindWall ? 0.86 : 0.92, T);
        CurM4Loc = SlingM4Loc;
        CurM4Rot = SlingM4Rot;
        CurAT4Loc = FMath::Lerp(ShoulderAT4Loc, FVector(12.0, 26.0, 42.0), T);
        CurAT4Quat = FQuat::Slerp(ShoulderAT4Rot.Quaternion(), FRotator(-24.0, -18.0, 12.0).Quaternion(), T);
        AT4Torso = FRotator(FMath::Lerp(1.0, -3.0, T), FMath::Lerp(26.0, 16.0, T), 0.0);
        AT4Head = FRotator(FMath::Lerp(2.0, -2.0, T), FMath::Lerp(-24.0, -12.0, T), 0.0);
        FVector TargetL, TargetR;
        ComputeTubeHands(CurAT4Loc, CurAT4Quat, TargetL, TargetR);
        LeftHand = FMath::Lerp(TargetL, FVector(16.0, -14.0, 22.0), T);
        RightHand = TargetR;
    }
    else
    {
        // Stage 4C (1.24..1.48): Physical tube released onto grass — smoothly bring primary M4A1 carbine back into combat hands!
        const double T = FMath::SmoothStep(1.24, 1.48, AT4Phase);
        bShowAT4 = false;
        RiseT = FMath::Lerp(bBehindWall ? 0.86 : 0.92, bBehindWall ? 0.55 : 0.85, T);
        CurM4Loc = FMath::Lerp(SlingM4Loc, ReadyM4Loc, T);
        CurM4Rot = FMath::Lerp(SlingM4Rot, ReadyM4Rot, T);
        AT4Torso = FRotator(FMath::Lerp(-3.0, -2.0, T), FMath::Lerp(16.0, 0.0, T), 0.0);
        AT4Head = FRotator(0.0, FMath::Lerp(-12.0, 0.0, T), 0.0);
        LeftHand = FMath::Lerp(FVector(16.0, -14.0, 22.0), FVector(37.0, 10.0, 30.0), T);
        RightHand = FMath::Lerp(FVector(20.0, 22.0, 26.0), FVector(16.0, 14.0, 28.0), T);
    }

    const double HipZ = FMath::Lerp(bBehindWall ? 62.0 : 78.0, StanceHipZ, RiseT);
    Soldier.Hips->SetRelativeLocation(FVector(StanceHipX, 0.0, HipZ));
    Soldier.Hips->SetRelativeRotation(FRotator::ZeroRotator);
    Soldier.Torso->SetRelativeRotation(AT4Torso);
    Soldier.Head->SetRelativeRotation(AT4Head);
    Soldier.Pack->SetRelativeLocation(StowedPack);
    Soldier.Pack->SetRelativeRotation(FQuat::Identity);
    Soldier.Weapon->SetRelativeLocation(CurM4Loc);
    Soldier.Weapon->SetRelativeRotation(CurM4Rot);
    Soldier.AT4TubeProp->SetRelativeLocation(CurAT4Loc);
    Soldier.AT4TubeProp->SetRelativeRotation(CurAT4Quat);
    [](USceneComponent* Comp, bool bVis) { if (Comp) Comp->SetVisibility(bVis, true); }(Soldier.AT4TubeProp, bShowAT4);

    // Athletic braced standing stance (matching reference photos 2 & 6: forward knee bent, rear leg planted firmly!)
    const double FrontThigh = FMath::Lerp(54.0, bBehindWall ? 18.0 : 22.0, RiseT);
    const double FrontShin = FMath::Lerp(-58.0, bBehindWall ? -20.0 : -24.0, RiseT);
    const double RearThigh = FMath::Lerp(-14.0, -18.0, RiseT);
    const double RearShin = FMath::Lerp(-52.0, -12.0, RiseT);
    Soldier.Thighs[0]->SetRelativeRotation(FRotator(FrontThigh, -10.0, -4.0));
    Soldier.Shins[0]->SetRelativeRotation(FRotator(FrontShin, 0.0, 0.0));
    Soldier.Thighs[1]->SetRelativeRotation(FRotator(RearThigh, 14.0, 5.0));
    Soldier.Shins[1]->SetRelativeRotation(FRotator(RearShin, 0.0, 0.0));
    PoseHandToTorsoPoint(Soldier, 0, LeftHand, LeftHint);
    PoseHandToTorsoPoint(Soldier, 1, RightHand, RightHint);
    ApplySmoothedPoseAndUpdateSkin(Soldier, DeltaSeconds, PoseMode_AT4Deploy, 22.0, 12.0, 0.24);
}

void AnimateSoldierHandGrenadeThrow(FRiverfrontSoldierVisual& Soldier, ARiverfrontEnvironment* Environment,
    const FQuat& Rotation, const FVector2D& WorldPos, double BaseHeight, double Facing, double ActorYawWorld,
    const FVector2D& HandGrenadeTargetWorld, double FragThrowPhase, bool bBehindWall, bool bThrowingSmoke, float DeltaSeconds)
{
    Soldier.bWallLullActive = false;
    Soldier.SeatedBlend = FMath::FInterpConstantTo(Soldier.SeatedBlend, 0.0, DeltaSeconds, 2.8);
    Soldier.PackDropBlend = FMath::FInterpConstantTo(Soldier.PackDropBlend, 0.0, DeltaSeconds, 3.2);
    const double StepHeight = Environment->SurfaceZ(WorldPos) - BaseHeight;
    Soldier.Root->SetRelativeLocation(FVector(Soldier.Placement.X, Soldier.Placement.Y, StepHeight) * Cm);
    const FVector2D ThrowDirW = (HandGrenadeTargetWorld - WorldPos).GetSafeNormal();
    const FVector ThrowDirL = Rotation.UnrotateVector(FVector(ThrowDirW.X, ThrowDirW.Y, 0.0));
    const double ThrowYaw = !ThrowDirW.IsNearlyZero()
        ? FMath::RadiansToDegrees(FMath::Atan2(ThrowDirL.Y, ThrowDirL.X)) : Facing;
    const double CurYaw = Soldier.Root->GetRelativeRotation().Yaw;
    const double NextThrowLocalYaw = TurnYawSmoothly(CurYaw, ThrowYaw, DeltaSeconds, 10.0, 320.0);
    Soldier.Root->SetRelativeRotation(FRotator(0.0, NextThrowLocalYaw, 0.0));
    Soldier.WorldPos = WorldPos;
    Soldier.WorldVel = FVector2D::ZeroVector;
    Soldier.MoveTurnBank = 0.0;
    Soldier.WorldYaw = FRotator::NormalizeAxis(ActorYawWorld + NextThrowLocalYaw);

    
    // Stay strictly crouched/kneeling behind cover (helmet stays BELOW the 120 cm wall crest — NEVER pop up into enemy fire!)
    // Only the throwing arm arcs above the top lip of the wall to lob the grenade cleanly over.
    const double LowHipZ = bBehindWall ? 48.0 : 72.0;
    const double HighHipZ = bBehindWall ? 55.0 : 78.0;
    double RiseT = 0.0;
    FRotator ThrowTorso(0.0, 0.0, 0.0);
    FRotator ThrowHead(0.0, 0.0, 0.0);
    FVector LeftHand(20.0, -4.0, 35.0);
    FVector RightHand(21.0, 5.0, 35.0);
    FVector LeftHint(-0.15, -0.65, -0.95);
    FVector RightHint(-0.15, 0.65, -0.95);

    if (FragThrowPhase < 0.40)
    {
        // Phase 1 (0.00..0.40): Pull safety pin low at chest while tightly crouched behind cover
        const double T = FMath::SmoothStep(0.0, 0.40, FragThrowPhase);
        const double Pull = FMath::Sin(T * UE_DOUBLE_PI);
        RiseT = 0.12 * T;
        ThrowTorso = FRotator((bBehindWall ? -16.0 : -10.0) + 3.0 * Pull, -6.0 * Pull, 0.0);
        ThrowHead = FRotator((bBehindWall ? -18.0 : -14.0) + 4.0 * T, 0.0, 0.0);
        LeftHand = FMath::Lerp(FVector(20.0, -3.0, 34.0), FVector(18.0, -14.0, 36.0), Pull);
        RightHand = FVector(21.0, 5.0, 34.0);
    }
    else if (FragThrowPhase < 0.85)
    {
        // Phase 2 (0.40..0.85): Stay crouched low behind wall, rotate shoulders back-right, cock arm behind shoulder
        const double T = FMath::SmoothStep(0.40, 0.85, FragThrowPhase);
        RiseT = FMath::Lerp(0.12, 1.0, T);
        ThrowTorso = FRotator(
            FMath::Lerp(bBehindWall ? -14.0 : -6.0, bBehindWall ? -5.0 : 10.0, T),
            FMath::Lerp(0.0, 32.0, T),
            FMath::Lerp(0.0, -7.0, T));
        ThrowHead = FRotator(
            FMath::Lerp(bBehindWall ? -14.0 : -6.0, bBehindWall ? -8.0 : 4.0, T),
            FMath::Lerp(0.0, -24.0, T), 0.0);
        LeftHand = FMath::Lerp(FVector(20.0, -6.0, 35.0), FVector(26.0, -14.0, bBehindWall ? 40.0 : 50.0), T);
        RightHand = FMath::Lerp(FVector(21.0, 6.0, 35.0), FVector(-12.0, 28.0, bBehindWall ? 62.0 : 66.0), T);
        LeftHint = FVector(0.0, -0.75, -0.80);
        RightHint = FVector(-0.35, 0.90, -0.25);
    }
    else if (FragThrowPhase < 1.00)
    {
        // Phase 3 (0.85..1.00): Whip throwing arm high over the wall crest while head & chest stay tucked behind cover!
        const double T = FMath::SmoothStep(0.85, 1.00, FragThrowPhase);
        const double Arc = FMath::Sin(T * UE_DOUBLE_PI);
        RiseT = 1.0;
        ThrowTorso = FRotator(
            FMath::Lerp(bBehindWall ? -5.0 : 10.0, bBehindWall ? -18.0 : -14.0, T),
            FMath::Lerp(32.0, -22.0, T),
            FMath::Lerp(-7.0, 6.0, T));
        ThrowHead = FRotator(
            FMath::Lerp(bBehindWall ? -8.0 : 4.0, bBehindWall ? -12.0 : 2.0, T),
            FMath::Lerp(-24.0, 18.0, T), 0.0);
        LeftHand = FMath::Lerp(FVector(26.0, -14.0, bBehindWall ? 40.0 : 50.0), FVector(12.0, -22.0, 26.0), T);
        RightHand = FMath::Lerp(FVector(-12.0, 28.0, bBehindWall ? 62.0 : 66.0), FVector(30.0, 10.0, bBehindWall ? 76.0 : 72.0), T)
            + FVector(0.0, 5.0 * Arc, 14.0 * Arc);
        RightHint = FVector(0.10, 0.82, 0.32);
    }
    else
    {
        // Phase 4 (1.00..1.35): Snap throwing arm right back down tight behind cover!
        const double T = FMath::SmoothStep(1.00, 1.35, FragThrowPhase);
        RiseT = 1.0 - T;
        ThrowTorso = FRotator(FMath::Lerp(bBehindWall ? -18.0 : -14.0, bBehindWall ? -14.0 : -10.0, T),
            FMath::Lerp(-22.0, 0.0, T), FMath::Lerp(6.0, 0.0, T));
        ThrowHead = FRotator(FMath::Lerp(bBehindWall ? -12.0 : 2.0, bBehindWall ? -10.0 : -4.0, T),
            FMath::Lerp(18.0, 0.0, T), 0.0);
        LeftHand = FMath::Lerp(FVector(12.0, -22.0, 26.0), FVector(22.0, -8.0, 30.0), T);
        RightHand = FMath::Lerp(FVector(30.0, 10.0, bBehindWall ? 76.0 : 72.0), FVector(22.0, 6.0, 30.0), T);
    }

    const double HipZ = FMath::Lerp(LowHipZ, HighHipZ, RiseT);
    // Keep hips tucked BACK behind the wall when in cover (never lunge forward over the barrier!)
    const double HipX = bBehindWall ? (-5.0 + 1.5 * RiseT) : (3.0 + 3.0 * RiseT);
    Soldier.Hips->SetRelativeLocation(FVector(HipX, 0.0, HipZ));
    Soldier.Hips->SetRelativeRotation(FRotator::ZeroRotator);
    Soldier.Torso->SetRelativeRotation(ThrowTorso);
    Soldier.Head->SetRelativeRotation(ThrowHead);
    Soldier.Pack->SetRelativeLocation(StowedPack);
    Soldier.Pack->SetRelativeRotation(FQuat::Identity);
    // Sling/tuck rifle neatly across left hip while throwing with right hand
    Soldier.Weapon->SetRelativeLocation(FVector(14.0, -15.0, 14.0));
    Soldier.Weapon->SetRelativeRotation(FRotator(-34.0, 52.0, 16.0));
    // Keep kneeling/crouched cover stance throughout the throw when behind a wall!
    const double FrontThigh = bBehindWall ? FMath::Lerp(84.0, 72.0, RiseT) : FMath::Lerp(34.0, 24.0, RiseT);
    const double FrontShin = bBehindWall ? FMath::Lerp(-88.0, -76.0, RiseT) : FMath::Lerp(-40.0, -28.0, RiseT);
    const double RearThigh = bBehindWall ? FMath::Lerp(-8.0, -12.0, RiseT) : FMath::Lerp(-18.0, -22.0, RiseT);
    const double RearShin = bBehindWall ? FMath::Lerp(-88.0, -80.0, RiseT) : FMath::Lerp(-28.0, -22.0, RiseT);
    Soldier.Thighs[0]->SetRelativeRotation(FRotator(FrontThigh, -8.0, -4.0));
    Soldier.Shins[0]->SetRelativeRotation(FRotator(FrontShin, 0.0, 0.0));
    Soldier.Thighs[1]->SetRelativeRotation(FRotator(RearThigh, 10.0, 4.0));
    Soldier.Shins[1]->SetRelativeRotation(FRotator(RearShin, 0.0, 0.0));
    PoseHandToTorsoPoint(Soldier, 0, LeftHand, LeftHint);
    PoseHandToTorsoPoint(Soldier, 1, RightHand, RightHint);
    [](USceneComponent* Comp, bool bVis) { if (Comp) Comp->SetVisibility(bVis, true); }(Soldier.HandGrenadeProp, !bThrowingSmoke && FragThrowPhase < 1.00);
    [](USceneComponent* Comp, bool bVis) { if (Comp) Comp->SetVisibility(bVis, true); }(Soldier.SmokeGrenadeProp, bThrowingSmoke && FragThrowPhase < 1.00);
    ApplySmoothedPoseAndUpdateSkin(Soldier, DeltaSeconds, PoseMode_FragThrow, 20.0, 12.0, 0.22);
}

ERiverfrontWallIdle UpdateSoldierCalmWallSchedule(FRiverfrontSoldierVisual& Soldier, const FRiverfrontSoldierSpec& Spec,
    int32 Index, bool bCalmAtWall, bool bLeaderDown, bool bMedicSlotDown,
    double Now, float DeltaSeconds, double& NextWallLullTransitionAt)
{
    ERiverfrontWallIdle EffectiveWallAct = Soldier.WallIdleActivity;
    // If Squad Leader (index 0) is down, a surviving rifleman/AR steps up to handle squad radio comms behind cover!
    if (Index == 4 && bLeaderDown)
    {
        EffectiveWallAct = ERiverfrontWallIdle::RadioCall;
    }
    else if (Index == 5 && bMedicSlotDown)
    {
        EffectiveWallAct = ERiverfrontWallIdle::EatMRE;
    }
    if (!bCalmAtWall)
    {
        Soldier.bWallLullActive = false;
        Soldier.WallLullStartAt = -1.0;
        Soldier.WallLullEndAt = -1.0;
        Soldier.WallSecurityNextAt = 0.0;
    }
    else
    {
        const ERiverfrontWallIdle AssignedAct = EffectiveWallAct;
        const bool bIsSecurityRole = AssignedAct == ERiverfrontWallIdle::CornerPeekWatch
            || AssignedAct == ERiverfrontWallIdle::WallOverwatch;

        if (!bIsSecurityRole)
        {
            if (Soldier.WallLullStartAt < 0.0)
            {
                // Calm ~10-second staggered cadence across the squad so one soldier transitions at a time!
                double BaseDelay = 2.5;
                if (AssignedAct == ERiverfrontWallIdle::BinoScan) BaseDelay = 2.5;
                else if (AssignedAct == ERiverfrontWallIdle::RadioCall) BaseDelay = 12.5;
                else if (AssignedAct == ERiverfrontWallIdle::EatMRE) BaseDelay = 22.5;
                else if (AssignedAct == ERiverfrontWallIdle::CanteenDrink) BaseDelay = 32.5;
                else if (AssignedAct == ERiverfrontWallIdle::BackToWallSmoke) BaseDelay = 42.5;
                else if (AssignedAct == ERiverfrontWallIdle::CleanRifle) BaseDelay = 52.5;
                else BaseDelay = 62.5;
                Soldier.WallLullStartAt = Now + BaseDelay + Soldier.WanderRandom.FRandRange(0.0f, 1.8f);
                Soldier.bWallLullActive = false;
            }
            else if (!Soldier.bWallLullActive && Now >= Soldier.WallLullStartAt && Now >= NextWallLullTransitionAt)
            {
                // Begin finite personal activity & enforce ~10s squad-wide pacing before the next soldier transitions!
                Soldier.bWallLullActive = true;
                NextWallLullTransitionAt = Now + Soldier.WanderRandom.FRandRange(8.8f, 11.5f);
                const double BreakLen = (AssignedAct == ERiverfrontWallIdle::BinoScan || AssignedAct == ERiverfrontWallIdle::RadioCall)
                    ? Soldier.WanderRandom.FRandRange(10.5f, 14.0f)
                    : (AssignedAct == ERiverfrontWallIdle::BackToWallSmoke || AssignedAct == ERiverfrontWallIdle::CanteenDrink
                        ? Soldier.WanderRandom.FRandRange(13.5f, 18.0f)
                        : Soldier.WanderRandom.FRandRange(18.0f, 24.0f));
                Soldier.WallLullEndAt = Now + BreakLen;
            }
            else if (Soldier.bWallLullActive && Now >= Soldier.WallLullEndAt)
            {
                // Finish activity, stow gear, and hold combat watch for a while before taking another break!
                Soldier.bWallLullActive = false;
                Soldier.WallLullStartAt = Now + Soldier.WanderRandom.FRandRange(22.0f, 36.0f);
            }
        }
        else
        {
            Soldier.bWallLullActive = false;
        }

        // Unhurried security peek timer for corner-leaners, wall overwatchers, and break-takers while on watch!
        if (Soldier.WallSecurityNextAt <= 0.0)
        {
            Soldier.bWallSecurityPeeking = (Index % 2 == 0);
            Soldier.WallSecurityNextAt = Now + 1.8 + (Index % 5) * 1.4 + Soldier.WanderRandom.FRandRange(0.5f, 2.2f);
        }
        else if (Now >= Soldier.WallSecurityNextAt)
        {
            Soldier.bWallSecurityPeeking = !Soldier.bWallSecurityPeeking;
            Soldier.WallSecurityNextAt = Now + (Soldier.bWallSecurityPeeking
                ? Soldier.WanderRandom.FRandRange(4.8f, 7.6f)
                : Soldier.WanderRandom.FRandRange(5.0f, 9.2f));
        }
        Soldier.WallSecurityBlend = FMath::FInterpConstantTo(Soldier.WallSecurityBlend,
            (!Soldier.bWallLullActive && Soldier.bWallSecurityPeeking) ? 1.0 : 0.0, DeltaSeconds, 1.4);

        // Periodic behind-cover rifle optics spotting: while peeking over cover or around a corner,
        // soldiers smoothly shoulder their rifle and scan downrange through their optic like binoculars!
        const bool bCanOpticWatch = !Soldier.bWallLullActive && Soldier.bWallSecurityPeeking
            && Soldier.WallSecurityBlend > 0.42 && Spec.Weapon != ERiverfrontSquadWeapon::RPG;
        if (!bCanOpticWatch)
        {
            Soldier.bWallOpticAiming = false;
            Soldier.WallOpticNextAt = 0.0;
        }
        else if (Soldier.WallOpticNextAt <= 0.0)
        {
            Soldier.bWallOpticAiming = true;
            Soldier.WallOpticNextAt = Now + Soldier.WanderRandom.FRandRange(2.8f, 4.8f);
        }
        else if (Now >= Soldier.WallOpticNextAt)
        {
            Soldier.bWallOpticAiming = !Soldier.bWallOpticAiming;
            Soldier.WallOpticNextAt = Now + (Soldier.bWallOpticAiming
                ? Soldier.WanderRandom.FRandRange(2.8f, 4.6f)
                : Soldier.WanderRandom.FRandRange(1.6f, 2.8f));
        }
        Soldier.WallOpticBlend = FMath::FInterpConstantTo(Soldier.WallOpticBlend,
            (bCanOpticWatch && Soldier.bWallOpticAiming) ? 1.0 : 0.0, DeltaSeconds,
            Soldier.bWallOpticAiming ? 2.4 : 2.1);
    }
    return EffectiveWallAct;
}
}

void ARiverfrontUnit::AnimateSquad(double Now, float DeltaSeconds, bool bMoving)
{
    if (HouseFloor == 2 && IsAlive()) UpdateRoofWatch(Now);
    const bool bHasLiveAutoTarget = AutoEngagementTarget.IsValid() && AutoEngagementTarget->IsAlive() && !AutoEngagementTarget->IsWiped();
    const bool bAlert = !IsMortar() && (IsGarrisoned() || bBoundingOverwatch || bFlankTeamSplit
        || Now < AlertUntil || IsSuppressed(Now) || IsSuppressingFire(Now) || bCasualtyPerimeterActive
        || IsAnySoldierInMelee() || Now < FlankBurstUntil
        || (AttackTarget && AttackTarget->IsAlive()) || bHasLiveAutoTarget);
    if (!bIdleSinceInitialized)
    {
        bIdleSinceInitialized = true;
        IdleSince = Now;
        ActiveIdleRestSoldier = INDEX_NONE;
        NextIdleRestAt = Now + FMath::FRandRange(30.0f, 55.0f);
        IdleRestEndAt = 0.0;
    }
    if (bMoving || bAlert)
    {
        IdleSince = Now;
        NextWallLullTransitionAt = Now + 2.5;
        ActiveIdleRestSoldier = INDEX_NONE;
        NextIdleRestAt = Now + FMath::FRandRange(30.0f, 55.0f);
        IdleRestEndAt = 0.0;
    }
    const double IdleAge = FMath::Max(0.0, Now - IdleSince);

    // Idle lying-down scheduler (strictly non-combat RestBlend; combat ProneBlend is unchanged):
    // Wait a random 30s+ of continuous idle before allowing at most 1 healthy US soldier to rest at a time.
    if (!bMoving && !bAlert && Side == ERiverfrontSide::Allied && !IsMortar())
    {
        auto IsEligibleForIdleRest = [this, Now](int32 Idx) -> bool
        {
            if (!Soldiers.IsValidIndex(Idx))
            {
                return false;
            }
            const FRiverfrontSoldierSpec& SSpec = GetSoldierSpec(Idx);
            if (SSpec.Role == ERiverfrontSquadRole::SquadLeader || SSpec.Role == ERiverfrontSquadRole::TeamLeader)
            {
                return false;
            }
            const FRiverfrontSoldierVisual& S = Soldiers[Idx];
            if (S.Health != ERiverfrontSoldierHealth::Healthy || S.bInMelee || S.WallIdleBlend > 0.1 || S.bWanderWalking)
            {
                return false;
            }
            if (bRenderingAid && (Idx == AidMedicIndex || Idx == AidPatientIndex))
            {
                return false;
            }
            if (IsSoldierBusyThrowing(Idx, Now) || IsSoldierBusyAT4(Idx, Now))
            {
                return false;
            }
            return true;
        };

        if (ActiveIdleRestSoldier != INDEX_NONE)
        {
            if (Now >= IdleRestEndAt || !IsEligibleForIdleRest(ActiveIdleRestSoldier))
            {
                ActiveIdleRestSoldier = INDEX_NONE;
                NextIdleRestAt = Now + FMath::FRandRange(30.0f, 60.0f);
                IdleRestEndAt = 0.0;
            }
        }
        else if (IdleAge >= 30.0 && Now >= NextIdleRestAt)
        {
            TArray<int32, TInlineAllocator<RiverfrontSquadSize>> Candidates;
            for (int32 SIdx = 0; SIdx < Soldiers.Num(); ++SIdx)
            {
                if (IsEligibleForIdleRest(SIdx))
                {
                    Candidates.Add(SIdx);
                }
            }
            if (!Candidates.IsEmpty())
            {
                ActiveIdleRestSoldier = Candidates[FMath::RandHelper(Candidates.Num())];
                const double RestDuration = FMath::FRandRange(20.0f, 38.0f);
                IdleRestEndAt = Now + RestDuration;
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_IDLE_REST squad=%s soldier=%d idle_age=%.1fs duration=%.1fs"),
                    *GetCallsign(), ActiveIdleRestSoldier, IdleAge, RestDuration);
            }
            else
            {
                NextIdleRestAt = Now + FMath::FRandRange(12.0f, 22.0f);
            }
        }
    }
    const FQuat Rotation = GetActorQuat();
    FVector2D ThreatDir = FVector2D::ZeroVector;
    if (AttackTarget && AttackTarget->IsAlive())
    {
        const FVector2D ToTarget = AttackTarget->GetGroundPosition() - GroundPosition;
        if (!ToTarget.IsNearlyZero())
        {
            ThreatDir = ToTarget.GetSafeNormal();
        }
    }
    else if (bHasOrderedCoverFacing && !OrderedCoverFacingDir.IsNearlyZero())
    {
        ThreatDir = OrderedCoverFacingDir.GetSafeNormal();
    }
    else if (!CoverThreatHint.IsNearlyZero())
    {
        ThreatDir = CoverThreatHint.GetSafeNormal();
    }
    if (!bMoving && !AttackTarget && !ThreatDir.IsNearlyZero() && (bHasOrderedCoverFacing || !CoverThreatHint.IsNearlyZero()))
    {
        const double TargetAimYaw = FMath::RadiansToDegrees(FMath::Atan2(ThreatDir.Y, ThreatDir.X));
        AimYaw = FMath::FixedTurn(AimYaw, TargetAimYaw, 180.0 * DeltaSeconds);
    }
    const double Facing = FRotator::NormalizeAxis(AimYaw - GetActorRotation().Yaw);
    const FVector Aim = FRotator(0, AimYaw, 0).Vector();
    if (ThreatDir.IsNearlyZero())
    {
        ThreatDir = FVector2D(Aim.X, Aim.Y).GetSafeNormal();
    }
    const double BaseHeight = GetActorLocation().Z / Cm;

    // Pre-check if either fireteam (or the stationary squad) is anchored next to a directional cover wall
    // so soldiers stack cleanly & evenly along the concrete barrier instead of piling onto one corner!
    struct FTeamWallStack
    {
        bool bHasWall = false;
        bool bIsBuildingWall = false;
        FVector2D SafeCenter = FVector2D::ZeroVector;
        FVector2D SafeNormal = FVector2D::ZeroVector;
        FVector2D AlongWall = FVector2D::ZeroVector;
        double WallLen = 0.0;
    };
    FTeamWallStack TeamWalls[2];
    const bool bApproachingCover = bMoving && !bBoundingOverwatch && bHasOrderedCoverFacing
        && !bOrderedNaturalCover && !Path.IsEmpty() && NextPoint == Path.Num() - 1
        && FVector2D::DistSquared(GroundPosition, Path.Last()) < FMath::Square(6.0);
    if (!IsMortar())
    {
        for (int32 T = 0; T < 2; ++T)
        {
            const ERiverfrontTeam TeamEnum = (T == 0) ? ERiverfrontTeam::Alpha : ERiverfrontTeam::Bravo;
            const bool bTeamMoving = (bBoundingOverwatch || bFlankTeamSplit) ? IsTeamCurrentlyMoving(TeamEnum) : bMoving;
            if (!bTeamMoving || bApproachingCover)
            {
                const FVector2D Anchor = (bBoundingOverwatch || bFlankTeamSplit) ? GetEffectiveTeamAnchor(TeamEnum)
                    : (bApproachingCover ? Path.Last() : GroundPosition);
                FBox2D Barrier;
                TeamWalls[T].bHasWall = Environment->FindCoverWallNear(Anchor, ThreatDir, Barrier,
                    TeamWalls[T].SafeCenter, TeamWalls[T].SafeNormal, TeamWalls[T].AlongWall, TeamWalls[T].WallLen);
                if (!TeamWalls[T].bHasWall)
                {
                    FBox2D Building;
                    if (Environment->FindBuildingWallNear(Anchor, Anchor, Building,
                        TeamWalls[T].SafeNormal, TeamWalls[T].AlongWall, TeamWalls[T].SafeCenter, TeamWalls[T].WallLen))
                    {
                        TeamWalls[T].bHasWall = true;
                        TeamWalls[T].bIsBuildingWall = true;
                    }
                }
            }
        }
    }

    // Reserve low-cover positions in world space before steering. Include both
    // fireteams and other squads, even while their owners are still approaching.
    auto WallFor = [&](int32 I) -> const FTeamWallStack&
    {
        return TeamWalls[GetSoldierSpec(I).Team == ERiverfrontTeam::Alpha ? 0 : 1];
    };
    // Keep each order tied to its original face, but let the firing line extend
    // in either direction along reachable, parallel sections of the same wall.
    using FWallLine = TArray<FTeamWallStack, TInlineAllocator<4>>;
    FWallLine Lines[2];
    for (int32 T = 0; T < 2; ++T)
    {
        const auto& Main = TeamWalls[T];
        if (!Main.bHasWall || Main.bIsBuildingWall) continue;
        if (T && Main.SafeCenter.Equals(TeamWalls[0].SafeCenter, 0.05))
        {
            Lines[T] = Lines[0];
            continue;
        }
        auto& Line = Lines[T];
        Line.Add(Main);
        for (const FBox2D& Box : Environment->GetLowCoverBounds())
        {
            const FVector2D Delta = Box.GetCenter() - Main.SafeCenter;
            if (Delta.SizeSquared() > 14.0 * 14.0) continue;
            const double Thickness = FMath::Abs(FVector2D::DotProduct(Box.GetSize(), Main.SafeNormal));
            const double Length = FVector2D::DotProduct(Box.GetSize(), Main.AlongWall);
            if (Length < 1.35) continue;
            const FVector2D Center = Box.GetCenter() + Main.SafeNormal * (Thickness * 0.5 + (Thickness >= 1.5 ? 0.86 : 0.64));
            const double SpanOffset = FMath::Abs(FVector2D::DotProduct(Delta, Main.AlongWall));
            const double Gap = SpanOffset - (Main.WallLen + Length) * 0.5;
            if (Gap < -0.25 || Gap > 6.0 || SpanOffset > 11.5
                || FMath::Abs(FVector2D::DotProduct(Center - Main.SafeCenter, Main.SafeNormal)) > 1.8) continue;
            const FVector2D Apron = Main.SafeNormal * 1.9;
            if (!Environment->CanTraverse(Main.SafeCenter + Apron, Center + Apron, 0.18f)) continue;
            FTeamWallStack Neighbor = Main;
            Neighbor.SafeCenter = Center;
            Neighbor.WallLen = Length;
            Line.Add(Neighbor);
        }
        Line.Sort([&](const FTeamWallStack& A, const FTeamWallStack& B)
        {
            return (A.SafeCenter - Main.SafeCenter).SizeSquared() < (B.SafeCenter - Main.SafeCenter).SizeSquared();
        });
    }
    // Dedicated 2-man Sniper Team hide placement: keep Marksman & Spotter shoulder-to-shoulder beside each other,
    // never spreading along multi-section infantry wall lines or splitting into separate front/rear ranks!
    TArray<int32, TInlineAllocator<12>> Unassigned;
    if (IsSniperTeam())
    {
        const auto& Wall = TeamWalls[0];
        if (!bMoving && Wall.bHasWall && !Wall.bIsBuildingWall)
        {
            const double PairHalfSpan = FMath::Min(0.58, FMath::Max(0.48, Wall.WallLen * 0.35));
            for (int32 I = 0; I < Soldiers.Num(); ++I)
            {
                auto& S = Soldiers[I];
                if (S.IsDown() || S.bEvacuated || S.bCapturedByEnemy)
                {
                    S.CoverSlot.Reset();
                    continue;
                }
                const double SideSign = (I == 0) ? -1.0 : 1.0;
                const double Depth = (I == 0) ? -0.12 : 0.16;
                const FVector2D Slot = Wall.SafeCenter + Wall.AlongWall * (SideSign * PairHalfSpan) + Wall.SafeNormal * Depth;
                if (Environment->CanMoveTo(Slot, 0.16f))
                {
                    S.CoverSlot = Slot;
                    S.CoverFace = Wall.SafeCenter;
                    S.bFrontRank = true;
                    S.CoverEdge = 0.0;
                }
                else
                {
                    S.CoverSlot.Reset();
                }
            }
        }
        else
        {
            for (auto& S : Soldiers)
            {
                S.CoverSlot.Reset();
            }
        }
    }
    else
    {
    for (int32 I = 0; I < Soldiers.Num(); ++I)
    {
        auto& S = Soldiers[I];
        const auto& Wall = WallFor(I);
        if (S.bHasAngleSlot || !Wall.bHasWall || Wall.bIsBuildingWall || S.IsDown() || S.bEvacuated || S.bCapturedByEnemy)
        {
            S.CoverSlot.Reset();
            continue;
        }
        const auto& Line = Lines[GetSoldierSpec(I).Team == ERiverfrontTeam::Alpha ? 0 : 1];
        if (!S.CoverSlot || !Line.ContainsByPredicate([&](const FTeamWallStack& Face)
            { return S.CoverFace.Equals(Face.SafeCenter, 0.05); })
            || !Environment->CanMoveTo(*S.CoverSlot, 0.18f))
        {
            S.CoverSlot.Reset();
            Unassigned.Add(I);
        }
        else if (!S.bFrontRank && FMath::FloorToInt(Now) != FMath::FloorToInt(Now - DeltaSeconds))
        {
            // Keep the rear reservation unless a better position has opened.
            Unassigned.Add(I);
        }
    }
    }
    if (!Unassigned.IsEmpty())
    {
        TArray<FVector2D> Occupied;
        if (Environment)
        {
            for (const TWeakObjectPtr<ARiverfrontUnit>& WeakOther : Environment->GetRegisteredUnits())
            {
                const ARiverfrontUnit* OtherUnit = WeakOther.Get();
                if (!OtherUnit || !OtherUnit->IsInfantry() || !OtherUnit->IsAlive() || OtherUnit->IsEmbarked()) continue;
                for (const auto& Other : OtherUnit->Soldiers)
                {
                    if (Other.bHasAngleSlot && !Other.IsDown()) Occupied.Add(Other.AngleSlotWorld);
                    else if (Other.CoverSlot) Occupied.Add(*Other.CoverSlot);
                    else if (Other.IsDown() && !Other.bEvacuated) Occupied.Add(Other.DownWorldPos);
                }
            }
        }
        for (int32 Row = 0; Row < 10 && !Unassigned.IsEmpty(); ++Row)
        {
            if (Row == 1) Unassigned.RemoveAll([&](int32 I) { return Soldiers[I].CoverSlot.IsSet(); });
            for (int32 T = 0; T < 2; ++T)
            {
                const auto& Line = Lines[T];
                if (Line.IsEmpty() || (T && TeamWalls[0].SafeCenter.Equals(TeamWalls[T].SafeCenter, 0.05))) continue;
                for (const auto& Wall : Line)
                {
                    if (Row > 0 && &Wall != &Line[0]) break;
                    constexpr double FrontPitch = 0.95; // above the 0.92 m separation constraint
                    const int32 Front = FMath::Max(1, FMath::FloorToInt((Wall.WallLen - 0.64) / FrontPitch) + 1);
                    // Prone soldiers need room for their full body. Offset successive
                    // support ranks so a rifle never points straight into a pair of boots.
                    const int32 Count = Row == 0 ? Front : FMath::Max(3, FMath::FloorToInt(Wall.WallLen / 1.65));
                    const double Pitch = Row == 0 ? FrontPitch : 1.70;
                    const double Stagger = Row == 0 ? 0.0 : (Row % 2 ? -0.42 : 0.42);
                    for (int32 Col = 0; Col < Count; ++Col)
                    {
                        const double Offset = (Col - 0.5 * (Count - 1)) * Pitch + Stagger;
                        const double Depth = Row == 0 ? -0.12 : 2.25 * Row + 0.16 * FMath::Abs(Offset);
                        const FVector2D Slot = Wall.SafeCenter + Wall.AlongWall * Offset + Wall.SafeNormal * Depth;
                        if (Occupied.ContainsByPredicate([&](FVector2D P)
                            { return FVector2D::DistSquared(P, Slot) < FMath::Square(0.94); })
                            || !Environment->CanMoveTo(Slot, 0.18f)
                            || (Row > 0 && !Environment->CanTraverse(Slot, Slot + Wall.SafeNormal * 1.15, 0.14f))) continue;

                        if (Row == 0 && !Environment->HasClearShot(Slot, AttackTarget && AttackTarget->IsAlive()
                            ? AttackTarget->GetGroundPosition() : Slot + ThreatDir * 8.0)) continue;
                        // Prefer the nearest incoming soldier, not an arbitrary roster
                        // index on the other flank. Never reshuffle the settled ranks.
                        int32 Best = INDEX_NONE;
                        double BestCost = TNumericLimits<double>::Max();
                        for (int32 I : Unassigned)
                        {
                            if (!WallFor(I).SafeCenter.Equals(TeamWalls[T].SafeCenter, 0.05)) continue;
                            const FVector2D From = GetSoldierWorldPos2D(I);
                            const double Cost = FVector2D::DistSquared(From, Slot);
                            if (Cost < BestCost) { BestCost = Cost; Best = I; }
                        }
                        if (Best == INDEX_NONE) break;
                        auto& Assigned = Soldiers[Best];
                        Assigned.CoverSlot = Slot;
                        Assigned.CoverFace = Wall.SafeCenter;
                        Assigned.bFrontRank = Row == 0;
                        // A seam between two sections is not an exposed corner.
                        Assigned.CoverEdge = Row == 0 && Front > 1 && (Col == 0 || Col == Count - 1)
                            && !Line.ContainsByPredicate([&](const FTeamWallStack& Other)
                            {
                                const double Along = FVector2D::DotProduct(Other.SafeCenter - Wall.SafeCenter, Wall.AlongWall);
                                return Along * FMath::Sign(Offset) > 0 && FMath::Abs(Along) < (Other.WallLen + Wall.WallLen) * 0.5 + 1.0;
                            }) ? FMath::Sign(Offset) : 0.0;
                        Occupied.Add(Slot);
                        Unassigned.RemoveSingleSwap(Best);
                    }
                }
            }
        }
    }

    // Real-time tangential steering around teammates & downed casualties so walking/limping soldiers curve cleanly around each other!
    auto SteerAroundSoldiers = [&](int32 SelfIdx, FVector2D SelfWorld, FVector2D DesiredDir, int32 IgnoreIdx, FVector2D WallOutNormal) -> FVector2D
    {
        FVector2D Steer = DesiredDir;
        for (int32 O = 0; O < Soldiers.Num(); ++O)
        {
            if (O == SelfIdx || O == IgnoreIdx || !Soldiers[O].Root) continue;
            const FVector2D OWorld = GetSoldierWorldPos2D(O);
            const FVector2D ToO = OWorld - SelfWorld;
            const double Dist = ToO.Size();
            const double MaxCheck = Soldiers[O].bInMelee ? 2.50 : 2.10;
            if (Dist < 0.05 || Dist > MaxCheck) continue;
            const double Fwd = FVector2D::DotProduct(ToO, DesiredDir);
            if (Fwd < -0.25 || Fwd > MaxCheck) continue;
            const FVector2D Right(-DesiredDir.Y, DesiredDir.X);
            const double Lat = FVector2D::DotProduct(ToO, Right);
            const double AvoidRadius = Soldiers[O].bInMelee ? 1.75 : (Soldiers[O].IsDown() ? 1.15 : 1.05);
            if (FMath::Abs(Lat) < AvoidRadius)
            {
                double SideSign = (Lat >= 0.0) ? -1.0 : 1.0;
                // Near a cover wall, prefer steering OUTWARD into the open grass instead of squeezing against the concrete!
                if (!WallOutNormal.IsNearlyZero())
                {
                    const double OutDot = FVector2D::DotProduct(Right, WallOutNormal);
                    if (FMath::Abs(OutDot) > 0.25)
                    {
                        SideSign = (OutDot > 0.0) ? 1.0 : -1.0;
                    }
                }
                const double Closeness = (1.0 - FMath::Abs(Lat) / AvoidRadius) * FMath::Clamp(1.15 - Fwd / 2.0, 0.2, 1.0);
                Steer += Right * (SideSign * Closeness * 2.1);
                if (Dist < 0.95)
                {
                    Steer -= (ToO / Dist) * ((0.95 - Dist) * 2.5);
                }
            }
        }
        const FVector2D Norm = Steer.GetSafeNormal();
        return Norm.IsNearlyZero() ? DesiredDir : Norm;
    };

    int32 VaultingNowCount = 0;
    int32 VaultApproachCount = 0;
    for (const FRiverfrontSoldierVisual& S : Soldiers)
    {
        if (!S.IsDown() && S.bVaulting)
        {
            ++VaultingNowCount;
        }
    }
    const FVector2D SquadFinalDestWorld = (!Path.IsEmpty() && NextPoint < Path.Num())
        ? Path.Last()
        : (bBoundingOverwatch ? BoundTeamTarget : GroundPosition);

    TArray<FVector2D> ClaimedNaturalSpots;
    for (int32 Index = 0; Index < Soldiers.Num(); ++Index)
    {
        FRiverfrontSoldierVisual& Soldier = Soldiers[Index];
        const FRiverfrontSoldierSpec& Spec = GetSoldierSpec(Index);
        Soldier.Hands[0].Target = Soldier.Hands[1].Target = 0.0;
        if (Soldier.RifleSling) Soldier.RifleSling->SetVisibility(false, true);
        if (Soldier.Hands[0].Palm != INDEX_NONE) Soldier.Head->SetRelativeLocation(FVector(1.8, 0, 57));
        Soldier.TriggerCurl = 1.0 - FMath::SmoothStep(0.055, 0.18, Now - Soldier.LastShotAt);

        // Hide temporary handheld/lull props by default; keep applied casualty dressings & wound blood stains visible!
        auto SetVis = [](USceneComponent* Comp, bool bVis) { if (Comp) Comp->SetVisibility(bVis, true); };
        const bool bShowDressing = Soldier.bDressingApplied && Soldier.IsWounded();
        SetVis(Soldier.TourniquetProp, bShowDressing && Soldier.InjuryType == ERiverfrontInjuryType::LimbTourniquet);
        SetVis(Soldier.ChestSealProp, bShowDressing && Soldier.InjuryType == ERiverfrontInjuryType::ChestSeal);
        SetVis(Soldier.BandageProp, bShowDressing && Soldier.InjuryType == ERiverfrontInjuryType::FieldBandage);

        const bool bShowBloodStain = Soldier.IsWounded() || Soldier.IsKilled();
        ERiverfrontInjuryType StainSite = Soldier.InjuryType;
        if (bShowBloodStain && StainSite == ERiverfrontInjuryType::None)
        {
            StainSite = (Index % 3 == 0) ? ERiverfrontInjuryType::ChestSeal
                : ((Index % 3 == 1) ? ERiverfrontInjuryType::LimbTourniquet : ERiverfrontInjuryType::FieldBandage);
        }
        const double StainScale = Soldier.IsDown() ? 1.12 : 0.96;
        SetVis(Soldier.LegBloodStainProp, bShowBloodStain && StainSite == ERiverfrontInjuryType::LimbTourniquet);
        SetVis(Soldier.ChestBloodStainProp, bShowBloodStain && StainSite == ERiverfrontInjuryType::ChestSeal);
        SetVis(Soldier.ArmBloodStainProp, bShowBloodStain && StainSite == ERiverfrontInjuryType::FieldBandage);
        if (Soldier.LegBloodStainProp && bShowBloodStain && StainSite == ERiverfrontInjuryType::LimbTourniquet)
        {
            Soldier.LegBloodStainProp->SetRelativeScale3D(FVector(StainScale));
        }
        if (Soldier.ChestBloodStainProp && bShowBloodStain && StainSite == ERiverfrontInjuryType::ChestSeal)
        {
            Soldier.ChestBloodStainProp->SetRelativeScale3D(FVector(StainScale));
        }
        if (Soldier.ArmBloodStainProp && bShowBloodStain && StainSite == ERiverfrontInjuryType::FieldBandage)
        {
            Soldier.ArmBloodStainProp->SetRelativeScale3D(FVector(StainScale));
        }

        // Keep any existing ground blood pool strictly locked in world space on the grass (even after soldier stands up!)
        if (Soldier.BloodPoolProp)
        {
            if (Soldier.bHasBloodPool && Soldier.BloodPoolScale > 0.01)
            {
                const double PoolZ = Environment->SurfaceZ(Soldier.BloodPoolWorldPos);
                Soldier.BloodPoolProp->SetWorldLocationAndRotation(
                    FVector(Soldier.BloodPoolWorldPos.X * Cm, Soldier.BloodPoolWorldPos.Y * Cm, PoolZ * Cm + 0.5),
                    FRotator(0.0, Soldier.BloodPoolYaw, 0.0));
                Soldier.BloodPoolProp->SetWorldScale3D(FVector(Soldier.BloodPoolScale, Soldier.BloodPoolScale, 1.0));
                SetVis(Soldier.BloodPoolProp, true);
            }
            else
            {
                SetVis(Soldier.BloodPoolProp, false);
            }
        }

        SetVis(Soldier.MedicTourniquetProp, false);
        SetVis(Soldier.MedicChestSealProp, false);
        SetVis(Soldier.MedicBandageProp, false);
        SetVis(Soldier.CigaretteProp, false);
        SetVis(Soldier.SmokePuffProp, false);
        SetVis(Soldier.SpareMagProp, false);
        SetVis(Soldier.CleanRagProp, false);
        SetVis(Soldier.CanteenProp, false);
        SetVis(Soldier.BinocularsProp, false);
        SetVis(Soldier.RadioHandsetProp, false);
        SetVis(Soldier.MrePouchProp, false);
        SetVis(Soldier.MreSpoonProp, false);
        SetVis(Soldier.HandGrenadeProp, false);
        SetVis(Soldier.SmokeGrenadeProp, false);
        SetVis(Soldier.MeleeKnifeProp, false);
        SetVis(Soldier.MeleeSidearmProp, false);
        SetVis(Soldier.MeleeKnucklesProp, false);
        SetVis(Soldier.MeleeBayonetProp, false);
        if (Soldier.AT4TubeProp)
        {
            Soldier.AT4TubeProp->SetRelativeLocation(StowedAT4Loc);
            Soldier.AT4TubeProp->SetRelativeRotation(StowedAT4Rot);
            SetVis(Soldier.AT4TubeProp, AT4Count > 0);
        }
        if (IsMortar())
        {
            const int32 CrewRole = Index % 3;
            const double DP = MortarDeployProgress;
            const bool bCarryPiece = !Soldier.IsDown() && (
                (CrewRole == 0 && DP < 0.88) ||
                (CrewRole == 1 && DP < 0.56) ||
                (CrewRole == 2 && DP < 0.22));
            SetVis(Soldier.MortarCarryPrimaryProp, bCarryPiece);
            SetVis(Soldier.MortarCarrySecondaryProp, bCarryPiece);
        }

        // Evacuated or enemy-captured soldiers are no longer on the battlefield!
        if (Soldier.bEvacuated || Soldier.bCapturedByEnemy)
        {
            if (Soldier.Root) Soldier.Root->SetVisibility(false, true);
            continue;
        }

        // Taliban body-snatch drag animation: fighter slings AK across back, leans forward, and hauls fallen US soldier!
        if (Soldier.bDraggingEnemyBody && !Soldier.IsDown() && !Soldier.bInMelee)
        {
            Soldier.bVaulting = false;
            const double DragZ = Environment->SurfaceZ(Soldier.WorldPos);
            Soldier.Root->SetWorldLocationAndRotation(
                FVector(Soldier.WorldPos.X * Cm, Soldier.WorldPos.Y * Cm, DragZ * Cm),
                FRotator(0.0, Soldier.WorldYaw, 0.0));
            const double HaulWave = FMath::Sin(Now * 9.0 + Soldier.Phase);
            Soldier.Hips->SetRelativeLocation(FVector(0.0, 0.0, 74.0 + FMath::Abs(HaulWave) * 3.5));
            Soldier.Hips->SetRelativeRotation(FRotator::ZeroRotator);
            Soldier.Torso->SetRelativeRotation(FRotator(-28.0, HaulWave * 7.0, 0.0));
            Soldier.Head->SetRelativeRotation(FRotator(18.0, -HaulWave * 6.0, 0.0));
            Soldier.Pack->SetRelativeLocation(StowedPack);
            Soldier.Pack->SetRelativeRotation(FQuat::Identity);
            // Sling rifle across back while both hands haul the fallen US soldier behind him
            Soldier.Weapon->SetRelativeLocation(FVector(-16.0, 12.0, 26.0));
            Soldier.Weapon->SetRelativeRotation(FRotator(72.0, -24.0, 0.0));
            Soldier.Thighs[0]->SetRelativeRotation(FRotator(28.0 * HaulWave + 14.0, -6.0, 0.0));
            Soldier.Shins[0]->SetRelativeRotation(FRotator(-34.0 - 18.0 * FMath::Max(0.0, -HaulWave), 0.0, 0.0));
            Soldier.Thighs[1]->SetRelativeRotation(FRotator(-28.0 * HaulWave + 14.0, 6.0, 0.0));
            Soldier.Shins[1]->SetRelativeRotation(FRotator(-34.0 - 18.0 * FMath::Max(0.0, HaulWave), 0.0, 0.0));
            PoseHandToTorsoPoint(Soldier, 0, FVector(-26.0, -14.0, 4.0), FVector(-14.0, -24.0, -8.0));
            PoseHandToTorsoPoint(Soldier, 1, FVector(-26.0, 14.0, 4.0), FVector(-14.0, 24.0, -8.0));
            SyncSoldierPoseFromComponents(Soldier, PoseMode_MainMove);
            continue;
        }

        // Anatomically grounded Incapacitated (wounded on ground) AND Killed animations anchored at world fall spot!
        if (Soldier.IsDown())
        {
            Soldier.bVaulting = false;
            const double FallAge = FMath::Max(0.0, Now - Soldier.DownAt);
            const double Sign = Soldier.DownSideSign;
            const bool bWasProne = Soldier.DownStartProne > 0.55;
            const bool bWasLow = Soldier.DownStartHipZ < 68.0;

            // Keep slide subtle and obstacle-safe so bodies never slide through concrete walls (skip slide if actively dragged!)
            const double MaxSlide = Soldier.bBeingDraggedByEnemy ? 0.0 : (bWasProne ? 0.08 : (Soldier.bKilledByBlast ? 0.65 : (bWasLow ? 0.22 : 0.36)));
            const double SlideT = FMath::SmoothStep(0.0, 0.42, FallAge);
            FVector2D FallPos = Soldier.DownWorldPos;
            const FVector2D SlideCand = Soldier.DownWorldPos + Soldier.KnockbackDir * (MaxSlide * SlideT);
            if (!Soldier.bBeingDraggedByEnemy && Environment->CanMoveTo(SlideCand, 0.24f))
            {
                FallPos = SlideCand;
            }
            const double FallZ = Environment->SurfaceZ(FallPos) + Soldier.CurrentElevM;
            const FVector WorldFall(FallPos.X * Cm, FallPos.Y * Cm, FallZ * Cm);
            const double YawDrift = Sign * (bWasProne ? 6.0 : 16.0) * FMath::SmoothStep(0.08, 0.70, FallAge);
            Soldier.Root->SetWorldLocationAndRotation(WorldFall, FRotator(0.0, Soldier.DownYaw + YawDrift, 0.0));

            double HipHeight = 14.0;
            FRotator HipsRot = FRotator::ZeroRotator;
            FRotator TorsoRot = FRotator::ZeroRotator;
            FRotator HeadRot = FRotator::ZeroRotator;
            double ThighAngles[2] = {0.0, 0.0};
            double ShinAngles[2] = {-14.0, -14.0};
            double LegYaws[2] = {-6.0, 6.0};
            double ArmPitches[2] = {12.0, 12.0};
            double ArmRolls[2] = {-20.0, 20.0};
            double ReleaseT = FMath::SmoothStep(0.05, 0.55, FallAge);

            if (Soldier.IsIncapacitated())
            {
                // Wounded Incapacitated: pack slips off beside them; soldier lies flat on back OR on side visibly moving in pain!
                const double DropT = FMath::SmoothStep(0.0, 0.56, FallAge);
                const bool bBeingTreatedNow = bRenderingAid && AidPatientIndex == Index && bAidMedicArrived;
                const double PainRate = bBeingTreatedNow ? 2.8 : 1.9;
                const double PainWave = FMath::Sin(Now * PainRate + Soldier.Phase);
                const double LookWave = FMath::Sin(Now * 0.95 + Soldier.Phase * 1.7);
                const bool bLieOnSide = (Soldier.InjuryType == ERiverfrontInjuryType::FieldBandage)
                    || (Soldier.InjuryType == ERiverfrontInjuryType::LimbTourniquet && (Index % 2 == 1));

                if (bLieOnSide)
                {
                    // Curled on their side on the grass, clutching wound & shifting in pain
                    HipHeight = FMath::Lerp(Soldier.DownStartHipZ, 14.5, DropT);
                    HipsRot = FRotator(14.0 * DropT, 0.0, Sign * 78.0 * DropT);
                    TorsoRot = FRotator((-16.0 + 4.5 * PainWave) * DropT, Sign * 6.0 * LookWave * DropT, Sign * (5.0 + 3.0 * PainWave) * DropT);
                    HeadRot = FRotator((-8.0 + 4.5 * PainWave) * DropT, Sign * 20.0 * LookWave * DropT, -Sign * 14.0 * DropT);
                    ThighAngles[0] = (50.0 + 5.0 * PainWave) * DropT;
                    ShinAngles[0] = (-74.0 - 5.0 * PainWave) * DropT;
                    ThighAngles[1] = 28.0 * DropT;
                    ShinAngles[1] = -46.0 * DropT;
                    ArmPitches[0] = (24.0 + 4.0 * PainWave) * DropT;
                    ArmRolls[0] = -26.0 * DropT;
                    ArmPitches[1] = (18.0 + 4.0 * PainWave) * DropT;
                    ArmRolls[1] = 28.0 * DropT;
                }
                else
                {
                    // Flat on their back on the grass (no sitting propped on pack!), chest heaving, head rolling in pain
                    HipHeight = FMath::Lerp(Soldier.DownStartHipZ, 13.8, DropT);
                    HipsRot = FRotator(83.0 * DropT, 0.0, Sign * 12.0 * DropT);
                    TorsoRot = FRotator((-6.0 + 4.0 * PainWave) * DropT, Sign * 5.0 * LookWave * DropT, Sign * 3.5 * PainWave * DropT);
                    HeadRot = FRotator((-12.0 + 6.0 * PainWave) * DropT, 28.0 * LookWave * DropT, Sign * 12.0 * DropT);
                    if (Soldier.InjuryType == ERiverfrontInjuryType::LimbTourniquet)
                    {
                        // Arterial thigh wound: right knee drawn up twitching in pain, left hand clutching thigh
                        ThighAngles[1] = (46.0 + 6.0 * PainWave) * DropT;
                        ShinAngles[1] = (-76.0 - 6.0 * PainWave) * DropT;
                        ThighAngles[0] = 12.0 * DropT;
                        ShinAngles[0] = -18.0 * DropT;
                        ArmPitches[0] = (22.0 + 4.0 * PainWave) * DropT;
                        ArmRolls[0] = -26.0 * DropT;
                        ArmPitches[1] = -14.0 * DropT;
                        ArmRolls[1] = -34.0 * DropT;
                    }
                    else
                    {
                        // Sucking chest wound: flat on back with deeper labored chest heave, right hand pressing chest
                        TorsoRot = FRotator((-5.0 + 6.5 * PainWave) * DropT, Sign * 5.0 * LookWave * DropT, Sign * 3.0 * DropT);
                        ThighAngles[0] = (32.0 + 3.0 * PainWave) * DropT;
                        ShinAngles[0] = -52.0 * DropT;
                        ThighAngles[1] = 16.0 * DropT;
                        ShinAngles[1] = -24.0 * DropT;
                        ArmPitches[1] = (14.0 + 3.5 * PainWave) * DropT;
                        ArmRolls[1] = 30.0 * DropT;
                        ArmPitches[0] = -16.0 * DropT;
                        ArmRolls[0] = 36.0 * DropT;
                    }
                }
                LegYaws[0] = -10.0 * DropT;
                LegYaws[1] = 12.0 * DropT;
            }
            else if (bWasProne)
            {
                // Already prone on ground: natural slump/head-drop + slight side roll — NEVER pop upward!
                const double Slump = FMath::SmoothStep(0.0, 0.48, FallAge);
                HipHeight = FMath::Lerp(Soldier.DownStartHipZ, 13.5, Slump);
                HipsRot = FRotator(-84.0, 0.0, Sign * 22.0 * Slump);
                TorsoRot = FRotator(-6.0 * Slump, Sign * 8.0 * Slump, Sign * 12.0 * Slump);
                HeadRot = FRotator(FMath::Lerp(48.0, 6.0, Slump), Sign * 42.0 * Slump, Sign * 14.0 * Slump);
                ThighAngles[0] = -4.0;
                ThighAngles[1] = 6.0 * Slump;
                ShinAngles[0] = -8.0 - 14.0 * Slump;
                ShinAngles[1] = -6.0 - 24.0 * Slump;
                LegYaws[0] = -10.0;
                LegYaws[1] = 14.0;
                ArmPitches[0] = 28.0 * Slump;
                ArmPitches[1] = -12.0 * Slump;
                ArmRolls[0] = -38.0 * Slump;
                ArmRolls[1] = 44.0 * Slump;
            }
            else if (Soldier.DeathStyle == 0)
            {
                // Style 0: Knees buckle instantly -> whole body pitches cleanly forward onto chest/side (pelvis rotates as one unit!)
                const double Buckle = FMath::SmoothStep(0.0, 0.24, FallAge);
                const double FallLin = FMath::Clamp((FallAge - 0.14) / 0.48, 0.0, 1.0);
                const double Fall = FallLin * FallLin; // gravity acceleration into the ground!
                const double Bounce = (FallAge > 0.62 && FallAge < 0.96)
                    ? FMath::Sin((FallAge - 0.62) * 16.0) * FMath::Exp(-(FallAge - 0.62) * 9.0) * 2.5 : 0.0;
                const double MidHip = FMath::Min(Soldier.DownStartHipZ, 48.0);
                HipHeight = FMath::Lerp(FMath::Lerp(Soldier.DownStartHipZ, MidHip, Buckle), 14.0, Fall) + FMath::Max(0.0, Bounce);
                HipsRot = FRotator(-84.0 * Fall, 0.0, Sign * 18.0 * Fall);
                TorsoRot = FRotator(-18.0 * Buckle * (1.0 - 0.65 * Fall), Sign * 6.0 * Fall, Sign * 6.0 * Fall);
                HeadRot = FRotator(-10.0 * Buckle + 16.0 * Fall, Sign * 46.0 * Fall, Sign * 12.0 * Fall);
                ThighAngles[0] = FMath::Lerp(46.0 * Buckle, 12.0, Fall);
                ThighAngles[1] = FMath::Lerp(28.0 * Buckle, -4.0, Fall);
                ShinAngles[0] = FMath::Lerp(-78.0 * Buckle, -28.0, Fall);
                ShinAngles[1] = FMath::Lerp(-54.0 * Buckle, -12.0, Fall);
                LegYaws[0] = -9.0 * Fall;
                LegYaws[1] = 12.0 * Fall;
                ArmPitches[0] = 24.0 * Fall;
                ArmPitches[1] = 42.0 * Fall;
                ArmRolls[0] = -36.0 * Fall;
                ArmRolls[1] = 46.0 * Fall;
            }
            else if (Soldier.DeathStyle == 1)
            {
                // Style 1: Impact recoil jolt -> whole body falls cleanly backward onto back (pelvis pitches +85 deg as one unit!)
                const double Jolt = FMath::SmoothStep(0.0, 0.16, FallAge);
                const double FallLin = FMath::Clamp((FallAge - 0.10) / 0.50, 0.0, 1.0);
                const double Fall = FallLin * FallLin;
                const double Bounce = (FallAge > 0.60 && FallAge < 0.94)
                    ? FMath::Sin((FallAge - 0.60) * 16.0) * FMath::Exp(-(FallAge - 0.60) * 9.0) * 2.8 : 0.0;
                HipHeight = FMath::Lerp(Soldier.DownStartHipZ, 14.5, Fall) + FMath::Max(0.0, Bounce);
                HipsRot = FRotator(85.0 * Fall, 0.0, Sign * 14.0 * Fall);
                TorsoRot = FRotator(14.0 * Jolt * (1.0 - 0.6 * Fall), Sign * 5.0 * Fall, 0.0);
                HeadRot = FRotator(14.0 * Jolt - 6.0 * Fall, Sign * 34.0 * Fall, Sign * 10.0 * Fall);
                ThighAngles[0] = 18.0 * Fall;
                ThighAngles[1] = 6.0 * Fall;
                ShinAngles[0] = -36.0 * Fall;
                ShinAngles[1] = -14.0 * Fall;
                LegYaws[0] = -14.0 * Fall;
                LegYaws[1] = 18.0 * Fall;
                ArmPitches[0] = -14.0 * Fall;
                ArmPitches[1] = 18.0 * Fall;
                ArmRolls[0] = -48.0 * Fall;
                ArmRolls[1] = 52.0 * Fall;
            }
            else
            {
                // Style 2: Crumple onto knees -> whole body rolls sideways onto hip & shoulder (natural behind-wall fall!)
                const double KneelT = FMath::SmoothStep(0.0, 0.28, FallAge);
                const double RollLin = FMath::Clamp((FallAge - 0.22) / 0.48, 0.0, 1.0);
                const double RollT = RollLin * RollLin;
                const double Bounce = (FallAge > 0.70 && FallAge < 1.02)
                    ? FMath::Sin((FallAge - 0.70) * 15.0) * FMath::Exp(-(FallAge - 0.70) * 9.0) * 2.2 : 0.0;
                const double KneelHip = FMath::Min(Soldier.DownStartHipZ, 44.0);
                HipHeight = FMath::Lerp(FMath::Lerp(Soldier.DownStartHipZ, KneelHip, KneelT), 15.0, RollT) + FMath::Max(0.0, Bounce);
                HipsRot = FRotator(-14.0 * RollT, 0.0, Sign * 84.0 * RollT);
                TorsoRot = FRotator(-22.0 * KneelT * (1.0 - 0.55 * RollT), Sign * 10.0 * RollT, Sign * 8.0 * RollT);
                HeadRot = FRotator(-12.0 * KneelT + 6.0 * RollT, Sign * 22.0 * RollT, Sign * 18.0 * RollT);
                ThighAngles[0] = FMath::Lerp(62.0 * KneelT, 34.0, RollT);
                ThighAngles[1] = FMath::Lerp(12.0 * KneelT, 14.0, RollT);
                ShinAngles[0] = FMath::Lerp(-86.0 * KneelT, -56.0, RollT);
                ShinAngles[1] = FMath::Lerp(-78.0 * KneelT, -38.0, RollT);
                LegYaws[0] = -8.0 * RollT;
                LegYaws[1] = 12.0 * RollT;
                ArmPitches[0] = 16.0 * RollT;
                ArmPitches[1] = -12.0 * RollT;
                ArmRolls[0] = -28.0 * RollT;
                ArmRolls[1] = 42.0 * RollT;
            }

            Soldier.Hips->SetRelativeLocation(FVector(0.0, 0.0, HipHeight));
            Soldier.Hips->SetRelativeRotation(HipsRot);
            Soldier.Torso->SetRelativeRotation(TorsoRot);
            Soldier.Head->SetRelativeRotation(HeadRot);

            // Drop weapon cleanly onto the ground beside the fallen body (computed in Root space so it NEVER floats!)
            const FQuat BodyWorldLocal = HipsRot.Quaternion() * TorsoRot.Quaternion();
            const FVector WeaponOnGroundRoot(26.0, Sign * 34.0, 6.0 - HipHeight);
            const FVector WeaponStartLocal(27.5, 13.5, 33.0);
            const FVector WeaponEndLocal = BodyWorldLocal.UnrotateVector(WeaponOnGroundRoot);
            Soldier.Weapon->SetRelativeLocation(FMath::Lerp(WeaponStartLocal, WeaponEndLocal, ReleaseT));
            const FQuat WeaponEndRot = BodyWorldLocal.Inverse() * FRotator(0.0, Sign * 35.0, 90.0).Quaternion();
            Soldier.Weapon->SetRelativeRotation(FQuat::Slerp(FQuat::Identity, WeaponEndRot, ReleaseT));
            // For wounded soldiers, slip their rucksack off onto the grass beside them so they lie naturally on back/side!
            if (Soldier.IsIncapacitated())
            {
                const double PackDropT = FMath::SmoothStep(0.08, 0.65, FallAge);
                const FVector PackOnGroundRoot(-26.0, -Sign * 44.0, 12.0 - HipHeight);
                const FVector PackEndLocal = BodyWorldLocal.UnrotateVector(PackOnGroundRoot);
                Soldier.Pack->SetRelativeLocation(FMath::Lerp(StowedPack, PackEndLocal, PackDropT));
                const FQuat PackEndRot = BodyWorldLocal.Inverse() * FRotator(88.0, Sign * 28.0, 0.0).Quaternion();
                Soldier.Pack->SetRelativeRotation(FQuat::Slerp(FQuat::Identity, PackEndRot, PackDropT));
            }
            else
            {
                Soldier.Pack->SetRelativeLocation(StowedPack);
                Soldier.Pack->SetRelativeRotation(FQuat::Identity);
            }
            if (Soldier.ReloadRocket)
            {
                Soldier.ReloadRocket->SetVisibility(false, true);
            }

            for (int32 Limb = 0; Limb < 2; ++Limb)
            {
                const double Lateral = Limb == 0 ? -1.0 : 1.0;
                Soldier.Thighs[Limb]->SetRelativeRotation(FRotator(ThighAngles[Limb], LegYaws[Limb], Lateral * 5.0));
                Soldier.Shins[Limb]->SetRelativeRotation(FRotator(ShinAngles[Limb], 0.0, 0.0));
                const FRotator LimpArm(ArmPitches[Limb], 0.0, ArmRolls[Limb]);
                PoseSoldierArm(Soldier, Limb, LimpArm, FMath::Max(0.0, 1.0 - ReleaseT * 1.35), 0.0);
            }
            Soldier.SeatedBlend = 0.0;
            Soldier.PackDropBlend = 0.0;
            Soldier.ActiveGaitBlend = 0.0;
            Soldier.IdlePackBlend = 0.0;
            // Ballistic falls react crisply with zero smoothing lag, while syncing Smoothed* for smooth future get-up!
            SyncSoldierPoseFromComponents(Soldier, PoseMode_Down);

            // Spawn & slowly grow dark glossy blood pool directly beneath the bleeding wound on the grass!
            if (Soldier.BloodPoolProp && FallAge >= 0.30)
            {
                USceneComponent* WoundAnchor = Soldier.Torso;
                if (StainSite == ERiverfrontInjuryType::LimbTourniquet && Soldier.Thighs[1]) WoundAnchor = Soldier.Thighs[1];
                else if (StainSite == ERiverfrontInjuryType::FieldBandage && Soldier.Arms[0]) WoundAnchor = Soldier.Arms[0];
                if (!Soldier.bHasBloodPool && WoundAnchor)
                {
                    const FVector WoundW = WoundAnchor->GetComponentLocation();
                    Soldier.BloodPoolWorldPos = FVector2D(WoundW.X / Cm, WoundW.Y / Cm);
                    Soldier.BloodPoolYaw = Soldier.DownYaw + (Index * 47.0);
                    Soldier.bHasBloodPool = true;
                }
                else if (FallAge < 0.72 && WoundAnchor)
                {
                    // Follow body as it finishes settling onto the grass, then stay world-locked!
                    const FVector WoundW = WoundAnchor->GetComponentLocation();
                    Soldier.BloodPoolWorldPos = FMath::Vector2DInterpTo(
                        Soldier.BloodPoolWorldPos, FVector2D(WoundW.X / Cm, WoundW.Y / Cm), DeltaSeconds, 8.0);
                }
                const bool bBleedStopped = Soldier.bDressingApplied && Soldier.IsIncapacitated();
                const double MaxPoolScale = Soldier.IsKilled() ? (Soldier.bKilledByBlast ? 1.24 : 1.12) : 1.02;
                const double GrowDur = Soldier.IsKilled() ? 5.5 : 7.5;
                const double TargetScale = FMath::Lerp(0.42, MaxPoolScale, FMath::SmoothStep(0.30, 0.30 + GrowDur, FallAge));
                if (!bBleedStopped)
                {
                    Soldier.BloodPoolScale = FMath::Max(Soldier.BloodPoolScale, TargetScale);
                }
                const double PoolZ = Environment->SurfaceZ(Soldier.BloodPoolWorldPos);
                Soldier.BloodPoolProp->SetWorldLocationAndRotation(
                    FVector(Soldier.BloodPoolWorldPos.X * Cm, Soldier.BloodPoolWorldPos.Y * Cm, PoolZ * Cm + 0.5),
                    FRotator(0.0, Soldier.BloodPoolYaw, 0.0));
                Soldier.BloodPoolProp->SetWorldScale3D(FVector(Soldier.BloodPoolScale, Soldier.BloodPoolScale, 1.0));
                SetVis(Soldier.BloodPoolProp, true);
            }
            continue;
        }

        // Brutal Close-Quarters Hand-to-Hand Combat (1v1 & 2v1 Rescues)
        if (Soldier.bInMelee)
        {
            Soldier.bVaulting = false;
            const double MeleeDur = FMath::Max(0.8, Soldier.MeleeEndAt - Soldier.MeleeStartAt);
            const double Elapsed = FMath::Max(0.0, Now - Soldier.MeleeStartAt);
            const double Phase = FMath::Clamp(Elapsed / MeleeDur, 0.0, 1.0);

            // Rush rapidly into the melee lock position & face opponent (respecting barrier collision!)
            const double MoveSpeed = Soldier.bMeleeRescuer ? 8.0 : 5.6;
            const FVector2D ToSpot = Soldier.MeleeWorldPos - Soldier.WorldPos;
            const double DistToSpot = ToSpot.Size();
            if (DistToSpot > 0.02)
            {
                const double Step = FMath::Min(DistToSpot, MoveSpeed * FMath::Clamp(double(DeltaSeconds), 0.0, 0.1));
                const FVector2D MoveDir = ToSpot / DistToSpot;
                const FVector2D DirectCand = Soldier.WorldPos + MoveDir * Step;
                if (Environment->CanMoveTo(DirectCand, 0.28f))
                {
                    Soldier.WorldPos = DirectCand;
                }
                else
                {
                    // Slide tangentially around the sandbag/jersey barrier instead of walking through it!
                    const FVector2D TangL(-MoveDir.Y, MoveDir.X);
                    const FVector2D TangR(MoveDir.Y, -MoveDir.X);
                    const FVector2D CandL = Soldier.WorldPos + (MoveDir * 0.35 + TangL * 0.94).GetSafeNormal() * Step;
                    const FVector2D CandR = Soldier.WorldPos + (MoveDir * 0.35 + TangR * 0.94).GetSafeNormal() * Step;
                    if (Environment->CanMoveTo(CandL, 0.28f))
                    {
                        Soldier.WorldPos = CandL;
                    }
                    else if (Environment->CanMoveTo(CandR, 0.28f))
                    {
                        Soldier.WorldPos = CandR;
                    }
                }
                const FVector Loc3 = GetActorQuat().UnrotateVector(
                    FVector(Soldier.WorldPos.X - GroundPosition.X, Soldier.WorldPos.Y - GroundPosition.Y, 0.0));
                Soldier.Placement = FVector2D(Loc3.X, Loc3.Y);
            }
            Soldier.WorldYaw = TurnYawSmoothly(Soldier.WorldYaw, Soldier.MeleeFacingYaw, DeltaSeconds, 16.0, 640.0);
            const double GroundZ = Environment->SurfaceZ(Soldier.WorldPos);
            Soldier.Root->SetWorldLocationAndRotation(
                FVector(Soldier.WorldPos.X * Cm, Soldier.WorldPos.Y * Cm, GroundZ * Cm),
                FRotator(0.0, Soldier.WorldYaw, 0.0));

            const double StrideWave = FMath::Sin(Elapsed * 14.0 + Soldier.Phase);
            const double StrikeWave = FMath::Sin(Elapsed * 10.5 + (Soldier.bMeleeWinner ? 0.0 : 1.7));
            const double StrikeImpact = FMath::Max(0.0, StrikeWave);
            const double Flinch = (!Soldier.bMeleeWinner && Phase > 0.25)
                ? FMath::Max(0.0, FMath::Sin(Elapsed * 10.5 + 0.35)) : 0.0;

            // Show brutal bruises/blood smears mid-brawl
            if (Phase > 0.45 && !Soldier.bMeleeRescuer)
            {
                SetVis(Soldier.ChestBloodStainProp, !Soldier.bMeleeWinner);
                SetVis(Soldier.ArmBloodStainProp, true);
            }

            double HipHeight = 86.0;
            FRotator HipsRot = FRotator::ZeroRotator;
            FRotator TorsoRot = FRotator::ZeroRotator;
            FRotator HeadRot = FRotator::ZeroRotator;
            double ThighA[2] = {18.0, -14.0};
            double ShinA[2] = {-24.0, -18.0};
            FVector WeaponLoc(26.0, 12.0, 32.0);
            FRotator WeaponRot = FRotator::ZeroRotator;
            bool bCustomHands = false;
            FVector LeftHandT(22.0, -16.0, 36.0);
            FVector RightHandT(28.0, 16.0, 36.0);
            FVector LeftElbow(-10.0, -28.0, -18.0);
            FVector RightElbow(-10.0, 28.0, -18.0);

            const bool bRescuerSprinting = Soldier.bMeleeRescuer && !Soldier.bMeleeRescueExecuting;
            if (bRescuerSprinting || (!Soldier.bMeleeRescuer && (DistToSpot > 0.42 || !Soldier.bMeleeContact)))
            {
                // Sprint aggressively into melee contact before swinging/grappling/executing (NEVER punch air or shoot before arrival!)
                HipHeight = 84.0 + FMath::Abs(StrideWave) * 4.5;
                TorsoRot = FRotator(-18.0, StrideWave * 8.0, 0.0);
                HeadRot = FRotator(14.0, 0.0, 0.0);
                ThighA[0] = 36.0 * StrideWave;
                ThighA[1] = -36.0 * StrideWave;
                ShinA[0] = -32.0 - 28.0 * FMath::Max(0.0, -StrideWave);
                ShinA[1] = -32.0 - 28.0 * FMath::Max(0.0, StrideWave);
                if (Soldier.MeleeStyle == ERiverfrontMeleeStyle::KnifeSlash
                    || (Soldier.bMeleeRescuer && Soldier.MeleeRescueStyle == ERiverfrontMeleeRescueStyle::KBarBackstab))
                {
                    SetVis(Soldier.MeleeKnifeProp, true);
                    WeaponLoc = FVector(12.0, -20.0, 14.0);
                    WeaponRot = FRotator(-36.0, 48.0, 14.0);
                }
                else if (Soldier.MeleeStyle == ERiverfrontMeleeStyle::PistolPointBlank
                    || (Soldier.bMeleeRescuer && Soldier.MeleeRescueStyle == ERiverfrontMeleeRescueStyle::SidearmExecution))
                {
                    SetVis(Soldier.MeleeSidearmProp, true);
                    WeaponLoc = FVector(12.0, -20.0, 14.0);
                    WeaponRot = FRotator(-36.0, 48.0, 14.0);
                    bCustomHands = true;
                    RightHandT = FVector(36.0, 12.0, 38.0);
                    LeftHandT = FVector(22.0, -18.0, 30.0);
                }
            }
            else if (Soldier.bMeleeRescuer)
            {
                const double ExecDur = FMath::Max(0.4, Soldier.MeleeEndAt - Soldier.MeleeRescueExecStartAt);
                const double ExecPhase = FMath::Clamp((Now - Soldier.MeleeRescueExecStartAt) / ExecDur, 0.0, 1.0);
                if (Soldier.MeleeRescueStyle == ERiverfrontMeleeRescueStyle::SidearmExecution)
                {
                    // Draw gleaming M9 sidearm, aim straight at attacker's skull (downward if grappling on ground, level head-height if standing!), and double-tap!
                    SetVis(Soldier.MeleeSidearmProp, true);
                    const double Recoil1 = (ExecPhase >= 0.48 && ExecPhase <= 0.58) ? FMath::Sin(((ExecPhase - 0.48) / 0.10) * PI) : 0.0;
                    const double Recoil2 = (ExecPhase >= 0.62 && ExecPhase <= 0.72) ? FMath::Sin(((ExecPhase - 0.62) / 0.10) * PI) : 0.0;
                    const double FireRecoil = FMath::Max(Recoil1, Recoil2);
                    const double AimIn = FMath::SmoothStep(0.0, 0.22, ExecPhase);
                    bCustomHands = true;
                    if (Soldier.bMeleeRescueTargetGround)
                    {
                        HipHeight = FMath::Lerp(82.0, 70.0, AimIn);
                        TorsoRot = FRotator(-36.0 * AimIn + FireRecoil * 12.0, -8.0, 4.0);
                        HeadRot = FRotator(-34.0 * AimIn, 6.0, 0.0);
                        ThighA[0] = 36.0 * AimIn; ShinA[0] = -48.0 * AimIn;
                        ThighA[1] = -20.0 * AimIn; ShinA[1] = -26.0 * AimIn;
                        RightHandT = FVector(48.0, 4.0, FMath::Lerp(28.0, 2.0, AimIn) + FireRecoil * 18.0);
                        LeftHandT = FVector(40.0, -3.0, FMath::Lerp(24.0, 0.0, AimIn) + FireRecoil * 15.0);
                        RightElbow = FVector(6.0, 26.0, -2.0);
                        LeftElbow = FVector(6.0, -26.0, -2.0);
                    }
                    else
                    {
                        HipHeight = 84.0;
                        TorsoRot = FRotator(-6.0 + FireRecoil * 8.0, -10.0, 2.0);
                        HeadRot = FRotator(4.0, 8.0, 0.0);
                        ThighA[0] = 24.0 * AimIn; ShinA[0] = -28.0 * AimIn;
                        ThighA[1] = -20.0 * AimIn; ShinA[1] = -18.0 * AimIn;
                        RightHandT = FVector(50.0, 4.0, FMath::Lerp(34.0, 46.0, AimIn) + FireRecoil * 14.0);
                        LeftHandT = FVector(43.0, -3.0, FMath::Lerp(32.0, 44.0, AimIn) + FireRecoil * 12.0);
                        RightElbow = FVector(4.0, 24.0, -4.0);
                        LeftElbow = FVector(4.0, -24.0, -4.0);
                    }
                }
                else if (Soldier.MeleeRescueStyle == ERiverfrontMeleeRescueStyle::ButtstockCrush)
                {
                    // Hoist rifle high overhead with both hands (0.0 -> 0.42), then smash buttstock into attacker's skull (0.44 -> 0.56)!
                    const double RaiseT = FMath::SmoothStep(0.0, 0.42, ExecPhase);
                    const double SlamT = FMath::SmoothStep(0.44, 0.56, ExecPhase);
                    bCustomHands = true;
                    if (Soldier.bMeleeRescueTargetGround)
                    {
                        HipHeight = FMath::Lerp(88.0, 62.0, SlamT);
                        TorsoRot = FRotator(FMath::Lerp(18.0 * RaiseT, -48.0, SlamT), -14.0 + 28.0 * SlamT, 0.0);
                        HeadRot = FRotator(FMath::Lerp(-8.0, -28.0, SlamT), 0.0, 0.0);
                        ThighA[0] = 28.0 + 20.0 * SlamT; ShinA[0] = -36.0 - 26.0 * SlamT;
                        ThighA[1] = -18.0; ShinA[1] = -24.0;
                        WeaponLoc = FMath::Lerp(FVector(22.0, 10.0, 56.0 + 26.0 * RaiseT), FVector(46.0, 4.0, -8.0), SlamT);
                        WeaponRot = LerpRotator(FRotator(-68.0 * RaiseT, 160.0, 15.0), FRotator(52.0, 172.0, 10.0), SlamT);
                    }
                    else
                    {
                        HipHeight = FMath::Lerp(85.0, 78.0, SlamT);
                        TorsoRot = FRotator(FMath::Lerp(8.0 * RaiseT, -18.0, SlamT), -28.0 * RaiseT + 56.0 * SlamT, 0.0);
                        HeadRot = FRotator(4.0, 14.0 - 26.0 * SlamT, 0.0);
                        ThighA[0] = 26.0 + 12.0 * SlamT; ShinA[0] = -32.0 - 12.0 * SlamT;
                        ThighA[1] = -22.0; ShinA[1] = -20.0;
                        WeaponLoc = FMath::Lerp(FVector(16.0, 26.0, 50.0 + 12.0 * RaiseT), FVector(48.0, -8.0, 42.0), SlamT);
                        WeaponRot = LerpRotator(FRotator(-24.0, 128.0, 18.0), FRotator(20.0, 212.0, -14.0), SlamT);
                    }
                    RightHandT = WeaponLoc + FVector(-4.0, 6.0, 4.0);
                    LeftHandT = WeaponLoc + FVector(8.0, -6.0, -4.0);
                }
                else // KBarBackstab
                {
                    // Close behind attacker, pin shoulder with left hand, raise gleaming KA-BAR high (0 -> 0.42), plunge into back (0.44 -> 0.56)!
                    SetVis(Soldier.MeleeKnifeProp, true);
                    const double WindT = FMath::SmoothStep(0.0, 0.42, ExecPhase);
                    const double StabT = FMath::SmoothStep(0.44, 0.56, ExecPhase);
                    const double Twist = (ExecPhase > 0.56 && ExecPhase < 0.85) ? FMath::Sin((ExecPhase - 0.56) * 44.0) * 6.0 : 0.0;
                    bCustomHands = true;
                    if (Soldier.bMeleeRescueTargetGround)
                    {
                        HipHeight = FMath::Lerp(72.0, 52.0, StabT);
                        TorsoRot = FRotator(FMath::Lerp(-14.0, -44.0, StabT), FMath::Lerp(-32.0 * WindT, 26.0, StabT), 6.0);
                        HeadRot = FRotator(-24.0, -10.0, 0.0);
                        ThighA[0] = 48.0; ShinA[0] = -70.0;
                        ThighA[1] = -8.0; ShinA[1] = -40.0;
                        LeftHandT = FVector(40.0, -12.0, 14.0);
                        RightHandT = FMath::Lerp(FVector(14.0, 28.0, 64.0 * WindT + 26.0 * (1.0 - WindT)), FVector(46.0, 4.0 + Twist * 0.5, 4.0), StabT);
                        RightElbow = FVector(-6.0, 34.0, 22.0 * (1.0 - StabT));
                    }
                    else
                    {
                        HipHeight = FMath::Lerp(82.0, 76.0, StabT);
                        TorsoRot = FRotator(FMath::Lerp(-8.0, -22.0, StabT), FMath::Lerp(-28.0 * WindT, 28.0, StabT), 4.0);
                        HeadRot = FRotator(6.0, -8.0, 0.0);
                        ThighA[0] = 30.0 + 10.0 * StabT; ShinA[0] = -36.0;
                        ThighA[1] = -22.0; ShinA[1] = -20.0;
                        LeftHandT = FVector(42.0, -10.0, 44.0);
                        RightHandT = FMath::Lerp(FVector(16.0, 28.0, 56.0 * WindT + 38.0 * (1.0 - WindT)), FVector(48.0, 2.0 + Twist * 0.5, 40.0), StabT);
                        RightElbow = FVector(-6.0, 32.0, 14.0 * (1.0 - StabT));
                    }
                }
            }
            else if (Soldier.MeleeStyle == ERiverfrontMeleeStyle::GroundGrapple)
            {
                // Brutal wrestling on the ground (one pinned on back, one mounted on top)
                WeaponLoc = FVector(-14.0, 38.0, -8.0);
                WeaponRot = FRotator(0.0, 42.0, 90.0);
                const double Wrestle = FMath::Sin(Elapsed * 9.5 + Soldier.Phase);
                const double Pound = FMath::Max(0.0, FMath::Sin(Elapsed * 11.5));
                if (Soldier.bMeleeOnBottom)
                {
                    HipHeight = 14.5 + FMath::Abs(Wrestle) * 2.5;
                    HipsRot = FRotator(82.0, 0.0, Wrestle * 14.0);
                    TorsoRot = FRotator(-14.0 + Wrestle * 6.0, Wrestle * 10.0, Wrestle * 8.0);
                    HeadRot = FRotator(-18.0 + Flinch * 14.0, Wrestle * 24.0, Wrestle * 12.0);
                    ThighA[0] = 46.0 + Wrestle * 18.0; ShinA[0] = -68.0 - Wrestle * 12.0;
                    ThighA[1] = 38.0 - Wrestle * 18.0; ShinA[1] = -62.0 + Wrestle * 12.0;
                    bCustomHands = true;
                    LeftHandT = FVector(32.0, -14.0 + Wrestle * 6.0, 38.0);
                    RightHandT = FVector(34.0, 14.0 - Wrestle * 6.0, 40.0);
                    LeftElbow = FVector(6.0, -26.0, 8.0);
                    RightElbow = FVector(6.0, 26.0, 8.0);
                }
                else
                {
                    // Mounted attacker pounding / choking the pinned victim on the ground
                    SetVis(Soldier.MeleeKnifeProp, (Index % 2 == 1));
                    HipHeight = 36.0 + Pound * 5.0;
                    HipsRot = FRotator(-12.0, 0.0, Wrestle * 8.0);
                    TorsoRot = FRotator(-46.0 + Pound * 14.0, -12.0 + Pound * 26.0, Wrestle * 6.0);
                    HeadRot = FRotator(-24.0, 6.0, 0.0);
                    ThighA[0] = 68.0; ShinA[0] = -108.0;
                    ThighA[1] = 64.0; ShinA[1] = -104.0;
                    bCustomHands = true;
                    LeftHandT = FVector(36.0, -8.0, 4.0); // pinning victim's throat/collar
                    RightHandT = FMath::Lerp(FVector(18.0, 24.0, 44.0), FVector(40.0, 4.0, -2.0), Pound);
                    RightElbow = FVector(-8.0, 30.0, 14.0 * (1.0 - Pound));
                }
            }
            else if (Soldier.MeleeStyle == ERiverfrontMeleeStyle::RifleButtSmash)
            {
                // Vicious two-handed rifle buttstock horizontal & downward smashes
                HipHeight = 82.0 - StrikeImpact * 8.0;
                TorsoRot = FRotator(-16.0 - StrikeImpact * 14.0 + Flinch * 16.0, -28.0 + StrikeImpact * 58.0, StrikeWave * 8.0);
                HeadRot = FRotator(10.0 - Flinch * 18.0, 18.0 - StrikeImpact * 34.0, 0.0);
                ThighA[0] = 28.0 + StrikeImpact * 14.0; ShinA[0] = -36.0 - StrikeImpact * 12.0;
                ThighA[1] = -22.0; ShinA[1] = -20.0;
                WeaponLoc = FMath::Lerp(FVector(18.0, 24.0, 42.0), FVector(40.0, -12.0, 34.0), StrikeImpact);
                WeaponRot = LerpRotator(FRotator(-22.0, 132.0, 18.0), FRotator(24.0, 215.0, -14.0), StrikeImpact);
            }
            else if (Soldier.MeleeStyle == ERiverfrontMeleeStyle::BayonetThrust)
            {
                // Fixed bayonet lunges and parries
                SetVis(Soldier.MeleeBayonetProp, true);
                HipHeight = 79.0 - StrikeImpact * 9.0;
                TorsoRot = FRotator(-20.0 - StrikeImpact * 12.0 + Flinch * 18.0, -18.0 + StrikeImpact * 28.0, 0.0);
                HeadRot = FRotator(16.0 - Flinch * 16.0, 8.0, 0.0);
                ThighA[0] = 34.0 + StrikeImpact * 18.0; ShinA[0] = -42.0 - StrikeImpact * 14.0;
                ThighA[1] = -28.0; ShinA[1] = -18.0;
                WeaponLoc = FVector(20.0 + StrikeImpact * 26.0, 10.0 - StrikeImpact * 4.0, 32.0 + StrikeImpact * 6.0);
                WeaponRot = FRotator(-6.0 + StrikeImpact * 8.0, -8.0 + StrikeImpact * 10.0, 0.0);
            }
            else if (Soldier.MeleeStyle == ERiverfrontMeleeStyle::KnifeSlash)
            {
                // Ferocious KA-BAR / dagger slashing & stabbing while left hand grabs/parries
                SetVis(Soldier.MeleeKnifeProp, true);
                WeaponLoc = FVector(-8.0, -22.0, 16.0);
                WeaponRot = FRotator(68.0, -28.0, -14.0);
                HipHeight = 80.0 - StrikeImpact * 7.0;
                TorsoRot = FRotator(-18.0 - StrikeImpact * 12.0 + Flinch * 18.0, -26.0 + StrikeImpact * 54.0, StrikeWave * 10.0);
                HeadRot = FRotator(12.0 - Flinch * 16.0, 14.0 - StrikeImpact * 26.0, 0.0);
                ThighA[0] = 30.0 + StrikeImpact * 12.0; ShinA[0] = -38.0;
                ThighA[1] = -22.0; ShinA[1] = -22.0;
                bCustomHands = true;
                LeftHandT = FVector(34.0, -14.0 + StrikeWave * 6.0, 38.0);
                RightHandT = FMath::Lerp(FVector(16.0, 28.0, 48.0), FVector(46.0, -8.0, 30.0), StrikeImpact);
                RightElbow = FVector(-6.0, 32.0, 8.0);
            }
            else if (Soldier.MeleeStyle == ERiverfrontMeleeStyle::PistolPointBlank)
            {
                // Close-quarters point-blank sidearm combat: winner draws M9/Makarov & fires at point-blank while shoving opponent; loser lunges/recoils!
                if (Soldier.bMeleeWinner)
                {
                    SetVis(Soldier.MeleeSidearmProp, true);
                    const double Shot1 = (Phase >= 0.34 && Phase <= 0.44) ? FMath::Sin(((Phase - 0.34) / 0.10) * PI) : 0.0;
                    const double Shot2 = (Phase >= 0.62 && Phase <= 0.72) ? FMath::Sin(((Phase - 0.62) / 0.10) * PI) : 0.0;
                    const double Shot3 = (Phase >= 0.80 && Phase <= 0.90) ? FMath::Sin(((Phase - 0.80) / 0.10) * PI) : 0.0;
                    const double Recoil = FMath::Max3(Shot1, Shot2, Shot3);
                    HipHeight = 82.0;
                    TorsoRot = FRotator(-10.0 + Recoil * 8.0, -14.0, 0.0);
                    HeadRot = FRotator(6.0, 10.0, 0.0);
                    ThighA[0] = 26.0; ShinA[0] = -32.0;
                    ThighA[1] = -22.0; ShinA[1] = -20.0;
                    bCustomHands = true;
                    LeftHandT = FVector(40.0, -10.0, 42.0); // shoving/fending off lunging attacker
                    RightHandT = FVector(48.0 - Recoil * 6.0, 8.0, 42.0 + Recoil * 12.0);
                    LeftElbow = FVector(2.0, -28.0, -4.0);
                    RightElbow = FVector(4.0, 26.0, -4.0);
                }
                else
                {
                    // Opponent lunging in with knife & snapping backward on each point-blank pistol hit
                    SetVis(Soldier.MeleeKnifeProp, true);
                    const double Hit1 = (Phase >= 0.36 && Phase <= 0.50) ? FMath::Sin(((Phase - 0.36) / 0.14) * PI) : 0.0;
                    const double Hit2 = (Phase >= 0.64 && Phase <= 0.78) ? FMath::Sin(((Phase - 0.64) / 0.14) * PI) : 0.0;
                    const double HitSnap = FMath::Max(Hit1, Hit2);
                    HipHeight = 80.0 - HitSnap * 6.0;
                    TorsoRot = FRotator(-16.0 + HitSnap * 32.0, -18.0 + StrikeImpact * 36.0, HitSnap * 10.0);
                    HeadRot = FRotator(10.0 + HitSnap * 24.0, 0.0, 0.0);
                    ThighA[0] = 28.0; ShinA[0] = -36.0;
                    ThighA[1] = -20.0; ShinA[1] = -22.0;
                    bCustomHands = true;
                    LeftHandT = FVector(32.0 - HitSnap * 10.0, -16.0, 38.0);
                    RightHandT = FMath::Lerp(FVector(18.0, 26.0, 46.0), FVector(44.0, -6.0, 32.0), StrikeImpact * (1.0 - HitSnap));
                    RightElbow = FVector(-6.0, 32.0, 8.0);
                }
            }
            else // BrassKnuckleBrawl
            {
                // Savage close-range brass-knuckle hooks, jabs, and uppercuts
                SetVis(Soldier.MeleeKnucklesProp, true);
                WeaponLoc = FVector(-8.0, -22.0, 16.0);
                WeaponRot = FRotator(68.0, -28.0, -14.0);
                const double RightHook = FMath::Max(0.0, FMath::Sin(Elapsed * 11.5 + Soldier.Phase));
                const double LeftJab = FMath::Max(0.0, FMath::Sin(Elapsed * 11.5 + Soldier.Phase + PI));
                HipHeight = 81.0 - (RightHook + LeftJab) * 5.0;
                TorsoRot = FRotator(-16.0 + Flinch * 20.0, -24.0 * LeftJab + 34.0 * RightHook, (RightHook - LeftJab) * 10.0);
                HeadRot = FRotator(12.0 - Flinch * 20.0, -10.0 * RightHook + 10.0 * LeftJab, 0.0);
                ThighA[0] = 28.0 + RightHook * 10.0; ShinA[0] = -36.0;
                ThighA[1] = -20.0 + LeftJab * 10.0; ShinA[1] = -26.0;
                bCustomHands = true;
                LeftHandT = FMath::Lerp(FVector(22.0, -16.0, 44.0), FVector(46.0, -4.0, 46.0), LeftJab);
                RightHandT = FMath::Lerp(FVector(18.0, 22.0, 40.0), FVector(48.0, -6.0, 48.0), RightHook);
                LeftElbow = FVector(0.0, -30.0, -4.0);
                RightElbow = FVector(-4.0, 32.0, 2.0);
            }

            // Determine whether the soldier is actively wielding their primary rifle in this melee style
            // Only drop primary rifle / AT4 onto the grass once engaged at the fight (NEVER skate a dropped rifle along the grass while sprinting in!)
            const bool bAtMeleeFight = !bRescuerSprinting && (Soldier.bMeleeRescuer || Soldier.bMeleeContact);
            const bool bUsingPrimaryRifle =
                (Soldier.bMeleeRescuer && Soldier.MeleeRescueStyle == ERiverfrontMeleeRescueStyle::ButtstockCrush)
                || (!Soldier.bMeleeRescuer && (Soldier.MeleeStyle == ERiverfrontMeleeStyle::RifleButtSmash
                    || Soldier.MeleeStyle == ERiverfrontMeleeStyle::BayonetThrust));
            const bool bDropPrimaryToGround = bAtMeleeFight && (!bUsingPrimaryRifle || (Spec.Weapon == ERiverfrontSquadWeapon::RPG));

            Soldier.Hips->SetRelativeLocation(FVector(0.0, 0.0, HipHeight));
            Soldier.Hips->SetRelativeRotation(HipsRot);
            Soldier.Torso->SetRelativeRotation(TorsoRot);
            Soldier.Head->SetRelativeRotation(HeadRot);
            Soldier.Pack->SetRelativeLocation(StowedPack);
            Soldier.Pack->SetRelativeRotation(FQuat::Identity);

            const FQuat BodyWorldLocal = HipsRot.Quaternion() * TorsoRot.Quaternion();
            if (bDropPrimaryToGround)
            {
                // Drop unused rifle / RPG flat onto the ground beside the fighter (Root space so it NEVER floats or stays slung!)
                const double SideSign = (Index % 2 == 0) ? 1.0 : -1.0;
                const FVector WeaponOnGroundRoot(-24.0, SideSign * 42.0, 6.0 - HipHeight);
                Soldier.Weapon->SetRelativeLocation(BodyWorldLocal.UnrotateVector(WeaponOnGroundRoot));
                const FQuat WeaponGroundRot = BodyWorldLocal.Inverse() * FRotator(0.0, SideSign * 38.0, 90.0).Quaternion();
                Soldier.Weapon->SetRelativeRotation(WeaponGroundRot);
            }
            else
            {
                Soldier.Weapon->SetRelativeLocation(WeaponLoc);
                Soldier.Weapon->SetRelativeRotation(WeaponRot);
            }
            // Drop any carried AT4 tube flat onto the ground beside the fighter once engaged in hand-to-hand combat
            if (Soldier.AT4TubeProp && AT4Count > 0)
            {
                if (bAtMeleeFight)
                {
                    const FVector AT4OnGroundRoot(-32.0, -48.0, 7.0 - HipHeight);
                    Soldier.AT4TubeProp->SetRelativeLocation(BodyWorldLocal.UnrotateVector(AT4OnGroundRoot));
                    const FQuat AT4GroundRot = BodyWorldLocal.Inverse() * FRotator(0.0, -32.0, 90.0).Quaternion();
                    Soldier.AT4TubeProp->SetRelativeRotation(AT4GroundRot);
                }
                else
                {
                    Soldier.AT4TubeProp->SetRelativeLocation(StowedAT4Loc);
                    Soldier.AT4TubeProp->SetRelativeRotation(StowedAT4Rot);
                }
            }
            if (Soldier.ReloadRocket)
            {
                Soldier.ReloadRocket->SetVisibility(false, true);
            }

            for (int32 Limb = 0; Limb < 2; ++Limb)
            {
                const double Lat = Limb == 0 ? -1.0 : 1.0;
                Soldier.Thighs[Limb]->SetRelativeRotation(FRotator(ThighA[Limb], Lat * 6.0, Lat * 4.0));
                Soldier.Shins[Limb]->SetRelativeRotation(FRotator(ShinA[Limb], 0.0, 0.0));
            }
            if (bCustomHands)
            {
                PoseHandToTorsoPoint(Soldier, 0, LeftHandT, LeftElbow);
                PoseHandToTorsoPoint(Soldier, 1, RightHandT, RightElbow);
            }
            else
            {
                PoseSoldierArm(Soldier, 0, FRotator(16.0, 0.0, -18.0), 1.0, 0.0);
                PoseSoldierArm(Soldier, 1, FRotator(16.0, 0.0, 18.0), 1.0, 0.0);
            }

            Soldier.SeatedBlend = 0.0;
            Soldier.PackDropBlend = 0.0;
            Soldier.ActiveGaitBlend = 0.0;
            Soldier.IdlePackBlend = 0.0;
            SyncSoldierPoseFromComponents(Soldier, PoseMode_Melee);
            continue;
        }

        // Ensure living soldiers keep upright pelvis orientation
        Soldier.Hips->SetRelativeRotation(FRotator::ZeroRotator);

        // Buddy Aid Medic: measured tactical approach (3.05 m/s) -> smooth kneel -> 3-phase injury-specific TCCC treatment!
        const bool bIsMedic = bRenderingAid && Index == AidMedicIndex && Soldiers.IsValidIndex(AidPatientIndex);
        bool bMedicRunning = false;
        FVector2D MedicNextLocal = Soldier.Placement;
        double MedicFaceYaw = Facing;
        if (bIsMedic)
        {
            const FRiverfrontSoldierVisual& Patient = Soldiers[AidPatientIndex];
            const FVector PatientWorld = Patient.Root->GetComponentLocation();
            const FVector2D PatientXY(PatientWorld.X / Cm, PatientWorld.Y / Cm);
            const FVector MedicWorld = Soldier.Root->GetComponentLocation();
            const FVector2D MedicXY(MedicWorld.X / Cm, MedicWorld.Y / Cm);
            const FVector2D ToPatient = PatientXY - MedicXY;
            const double DistM = ToPatient.Size();
            const FVector2D Dir = DistM > 0.05 ? (ToPatient / DistM) : FVector2D(1.0, 0.0);
            bMedicRunning = DistM > 1.05;
            FVector2D NextWorldXY = MedicXY;
            FVector2D MoveDir = Dir;
            if (bMedicRunning)
            {
                // Deliberate, grounded tactical jog speed (~3.05 m/s) steering cleanly around seated buddies & casualties!
                const FVector2D WallOut = TeamWalls[0].bHasWall ? TeamWalls[0].SafeNormal : FVector2D::ZeroVector;
                MoveDir = SteerAroundSoldiers(Index, MedicXY, Dir, AidPatientIndex, WallOut);
                const double ApproachSpeed = FMath::Lerp(1.6, 3.05, FMath::SmoothStep(0.85, 2.2, DistM));
                const double StepM = FMath::Min(FMath::Max(0.0, DistM - 0.80), ApproachSpeed * DeltaSeconds);
                const FVector2D CandXY = MedicXY + MoveDir * StepM;
                NextWorldXY = Environment->CanMoveTo(CandXY, 0.16f) ? CandXY : (MedicXY + Dir * StepM);
            }
            const FVector LocalDelta = Rotation.UnrotateVector(FVector(NextWorldXY.X - GroundPosition.X, NextWorldXY.Y - GroundPosition.Y, 0.0));
            MedicNextLocal = FVector2D(LocalDelta.X, LocalDelta.Y);
            const FVector2D FaceDir = bMedicRunning ? MoveDir : Dir;
            MedicFaceYaw = FRotator::NormalizeAxis(FMath::RadiansToDegrees(FMath::Atan2(FaceDir.Y, FaceDir.X)) - GetActorRotation().Yaw);

            if (!bMedicRunning)
            {
                Soldier.Placement = MedicNextLocal;
                const double StepZ = Environment->SurfaceZ(NextWorldXY) - BaseHeight;
                Soldier.Root->SetRelativeLocation(FVector(Soldier.Placement.X, Soldier.Placement.Y, StepZ) * Cm);
                Soldier.Root->SetRelativeRotation(FMath::RInterpTo(Soldier.Root->GetRelativeRotation(), FRotator(0.0, MedicFaceYaw, 0.0), DeltaSeconds, 7.0f));

                // Smooth 3-phase TCCC procedure keyed to AidProgress (0..1) and Patient.InjuryType
                const double P = FMath::Clamp(AidProgress, 0.0, 1.0);
                const double KneelIn = FMath::SmoothStep(0.0, 0.09, P);
                const double HipZ = FMath::Lerp(84.0, 43.0, KneelIn);
                Soldier.Hips->SetRelativeLocation(FVector(6.0 * KneelIn, 0.0, HipZ));
                Soldier.Pack->SetRelativeLocation(StowedPack);
                Soldier.Pack->SetRelativeRotation(FQuat::Identity);
                // Sling rifle cleanly along right hip/back while both hands work
                Soldier.Weapon->SetRelativeLocation(FVector(4.0, 25.0, 11.0));
                Soldier.Weapon->SetRelativeRotation(FRotator(58.0, -32.0, 22.0));
                Soldier.Thighs[0]->SetRelativeRotation(FRotator(88.0 * KneelIn, -7.0 * KneelIn, 0.0));
                Soldier.Shins[0]->SetRelativeRotation(FRotator(-88.0 * KneelIn, 0.0, 0.0));
                Soldier.Thighs[1]->SetRelativeRotation(FRotator(-18.0 * KneelIn, 9.0 * KneelIn, 0.0));
                Soldier.Shins[1]->SetRelativeRotation(FRotator(-102.0 * KneelIn, 0.0, 0.0));

                const ERiverfrontInjuryType Proc = Patient.InjuryType;
                const bool bShowTool = P >= 0.12 && P <= 0.78;
                SetVis(Soldier.MedicTourniquetProp, bShowTool && Proc == ERiverfrontInjuryType::LimbTourniquet);
                SetVis(Soldier.MedicChestSealProp, bShowTool && Proc == ERiverfrontInjuryType::ChestSeal);
                SetVis(Soldier.MedicBandageProp, bShowTool && Proc == ERiverfrontInjuryType::FieldBandage);

                FRotator MedicTorso(-26.0 * KneelIn, 0.0, 0.0);
                FRotator MedicHead(-18.0 * KneelIn, 0.0, 0.0);
                FRotator LeftArm(40.0, 0.0, -14.0);
                FRotator RightArm(40.0, 0.0, 14.0);
                uint8 MedicPoseMode = PoseMode_MedicPhase1;

                if (P < 0.22)
                {
                    MedicPoseMode = PoseMode_MedicPhase1;
                    // Phase 1 (0..22%): Kneel beside casualty, reach to belt/IFAK pouch, pull out sterile supply!
                    const double T = FMath::SmoothStep(0.04, 0.22, P);
                    const double ReachHip = FMath::Sin(T * UE_DOUBLE_PI);
                    MedicTorso = FRotator(-24.0 * KneelIn, 12.0 * ReachHip, 6.0 * ReachHip);
                    MedicHead = FRotator(-18.0 * KneelIn, 14.0 * ReachHip, 0.0);
                    LeftArm = FRotator(FMath::Lerp(34.0, 48.0, T), 0.0, -16.0);
                    RightArm = FRotator(FMath::Lerp(-14.0, 46.0, T) - 24.0 * ReachHip, 0.0, FMath::Lerp(-18.0, 16.0, T));
                }
                else if (P < 0.80)
                {
                    // Phase 2 (22..80%): Deliberate, weighted injury-specific TCCC treatment!
                    const double PhaseT = (P - 0.22) / 0.58;
                    if (Proc == ERiverfrontInjuryType::LimbTourniquet)
                    {
                        if (PhaseT < 0.40)
                        {
                            MedicPoseMode = PoseMode_MedicPhase2A;
                            // Route CAT strap around upper thigh & pull slack tight
                            const double WrapWave = FMath::Sin(Now * 2.1);
                            MedicTorso = FRotator(-37.0 + 2.5 * WrapWave, -8.0, 4.0 * WrapWave);
                            MedicHead = FRotator(-22.0, -6.0, 0.0);
                            LeftArm = FRotator(56.0 + 7.0 * WrapWave, 0.0, -20.0);
                            RightArm = FRotator(56.0 - 7.0 * WrapWave, 0.0, 20.0);
                        }
                        else
                        {
                            MedicPoseMode = PoseMode_MedicPhase2B;
                            // Deliberate windlass rod cranking turns (slow weighty torque with torso bracing!)
                            const double Crank = FMath::Sin(Now * 2.5);
                            const double Torque = FMath::Cos(Now * 2.5);
                            MedicTorso = FRotator(-39.0 + 3.0 * Torque, -10.0 + 5.0 * Crank, 6.0 * Crank);
                            MedicHead = FRotator(-24.0, -4.0 + 4.0 * Crank, 0.0);
                            LeftArm = FRotator(58.0, 0.0, -22.0); // pins strap base steady
                            RightArm = FRotator(52.0 + 11.0 * Crank, 0.0, 18.0 + 18.0 * Torque); // twists windlass rod!
                        }
                    }
                    else if (Proc == ERiverfrontInjuryType::ChestSeal)
                    {
                        if (PhaseT < 0.30)
                        {
                            MedicPoseMode = PoseMode_MedicPhase2A;
                            // Hold sterile chest seal packet steady and peel backing liner smoothly!
                            const double PeelT = FMath::SmoothStep(0.0, 0.30, PhaseT);
                            MedicTorso = FRotator(-26.0, 4.0 * PeelT, 0.0);
                            MedicHead = FRotator(-18.0, 0.0, 0.0);
                            LeftArm = FRotator(48.0, 0.0, -22.0);
                            RightArm = FRotator(46.0 + 10.0 * PeelT, 0.0, FMath::Lerp(20.0, -14.0, PeelT));
                        }
                        else
                        {
                            MedicPoseMode = PoseMode_MedicPhase2B;
                            // Press vented seal firmly onto chest and smooth edges in slow circular palm sweeps!
                            const double PressS = FMath::Sin(Now * 1.85);
                            const double PressC = FMath::Cos(Now * 1.85);
                            MedicTorso = FRotator(-41.0 + 2.5 * PressS, 3.0 * PressC, 2.5 * PressC);
                            MedicHead = FRotator(-24.0, 3.0 * PressC, 0.0);
                            LeftArm = FRotator(60.0 + 5.0 * PressS, 0.0, -18.0 - 8.0 * PressC);
                            RightArm = FRotator(60.0 - 5.0 * PressS, 0.0, 18.0 + 8.0 * PressC);
                        }
                    }
                    else
                    {
                        MedicPoseMode = PoseMode_MedicPhase2A;
                        // Field Bandage: slow alternating two-hand figure-8 compression wrapping around arm/shoulder!
                        const double WrapL = FMath::Sin(Now * 2.15);
                        const double WrapR = FMath::Sin(Now * 2.15 + 1.55);
                        MedicTorso = FRotator(-35.0 + 2.5 * WrapL, 4.0 * WrapR, 3.5 * WrapL);
                        MedicHead = FRotator(-20.0, 4.0 * WrapR, 0.0);
                        LeftArm = FRotator(54.0 + 10.0 * WrapL, 0.0, -20.0 - 8.0 * WrapR);
                        RightArm = FRotator(54.0 + 10.0 * WrapR, 0.0, 20.0 + 8.0 * WrapL);
                    }
                }
                else
                {
                    MedicPoseMode = PoseMode_MedicPhase3;
                    // Phase 3 (80..100%): Secure dressing, check casualty's breathing/shoulder, and help steady them up!
                    const double EndT = FMath::SmoothStep(0.80, 1.0, P);
                    const double PatWave = FMath::Sin(EndT * UE_DOUBLE_PI * 2.0);
                    MedicTorso = FRotator(FMath::Lerp(-34.0, -18.0, EndT), 0.0, 0.0);
                    MedicHead = FRotator(FMath::Lerp(-20.0, -8.0, EndT), 6.0 * PatWave, 0.0);
                    LeftArm = FRotator(FMath::Lerp(54.0, 36.0, EndT), 0.0, -16.0);
                    RightArm = FRotator(FMath::Lerp(52.0, 38.0, EndT) + 6.0 * PatWave, 0.0, 14.0);
                }

                Soldier.Torso->SetRelativeRotation(MedicTorso);
                Soldier.Head->SetRelativeRotation(MedicHead);
                PoseSoldierArm(Soldier, 0, LeftArm, 0.0, 0.0);
                PoseSoldierArm(Soldier, 1, RightArm, 0.0, 0.0);

                Soldier.SeatedBlend = FMath::FInterpConstantTo(Soldier.SeatedBlend, 0.0, DeltaSeconds, 3.0);
                Soldier.PackDropBlend = FMath::FInterpConstantTo(Soldier.PackDropBlend, 0.0, DeltaSeconds, 3.0);
                Soldier.ActiveGaitBlend = FMath::FInterpConstantTo(Soldier.ActiveGaitBlend, 0.0, DeltaSeconds, 8.0);
                Soldier.WallIdleBlend = FMath::FInterpConstantTo(Soldier.WallIdleBlend, 0.0, DeltaSeconds, 6.0);
                ApplySmoothedPoseAndUpdateSkin(Soldier, DeltaSeconds, MedicPoseMode, 11.5, 7.5, 0.48);
                continue;
            }
        }

        const bool bLimping = Soldier.IsLimping();
        const double LimpSign = Soldier.DownSideSign;
        const bool bSoldierMoving = bIsMedic || ((bBoundingOverwatch || bFlankTeamSplit) ? IsTeamCurrentlyMoving(Spec.Team) : bMoving);
        const bool bWanders = Spec.IdlePose == ERiverfrontIdlePose::Wander && Index != ActiveIdleRestSoldier;
        const bool bKneels = Spec.IdlePose == ERiverfrontIdlePose::Kneel;
        const double Phase = Soldier.Phase;
        const double Drift = Now * 0.68 + Phase;
        // Realistic combat jog/rush cadence (~165 steps/min; slower asymmetrical limp if walking-wounded!)
        const double RunRate = ((bBoundingOverwatch || bFlankTeamSplit) ? 9.2 : 8.4) * (bLimping ? 0.78 : 1.0);
        const double ShotAge = Now - Soldier.LastShotAt;
        const double Kick = FMath::Square(FMath::Max(0.0, 1.0 - ShotAge / 0.19));
        const double Raise = FMath::Max(0.0, 1.0 - (Now - Soldier.LastGrenadeAt) / 0.42);

        // Smooth 0.95s in-place stand-up transition right after Buddy Aid stabilizes a downed casualty (NEVER snaps or slides!)
        const double StandUpAge = Now - Soldier.WoundedAt;
        const bool bGettingUp = bLimping && !bIsMedic && Soldier.bDressingApplied && StandUpAge >= 0.0 && StandUpAge < 0.95;
        if (bGettingUp)
        {
            const double T = FMath::SmoothStep(0.0, 0.95, StandUpAge);
            const double Mid = FMath::Sin(T * UE_DOUBLE_PI);
            const FVector HorzPos = Rotation.RotateVector(FVector(Soldier.Placement.X, Soldier.Placement.Y, 0.0));
            const FVector2D StandWorldXY = GroundPosition + FVector2D(HorzPos.X, HorzPos.Y);
            const double StepHeight = Environment->SurfaceZ(StandWorldXY) - BaseHeight;
            Soldier.Root->SetRelativeLocation(FVector(Soldier.Placement.X, Soldier.Placement.Y, StepHeight) * Cm);
            // Push up smoothly from seated/kneeling on grass (18 cm) -> one-knee rise (50 cm) -> hunched standing (86 cm)
            const double RiseHipZ = T < 0.45
                ? FMath::Lerp(18.0, 50.0, FMath::SmoothStep(0.0, 0.45, T))
                : FMath::Lerp(50.0, 86.0, FMath::SmoothStep(0.45, 1.0, T));
            Soldier.Hips->SetRelativeLocation(FVector(4.0 * Mid, 0.0, RiseHipZ));
            const FRotator RiseTorso(FMath::Lerp(14.0, -10.0, T) - 18.0 * Mid, 0.0, LimpSign * 8.0 * T);
            Soldier.Torso->SetRelativeRotation(RiseTorso);
            Soldier.Head->SetRelativeRotation(FRotator(-12.0 * Mid, 0.0, 0.0));
            // Pack returns cleanly onto back as soldier gets upright
            const FQuat RiseQ = RiseTorso.Quaternion();
            const FVector PackOnGrass = RiseQ.UnrotateVector(FVector(-20.0, -LimpSign * 36.0, 12.0) - Soldier.Hips->GetRelativeLocation());
            Soldier.Pack->SetRelativeLocation(FMath::Lerp(PackOnGrass, StowedPack, FMath::SmoothStep(0.25, 0.90, T)));
            Soldier.Pack->SetRelativeRotation(FQuat::Slerp(RiseQ.Inverse() * FRotator(86.0, LimpSign * 22.0, 0.0).Quaternion(), FQuat::Identity, FMath::SmoothStep(0.25, 0.90, T)));
            Soldier.Weapon->SetRelativeLocation(FMath::Lerp(FVector(22.0, 18.0, 12.0), FVector(27.5, 13.5, 28.0), T));
            Soldier.Weapon->SetRelativeRotation(FQuat::Slerp(FRotator(-35.0, -18.0, 0.0).Quaternion(), FRotator(-14.0, 0.0, 0.0).Quaternion(), T));
            // Legs push smoothly off the grass from kneeling push-up into standing!
            const double FrontThigh = FMath::Lerp(96.0, 8.0, T);
            const double FrontShin = FMath::Lerp(-98.0, -12.0, T);
            const double RearThigh = FMath::Lerp(-12.0, -4.0, T);
            const double RearShin = FMath::Lerp(-92.0, -8.0, T);
            Soldier.Thighs[0]->SetRelativeRotation(FRotator(FrontThigh, -6.0, -4.0));
            Soldier.Shins[0]->SetRelativeRotation(FRotator(FrontShin, 0.0, 0.0));
            Soldier.Thighs[1]->SetRelativeRotation(FRotator(RearThigh, 6.0, 4.0));
            Soldier.Shins[1]->SetRelativeRotation(FRotator(RearShin, 0.0, 0.0));
            PoseSoldierArm(Soldier, 0, FRotator(42.0, 0.0, -12.0), FMath::SmoothStep(0.35, 0.95, T), 0.0);
            PoseSoldierArm(Soldier, 1, FRotator(36.0, 0.0, 12.0), FMath::SmoothStep(0.35, 0.95, T), 0.0);
            Soldier.SeatedBlend = 0.0;
            Soldier.PackDropBlend = 0.0;
            Soldier.ActiveGaitBlend = 0.0;
            // Smoothly rolls pelvis & legs from exact downed pose on frame 1 (zero snap!) into upright stand-up
            ApplySmoothedPoseAndUpdateSkin(Soldier, DeltaSeconds, PoseMode_GettingUp, 11.5, 7.0, 0.55);
            continue;
        }

        FVector2D Goal(Spec.X, Spec.Y);
        FVector2D TeamOffset = FVector2D::ZeroVector;
        if (bBoundingOverwatch || bFlankTeamSplit)
        {
            const FVector2D WorldDelta = GetEffectiveTeamAnchor(Spec.Team) - GroundPosition;
            const FVector LocalDelta = Rotation.UnrotateVector(FVector(WorldDelta.X, WorldDelta.Y, 0));
            TeamOffset = FVector2D(LocalDelta.X, LocalDelta.Y);
            // Doctrinal dispersed fireteam wedge (~3.5-4.5 m between individual soldiers, centered cleanly on this fireteam's lane!)
            static const FVector2D AlphaWedge[] = {
                {2.4, -0.4}, {1.6, 2.7}, {0.2, -3.5}, {-1.8, 1.4}, {-0.9, -6.2}, {-3.4, -2.1}
            };
            static const FVector2D BravoWedge[] = {
                {2.3, 0.5}, {0.7, 3.6}, {-1.1, -2.2}, {-2.6, 4.4}, {-3.1, 0.8}
            };
            int32 SlotInTeam = 0;
            for (int32 Prior = 0; Prior < Index; ++Prior)
            {
                if (GetSoldierSpec(Prior).Team == Spec.Team)
                {
                    ++SlotInTeam;
                }
            }
            const FVector2D LocalSlot = (Spec.Team == ERiverfrontTeam::Alpha)
                ? AlphaWedge[SlotInTeam % UE_ARRAY_COUNT(AlphaWedge)]
                : BravoWedge[SlotInTeam % UE_ARRAY_COUNT(BravoWedge)];
            Goal = TeamOffset + LocalSlot;
        }
        auto InWorld = [&](FVector2D Offset)
        {
            const FVector Horizontal = Rotation.RotateVector(FVector(Offset.X, Offset.Y, 0));
            return GroundPosition + FVector2D(Horizontal.X, Horizontal.Y);
        };
        auto WorldToLocal2D = [&](FVector2D WorldXY)
        {
            const FVector Local3 = Rotation.UnrotateVector(FVector(WorldXY.X - GroundPosition.X, WorldXY.Y - GroundPosition.Y, 0.0));
            return FVector2D(Local3.X, Local3.Y);
        };
        // Autonomous US 360-degree Defensive Casualty Perimeter: healthy soldiers automatically form a protective cordon around their fallen buddy!
        // Never pull Bravo flankers away from Fire & Maneuver, override explicit Tactical angle slots, or spin slots when AimYaw shifts!
        if (Side == ERiverfrontSide::Allied && bCasualtyPerimeterActive && !bSoldierMoving && !bMedicRunning && !bBoundingOverwatch
            && !Soldier.bHasAngleSlot && (!bFlankTeamSplit || Spec.Team == ERiverfrontTeam::Alpha))
        {
            int32 GuardSlot = 0;
            int32 GuardTotal = 0;
            for (int32 SIdx = 0; SIdx < Soldiers.Num(); ++SIdx)
            {
                if (!Soldiers[SIdx].IsDown() && !Soldiers[SIdx].bEvacuated && !Soldiers[SIdx].bCapturedByEnemy
                    && !(bRenderingAid && SIdx == AidMedicIndex))
                {
                    if (SIdx < Index) ++GuardSlot;
                    ++GuardTotal;
                }
            }
            // Use fixed squad facing (never jittering AimYaw) so perimeter positions never spin and unsettle firing soldiers!
            const double ThreatRad = FMath::DegreesToRadians(GetActorRotation().Yaw);
            const double SpreadAngle = (GuardTotal > 0)
                ? (ThreatRad + ((double(GuardSlot) / double(GuardTotal)) - 0.5) * (2.0 * UE_DOUBLE_PI * 0.92))
                : ThreatRad;
            const double RingRadius = (GuardSlot % 2 == 0) ? 2.65 : 3.35;
            const FVector2D PerimWorld = CasualtyPerimeterCenter + FVector2D(FMath::Cos(SpreadAngle), FMath::Sin(SpreadAngle)) * RingRadius;
            if (Environment->CanMoveTo(PerimWorld, 0.24f))
            {
                Goal = WorldToLocal2D(PerimWorld);
            }
        }
        const bool bIdleWalk = bWanders && !bSoldierMoving && !bAlert && !Soldier.CoverSlot && !Soldier.bHasAngleSlot
            && !bOrderedNaturalCover && !WallFor(Index).bHasWall && !Soldier.bWasSquadMoving
            && FVector2D::DistSquared(Soldier.Placement, Goal) < FMath::Square(0.5);
        double IdleYaw = Soldier.IdleBlend * FMath::Sin(Drift) * 9.0;
        if (bIdleWalk)
        {
            // Keep idle infantry cohesive in formation (subtle weight-shift/step, never wandering far out of formation)
            auto Pause = [&]()
            {
                Soldier.bWanderWalking = false;
                Soldier.WanderNextDecision = Now + Soldier.WanderRandom.FRandRange(2.40f, 5.20f);
            };
            if (Soldier.WanderNextDecision == 0.0)
            {
                Pause();
            }
            if (!Soldier.bWanderWalking && Now >= Soldier.WanderNextDecision)
            {
                const double Angle = Soldier.WanderRandom.FRandRange(-UE_PI, UE_PI);
                const double Radius = Soldier.WanderRandom.FRandRange(0.15f, 0.38f);
                Soldier.WanderDestination = Goal + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius;
                const FVector2D ToDestination = Soldier.WanderDestination - Soldier.Placement;
                const FVector2D Midpoint = Soldier.Placement + ToDestination * 0.5;
                if (ToDestination.SizeSquared() > FMath::Square(0.32)
                    && Environment->CanMoveTo(InWorld(Midpoint), 0.19f)
                    && Environment->CanMoveTo(InWorld(Soldier.WanderDestination), 0.19f))
                {
                    Soldier.WanderSpeed = Soldier.WanderRandom.FRandRange(0.43f, 0.68f);
                    Soldier.bWanderWalking = true;
                }
                else
                {
                    Pause();
                }
            }

            Goal = Soldier.Placement;
            IdleYaw = Soldier.Root->GetRelativeRotation().Yaw;
            if (Soldier.bWanderWalking)
            {
                const FVector2D ToDestination = Soldier.WanderDestination - Soldier.Placement;
                const double Remaining = ToDestination.Size();
                if (Remaining < 0.025)
                {
                    Pause();
                }
                else
                {
                    const double Heading = FMath::RadiansToDegrees(FMath::Atan2(ToDestination.Y, ToDestination.X));
                    const double Turn = FMath::Abs(FMath::FindDeltaAngleDegrees(IdleYaw, Heading));
                    IdleYaw = Heading;
                    const double Pace = Soldier.WanderSpeed * FMath::SmoothStep(0.0, 0.32, Remaining);
                    if (Turn < 28.0)
                    {
                        const double Step = FMath::Min(Remaining, FMath::Max(0.12, Pace) * DeltaSeconds);
                        const FVector2D Next = Soldier.Placement + ToDestination * (Step / Remaining);
                        if (Environment->CanMoveTo(InWorld(Next), 0.19f))
                        {
                            Goal = Next;
                        }
                        else
                        {
                            Pause();
                        }
                    }
                }
            }
        }
        else
        {
            Soldier.WanderNextDecision = 0.0;
            Soldier.bWanderWalking = false;
        }

        ERiverfrontShelter Shelter = ERiverfrontShelter::Open;
        ERiverfrontNaturalStance NaturalStance = ERiverfrontNaturalStance::Default;
        double NaturalLeanSide = 0.0;
        bool bOnWallEdge = false;
        bool bRearGuard = false;
        double WallEdgeSign = 0.0;
        FVector2D WallSafeNormal = FVector2D::ZeroVector;
        bool bCoverOverflowProne = false;
        if (Soldier.CoverSlot && !bMedicRunning)
        {
            Goal = WorldToLocal2D(*Soldier.CoverSlot);
            WallSafeNormal = WallFor(Index).SafeNormal;
            Shelter = Soldier.bFrontRank ? ERiverfrontShelter::Cover : ERiverfrontShelter::Open;
            bCoverOverflowProne = !Soldier.bFrontRank;
            bOnWallEdge = Soldier.CoverEdge != 0.0;
            WallEdgeSign = Soldier.CoverEdge;
            if (!Soldier.bPoseInitialized) Soldier.Placement = Goal;
        }
        else if (!bSoldierMoving && !bMedicRunning && !IsSniperTeam())
        {
            const int32 TeamIdx = (Spec.Team == ERiverfrontTeam::Alpha) ? 0 : 1;
            const FTeamWallStack& Wall = TeamWalls[TeamIdx];
            // Building stacks have their own corner and rear-guard poses.
            const int32 MaxWallFit = FMath::Max(4, FMath::FloorToInt((Wall.WallLen - 0.30) / 0.72) + 2);
            const bool bWholeSquadOnWall = !bBoundingOverwatch && Soldiers.Num() <= FMath::Min(11, MaxWallFit);
            const bool bTakeWallSlot = Wall.bIsBuildingWall
                && (bWholeSquadOnWall || bBoundingOverwatch || Spec.Team == ERiverfrontTeam::Alpha);
            if (bTakeWallSlot)
            {
                int32 FixedSlotIdx = 0;
                int32 FixedWallSlots = 0;
                for (int32 S = 0; S < Soldiers.Num(); ++S)
                {
                    if (bWholeSquadOnWall || GetSoldierSpec(S).Team == Spec.Team)
                    {
                        if (S < Index) ++FixedSlotIdx;
                        ++FixedWallSlots;
                    }
                }
                FVector2D WorldSlot;
                const int32 RearCount = (FixedWallSlots >= 5) ? 2 : ((FixedWallSlots >= 3) ? 1 : 0);
                const int32 MainCount = FixedWallSlots - RearCount;
                if (FixedSlotIdx >= MainCount)
                {
                    // Rear guard duty: 1-2 soldiers watch the rear flank behind the building stack
                    bRearGuard = true;
                    const double RearSide = (RearCount == 1) ? 0.0 : ((FixedSlotIdx == MainCount) ? -1.0 : 1.0);
                    WorldSlot = Wall.SafeCenter + Wall.SafeNormal * 1.35 + Wall.AlongWall * (RearSide * 1.35);
                }
                else
                {
                    const double Span = FMath::Max(1.2, FMath::Min(Wall.WallLen - 0.35, MainCount * 0.95));
                    const double Frac = (MainCount <= 1) ? 0.0 : (double(FixedSlotIdx) / double(MainCount - 1) - 0.5);
                    const bool bCorner = (MainCount >= 2) && (FixedSlotIdx == 0 || FixedSlotIdx == MainCount - 1);
                    const double CornerHalf = FMath::Max(0.6, Wall.WallLen * 0.5 - 0.25);
                    const double AlongPos = bCorner ? ((FixedSlotIdx == 0 ? -1.0 : 1.0) * CornerHalf) : (Frac * Span);
                    const double DepthOff = bCorner ? 0.06 : -0.14;
                    WorldSlot = Wall.SafeCenter + Wall.AlongWall * AlongPos + Wall.SafeNormal * (DepthOff - 0.32);
                    if (bCorner)
                    {
                        bOnWallEdge = true;
                        WallEdgeSign = (FixedSlotIdx == 0) ? -1.0 : 1.0;
                    }
                }
                if (Environment->CanMoveTo(WorldSlot, 0.14f))
                {
                    Shelter = ERiverfrontShelter::Cover;
                    WallSafeNormal = Wall.SafeNormal;
                    const FVector2D Shift = WorldSlot - GroundPosition;
                    const FVector Local = Rotation.UnrotateVector(FVector(Shift.X, Shift.Y, 0));
                    Goal = {Local.X, Local.Y};
                    // On initial spawn behind a cover wall, never leave front-rank formation offsets stranded on the enemy side of the wall!
                    if (!Soldier.bPoseInitialized)
                    {
                        const FVector2D CurW = InWorld(Soldier.Placement);
                        const double SideDot = FVector2D::DotProduct(CurW - Wall.SafeCenter, Wall.SafeNormal);
                        if (SideDot < -0.10 || !Environment->CanMoveTo(CurW, 0.14f))
                        {
                            Soldier.Placement = Goal;
                        }
                    }
                }
            }
            if (Wall.bIsBuildingWall && !bTakeWallSlot)
            {
                // Overflow fireteam (e.g. Bravo when Alpha fills the cover wall):
                // 1) Try to claim the nearest alternate cover wall within 11.5 m (excluding the primary wall).
                // 2) Otherwise check for nearby infantry shelter (cover/concealment) outside the primary wall.
                // 3) If no nearby cover exists, spread behind the cover apron and go prone!
                bool bFoundOverflowCover = false;
                FBox2D AltBarrier;
                FVector2D AltSafeCenter, AltSafeNormal, AltAlongWall;
                double AltWallLen = 0.0;
                if (Environment->FindAlternateCoverWallNear(GroundPosition, ThreatDir, Wall.SafeCenter, 11.5,
                    AltBarrier, AltSafeCenter, AltSafeNormal, AltAlongWall, AltWallLen))
                {
                    int32 OverflowIdx = 0;
                    int32 OverflowCount = 0;
                    for (int32 S = 0; S < Soldiers.Num(); ++S)
                    {
                        if (GetSoldierSpec(S).Team == Spec.Team)
                        {
                            if (S < Index) ++OverflowIdx;
                            ++OverflowCount;
                        }
                    }
                    OverflowCount = FMath::Max(1, OverflowCount);
                    const double AltSpan = FMath::Max(1.0, AltWallLen - 0.65);
                    const double AltFrac = (OverflowCount == 1) ? 0.0 : (double(OverflowIdx) / double(OverflowCount - 1) - 0.5);
                    const double AltDepth = (OverflowIdx % 2 == 0) ? -0.26 : -0.22;
                    const FVector2D AltSlot = AltSafeCenter + AltAlongWall * (AltFrac * AltSpan) + AltSafeNormal * AltDepth;
                    if (Environment->CanMoveTo(AltSlot, 0.14f))
                    {
                        Shelter = ERiverfrontShelter::Cover;
                        WallSafeNormal = AltSafeNormal;
                        const FVector2D Shift = AltSlot - GroundPosition;
                        const FVector Local = Rotation.UnrotateVector(FVector(Shift.X, Shift.Y, 0));
                        Goal = {Local.X, Local.Y};
                        bFoundOverflowCover = true;
                        if (!Soldier.bPoseInitialized)
                        {
                            const FVector2D CurW = InWorld(Soldier.Placement);
                            if (FVector2D::DotProduct(CurW - AltSafeCenter, AltSafeNormal) < -0.10 || !Environment->CanMoveTo(CurW, 0.14f))
                            {
                                Soldier.Placement = Goal;
                            }
                        }
                    }
                }
                if (!bFoundOverflowCover)
                {
                    // Keep non-wall support fireteam cleanly behind the primary wall apron so they NEVER stand inside Alpha's line or on the enemy side!
                    FVector2D PushedWorld = InWorld(Goal);
                    const FVector2D RelToWall = PushedWorld - Wall.SafeCenter;
                    const double AlongDist = FVector2D::DotProduct(RelToWall, Wall.AlongWall);
                    const double NormalDist = FVector2D::DotProduct(RelToWall, Wall.SafeNormal);
                    if (FMath::Abs(AlongDist) < Wall.WallLen * 0.5 + 1.35 && NormalDist < 2.25)
                    {
                        const FVector2D Cand = PushedWorld + Wall.SafeNormal * (2.25 - NormalDist);
                        if (Environment->CanMoveTo(Cand, 0.22f))
                        {
                            PushedWorld = Cand;
                            const FVector2D Shift = PushedWorld - GroundPosition;
                            const FVector Local = Rotation.UnrotateVector(FVector(Shift.X, Shift.Y, 0));
                            Goal = {Local.X, Local.Y};
                        }
                    }
                    const FRiverfrontShelterSpot NearSpot = Environment->FindInfantryShelter(PushedWorld, ThreatDir, Index, &ClaimedNaturalSpots);
                    if (NearSpot.Kind != ERiverfrontShelter::Open
                        && FVector2D::Distance(NearSpot.Position, Wall.SafeCenter) > 2.2
                        && Environment->CanMoveTo(NearSpot.Position, 0.16f))
                    {
                        Shelter = NearSpot.Kind;
                        NaturalStance = NearSpot.NaturalStance;
                        NaturalLeanSide = NearSpot.LeanSide;
                        if (NearSpot.NaturalStance != ERiverfrontNaturalStance::Default)
                        {
                            ClaimedNaturalSpots.Add(NearSpot.Position);
                        }
                        const FVector2D Shift = NearSpot.Position - GroundPosition;
                        const FVector Local = Rotation.UnrotateVector(FVector(Shift.X, Shift.Y, 0));
                        Goal = {Local.X, Local.Y};
                    }
                    else
                    {
                        bCoverOverflowProne = true;
                    }
                    if (!Soldier.bPoseInitialized)
                    {
                        const FVector2D CurW = InWorld(Soldier.Placement);
                        const double CurNormalDist = FVector2D::DotProduct(CurW - Wall.SafeCenter, Wall.SafeNormal);
                        if (CurNormalDist < 0.60 || !Environment->CanMoveTo(CurW, 0.14f))
                        {
                            Soldier.Placement = Goal;
                        }
                    }
                }
            }
            else if (bDiggingFoxhole)
            {
                Shelter = ERiverfrontShelter::Cover;
            }
            else if ((bAlert || bOrderedNaturalCover || !CoverThreatHint.IsNearlyZero() || bHasOrderedCoverFacing) && Shelter == ERiverfrontShelter::Open)
            {
                const FRiverfrontShelterSpot Spot = Environment->FindInfantryShelter(InWorld(Goal), ThreatDir, Index, &ClaimedNaturalSpots);
                if (bAlert || Spot.Kind == ERiverfrontShelter::Cover)
                {
                    Shelter = Spot.Kind;
                    NaturalStance = Spot.NaturalStance;
                    NaturalLeanSide = Spot.LeanSide;
                    if (Spot.Kind == ERiverfrontShelter::Cover)
                    {
                        ClaimedNaturalSpots.Add(Spot.Position);
                    }
                    const FVector2D Shift = Spot.Position - GroundPosition;
                    const FVector Local = Rotation.UnrotateVector(FVector(Shift.X, Shift.Y, 0));
                    Goal = {Local.X, Local.Y};
                    if (!Soldier.bPoseInitialized && Spot.NaturalStance != ERiverfrontNaturalStance::Default)
                    {
                        Soldier.Placement = Goal;
                    }
                }
            }
        }

        // Capture the base non-angle goal so stuck-settling off an unreachable AngleSlot doesn't immediately re-wake on the next frame.
        const FVector2D BaseGoalWorld = InWorld(Goal);
        // Seek Angles micro-positioning override (wreck climbing, side-edge pieing, adjacent trees)
        const bool bAllowAngleHere = Soldier.bHasAngleSlot && !bSoldierMoving && !bMedicRunning
            && (!bFlankTeamSplit || Spec.Team == ERiverfrontTeam::Alpha);
        const bool bElevatedGoal = bAllowAngleHere && Soldier.AngleSlotElevM > 0.05;
        if (bAllowAngleHere)
        {
            if (bElevatedGoal && Soldier.ClimbPhase == FRiverfrontSoldierVisual::EClimbPhase::ApproachMount)
            {
                Goal = WorldToLocal2D(Soldier.ClimbMountGroundPos);
            }
            else
            {
                Goal = WorldToLocal2D(Soldier.AngleSlotWorld);
            }
            Shelter = ERiverfrontShelter::Cover;
            WallSafeNormal = -Soldier.AngleSlotFace;
            bCoverOverflowProne = false;
            bOnWallEdge = !bElevatedGoal;
            WallEdgeSign = (Index % 2 == 0) ? -1.0 : 1.0;
        }

        if (IsGarrisoned())
        {
            if (HouseFloor != 2) Soldier.WorldPos = Soldier.WindowPosition;
            Goal = WorldToLocal2D(Soldier.WindowPosition);
            Soldier.Placement = WorldToLocal2D(Soldier.WorldPos);
            WallSafeNormal = -Soldier.WindowNormal;
            Shelter = ERiverfrontShelter::Cover;
            bCoverOverflowProne = false;
            bOnWallEdge = false;
        }

        // Independent world-space locomotion bootstrap (decouples every soldier from rigid squad-actor carousel pivoting!)
        const double ActorYawWorld = GetActorRotation().Yaw;
        if (!Soldier.bWorldLocomotionInit || !Soldier.bPoseInitialized)
        {
            Soldier.WorldPos = InWorld(Soldier.Placement);
            Soldier.PrevNetAnchorPos = Soldier.WorldPos;
            Soldier.NetSpeedMps = 0.0;
            Soldier.WorldVel = FVector2D::ZeroVector;
            Soldier.WorldYaw = FRotator::NormalizeAxis(ActorYawWorld + Soldier.Root->GetRelativeRotation().Yaw);
            Soldier.MoveTurnBank = 0.0;
            Soldier.PaceScale = 0.92 + 0.16 * FMath::Frac(FMath::Sin(Index * 12.9898 + 4.1414) * 43758.5453);
            Soldier.TurnRateScale = 0.84 + 0.32 * FMath::Frac(FMath::Sin(Index * 78.233 + 1.618) * 19341.123);
            Soldier.bWorldLocomotionInit = true;
        }
        else
        {
            // True post-separation net horizontal displacement (immune to treadmill pushback oscillation!)
            const double DtMeasure = FMath::Clamp(static_cast<double>(DeltaSeconds), 0.001, 0.1);
            const double RealStepM = FVector2D::Distance(Soldier.WorldPos, Soldier.PrevNetAnchorPos);
            Soldier.NetSpeedMps = FMath::FInterpTo(Soldier.NetSpeedMps, RealStepM / DtMeasure, DeltaSeconds, 9.0);
            Soldier.PrevNetAnchorPos = Soldier.WorldPos;
        }
        if (bSoldierMoving && !Soldier.bWasSquadMoving)
        {
            // Natural staggered move-out reaction: point man steps off immediately, rear flankers react 0.08..0.28s later
            const double RearRank = FMath::Clamp((-Goal.X + 2.8) / 5.6, 0.0, 1.0);
            const double Jitter = 0.07 * FMath::Frac(FMath::Sin(Index * 31.7 + Now * 1.3) * 43758.5);
            Soldier.MoveReactionUntil = Now + RearRank * 0.20 + Jitter;
        }
        Soldier.bWasSquadMoving = bSoldierMoving;
        if (!bMedicRunning && !bIdleWalk && !Soldier.bVaulting)
        {
            Soldier.Placement = WorldToLocal2D(Soldier.WorldPos);
        }

        // --- Athletic Low-Cover Wall Vault / Hurdle Hop (left hand plants on concrete/sandbag crest, tucked legs swing cleanly over!) ---
        if (Soldier.bVaulting)
        {
            const double ElapsedVault = Now - Soldier.VaultStartAt;
            const double VT = FMath::Clamp(ElapsedVault / FMath::Max(0.25, Soldier.VaultDuration), 0.0, 1.0);
            // Smooth forward glide: brief hand-plant deceleration (0..0.20), fast athletic carry over crest (0.20..0.80), grounded landing stride (0.80..1.0)
            double HorizT = VT;
            if (VT < 0.20)
            {
                HorizT = 0.15 * FMath::SmoothStep(0.0, 0.20, VT);
            }
            else if (VT < 0.80)
            {
                HorizT = FMath::Lerp(0.15, 0.90, FMath::SmoothStep(0.20, 0.80, VT));
            }
            else
            {
                HorizT = FMath::Lerp(0.90, 1.0, FMath::SmoothStep(0.80, 1.0, VT));
            }

            const FVector2D VaultPos2D = FMath::Lerp(Soldier.VaultStartPos, Soldier.VaultEndPos, HorizT);
            const FVector2D VaultDir = (Soldier.VaultEndPos - Soldier.VaultStartPos).GetSafeNormal();
            const double GroundZNow = Environment->SurfaceZ(VaultPos2D);
            // Grounded military speed-vault clearance (120 cm wall -> RootZ peaks ~96 cm + tucked HipsZ ~78 cm -> boots clear cap cleanly across full wall width!)
            const double PeakLiftCm = FMath::Max(68.0, Soldier.VaultWallHeightM * 100.0 - 24.0);
            double LiftCm = 0.0;
            if (VT < 0.16)
            {
                LiftCm = PeakLiftCm * 0.10 * FMath::SmoothStep(0.0, 0.16, VT);
            }
            else if (VT < 0.84)
            {
                const double AirT = (VT - 0.16) / 0.68;
                const double Bell = FMath::Sin(UE_DOUBLE_PI * AirT);
                LiftCm = PeakLiftCm * FMath::Lerp(0.10, 1.0, FMath::Pow(FMath::Max(0.0, Bell), 0.52));
            }
            else
            {
                LiftCm = PeakLiftCm * 0.10 * (1.0 - FMath::SmoothStep(0.84, 0.92, VT));
            }

            Soldier.WorldPos = VaultPos2D;
            Soldier.Placement = WorldToLocal2D(VaultPos2D);
            Soldier.WorldYaw = TurnYawSmoothly(Soldier.WorldYaw, Soldier.VaultYaw, DeltaSeconds, 14.0, 460.0);
            Soldier.WorldVel = VaultDir * (FVector2D::Distance(Soldier.VaultStartPos, Soldier.VaultEndPos) / FMath::Max(0.3, Soldier.VaultDuration));
            Soldier.StrideDistance += Soldier.WorldVel.Size() * FMath::Clamp(static_cast<double>(DeltaSeconds), 0.001, 0.1);
            Soldier.MoveTurnBank = 0.0;
            Soldier.SeatedBlend = 0.0;
            Soldier.PackDropBlend = 0.0;
            Soldier.CoverBlend = 0.0;
            Soldier.ProneBlend = 0.0;
            Soldier.WallIdleBlend = 0.0;
            Soldier.ActiveGaitBlend = FMath::FInterpConstantTo(Soldier.ActiveGaitBlend, 1.0, DeltaSeconds, 8.0);

            Soldier.Root->SetWorldLocationAndRotation(
                FVector(VaultPos2D.X, VaultPos2D.Y, GroundZNow) * Cm + FVector(0.0, 0.0, LiftCm),
                FRotator(0.0, Soldier.WorldYaw, 0.0));

            // 3-stage athletic speed-vault pose:
            //   1. Plant left palm on wall cap & coil knees (0..0.20)
            //   2. Tuck knees high & swing legs cleanly right over wall crest while bracing on left arm & carrying rifle right (0.20..0.80)
            //   3. Extend legs to land solidly on grass, absorb impact crouch, and drive forward with rifle ready (0.80..1.00)
            const double AirPeak = (VT >= 0.16 && VT <= 0.84)
                ? FMath::Pow(FMath::Max(0.0, FMath::Sin(UE_DOUBLE_PI * FMath::Clamp((VT - 0.16) / 0.68, 0.0, 1.0))), 0.72) : 0.0;
            const double PlantReach = (VT >= 0.06 && VT <= 0.74)
                ? FMath::Sin(UE_DOUBLE_PI * FMath::Clamp((VT - 0.06) / 0.68, 0.0, 1.0)) : 0.0;
            const double LandAbsorb = (VT >= 0.80)
                ? FMath::Sin(UE_DOUBLE_PI * FMath::Clamp((VT - 0.80) / 0.20, 0.0, 1.0)) : 0.0;
            const double HipZNow = 88.0 - 10.0 * (1.0 - FMath::SmoothStep(0.0, 0.22, VT)) * FMath::SmoothStep(0.0, 0.12, VT)
                - 10.0 * AirPeak - 18.0 * LandAbsorb;
            Soldier.Hips->SetRelativeLocation(FVector(5.0 * AirPeak, 0.0, HipZNow));
            Soldier.Hips->SetRelativeRotation(FRotator(0.0, 0.0, 0.0));

            // Always dip torso slightly left onto the planted left palm while legs kick cleanly right (away from support arm!)
            const FRotator VaultTorso(
                -14.0 - 30.0 * AirPeak - 10.0 * LandAbsorb,
                14.0 * AirPeak,
                -22.0 * AirPeak);
            const FRotator VaultHead(
                22.0 * AirPeak - 6.0 * LandAbsorb,
                -12.0 * AirPeak,
                12.0 * AirPeak);
            Soldier.Torso->SetRelativeRotation(VaultTorso);
            Soldier.Head->SetRelativeRotation(VaultHead);
            Soldier.Pack->SetRelativeLocation(StowedPack);
            Soldier.Pack->SetRelativeRotation(FQuat::Identity);

            // Tuck knees & heels high and swing both legs cleanly right over the barrier crest (zero boot clipping!)
            const double FrontThigh = FMath::Lerp(28.0, 118.0, AirPeak) + 26.0 * LandAbsorb;
            const double FrontShin = FMath::Lerp(-32.0, -130.0, AirPeak) - 34.0 * LandAbsorb;
            const double RearThigh = FMath::Lerp(-18.0, 104.0, AirPeak) + 14.0 * LandAbsorb;
            const double RearShin = FMath::Lerp(-28.0, -128.0, AirPeak) - 24.0 * LandAbsorb;
            const double LegCant = 34.0 * AirPeak;
            Soldier.Thighs[0]->SetRelativeRotation(FRotator(FrontThigh, LegCant - 6.0, 18.0 * AirPeak));
            Soldier.Shins[0]->SetRelativeRotation(FRotator(FrontShin, 0.0, 0.0));
            Soldier.Thighs[1]->SetRelativeRotation(FRotator(RearThigh, LegCant + 8.0, 16.0 * AirPeak));
            Soldier.Shins[1]->SetRelativeRotation(FRotator(RearShin, 0.0, 0.0));

            // Left hand reaches down to plant firmly on concrete/sandbag crest & push off; right hand keeps rifle clear at right hip!
            const FVector PlantHand = FMath::Lerp(FVector(30.0, -16.0, 20.0), FVector(12.0, -26.0, -16.0), AirPeak);
            const FVector RifleCarryPos = FMath::Lerp(FVector(24.0, 15.0, 24.0), FVector(16.0, 24.0, 14.0), AirPeak);
            Soldier.Weapon->SetRelativeLocation(RifleCarryPos);
            Soldier.Weapon->SetRelativeRotation(FRotator(-16.0 - 12.0 * AirPeak, -12.0 * AirPeak, 14.0 * AirPeak));
            if (PlantReach > 0.08)
            {
                PoseHandToTorsoPoint(Soldier, 0, PlantHand, FVector(-0.15, -0.88, 0.32));
                PoseSoldierArm(Soldier, 1, FRotator(28.0, 0.0, 14.0), 1.0, 0.0);
            }
            else
            {
                PoseSoldierArm(Soldier, 0, FRotator(30.0, 0.0, -12.0), 1.0, 0.0);
                PoseSoldierArm(Soldier, 1, FRotator(28.0, 0.0, 12.0), 1.0, 0.0);
            }

            ApplySmoothedPoseAndUpdateSkin(Soldier, DeltaSeconds, PoseMode_WallVault, 24.0, 18.0, 0.16);

            if (VT >= 1.0)
            {
                Soldier.bVaulting = false;
                Soldier.VaultCooldownUntil = Now + 1.25;
                // Preserve crisp forward sprint momentum right out of landing!
                Soldier.WorldVel = VaultDir * (3.95 * Soldier.PaceScale);
            }
            continue;
        }

        // --- Wreck Climb-Up, Turret-Cover Perched Pose, and Safe Rear Dismount (ZERO hull sinking, ZERO dropping through steel!) ---
        {
            auto SolveDeckLegIK = [&](int32 Limb, const FVector& AnkleFromHip, double ToeDeg)
            {
                constexpr double LegThighLen = 43.0;
                constexpr double LegCalfLen = 36.0;
                const double Lat = (Limb == 0) ? -1.0 : 1.0;
                const FVector Boot = AnkleFromHip - FVector(0.0, Lat * 10.8, 0.0);
                const FQuat Toe = FRotator(0.0, Lat * ToeDeg, 0.0).Quaternion();
                const FVector Local = Toe.UnrotateVector(Boot);
                const FQuat Plane = Toe * FQuat(FVector::ForwardVector, FMath::Atan2(Local.Y, -Local.Z));
                const double D = FMath::Clamp(Boot.Size(), 18.0, LegThighLen + LegCalfLen - 0.5);
                const double Bend = FMath::Acos(FMath::Clamp((D * D - LegThighLen * LegThighLen - LegCalfLen * LegCalfLen) / (2.0 * LegThighLen * LegCalfLen), -1.0, 1.0));
                const double Flex = FMath::Atan2(LegCalfLen * FMath::Sin(Bend), LegThighLen + LegCalfLen * FMath::Cos(Bend));
                const FVector LocalBoot = Plane.UnrotateVector(Boot);
                const double Pitch = FMath::RadiansToDegrees(FMath::Atan2(LocalBoot.X, -LocalBoot.Z)) + FMath::RadiansToDegrees(Flex);
                Soldier.Thighs[Limb]->SetRelativeRotation(Plane * FRotator(Pitch, 0.0, 0.0).Quaternion());
                Soldier.Shins[Limb]->SetRelativeRotation(FRotator(-FMath::RadiansToDegrees(Bend), 0.0, 0.0));
            };

            using EClimb = FRiverfrontSoldierVisual::EClimbPhase;
            if (Soldier.ClimbPhase == EClimb::ApproachMount)
            {
                if (!bElevatedGoal || bSoldierMoving)
                {
                    Soldier.ClimbPhase = EClimb::None;
                }
                else
                {
                    const double DistMountSq = FVector2D::DistSquared(Soldier.WorldPos, Soldier.ClimbMountGroundPos);
                    const bool bUprightEnough = !Soldier.bPoseInitialized || (Soldier.ProneBlend < 0.25 && Soldier.SeatedBlend < 0.15 && Soldier.SmoothedHipsLoc.Z > 62.0);
                    if (DistMountSq <= FMath::Square(0.68) && bUprightEnough)
                    {
                        Soldier.ClimbPhase = EClimb::ClimbingUp;
                        Soldier.ClimbStartedAt = Now;
                        Soldier.ClimbStartXY = Soldier.WorldPos;
                        Soldier.WorldVel = FVector2D::ZeroVector;
                        Soldier.ActiveGaitBlend = 0.0;
                    }
                }
            }

            if (Soldier.ClimbPhase == EClimb::ClimbingUp)
            {
                constexpr double ClimbUpDur = 1.15;
                const double T = FMath::Clamp((Now - Soldier.ClimbStartedAt) / ClimbUpDur, 0.0, 1.0);
                const double GroundStartZ = Environment->SurfaceZ(Soldier.ClimbStartXY);
                // Coordinated mantle arc: lift onto rear deck lip AS forward body pulls onto top of louvers (zero hover behind drums!)
                const double LiftT = FMath::SmoothStep(0.08, 0.56, T);
                const double CurWorldZ = FMath::Lerp(GroundStartZ, Soldier.ClimbDeckWorldZ, LiftT);
                FVector2D CurXY = Soldier.ClimbStartXY;
                if (T < 0.66)
                {
                    const double HorizT = FMath::SmoothStep(0.14, 0.62, T);
                    CurXY = FMath::Lerp(Soldier.ClimbStartXY, Soldier.ClimbEdgeDeckPos, HorizT);
                }
                else
                {
                    const double ScramT = FMath::SmoothStep(0.66, 1.00, T);
                    CurXY = FMath::Lerp(Soldier.ClimbEdgeDeckPos, Soldier.ClimbPerchPos, ScramT);
                }

                const double FaceYaw = FMath::RadiansToDegrees(FMath::Atan2(Soldier.ClimbHullFwd.Y, Soldier.ClimbHullFwd.X));
                Soldier.WorldPos = CurXY;
                Soldier.Placement = WorldToLocal2D(CurXY);
                Soldier.WorldYaw = TurnYawSmoothly(Soldier.WorldYaw, FaceYaw, DeltaSeconds, 11.0, 340.0);
                Soldier.WorldVel = FVector2D::ZeroVector;
                Soldier.ActiveGaitBlend = 0.0;
                Soldier.MoveTurnBank = 0.0;
                Soldier.ProneBlend = 0.0;
                Soldier.CoverBlend = 0.0;
                Soldier.SeatedBlend = 0.0;
                Soldier.PackDropBlend = 0.0;
                Soldier.WallIdleBlend = 0.0;
                Soldier.CurrentElevM = CurWorldZ - Environment->SurfaceZ(CurXY);
                Soldier.bOnElevatedWreck = (T >= 0.50);

                Soldier.Root->SetWorldLocationAndRotation(
                    FVector(CurXY.X, CurXY.Y, CurWorldZ) * Cm,
                    FRotator(0.0, Soldier.WorldYaw, 0.0));

                // Authentic 3-stage tank-deck mantle: deep coil -> heavy forward lean + left hand plant + knee drive -> low crouch onto louvers
                const double Coil = FMath::Sin(UE_DOUBLE_PI * FMath::Clamp(T / 0.28, 0.0, 1.0));
                const double Mantle = FMath::Sin(UE_DOUBLE_PI * FMath::Clamp((T - 0.14) / 0.56, 0.0, 1.0));
                const double Scram = FMath::SmoothStep(0.64, 1.0, T);
                const double HipZ = FMath::Lerp(84.0 - 18.0 * Coil - 16.0 * Mantle, 52.0, Scram);
                const double HipX = FMath::Lerp(10.0 * Mantle, 2.0, Scram);
                const double HipY = FMath::Lerp(0.0, Soldier.ClimbTurretLeanSign * -3.0, Scram);
                Soldier.Hips->SetRelativeLocation(FVector(HipX, HipY, HipZ));
                Soldier.Hips->SetRelativeRotation(FRotator::ZeroRotator);

                const FRotator ClimbTorso(
                    FMath::Lerp(-22.0 * Coil - 46.0 * Mantle, -14.0, Scram),
                    FMath::Lerp(10.0 * Mantle, 8.0, Scram),
                    FMath::Lerp(-14.0 * Mantle, 0.0, Scram));
                const FRotator ClimbHead(
                    FMath::Lerp(16.0 * Coil + 30.0 * Mantle, 10.0, Scram),
                    0.0, 0.0);
                Soldier.Torso->SetRelativeRotation(ClimbTorso);
                Soldier.Head->SetRelativeRotation(ClimbHead);
                Soldier.Pack->SetRelativeLocation(StowedPack);
                Soldier.Pack->SetRelativeRotation(FQuat::Identity);

                if (T < 0.68)
                {
                    // Front knee drives high onto deck lip; rear leg presses hard off rear hull
                    const double FrontThigh = FMath::Lerp(34.0, 112.0, Mantle);
                    const double FrontShin = FMath::Lerp(-36.0, -118.0, Mantle);
                    const double RearThigh = FMath::Lerp(-10.0, 16.0, Mantle);
                    const double RearShin = FMath::Lerp(-24.0, -44.0, Mantle);
                    Soldier.Thighs[0]->SetRelativeRotation(FRotator(FrontThigh, -6.0, -4.0));
                    Soldier.Shins[0]->SetRelativeRotation(FRotator(FrontShin, 0.0, 0.0));
                    Soldier.Thighs[1]->SetRelativeRotation(FRotator(RearThigh, 6.0, 4.0));
                    Soldier.Shins[1]->SetRelativeRotation(FRotator(RearShin, 0.0, 0.0));
                }
                else
                {
                    // Grounded low crouch-step across louvers with boots strictly above louver Z
                    const double Stride = FMath::Sin((T - 0.66) / 0.34 * UE_DOUBLE_PI);
                    SolveDeckLegIK(0, FVector(20.0 + 6.0 * Stride, -13.0, 3.0 - HipZ), 8.0);
                    SolveDeckLegIK(1, FVector(-12.0 - 4.0 * Stride, 13.0, 3.0 - HipZ), 12.0);
                }

                // Rifle carried LEVEL/parallel across right flank (never diving toward squadmates below!), left palm planted firmly on deck!
                const FVector RifleCarry = FMath::Lerp(FVector(22.0, 22.0, 28.0), FVector(24.0, 12.0, 36.0), Scram);
                Soldier.Weapon->SetRelativeLocationAndRotation(RifleCarry,
                    FRotator(FMath::Lerp(6.0, -2.0, Scram), FMath::Lerp(-14.0, -8.0, Scram), FMath::Lerp(14.0, 0.0, Scram)));
                if (T < 0.66)
                {
                    // Extend left palm clearly forward-down to brace firmly onto the rear engine deck lip!
                    const FVector DeckGrab = FMath::Lerp(FVector(38.0, -16.0, 26.0), FVector(34.0, -14.0, -16.0), FMath::Clamp(T / 0.45, 0.0, 1.0));
                    PoseHandToTorsoPoint(Soldier, 0, DeckGrab, FVector(-0.10, -0.82, 0.45));
                    PoseSoldierArm(Soldier, 1, FRotator(28.0, 0.0, 14.0), 1.0, 0.0);
                }
                else
                {
                    PoseSoldierArm(Soldier, 0, FRotator(34.0, 0.0, -12.0), 1.0, 0.0);
                    PoseSoldierArm(Soldier, 1, FRotator(32.0, 0.0, 12.0), 1.0, 0.0);
                }

                ApplySmoothedPoseAndUpdateSkin(Soldier, DeltaSeconds, PoseMode_WreckClimb, 22.0, 14.0, 0.20);
                if (T >= 1.0)
                {
                    Soldier.ClimbPhase = (bElevatedGoal && !bSoldierMoving) ? EClimb::Perched : EClimb::StepToDismount;
                    Soldier.ClimbStartedAt = Now;
                    Soldier.ClimbStartXY = Soldier.ClimbPerchPos;
                    Soldier.PrevNetAnchorPos = Soldier.WorldPos;
                }
                continue;
            }

            if (Soldier.ClimbPhase == EClimb::Perched)
            {
                if (!bElevatedGoal || bSoldierMoving)
                {
                    Soldier.ClimbPhase = EClimb::StepToDismount;
                    Soldier.ClimbStartedAt = Now;
                    Soldier.ClimbStartXY = Soldier.WorldPos;
                }
                else
                {
                    const FVector2D CurXY = Soldier.ClimbPerchPos;
                    const double CurWorldZ = Soldier.ClimbDeckWorldZ;
                    Soldier.WorldPos = CurXY;
                    Soldier.Placement = WorldToLocal2D(CurXY);
                    Soldier.WorldVel = FVector2D::ZeroVector;
                    Soldier.NetSpeedMps = 0.0;
                    Soldier.PrevNetAnchorPos = CurXY;
                    Soldier.ActiveGaitBlend = 0.0;
                    Soldier.MoveTurnBank = 0.0;
                    Soldier.ProneBlend = 0.0;
                    Soldier.CoverBlend = 1.0;
                    Soldier.SeatedBlend = 0.0;
                    Soldier.PackDropBlend = 0.0;
                    Soldier.WallIdleBlend = 0.0;
                    Soldier.bSlotSettled = true;
                    Soldier.SettledPosRef = CurXY;
                    Soldier.SettledGoalRef = CurXY;
                    Soldier.CurrentElevM = CurWorldZ - Environment->SurfaceZ(CurXY);
                    Soldier.bOnElevatedWreck = true;

                    const FVector2D ShotDir = (AttackTarget && AttackTarget->IsAlive())
                        ? (AttackTarget->GetGroundPosition() - CurXY).GetSafeNormal()
                        : Soldier.AngleSlotFace.GetSafeNormal();
                    const double TargetWorldYaw = !ShotDir.IsNearlyZero()
                        ? FMath::RadiansToDegrees(FMath::Atan2(ShotDir.Y, ShotDir.X))
                        : Soldier.WorldYaw;
                    Soldier.WorldYaw = TurnYawSmoothly(Soldier.WorldYaw, TargetWorldYaw, DeltaSeconds, 7.5, 290.0);

                    Soldier.Root->SetWorldLocationAndRotation(
                        FVector(CurXY.X, CurXY.Y, CurWorldZ) * Cm,
                        FRotator(0.0, Soldier.WorldYaw, 0.0));

                    // Asynchronous turret-cover peek/duck cycle behind the cast turret cheek
                    if (Soldier.CoverPeekNextSwitch <= 0.0)
                    {
                        Soldier.bCoverPeeking = true;
                        Soldier.CoverPeekNextSwitch = Now + Soldier.WanderRandom.FRandRange(3.2f, 5.4f);
                    }
                    else if (Now >= Soldier.CoverPeekNextSwitch)
                    {
                        Soldier.bCoverPeeking = !Soldier.bCoverPeeking;
                        Soldier.CoverPeekNextSwitch = Now + (Soldier.bCoverPeeking
                            ? Soldier.WanderRandom.FRandRange(3.2f, 5.4f)
                            : Soldier.WanderRandom.FRandRange(1.4f, 2.5f));
                    }
                    const double RecentFire = FMath::Clamp(1.0 - (ShotAge - 0.25) / 1.35, 0.0, 1.0);
                    double PeekTarget = FMath::Max(FMath::Max(Kick, RecentFire), Soldier.bCoverPeeking ? 1.0 : 0.0);
                    if (IsPinned(Now) && Kick < 0.35) PeekTarget = 0.0;
                    if (IsSuppressReloading(Now)) PeekTarget = 0.0;
                    if (IsSuppressingFire(Now)) PeekTarget = 1.0;
                    Soldier.CoverPeekBlend = FMath::FInterpConstantTo(Soldier.CoverPeekBlend, PeekTarget, DeltaSeconds, IsPinned(Now) ? 5.2 : 2.6);
                    const double Peek = FMath::SmoothStep(0.0, 1.0, Soldier.CoverPeekBlend);
                    Soldier.AimShoulderBlend = FMath::FInterpConstantTo(Soldier.AimShoulderBlend, Peek > 0.25 ? 1.0 : 0.0, DeltaSeconds, 4.4);
                    const double SightPeek = FMath::SmoothStep(0.0, 1.0, Soldier.AimShoulderBlend);

                    // True low one-knee tactical kneeling cover behind the cast turret dome!
                    // Tuck behind dome when ducking/reloading; lean boldly laterally around turret cheek when aiming/firing.
                    // ALWAYS keep rifle aimed LEVEL downrange (zero downward barrel dive into turret ring/knee!).
                    const double LeanSign = (Soldier.ClimbTurretLeanSign >= 0.0) ? 1.0 : -1.0;
                    const double HipZ = FMath::Lerp(43.0, 48.0, Peek);
                    const double HipY = FMath::Lerp(-LeanSign * 4.0, LeanSign * 26.0, Peek);
                    const double HipX = FMath::Lerp(-4.0, 2.0, Peek);
                    const double Breathe = FMath::Sin(Now * 2.2 + Phase) * 0.5;
                    Soldier.Hips->SetRelativeLocation(FVector(HipX, HipY, HipZ + Breathe * 0.3));
                    Soldier.Hips->SetRelativeRotation(FRotator::ZeroRotator);

                    const FRotator PerchTorso(
                        FMath::Lerp(-13.0, -5.0 + 2.5 * Kick, Peek) + Breathe,
                        FMath::Lerp(-LeanSign * 6.0, 13.0, Peek),
                        FMath::Lerp(-LeanSign * 5.0, LeanSign * 17.0, Peek));
                    Soldier.Torso->SetRelativeRotation(PerchTorso);
                    const FQuat PerchTorsoQ = PerchTorso.Quaternion();

                    const FRotator PerchHead(
                        FMath::Lerp(-10.0, -6.0, Peek),
                        FMath::Lerp(0.0, -12.0, Peek),
                        FMath::Lerp(0.0, 18.0, Peek));
                    Soldier.Head->SetRelativeRotation(PerchHead);
                    if (SightPeek > 0.0)
                    {
                        Soldier.Head->SetRelativeRotation(FQuat::Slerp(
                            Soldier.Head->GetRelativeTransform().GetRotation(),
                            PerchTorsoQ.Inverse() * FRotator(-4.0, 0.0, 20.0).Quaternion(), SightPeek));
                    }
                    Soldier.Pack->SetRelativeLocation(StowedPack);
                    Soldier.Pack->SetRelativeRotation(FQuat::Identity);

                    // Grounded one-knee stance strictly ON TOP of louver slats (front boot flat via 2-bone IK; rear knee kneeling cleanly on slats!)
                    SolveDeckLegIK(0, FVector(24.0 - HipX, -14.0 - HipY * 0.35, 3.0 - HipZ), 10.0);
                    const double KneeCos = FMath::Clamp((HipZ - 7.5) / 43.0, -0.98, 0.98);
                    const double RearThigh = -FMath::RadiansToDegrees(FMath::Acos(KneeCos));
                    const double RearShinRel = -92.0 - RearThigh;
                    Soldier.Thighs[1]->SetRelativeRotation(FRotator(RearThigh, 8.0, 4.0));
                    Soldier.Shins[1]->SetRelativeRotation(FRotator(RearShinRel, 0.0, 0.0));

                    // Keep weapon strictly shouldered/level downrange (NEVER diving steeply into turret ring!)
                    const FTransform Hold = ShoulderRifle(Spec.Weapon, PerchTorsoQ, 0.0, 0.0, 0.0, 0.0, Kick);
                    Soldier.Weapon->SetRelativeLocationAndRotation(Hold.GetLocation(), Hold.GetRotation());
                    PoseSoldierArm(Soldier, 0, FRotator(38.0, 0.0, -10.0), 1.0, 0.0);
                    PoseSoldierArm(Soldier, 1, FRotator(38.0, 0.0, 10.0), 1.0, 0.0);

                    ApplySmoothedPoseAndUpdateSkin(Soldier, DeltaSeconds, PoseMode_WreckPerch, 16.0, 10.0, 0.30);
                    AlignSight(Soldier, Spec.Weapon, FMath::Max(SightPeek, 0.85));
                    continue;
                }
            }

            if (Soldier.ClimbPhase == EClimb::StepToDismount)
            {
                constexpr double StepDur = 0.45;
                const double T = FMath::Clamp((Now - Soldier.ClimbStartedAt) / StepDur, 0.0, 1.0);
                const FVector2D CurXY = FMath::Lerp(Soldier.ClimbStartXY, Soldier.ClimbEdgeDeckPos, FMath::SmoothStep(0.0, 1.0, T));
                const double CurWorldZ = Soldier.ClimbDeckWorldZ; // STAY at exact deck Z until rear lip!
                const FVector2D RearDir = -Soldier.ClimbHullFwd.GetSafeNormal();
                const double RearYaw = FMath::RadiansToDegrees(FMath::Atan2(RearDir.Y, RearDir.X));
                Soldier.WorldPos = CurXY;
                Soldier.Placement = WorldToLocal2D(CurXY);
                Soldier.WorldYaw = TurnYawSmoothly(Soldier.WorldYaw, RearYaw, DeltaSeconds, 12.0, 380.0);
                Soldier.WorldVel = FVector2D::ZeroVector;
                Soldier.ActiveGaitBlend = 0.0;
                Soldier.CurrentElevM = CurWorldZ - Environment->SurfaceZ(CurXY);
                Soldier.bOnElevatedWreck = true;
                Soldier.Root->SetWorldLocationAndRotation(
                    FVector(CurXY.X, CurXY.Y, CurWorldZ) * Cm,
                    FRotator(0.0, Soldier.WorldYaw, 0.0));

                const double HipZ = 68.0;
                Soldier.Hips->SetRelativeLocation(FVector(0.0, 0.0, HipZ));
                Soldier.Hips->SetRelativeRotation(FRotator::ZeroRotator);
                Soldier.Torso->SetRelativeRotation(FRotator(-16.0, 0.0, 0.0));
                Soldier.Head->SetRelativeRotation(FRotator(10.0, 0.0, 0.0));
                Soldier.Pack->SetRelativeLocation(StowedPack);
                Soldier.Pack->SetRelativeRotation(FQuat::Identity);
                const double Stride = FMath::Sin(T * UE_DOUBLE_PI * 2.0);
                SolveDeckLegIK(0, FVector(12.0 + 10.0 * Stride, -12.0, 3.0 - HipZ), 8.0);
                SolveDeckLegIK(1, FVector(-10.0 - 10.0 * Stride, 12.0, 3.0 - HipZ), 12.0);
                Soldier.Weapon->SetRelativeLocationAndRotation(FVector(24.0, 13.0, 29.0), FRotator(-14.0, -10.0, 0.0));
                PoseSoldierArm(Soldier, 0, FRotator(34.0, 0.0, -12.0), 1.0, 0.0);
                PoseSoldierArm(Soldier, 1, FRotator(32.0, 0.0, 12.0), 1.0, 0.0);
                ApplySmoothedPoseAndUpdateSkin(Soldier, DeltaSeconds, PoseMode_WreckClimb, 18.0, 12.0, 0.25);

                if (T >= 1.0)
                {
                    Soldier.ClimbPhase = EClimb::ClimbingDown;
                    Soldier.ClimbStartedAt = Now;
                    Soldier.ClimbStartXY = Soldier.ClimbEdgeDeckPos;
                }
                continue;
            }

            if (Soldier.ClimbPhase == EClimb::ClimbingDown)
            {
                constexpr double DownDur = 0.85;
                const double T = FMath::Clamp((Now - Soldier.ClimbStartedAt) / DownDur, 0.0, 1.0);
                const double GroundEndZ = Environment->SurfaceZ(Soldier.ClimbMountGroundPos);
                // Crouch deep on rear lip -> athletic kick-off + rapid gravity drop well clear behind rear drums!
                const double HorizT = FMath::SmoothStep(0.18, 0.72, T);
                const double DropLinear = FMath::Clamp((T - 0.22) / 0.46, 0.0, 1.0);
                const double DropT = FMath::Pow(DropLinear, 1.45);
                const FVector2D CurXY = FMath::Lerp(Soldier.ClimbStartXY, Soldier.ClimbMountGroundPos, HorizT);
                const double CurWorldZ = FMath::Lerp(Soldier.ClimbDeckWorldZ, GroundEndZ, DropT);
                const FVector2D RearDir = -Soldier.ClimbHullFwd.GetSafeNormal();
                const double RearYaw = FMath::RadiansToDegrees(FMath::Atan2(RearDir.Y, RearDir.X));

                Soldier.WorldPos = CurXY;
                Soldier.Placement = WorldToLocal2D(CurXY);
                Soldier.WorldYaw = TurnYawSmoothly(Soldier.WorldYaw, RearYaw, DeltaSeconds, 12.0, 380.0);
                Soldier.WorldVel = FVector2D::ZeroVector;
                Soldier.ActiveGaitBlend = 0.0;
                Soldier.CurrentElevM = CurWorldZ - Environment->SurfaceZ(CurXY);
                Soldier.bOnElevatedWreck = (T < 0.24);
                Soldier.Root->SetWorldLocationAndRotation(
                    FVector(CurXY.X, CurXY.Y, CurWorldZ) * Cm,
                    FRotator(0.0, Soldier.WorldYaw, 0.0));

                const double EdgeCrouch = (T < 0.30) ? FMath::Sin(UE_DOUBLE_PI * FMath::Clamp(T / 0.30, 0.0, 1.0)) : 0.0;
                const double Air = (T >= 0.20 && T <= 0.74) ? FMath::Sin(UE_DOUBLE_PI * FMath::Clamp((T - 0.20) / 0.54, 0.0, 1.0)) : 0.0;
                const double LandAbsorb = (T >= 0.64) ? FMath::Sin(UE_DOUBLE_PI * FMath::Clamp((T - 0.64) / 0.36, 0.0, 1.0)) : 0.0;
                const double HipZ = FMath::Lerp(
                    FMath::Lerp(68.0, 52.0, EdgeCrouch),
                    84.0 - 34.0 * LandAbsorb,
                    FMath::SmoothStep(0.64, 1.0, T)) - 14.0 * Air;
                Soldier.Hips->SetRelativeLocation(FVector(6.0 * Air, 0.0, HipZ));
                Soldier.Hips->SetRelativeRotation(FRotator::ZeroRotator);
                Soldier.Torso->SetRelativeRotation(FRotator(-28.0 * EdgeCrouch - 28.0 * Air - 26.0 * LandAbsorb, 0.0, 0.0));
                Soldier.Head->SetRelativeRotation(FRotator(16.0 * EdgeCrouch + 18.0 * Air + 16.0 * LandAbsorb, 0.0, 0.0));
                Soldier.Pack->SetRelativeLocation(StowedPack);
                Soldier.Pack->SetRelativeRotation(FQuat::Identity);
                // Deep tucked athletic vault-down legs -> grounded knee-bend landing absorb (ZERO stiff upright hover!)
                Soldier.Thighs[0]->SetRelativeRotation(FRotator(28.0 + 42.0 * Air + 38.0 * LandAbsorb, -6.0, -4.0));
                Soldier.Shins[0]->SetRelativeRotation(FRotator(-34.0 - 64.0 * Air - 52.0 * LandAbsorb, 0.0, 0.0));
                Soldier.Thighs[1]->SetRelativeRotation(FRotator(16.0 + 30.0 * Air + 24.0 * LandAbsorb, 6.0, 4.0));
                Soldier.Shins[1]->SetRelativeRotation(FRotator(-30.0 - 52.0 * Air - 42.0 * LandAbsorb, 0.0, 0.0));
                Soldier.Weapon->SetRelativeLocationAndRotation(FVector(24.0, 14.0, 30.0), FRotator(-2.0, -14.0, 8.0));
                if (T < 0.64)
                {
                    // Left hand braces/trails back toward rear hull lip while jumping clear
                    const FVector BraceHand = FMath::Lerp(FVector(-12.0, -22.0, 10.0), FVector(-20.0, -24.0, 30.0), Air);
                    PoseHandToTorsoPoint(Soldier, 0, BraceHand, FVector(-0.35, -0.85, 0.25));
                }
                else
                {
                    PoseSoldierArm(Soldier, 0, FRotator(30.0, 0.0, -12.0), 1.0, 0.0);
                }
                PoseSoldierArm(Soldier, 1, FRotator(30.0, 0.0, 12.0), 1.0, 0.0);
                ApplySmoothedPoseAndUpdateSkin(Soldier, DeltaSeconds, PoseMode_WreckClimb, 22.0, 14.0, 0.18);

                if (T >= 1.0)
                {
                    Soldier.ClimbPhase = EClimb::None;
                    Soldier.CurrentElevM = 0.0;
                    Soldier.ClimbDeckWorldZ = 0.0;
                    Soldier.bOnElevatedWreck = false;
                    Soldier.bSlotSettled = false;
                    Soldier.SlotStuckSec = 0.0;
                    Soldier.PrevNetAnchorPos = Soldier.WorldPos;
                    Soldier.NetSpeedMps = 0.0;
                }
                continue;
            }
        }

        // Fold the formation target towards its fireteam anchor near walls and obstacles.
        const FVector2D AnchorLocal = (bBoundingOverwatch || bFlankTeamSplit) ? TeamOffset : FVector2D::ZeroVector;
        if (!bElevatedGoal && !IsGarrisoned())
        {
            for (int32 Attempt = 0; Attempt < 4 && !Environment->CanMoveTo(InWorld(Goal), 0.14f); ++Attempt)
            {
                Goal = AnchorLocal + (Goal - AnchorLocal) * 0.63;
            }
            if (!Environment->CanMoveTo(InWorld(Goal), 0.14f))
            {
                Goal = AnchorLocal;
            }
        }

        // Require soldiers to actually WALK or LIMP to their world slot before settling into cover or lull poses (NO magic sliding/teleport!)
        const FVector2D GoalWorldRaw = InWorld(Goal);
        const FVector2D ToGoalWorld = GoalWorldRaw - Soldier.WorldPos;
        const double DistToGoalM = ToGoalWorld.Size();
        const FVector2D ToGoalLocal = Goal - Soldier.Placement;
        // If this walking-wounded soldier is the active Buddy Aid patient and the medic is close, hold still so the medic can kneel and dress the wound!
        bool bWaitingForMedic = false;
        if (bRenderingAid && Index == AidPatientIndex && Soldiers.IsValidIndex(AidMedicIndex) && Soldiers[AidMedicIndex].Root && Soldier.Root)
        {
            const double MedicDistM = FVector::Dist2D(Soldiers[AidMedicIndex].Root->GetComponentLocation(), Soldier.Root->GetComponentLocation()) / Cm;
            bWaitingForMedic = MedicDistM <= 2.2;
        }
        const double ArriveTol = (bElevatedGoal && Soldier.ClimbPhase == FRiverfrontSoldierVisual::EClimbPhase::ApproachMount)
            ? 0.45 : (IsSniperTeam() ? (Soldier.CoverSlot ? 0.24 : 0.45) : (Soldier.CoverSlot ? 0.20 : 0.28));
        const double WakeTol = IsSniperTeam()
            ? (Soldier.CoverSlot ? 0.55 : ((bAlert || Now < Soldier.PendingAimUntil) ? 2.40 : 1.00))
            : (Soldier.CoverSlot ? 0.45 : (bAlert ? 1.15 : 0.55));
        // Hysteresis + stuck-slot release so soldiers NEVER freeze standing upright when a local slot is unreachable!
        const double ForceWakeDist = IsSniperTeam()
            ? WakeTol
            : ((bAlert && !Soldier.CoverSlot && !Soldier.bHasAngleSlot) ? 2.25 : 0.65);
        const bool bForceGoalWake = bSoldierMoving || bMedicRunning || bIdleWalk
            || (bElevatedGoal && Soldier.ClimbPhase == FRiverfrontSoldierVisual::EClimbPhase::ApproachMount)
            || FVector2D::DistSquared(GoalWorldRaw, Soldier.SettledGoalRef) > FMath::Square(ForceWakeDist);
        if (bForceGoalWake)
        {
            if (bSoldierMoving || FVector2D::DistSquared(GoalWorldRaw, Soldier.SettledGoalRef) > FMath::Square(ForceWakeDist))
            {
                Soldier.bSlotSettled = false;
                Soldier.SlotStuckSec = 0.0;
            }
        }
        bool bNeedWalkToSlot = false;
        if (!bSoldierMoving && !bMedicRunning && !bIdleWalk && !bWaitingForMedic)
        {
            if (Soldier.bSlotSettled)
            {
                // Compare against where the soldier ACTUALLY settled (SettledPosRef), NOT DistToGoalM,
                // so a stuck-settled soldier is NEVER woken back up into an infinite standing-statue loop on the next frame!
                if (FVector2D::DistSquared(Soldier.WorldPos, Soldier.SettledPosRef) > FMath::Square(WakeTol))
                {
                    Soldier.bSlotSettled = false;
                    Soldier.SlotStuckSec = 0.0;
                    bNeedWalkToSlot = true;
                }
            }
            else if (DistToGoalM <= ArriveTol)
            {
                Soldier.bSlotSettled = true;
                Soldier.SettledGoalRef = GoalWorldRaw;
                Soldier.SettledPosRef = Soldier.WorldPos;
                Soldier.SlotStuckSec = 0.0;
            }
            else
            {
                bNeedWalkToSlot = true;
            }
        }
        const bool bWalkingToSlot = bNeedWalkToSlot;
        const double WalkToGoalYaw = DistToGoalM > 0.02
            ? FMath::RadiansToDegrees(FMath::Atan2(ToGoalLocal.Y, ToGoalLocal.X)) : Facing;

        // Irregular per-soldier head scan timer (used by both combat spotters and calm wall-idle soldiers)
        if (Now >= Soldier.HeadScanNextAt)
        {
            Soldier.HeadScanTarget = Soldier.WanderRandom.FRandRange(-28.0f, 28.0f);
            Soldier.HeadScanNextAt = Now + Soldier.WanderRandom.FRandRange(2.4f, 5.2f);
        }
        Soldier.HeadScanYaw = FMath::FInterpTo(Soldier.HeadScanYaw, Soldier.HeadScanTarget, DeltaSeconds, 2.2);

        // --- M136 AT4 Deployment & Firing Animation (stow M4A1 -> unsling from back -> right-shoulder aim -> recoil -> discard empty tube -> return to M4A1) ---
        double AT4Phase = 0.0;
        if (!bSoldierMoving && !bMedicRunning && !IsMortar() && Soldier.AT4TubeProp && IsSoldierDeployingAT4(Index, Now, AT4Phase))
        {
            AnimateSoldierAT4Deployment(Soldier, Environment, Rotation, InWorld(Soldier.Placement),
                BaseHeight, Facing, ActorYawWorld, AT4TargetWorld, AT4Phase,
                Shelter == ERiverfrontShelter::Cover, IsAT4TubeDropped(), DeltaSeconds);
            continue;
        }

        // --- Tactical Hand Grenade Throw Animation (pin pull -> overhand cock-back over cover -> whip release -> duck back) ---
        double FragThrowPhase = 0.0;
        if (!bSoldierMoving && !bMedicRunning && !IsMortar() && IsSoldierThrowingGrenade(Index, Now, FragThrowPhase))
        {
            AnimateSoldierHandGrenadeThrow(Soldier, Environment, Rotation, InWorld(Soldier.Placement),
                BaseHeight, Facing, ActorYawWorld, HandGrenadeTargetWorld, FragThrowPhase,
                Shelter == ERiverfrontShelter::Cover, IsThrowingSmokeGrenade(), DeltaSeconds);
            continue;
        }

        // --- Independent Asynchronous Behind-Wall Security & Lull Scheduler (NEVER flip the whole squad at once!) ---
        const bool bWantsToShoot = (Now < Soldier.PendingAimUntil);
        const bool bNaturalCoverReady = Shelter == ERiverfrontShelter::Cover && NaturalStance != ERiverfrontNaturalStance::Default;
        const bool bCalmAtWall = !bSoldierMoving && !bMedicRunning && !bWalkingToSlot && !bWaitingForMedic
            && !bAlert && !bWantsToShoot && !IsSniperTeam() && !IsMortar()
            && Shelter == ERiverfrontShelter::Cover && !bNaturalCoverReady && DistToGoalM <= 0.35;
        const ERiverfrontWallIdle EffectiveWallAct = UpdateSoldierCalmWallSchedule(Soldier, Spec, Index, bCalmAtWall,
            Soldiers.Num() > 0 && Soldiers[0].IsDown(),
            Soldiers.Num() > 2 && Soldiers[2].IsDown(),
            Now, DeltaSeconds, NextWallLullTransitionAt);

        Soldier.WallIdleBlend = FMath::FInterpConstantTo(Soldier.WallIdleBlend, bCalmAtWall ? 1.0 : 0.0, DeltaSeconds, bCalmAtWall ? 2.2 : 6.0);
        if (bCalmAtWall)
        {
            // Cleanly decay non-calm combat/movement blends while settled calmly behind cover
            Soldier.CoverBlend = FMath::FInterpConstantTo(Soldier.CoverBlend, 0.0, DeltaSeconds, 3.0);
            Soldier.ProneBlend = FMath::FInterpConstantTo(Soldier.ProneBlend, 0.0, DeltaSeconds, 3.0);
            Soldier.ConcealmentBlend = FMath::FInterpConstantTo(Soldier.ConcealmentBlend, 0.0, DeltaSeconds, 3.0);
            Soldier.IdleBlend = FMath::FInterpConstantTo(Soldier.IdleBlend, 0.0, DeltaSeconds, 3.0);
            Soldier.RestBlend = FMath::FInterpConstantTo(Soldier.RestBlend, 0.0, DeltaSeconds, 3.0);
            Soldier.ActiveGaitBlend = FMath::FInterpConstantTo(Soldier.ActiveGaitBlend, 0.0, DeltaSeconds, 8.0);
            Soldier.IdlePackBlend = FMath::FInterpConstantTo(Soldier.IdlePackBlend, 0.0, DeltaSeconds, 4.0);
            Soldier.AimShoulderBlend = FMath::FInterpConstantTo(Soldier.AimShoulderBlend, 0.0, DeltaSeconds, 3.5);
            Soldier.HipFireBlend = FMath::FInterpConstantTo(Soldier.HipFireBlend, 0.0, DeltaSeconds, 3.5);
            Soldier.OverheadBlindBlend = FMath::FInterpConstantTo(Soldier.OverheadBlindBlend, 0.0, DeltaSeconds, 3.5);

            // Lock horizontal placement while seated (ZERO butt-sliding on grass!); gentle capped micro-settle only while kneeling/standing
            if (Soldier.SeatedBlend < 0.05 && DistToGoalM > 0.015)
            {
                const double MaxMicroStep = FMath::Min(DistToGoalM, 0.55 * static_cast<double>(DeltaSeconds));
                const FVector2D NextPos = Soldier.Placement + (ToGoalLocal / DistToGoalM) * MaxMicroStep;
                if (Environment->CanMoveTo(InWorld(NextPos), 0.14f))
                {
                    Soldier.Placement = NextPos;
                }
            }
            const double StepHeight = Environment->SurfaceZ(InWorld(Soldier.Placement)) - BaseHeight;
            Soldier.Root->SetRelativeLocation(FVector(Soldier.Placement.X, Soldier.Placement.Y, StepHeight) * Cm);

            const ERiverfrontWallIdle RawAct = EffectiveWallAct;
            // While NOT in an active personal activity, soldiers maintain grounded combat awareness (corner peek or periodic wall overwatch!)
            const ERiverfrontWallIdle Act = Soldier.bWallLullActive
                ? RawAct
                : (bOnWallEdge ? ERiverfrontWallIdle::CornerPeekWatch : ERiverfrontWallIdle::WallOverwatch);

            const bool bSeatedAct = IsSeatedWallActivity(Act);
            const double Elapsed = Soldier.bWallLullActive ? FMath::Max(0.0, Now - Soldier.WallLullStartAt) : 0.0;
            const double TimeLeft = Soldier.bWallLullActive ? FMath::Max(0.0, Soldier.WallLullEndAt - Now) : 0.0;
            const double TotalDur = Soldier.bWallLullActive ? FMath::Max(4.5, Soldier.WallLullEndAt - Soldier.WallLullStartAt) : 1.0;
            const double WatchYaw = bRearGuard && !WallSafeNormal.IsNearlyZero()
                ? FMath::RadiansToDegrees(FMath::Atan2(WallSafeNormal.Y, WallSafeNormal.X))
                : FRotator::NormalizeAxis(Facing + (bOnWallEdge ? WallEdgeSign * 8.0 : 0.0));

            double ActYaw = WatchYaw;
            if (Act == ERiverfrontWallIdle::BackToWallSmoke) ActYaw = FRotator::NormalizeAxis(Facing + 168.0);
            else if (Act == ERiverfrontWallIdle::EatMRE) ActYaw = FRotator::NormalizeAxis(Facing - 156.0);
            else if (Act == ERiverfrontWallIdle::RadioCall) ActYaw = FRotator::NormalizeAxis(Facing - 125.0);
            else if (Act == ERiverfrontWallIdle::CanteenDrink) ActYaw = FRotator::NormalizeAxis(Facing + 38.0);
            else if (Act == ERiverfrontWallIdle::LoadMagazine) ActYaw = FRotator::NormalizeAxis(Facing + 158.0);
            else if (Act == ERiverfrontWallIdle::CleanRifle) ActYaw = FRotator::NormalizeAxis(Facing - 154.0);

            const double CurrentYaw = Soldier.Root->GetRelativeRotation().Yaw;
            const bool bStandingUpFromSeat = bSeatedAct && TimeLeft <= 0.95;
            const bool bReturningFromKneelAct = Soldier.bWallLullActive && !bSeatedAct
                && (Act == ERiverfrontWallIdle::RadioCall || Act == ERiverfrontWallIdle::CanteenDrink)
                && TimeLeft <= 0.65;

            // Wall-safe turn choreography:
            // - Entering seated break: pull back from corner lean first, then pivot away from wall BEFORE extending legs!
            // - Leaving seated break: tuck legs & push up onto one knee FIRST, then pivot back toward the wall!
            double TargetYaw = ActYaw;
            if (bSeatedAct)
            {
                if (!bStandingUpFromSeat)
                {
                    const bool bClearedCornerLean = !bOnWallEdge || Elapsed >= 0.20 || FMath::Abs(Soldier.SmoothedHipsLoc.Y) < 4.5;
                    TargetYaw = bClearedCornerLean ? ActYaw : WatchYaw;
                }
                else
                {
                    TargetYaw = (Soldier.SeatedBlend < 0.30) ? WatchYaw : ActYaw;
                }
            }
            else if (Soldier.SeatedBlend > 0.30)
            {
                TargetYaw = CurrentYaw;
            }
            else if (bReturningFromKneelAct)
            {
                TargetYaw = WatchYaw;
            }
            const double NextYaw = TurnYawSmoothly(CurrentYaw, TargetYaw, DeltaSeconds, 5.2, 340.0);
            Soldier.Root->SetRelativeRotation(FRotator(0.0, NextYaw, 0.0));
            Soldier.WorldPos = InWorld(Soldier.Placement);
            Soldier.WorldVel = FVector2D::ZeroVector;
            Soldier.MoveTurnBank = 0.0;
            Soldier.WorldYaw = FRotator::NormalizeAxis(ActorYawWorld + NextYaw);

            // Gate seated hip drop & leg extension on turning away from the wall so boots NEVER sweep through concrete!
            const double YawErrorToSeated = FMath::Abs(FMath::FindDeltaAngleDegrees(NextYaw, ActYaw));
            const double TurnReady = 1.0 - FMath::SmoothStep(20.0, 75.0, YawErrorToSeated);
            const double SeatedTarget = (bSeatedAct && !bStandingUpFromSeat) ? TurnReady : 0.0;
            Soldier.SeatedBlend = FMath::FInterpConstantTo(
                Soldier.SeatedBlend, SeatedTarget, DeltaSeconds, SeatedTarget > Soldier.SeatedBlend ? 1.65 : 2.1);
            const double PackDropTarget = (bSeatedAct && !bStandingUpFromSeat)
                ? FMath::SmoothStep(0.20, 0.90, Soldier.SeatedBlend) : 0.0;
            Soldier.PackDropBlend = FMath::FInterpConstantTo(
                Soldier.PackDropBlend, PackDropTarget, DeltaSeconds, PackDropTarget > Soldier.PackDropBlend ? 2.1 : 2.5);
            const bool bSettledSeated = bSeatedAct && !bStandingUpFromSeat && Soldier.SeatedBlend >= 0.82;

            const double Breath = FMath::Sin(Now * 1.9 + Phase) * 1.0;
            FVector HipsLoc(4.0, 0.0, 52.0);
            FRotator TorsoRot(-10.0 + Breath, 0.0, 0.0);
            FRotator HeadRot(-4.0, Soldier.HeadScanYaw * 0.65, 0.0);
            FVector WeaponLoc(22.0, 8.0, 20.0);
            FRotator WeaponRot(-18.0, -30.0, 0.0);
            double ThighA[2] = {86.0, -8.0};
            double ShinA[2] = {-90.0, -88.0};
            double LegYaw[2] = {-8.0, 10.0};
            FRotator ArmPose[2] = {FRotator(40.0, 0.0, -12.0), FRotator(40.0, 0.0, 12.0)};
            double GripL = 0.0;
            double GripR = 0.0;
            bool bUseLeftHandIK = false;
            bool bUseRightHandIK = false;
            FVector LeftHandTarget = FVector::ZeroVector;
            FVector LeftElbowHint(-0.15, -0.55, -1.0);
            FVector RightHandTarget = FVector::ZeroVector;
            FVector RightElbowHint(-0.15, 0.55, -1.0);

            if (Act == ERiverfrontWallIdle::BinoScan)
            {
                // Recon over the wall with military binoculars: smoothly rises onto both boots, raises twin-barrel binos to eyes with BOTH hands, scans sector!
                const double RiseT = FMath::SmoothStep(0.0, 1.05, Elapsed) * (1.0 - FMath::SmoothStep(TotalDur - 1.05, TotalDur, Elapsed));
                const double ScanAngle = 24.0 * FMath::Sin(Elapsed * 0.72 + Phase * 0.5) * RiseT;
                const double BinoHipZ = FMath::Lerp(52.0, 75.0, RiseT);
                HipsLoc = FVector(4.0 + 4.0 * RiseT, 0.0, BinoHipZ);
                TorsoRot = FRotator(FMath::Lerp(-10.0, -6.0, RiseT) + Breath, ScanAngle * 0.65, 0.0);
                HeadRot = FRotator(4.0 * RiseT, ScanAngle * 0.35, 0.0);
                // Rifle slung securely across chest/side while both hands operate binoculars
                WeaponLoc = FVector(16.0, -14.0, 18.0);
                WeaponRot = FRotator(-38.0, 56.0, 18.0);
                // Grounded leg extension: boots stay glued to grass as soldier pushes up from one knee to braced two-boot scan!
                const double FrontThighW = FMath::Lerp(86.0, 44.0, RiseT);
                const double FrontShinW = FMath::Lerp(-4.0, -14.0, RiseT);
                const double RearThighW = FMath::Lerp(-8.0, -22.0, RiseT);
                const double RearShinW = FMath::Lerp(-96.0, -38.0, RiseT);
                ThighA[0] = FrontThighW; ShinA[0] = FrontShinW - FrontThighW;
                ThighA[1] = RearThighW; ShinA[1] = RearShinW - RearThighW;
                bUseLeftHandIK = true;
                bUseRightHandIK = true;
                const FVector HeadPivotLoc = IsOpforInfantry() ? FVector(-6.6, 0.0, 50.7) : FVector(1.8, 0.0, 57.0);
                const FVector BinoEyeLocal = IsOpforInfantry() ? FVector(11.5, 0.0, 11.5) : FVector(11.5, 0.0, 10.5);
                if (Soldier.BinocularsProp)
                {
                    Soldier.BinocularsProp->SetRelativeLocation(FMath::Lerp(FVector(12.0, 0.0, -8.0), BinoEyeLocal, RiseT));
                }
                const FVector ChestL(18.0, -12.0, 30.0);
                const FVector ChestR(18.0, +12.0, 30.0);
                const FVector EyeL = HeadPivotLoc + HeadRot.RotateVector(BinoEyeLocal + FVector(6.5, -5.8, -0.5));
                const FVector EyeR = HeadPivotLoc + HeadRot.RotateVector(BinoEyeLocal + FVector(6.5, +5.8, -0.5));
                LeftHandTarget = FMath::Lerp(ChestL, EyeL, RiseT);
                RightHandTarget = FMath::Lerp(ChestR, EyeR, RiseT);
                LeftElbowHint = FVector(0.14, -0.76, -0.72);
                RightElbowHint = FVector(0.14, +0.76, -0.72);
                SetVis(Soldier.BinocularsProp, RiseT > 0.15);
            }
            else if (Act == ERiverfrontWallIdle::RadioCall)
            {
                // Kneeling safely behind cover talking on H-250 military radio handset (left hand holds handset to ear/jaw, subtle speaking nods & hand gesture!)
                const double HoldT = FMath::SmoothStep(0.0, 0.95, Elapsed) * (1.0 - FMath::SmoothStep(TotalDur - 0.95, TotalDur, Elapsed));
                const double TalkNod = FMath::Sin(Elapsed * 3.6 + Phase) * HoldT;
                const double Gesture = 0.5 + 0.5 * FMath::Sin(Elapsed * 1.45 + Phase);
                HipsLoc = FVector(4.0, 0.0, 52.0);
                TorsoRot = FRotator(-10.0 + Breath + 2.0 * TalkNod, 4.0 * TalkNod, -4.0 * HoldT);
                HeadRot = FRotator(-4.0 + 3.5 * TalkNod, Soldier.HeadScanYaw * 0.35, -9.0 * HoldT);
                WeaponLoc = FVector(22.0, 12.0, 16.0);
                WeaponRot = FRotator(-24.0, -24.0, -8.0); // rifle resting across right knee/thigh
                ThighA[0] = 86.0; ShinA[0] = -90.0;
                ThighA[1] = -8.0; ShinA[1] = -88.0;
                bUseLeftHandIK = true;
                bUseRightHandIK = true;
                // Left hand reaches from shoulder clip straight to left ear/jaw with H-250 handset!
                const FVector ShoulderClip(6.0, -18.0, 38.0);
                const FVector EarMouth(13.0, -10.5, 56.0);
                LeftHandTarget = FMath::Lerp(ShoulderClip, EarMouth, HoldT);
                LeftElbowHint = FVector(0.05, -0.78, -0.75);
                // Right hand rests on rifle/knee and occasionally gestures while calling in sitrep!
                RightHandTarget = FMath::Lerp(FVector(24.0, 14.0, 20.0), FVector(28.0, 18.0, 34.0), Gesture * HoldT);
                RightElbowHint = FVector(-0.15, 0.60, -1.0);
                SetVis(Soldier.RadioHandsetProp, HoldT > 0.15);
            }
            else if (Act == ERiverfrontWallIdle::BackToWallSmoke)
            {
                // Finite smoke break sitting squarely on butt against wall; elbow-to-lips 2-bone IK!
                bUseRightHandIK = true;
                HipsLoc = FVector(-6.0, 0.0, 15.0);
                TorsoRot = FRotator(12.0 + Breath, 0.0, 2.0);
                WeaponLoc = FVector(22.0, -8.0, 8.0);
                WeaponRot = FRotator(10.0, 68.0, 14.0);
                ThighA[0] = 92.0; ShinA[0] = -12.0;
                ThighA[1] = 124.0; ShinA[1] = -114.0;
                LegYaw[0] = -14.0; LegYaw[1] = 12.0;
                const double SmokeElapsed = FMath::Max(0.0, Elapsed - 0.95);
                const double Cycle = FMath::Fmod(SmokeElapsed, 5.6);
                double Drag = 0.0;
                if (Cycle < 1.25) Drag = FMath::SmoothStep(0.0, 1.25, Cycle);
                else if (Cycle < 2.05) Drag = 1.0;
                else if (Cycle < 3.25) Drag = 1.0 - FMath::SmoothStep(2.05, 3.25, Cycle);
                const double ExhaleTilt = FMath::SmoothStep(2.2, 3.1, Cycle) * (1.0 - FMath::SmoothStep(4.0, 5.0, Cycle));
                HeadRot = FRotator(-6.0 * Drag + 9.0 * ExhaleTilt, Soldier.HeadScanYaw * 0.40 * (1.0 - Drag), 2.0);
                ArmPose[0] = FRotator(40.0, 0.0, -14.0);
                const FVector KneeRest(26.0, 16.0, 20.0);
                const FVector MouthDrag(16.0, 3.0, 55.0);
                RightHandTarget = FMath::Lerp(KneeRest, MouthDrag, Drag) + FVector(3.0 * FMath::Sin(Drag * UE_DOUBLE_PI), 2.0 * FMath::Sin(Drag * UE_DOUBLE_PI), 0.0);
                SetVis(Soldier.CigaretteProp, bSettledSeated);
                if (Soldier.SmokePuffProp)
                {
                    const bool bExhale = bSettledSeated && Cycle >= 2.25 && Cycle < 4.95;
                    SetVis(Soldier.SmokePuffProp, bExhale);
                    if (bExhale)
                    {
                        const double T = (Cycle - 2.25) / 2.70;
                        const double FadeScale = FMath::Sin(T * UE_DOUBLE_PI) * FMath::Lerp(0.35, 1.05, T);
                        Soldier.SmokePuffProp->SetRelativeLocation(FVector(14.0 + 24.0 * T, 2.0 + 8.0 * T, 6.0 + 28.0 * T));
                        Soldier.SmokePuffProp->SetRelativeScale3D(FVector(FMath::Max(0.05, FadeScale)));
                    }
                }
            }
            else if (Act == ERiverfrontWallIdle::CanteenDrink)
            {
                // Kneeling on one knee behind cover: unclip strap/wipe brow -> pull olive canteen -> tilt head back & drink!
                bUseRightHandIK = true;
                HipsLoc = FVector(4.0, 0.0, 52.0);
                ThighA[0] = 86.0; ShinA[0] = -90.0;      // front boot flat on grass
                ThighA[1] = -8.0; ShinA[1] = -88.0;      // rear knee firmly on grass
                LegYaw[0] = -6.0; LegYaw[1] = 8.0;
                WeaponLoc = FVector(18.0, -10.0, 14.0);
                WeaponRot = FRotator(-32.0, 52.0, 16.0); // rifle slung across left thigh
                ArmPose[0] = FRotator(42.0, 0.0, -14.0); // left hand steadies rifle on thigh
                const double Cycle = FMath::Fmod(Elapsed, 6.4);
                const FVector HipRest(14.0, 20.0, 16.0);
                const FVector MouthTilt(19.0, 4.0, 53.0);
                const FVector DrinkElbow(0.10, 0.78, -0.60);
                if (Cycle < 1.15)
                {
                    // Reach up from hip rest to adjust chinstrap / wipe brow and return seamlessly to hip rest
                    const double T = FMath::Sin(FMath::SmoothStep(0.0, 1.15, Cycle) * UE_DOUBLE_PI);
                    TorsoRot = FRotator(-6.0 + Breath, 0.0, 0.0);
                    HeadRot = FRotator(-4.0 - 5.0 * T, 8.0 * T, 0.0);
                    RightHandTarget = FMath::Lerp(HipRest, FVector(16.0, 6.0, 58.0), T);
                    SetVis(Soldier.CanteenProp, false);
                }
                else if (Cycle < 2.05)
                {
                    // Draw olive USGI canteen from hip pouch & raise smoothly to mouth tilt
                    const double T = FMath::SmoothStep(1.15, 2.05, Cycle);
                    TorsoRot = FRotator(FMath::Lerp(-6.0, 4.0, T) + Breath, 0.0, 0.0);
                    HeadRot = FRotator(FMath::Lerp(-4.0, 22.0, T), 0.0, 2.0 * T);
                    RightHandTarget = FMath::Lerp(HipRest, MouthTilt, T);
                    RightElbowHint = FMath::Lerp(RightElbowHint, DrinkElbow, T);
                    SetVis(Soldier.CanteenProp, Cycle >= 1.35 && TimeLeft > 0.65);
                }
                else if (Cycle < 4.75)
                {
                    // Head tilted back taking two smooth continuous gulps (0 at both endpoints for zero seam!)
                    const double Phase01 = (Cycle - 2.05) / 2.70;
                    const double Gulp = 0.5 - 0.5 * FMath::Cos(Phase01 * 4.0 * UE_DOUBLE_PI);
                    TorsoRot = FRotator(4.0 + 3.0 * Gulp + Breath, 0.0, 0.0);
                    HeadRot = FRotator(22.0 + 6.0 * Gulp, 0.0, 2.0);
                    RightHandTarget = MouthTilt + FVector(-1.5 * Gulp, 0.0, 3.0 * Gulp);
                    RightElbowHint = DrinkElbow;
                    SetVis(Soldier.CanteenProp, TimeLeft > 0.65);
                }
                else
                {
                    // Lower canteen smoothly back to hip rest to cap it
                    const double T = FMath::SmoothStep(4.75, 6.40, Cycle);
                    TorsoRot = FRotator(FMath::Lerp(4.0, -6.0, T) + Breath, 0.0, 0.0);
                    HeadRot = FRotator(FMath::Lerp(22.0, -4.0, T), Soldier.HeadScanYaw * 0.35 * FMath::Sin(T * UE_DOUBLE_PI), 2.0 * (1.0 - T));
                    RightHandTarget = FMath::Lerp(MouthTilt, HipRest, T);
                    RightElbowHint = FMath::Lerp(DrinkElbow, RightElbowHint, T);
                    SetVis(Soldier.CanteenProp, Cycle < 6.05 && TimeLeft > 0.65);
                }
            }
            else if (Act == ERiverfrontWallIdle::EatMRE)
            {
                // Sitting squarely ON THEIR BUTT against the wall (HipZ=15cm) pulling out a tan USGI MRE pouch & eating with a long brown spoon!
                bUseLeftHandIK = true;
                bUseRightHandIK = true;
                HipsLoc = FVector(-6.0, 0.0, 15.0);
                WeaponLoc = FVector(20.0, 20.0, 5.0);
                WeaponRot = FRotator(14.0, -48.0, -22.0); // rifle resting cleanly beside right thigh/hip
                ThighA[0] = 122.0; ShinA[0] = -112.0;     // left knee bent comfortably up
                ThighA[1] = 92.0; ShinA[1] = -12.0;       // right leg stretched out on grass
                LegYaw[0] = -12.0; LegYaw[1] = 14.0;
                const double MreElapsed = FMath::Max(0.0, Elapsed - 0.90);
                const double MreDur = FMath::Max(3.0, TotalDur - 1.85);
                const double PullOut = FMath::SmoothStep(0.0, 0.80, MreElapsed) * (1.0 - FMath::SmoothStep(MreDur - 0.65, MreDur, MreElapsed));
                const FVector PouchStow(10.0, -24.0, 14.0);
                const FVector PouchHold(23.0, -7.5, 29.0);
                const FVector SpoonStow(12.0, 22.0, 14.0);
                const FVector PouchTop(22.5, -5.0, 35.5);
                const FVector PouchDeep(23.5, -6.5, 31.0);
                const FVector MouthTarget(17.5, 2.0, 53.5);
                const FVector ChewRest(23.0, 11.5, 29.0);
                LeftElbowHint = FVector(-0.22, -0.62, -1.0);
                RightElbowHint = FVector(-0.12, 0.62, -1.0);

                // Compute continuous 4.0 s bite rhythm, then smoothly blend with stow pose via PullOut (zero seam at end!)
                const double EatT = FMath::Max(0.0, MreElapsed - 0.55);
                const double Cycle = FMath::Fmod(EatT, 4.0);
                FRotator EatTorso(8.0 + Breath, 0.0, 0.0);
                FRotator EatHead(-24.0, -6.0, 0.0);
                FVector EatLeftHand = PouchHold;
                FVector EatRightHand = PouchTop;
                FVector EatRightElbow = RightElbowHint;
                if (Cycle < 1.05)
                {
                    const double T = FMath::SmoothStep(0.0, 1.05, Cycle);
                    const double Scoop = FMath::Sin(T * UE_DOUBLE_PI);
                    EatTorso = FRotator(8.0 - 2.0 * Scoop + Breath, -2.0 * Scoop, 0.0);
                    EatHead = FRotator(-24.0 - 3.0 * Scoop, -6.0, 0.0);
                    EatLeftHand = PouchHold + FVector(0.0, 1.0 * Scoop, -1.0 * Scoop);
                    EatRightHand = FMath::Lerp(PouchTop, PouchDeep, Scoop) + FVector(1.5 * Scoop, 0.0, 0.0);
                }
                else if (Cycle < 1.95)
                {
                    const double T = FMath::SmoothStep(1.05, 1.95, Cycle);
                    const double Arc = FMath::Sin(T * UE_DOUBLE_PI);
                    EatTorso = FRotator(FMath::Lerp(8.0, 11.0, T) + Breath, 0.0, 0.0);
                    EatHead = FRotator(FMath::Lerp(-24.0, -6.0, T), FMath::Lerp(-6.0, 0.0, T), 0.0);
                    EatRightHand = FMath::Lerp(PouchTop, MouthTarget, T) + FVector(3.5 * Arc, 3.0 * Arc, 2.0 * Arc);
                    EatRightElbow = FMath::Lerp(RightElbowHint, FVector(0.05, 0.72, -0.82), Arc);
                }
                else if (Cycle < 3.40)
                {
                    const double DropT = FMath::SmoothStep(1.95, 2.55, Cycle);
                    const double Chew = FMath::Sin((Cycle - 2.05) * 14.0) * (1.0 - FMath::SmoothStep(3.10, 3.40, Cycle));
                    EatTorso = FRotator(11.0 + Breath, 0.0, 1.5);
                    EatHead = FRotator(-6.0 + 2.4 * Chew, Soldier.HeadScanYaw * 0.45 * DropT, 1.5);
                    EatRightHand = FMath::Lerp(MouthTarget, ChewRest, DropT);
                }
                else
                {
                    const double T = FMath::SmoothStep(3.40, 4.00, Cycle);
                    EatTorso = FRotator(FMath::Lerp(11.0, 8.0, T) + Breath, 0.0, 1.5 * (1.0 - T));
                    EatHead = FRotator(FMath::Lerp(-6.0, -24.0, T), FMath::Lerp(Soldier.HeadScanYaw * 0.45, -6.0, T), 1.5 * (1.0 - T));
                    EatRightHand = FMath::Lerp(ChewRest, PouchTop, T);
                }
                TorsoRot = LerpRotator(FRotator(6.0 + Breath, 0.0, 0.0), EatTorso, PullOut);
                HeadRot = LerpRotator(FRotator(-22.0, -10.0, 0.0), EatHead, PullOut);
                LeftHandTarget = FMath::Lerp(PouchStow, EatLeftHand, PullOut);
                RightHandTarget = FMath::Lerp(SpoonStow, EatRightHand, PullOut);
                RightElbowHint = FMath::Lerp(RightElbowHint, EatRightElbow, PullOut);
                SetVis(Soldier.MrePouchProp, bSettledSeated && PullOut > 0.22);
                SetVis(Soldier.MreSpoonProp, bSettledSeated && PullOut > 0.22);
            }
            else if (Act == ERiverfrontWallIdle::LoadMagazine)
            {
                // Sitting squarely ON THEIR BUTT on the grass (HipZ=15cm) with legs stretched forward, loading spare mag!
                HipsLoc = FVector(-6.0, 0.0, 15.0);
                TorsoRot = FRotator(10.0 + Breath, 0.0, -2.0);
                HeadRot = FRotator(-26.0, -4.0, 0.0);
                WeaponLoc = FVector(24.0, 14.0, 6.0);
                WeaponRot = FRotator(6.0, -68.0, -16.0);
                ThighA[0] = 92.0; ShinA[0] = -12.0;
                ThighA[1] = 124.0; ShinA[1] = -114.0;
                LegYaw[0] = -14.0; LegYaw[1] = 14.0;
                const double RoundCycle = FMath::Fmod(Now + Phase * 0.7, 1.55) / 1.55;
                const double Lift = FMath::SmoothStep(0.08, 0.48, RoundCycle) * (1.0 - FMath::SmoothStep(0.68, 0.96, RoundCycle));
                ArmPose[0] = FRotator(64.0, 0.0, -28.0);
                ArmPose[1] = FRotator(FMath::Lerp(24.0, 68.0, Lift), 0.0, FMath::Lerp(8.0, 28.0, Lift));
                SetVis(Soldier.SpareMagProp, bSettledSeated);
            }
            else if (Act == ERiverfrontWallIdle::CleanRifle)
            {
                // Sitting squarely ON THEIR BUTT on the grass (HipZ=15cm) with legs stretched out, rifle across lap, wiping with cloth!
                HipsLoc = FVector(-6.0, 0.0, 15.0);
                const double Wipe = FMath::Sin(Now * 2.05 + Phase);
                const double Inspect = FMath::SmoothStep(0.65, 0.95, 0.5 + 0.5 * FMath::Sin(Now * 0.65 + Phase));
                TorsoRot = FRotator(6.0 + Breath + 2.0 * Wipe, 3.0 * Wipe, 2.0 * Wipe);
                HeadRot = FRotator(-24.0 + 4.0 * Inspect, 4.0 * Wipe, 0.0);
                WeaponLoc = FVector(28.0, 0.0, 16.0 + 3.0 * Inspect);
                WeaponRot = FRotator(6.0 + 8.0 * Inspect, -78.0, -10.0 + 10.0 * Inspect);
                ThighA[0] = 120.0; ShinA[0] = -110.0;
                ThighA[1] = 94.0; ShinA[1] = -14.0;
                LegYaw[0] = -12.0; LegYaw[1] = 16.0;
                ArmPose[0] = FRotator(58.0, 0.0, -24.0);
                ArmPose[1] = FRotator(56.0 + 7.0 * Wipe, 0.0, 22.0 + 16.0 * Wipe);
                SetVis(Soldier.CleanRagProp, bSettledSeated);
            }
            else if (Act == ERiverfrontWallIdle::CornerPeekWatch)
            {
                // Corner security soldier: grounded one-knee tucked behind corner -> periodically leans laterally around edge,
                // smoothly shouldering the rifle onto cheek to scan downrange through the optic!
                const double PeekT = FMath::SmoothStep(0.0, 1.0, Soldier.WallSecurityBlend);
                const double OpticT = FMath::SmoothStep(0.0, 1.0, Soldier.WallOpticBlend) * PeekT;
                const double EdgeDir = bOnWallEdge ? WallEdgeSign : -1.0;
                const double OpticSweep = FMath::Sin(Now * 0.65 + Phase) * 12.0 * OpticT;
                const double ShoulderZ = IsOpforInfantry() ? 49.0 : 54.0;
                const double ShoulderX = IsOpforInfantry() ? 21.5 : 23.5;
                HipsLoc = FVector(4.0 + 3.0 * PeekT, EdgeDir * 22.0 * PeekT, 54.0);
                TorsoRot = FRotator(-14.0 + 8.0 * PeekT - 2.0 * OpticT + Breath,
                    EdgeDir * 10.0 * PeekT + 11.0 * OpticT + OpticSweep,
                    EdgeDir * 22.0 * PeekT);
                HeadRot = FRotator(-6.0 + 10.0 * PeekT - 13.0 * OpticT,
                    FMath::Lerp(Soldier.HeadScanYaw * 0.55 * PeekT, -11.0, OpticT),
                    EdgeDir * 8.0 * PeekT + 20.0 * OpticT);
                const FVector ReadyLoc(17.0 + 9.0 * PeekT, 12.5, 24.0 + 7.0 * PeekT);
                const FVector AimLoc(ShoulderX, 6.8, ShoulderZ);
                WeaponLoc = FMath::Lerp(ReadyLoc, AimLoc, OpticT);
                WeaponRot = FRotator(FMath::Lerp(-22.0 + 10.0 * PeekT, 0.5, OpticT), FMath::Lerp(-26.0 * (1.0 - PeekT), -11.0, OpticT), EdgeDir * 10.0 * PeekT);
                ThighA[0] = 86.0; ShinA[0] = -90.0;      // front boot planted flat on grass
                ThighA[1] = -8.0; ShinA[1] = -88.0;      // rear knee planted on grass
                GripL = 1.0;
                GripR = 1.0;
            }
            else
            {
                // Periodic Over-the-Wall Security Watch: one-knee low-ready (weapon tucked safely on soldier's side) ->
                // rises to braced chest-high stance (HipZ = 87 cm -> shouldered rifle at ~133 cm, cleanly ABOVE the 120 cm wall cap!)
                // and smoothly shoulders the rifle into a cheek-weld optic scan like binoculars!
                const double PeekT = FMath::SmoothStep(0.0, 1.0, Soldier.WallSecurityBlend);
                const double OpticT = FMath::SmoothStep(0.0, 1.0, Soldier.WallOpticBlend) * PeekT;
                const double OpticSweep = FMath::Sin(Now * 0.58 + Phase) * 14.0 * OpticT;
                const double ShoulderZ = IsOpforInfantry() ? 49.5 : 54.5;
                const double ShoulderX = IsOpforInfantry() ? 21.5 : 23.5;
                const double WatchHipZ = FMath::Lerp(52.0, 87.5, PeekT);
                HipsLoc = FVector(FMath::Lerp(-3.0, 3.0, PeekT), 0.0, WatchHipZ);
                TorsoRot = FRotator(FMath::Lerp(-12.0, -5.0, PeekT) - 1.5 * OpticT + Breath,
                    12.5 * OpticT + OpticSweep, 0.0);
                HeadRot = FRotator(FMath::Lerp(-6.0, 2.0, PeekT) - 13.0 * OpticT,
                    FMath::Lerp(Soldier.HeadScanYaw * (0.35 + 0.65 * PeekT), -12.5, OpticT),
                    20.0 * OpticT);
                const FVector TuckedLoc(16.0, 11.5, 24.0);
                const FVector ReadyOverWallLoc(24.0, 12.0, 40.0);
                const FVector AimLoc(ShoulderX, 6.8, ShoulderZ);
                WeaponLoc = FMath::Lerp(FMath::Lerp(TuckedLoc, ReadyOverWallLoc, PeekT), AimLoc, OpticT);
                WeaponRot = FRotator(FMath::Lerp(FMath::Lerp(-26.0, -8.0, PeekT), 0.5, OpticT),
                    FMath::Lerp(-32.0 * (1.0 - PeekT), -12.5, OpticT), 0.0);
                // Grounded leg extension: knee & boots stay glued to grass as soldier rises from one-knee (52cm) to braced stance (87.5cm)!
                const double FrontThighW = FMath::Lerp(86.0, 24.0, PeekT);
                const double FrontShinW = FMath::Lerp(-4.0, -10.0, PeekT);
                const double RearThighW = FMath::Lerp(-8.0, -14.0, PeekT);
                const double RearShinW = FMath::Lerp(-96.0, -24.0, PeekT);
                ThighA[0] = FrontThighW; ShinA[0] = FrontShinW - FrontThighW;
                ThighA[1] = RearThighW; ShinA[1] = RearShinW - RearThighW;
                GripL = 1.0;
                GripR = 1.0;
            }

            // Multi-stage seated sit-down / stand-up blend: smoothly lowers from compact one-knee pivot (SitT=0) to seated on grass (SitT=1)!
            double WatchSight = 0.0;
            FQuat WeaponQuat = WeaponRot.Quaternion();
            if (!IsOpforInfantry() && (Act == ERiverfrontWallIdle::WallOverwatch || Act == ERiverfrontWallIdle::CornerPeekWatch))
            {
                const double Watch = FMath::SmoothStep(0.0, 1.0, Soldier.WallSecurityBlend);
                const double Sight = Watch * FMath::SmoothStep(0.0, 1.0, Soldier.WallOpticBlend);
                WatchSight = Sight;
                const double Sweep = TorsoRot.Yaw + HeadRot.Yaw;
                const FTransform Hold = ShoulderRifle(Spec.Weapon, TorsoRot.Quaternion(), Sweep,
                    -7.0 * (1.0 - Sight), 0.0, 1.0 - Watch, 0.0);
                WeaponLoc = Hold.GetLocation();
                WeaponQuat = Hold.GetRotation();
                HeadRot = FQuat::Slerp(HeadRot.Quaternion(), TorsoRot.Quaternion().Inverse()
                    * FRotator(-5, Sweep, 21).Quaternion(), Sight).Rotator();
            }
            if (bSeatedAct && Soldier.SeatedBlend < 0.999)
            {
                const double SitT = FMath::SmoothStep(0.0, 1.0, Soldier.SeatedBlend);
                const FVector PivotHips(2.0, 0.0, 50.0);
                const FRotator PivotTorso(-10.0 + Breath, 0.0, 0.0);
                const FRotator PivotHead(-4.0, 0.0, 0.0);
                const FVector PivotWeaponLoc(22.0, 8.0, 20.0);
                const FQuat PivotWeaponQuat = FRotator(-18.0, -30.0, 0.0).Quaternion();
                const double PivotThighA[2] = {84.0, -6.0};
                const double PivotShinA[2] = {-90.0, -88.0};
                const double PivotLegYaw[2] = {-6.0, 8.0};
                const FRotator PivotArmPose[2] = {FRotator(42.0, 0.0, -14.0), FRotator(42.0, 0.0, 14.0)};

                HipsLoc = FMath::Lerp(PivotHips, HipsLoc, SitT);
                TorsoRot = LerpRotator(PivotTorso, TorsoRot, SitT);
                HeadRot = LerpRotator(PivotHead, HeadRot, SitT);
                WeaponLoc = FMath::Lerp(PivotWeaponLoc, WeaponLoc, SitT);
                WeaponQuat = FQuat::Slerp(PivotWeaponQuat, WeaponQuat, SitT).GetNormalized();
                for (int32 L = 0; L < 2; ++L)
                {
                    ThighA[L] = FMath::Lerp(PivotThighA[L], ThighA[L], SitT);
                    ShinA[L] = FMath::Lerp(PivotShinA[L], ShinA[L], SitT);
                    LegYaw[L] = FMath::Lerp(PivotLegYaw[L], LegYaw[L], SitT);
                    ArmPose[L] = LerpRotator(PivotArmPose[L], ArmPose[L], SitT);
                }
                if (SitT < 0.62)
                {
                    // Keep hands guiding the rifle while pivoting and lowering/rising; release into seated break once settled!
                    bUseLeftHandIK = false;
                    bUseRightHandIK = false;
                    const double CarryGrip = 1.0 - FMath::SmoothStep(0.12, 0.62, SitT);
                    GripL = CarryGrip;
                    GripR = CarryGrip;
                }
            }

            Soldier.Hips->SetRelativeLocation(HipsLoc);
            Soldier.Torso->SetRelativeRotation(TorsoRot);
            Soldier.Head->SetRelativeRotation(HeadRot);
            const FQuat LullTorsoQ = TorsoRot.Quaternion();
            if (Soldier.PackDropBlend > 0.001)
            {
                const double SideDir = (Index % 2 == 0) ? 1.0 : -1.0;
                const double DropT = FMath::SmoothStep(0.0, 1.0, Soldier.PackDropBlend);
                const FVector PackBeside = LullTorsoQ.UnrotateVector(FVector(4.0, SideDir * 40.0, 13.0) - HipsLoc);
                const FVector PackArc = LullTorsoQ.UnrotateVector(FVector(0.0, 0.0, 14.0 * FMath::Sin(DropT * UE_DOUBLE_PI)));
                Soldier.Pack->SetRelativeLocation(FMath::Lerp(StowedPack, PackBeside, DropT) + PackArc);
                const FQuat PackBesideRot = LullTorsoQ.Inverse() * FRotator(86.0, SideDir * 15.0, 0.0).Quaternion();
                Soldier.Pack->SetRelativeRotation(FQuat::Slerp(FQuat::Identity, PackBesideRot, DropT).GetNormalized());
            }
            else
            {
                Soldier.Pack->SetRelativeLocation(StowedPack);
                Soldier.Pack->SetRelativeRotation(FQuat::Identity);
            }
            Soldier.Weapon->SetRelativeLocation(WeaponLoc);
            Soldier.Weapon->SetRelativeRotation(WeaponQuat);
            for (int32 Limb = 0; Limb < 2; ++Limb)
            {
                const double Lat = Limb == 0 ? -1.0 : 1.0;
                Soldier.Thighs[Limb]->SetRelativeRotation(FRotator(ThighA[Limb], LegYaw[Limb], Lat * 5.0));
                Soldier.Shins[Limb]->SetRelativeRotation(FRotator(ShinA[Limb], 0.0, 0.0));
                if (bUseLeftHandIK && Limb == 0)
                {
                    PoseHandToTorsoPoint(Soldier, 0, LeftHandTarget, LeftElbowHint);
                }
                else if (bUseRightHandIK && Limb == 1)
                {
                    PoseHandToTorsoPoint(Soldier, 1, RightHandTarget, RightElbowHint);
                }
                else
                {
                    PoseSoldierArm(Soldier, Limb, ArmPose[Limb], Limb == 0 ? GripL : GripR, 0.0);
                }
            }
            const uint8 WallPoseMode = static_cast<uint8>(PoseMode_WallBase + static_cast<uint8>(Act));
            ApplySmoothedPoseAndUpdateSkin(Soldier, DeltaSeconds, WallPoseMode, 11.5, 7.6, 0.55);
            AlignSight(Soldier, Spec.Weapon, WatchSight);
            continue;
        }

        const double BlendSpeed = (bSoldierMoving || bWalkingToSlot) ? 7.5 : 3.0 + (Index % 4) * 0.35;
        const bool bSeekShelter = !bSoldierMoving && !bWalkingToSlot && (bAlert || bWantsToShoot || IsSniperTeam()
            || bAllowAngleHere || bCoverOverflowProne || bNaturalCoverReady
            || AttackPosture == ERiverfrontAttackPosture::Stealth || AttackPosture == ERiverfrontAttackPosture::Defensive);
        const bool bAnimatingMove = bSoldierMoving || bWalkingToSlot;
        // If alerted while calmly crouched/seated behind cover, inherit shelter directly into CoverBlend
        // so soldiers NEVER pop straight up to 92 cm standing before ducking behind the wall!
        if (bSeekShelter && Shelter == ERiverfrontShelter::Cover && Soldier.WallIdleBlend > 0.05)
        {
            Soldier.CoverBlend = FMath::Max(Soldier.CoverBlend, Soldier.WallIdleBlend);
            Soldier.CoverPeekBlend = FMath::Max(Soldier.CoverPeekBlend, Soldier.WallSecurityBlend);
        }
        // Smoothly recover from any interrupted seated wall break (tuck legs + lift pack smoothly!)
        Soldier.SeatedBlend = FMath::FInterpConstantTo(Soldier.SeatedBlend, 0.0, DeltaSeconds, (bAlert || bSoldierMoving) ? 2.8 : 2.1);
        Soldier.PackDropBlend = FMath::FInterpConstantTo(Soldier.PackDropBlend, 0.0, DeltaSeconds, 3.0);
        const double WallSitRecovery = FMath::SmoothStep(0.0, 1.0, Soldier.SeatedBlend);
        // Strictly zero ALL idle/rest/pack/kneel blends whenever moving OR walking/limping back to a wall slot (ZERO ground sliding!)
        const double IdleTarget = !bAnimatingMove && !bAlert && !bNaturalCoverReady ? 1.0 : 0.0;
        Soldier.IdleBlend = FMath::FInterpConstantTo(Soldier.IdleBlend, IdleTarget, DeltaSeconds, IdleTarget > 0.0 ? 1.1 : 6.0);
        const double Idle = Soldier.IdleBlend;
        const bool bAllowIdleRest = (Index == ActiveIdleRestSoldier) && IdleTarget > 0.0 && IdleAge >= 30.0;
        const double RestTarget = bAllowIdleRest ? 1.0 : 0.0;
        Soldier.RestBlend = FMath::FInterpConstantTo(Soldier.RestBlend, RestTarget, DeltaSeconds, RestTarget > 0.0 ? 1.2 : 6.0);
        const double Rest = Soldier.RestBlend;
        const double PackTarget = (!bAnimatingMove && Spec.IdlePose == ERiverfrontIdlePose::Pack)
            ? Idle * FMath::SmoothStep(0.8, 2.8, IdleAge + (Index % 4) * 0.27) : 0.0;
        Soldier.IdlePackBlend = FMath::FInterpConstantTo(Soldier.IdlePackBlend, PackTarget, DeltaSeconds, PackTarget > Soldier.IdlePackBlend ? 2.8 : 4.8);
        const double Pack = Soldier.IdlePackBlend;
        // Physical invariant: soldier must be genuinely upright on both feet before moving horizontally (NEVER baseball-slide while seated or half-kneeling!)
        const bool bUprightToWalk = (bElevatedGoal && DistToGoalM > 0.25)
            || (Soldier.RestBlend < 0.08 && Soldier.ProneBlend < 0.08 && Soldier.CoverBlend < 0.12
                && Soldier.WallIdleBlend < 0.12 && Soldier.SeatedBlend < 0.05 && Soldier.SpotterSitBlend < 0.12
                && Soldier.PackDropBlend < 0.12
                && (!Soldier.bPoseInitialized || Soldier.SmoothedHipsLoc.Z > 66.0));
        const bool bActuallyWalkingToSlot = bWalkingToSlot && bUprightToWalk;

        const FVector2D PreviousPlacement = Soldier.Placement;
        const double PrevWorldYaw = Soldier.WorldYaw;
        const FVector2D FinalGoalWorld = InWorld(Goal);
        const FVector2D ToFinalWorld = FinalGoalWorld - Soldier.WorldPos;
        const double FinalDistM = ToFinalWorld.Size();
        const bool bUseFluidWorldMove = !bMedicRunning && !bIdleWalk && (bSoldierMoving || bActuallyWalkingToSlot);
        const double DtSafe = FMath::Clamp(static_cast<double>(DeltaSeconds), 0.001, 0.1);

        const bool Shifting = HouseFloor == 2 && !Soldier.WorldPos.Equals(Soldier.WindowPosition,.001);
        if (HouseFloor == 2)
        {
            if (Shifting) StepAlongRoof(Soldier,DtSafe);
            else Soldier.WorldVel = FVector2D::ZeroVector;
            Soldier.Placement = WorldToLocal2D(Soldier.WorldPos);
        }
        else if (bMedicRunning)
        {
            Soldier.Placement = MedicNextLocal;
            Soldier.WorldPos = InWorld(Soldier.Placement);
            Soldier.WorldVel = FVector2D::ZeroVector;
            Soldier.MoveTurnBank = FMath::FInterpTo(Soldier.MoveTurnBank, 0.0, DeltaSeconds, 8.0);
            Soldier.WorldYaw = TurnYawSmoothly(Soldier.WorldYaw, FRotator::NormalizeAxis(ActorYawWorld + MedicFaceYaw),
                DeltaSeconds, 9.0, 380.0);
        }
        else if (bUseFluidWorldMove)
        {
            // Keep the existing short vaults. Walkers use the nearest clear route
            // to their own destination instead of being sent to a fixed wall end.
            FVector2D EffectiveGoalWorld = FinalGoalWorld;
            bool bApproachingVault = false;
            const FVector2D IntentWorld = bSoldierMoving && !Soldier.CoverSlot ? SquadFinalDestWorld : FinalGoalWorld;
            // Forward destination-oriented personal slot with wider lateral assault spread so fighters don't collapse onto one dot
            const FVector2D RouteToFinal = SquadFinalDestWorld - GroundPosition;
            const FVector2D RouteFwd = RouteToFinal.IsNearlyZero()
                ? FVector2D(Rotation.GetForwardVector().X, Rotation.GetForwardVector().Y).GetSafeNormal()
                : RouteToFinal.GetSafeNormal();
            const FVector2D RouteRight(-RouteFwd.Y, RouteFwd.X);
            const double LateralSpread = (IsOpforInfantry() && OpforPosture == ERiverfrontOpforPosture::ChargePosition) ? 1.55 : 1.0;
            const FVector2D DestSlotWorld = SquadFinalDestWorld + RouteFwd * Goal.X + RouteRight * (Goal.Y * LateralSpread);

            FRiverfrontBarrierCrossInfo Barrier;
            if (!Soldier.CoverSlot && Environment->FindBarrierBetween(Soldier.WorldPos, IntentWorld, Barrier))
            {
                const double AlongOff = FVector2D::DotProduct(Soldier.WorldPos - Barrier.Center, Barrier.AlongWall);
                const double SignedFromCenter = FVector2D::DotProduct(Soldier.WorldPos - Barrier.Center, Barrier.ThroughNormal);
                const double DistToNearFace = (-SignedFromCenter) - Barrier.HalfThick;

                const bool bCanVault = !bLimping && !IsMortar();
                const bool bPathingPinned = (Soldier.StuckNearBarrierSec >= 0.35) && (DistToNearFace <= 1.95);
                const bool bAssignedVaultLane = Barrier.bVaultable && bCanVault && Now >= Soldier.VaultCooldownUntil
                    && (Index % 3 == 0 || bPathingPinned);
                if ((bSoldierMoving || bActuallyWalkingToSlot || bPathingPinned) && bAssignedVaultLane)
                {
                    const double DesiredVaultAlong = FMath::Clamp(
                        ((Index / 3) % 2 == 0 ? -0.55 : 0.55),
                        -Barrier.WallLen * 0.36, Barrier.WallLen * 0.36);
                    if (VaultingNowCount < 4 && DistToNearFace >= -0.25 && DistToNearFace <= 1.45
                        && FMath::Abs(AlongOff) <= Barrier.WallLen * 0.46)
                    {
                        const FVector2D LandingSpot = Barrier.Center + Barrier.AlongWall * AlongOff
                            + Barrier.ThroughNormal * (Barrier.HalfThick + 1.15);
                        bool bLandingClear = Environment->CanMoveTo(LandingSpot, 0.16f);
                        if (bLandingClear)
                        {
                            for (int32 Other = 0; Other < Soldiers.Num(); ++Other)
                            {
                                if (Other != Index && Soldiers[Other].bVaulting
                                    && FVector2D::DistSquared(Soldiers[Other].VaultEndPos, LandingSpot) < FMath::Square(1.05))
                                {
                                    bLandingClear = false;
                                    break;
                                }
                            }
                        }
                        if (bLandingClear)
                        {
                            Soldier.bVaulting = true;
                            Soldier.VaultStartAt = Now;
                            Soldier.VaultStartPos = Soldier.WorldPos;
                            Soldier.VaultEndPos = LandingSpot;
                            Soldier.VaultWallHeightM = Barrier.HeightM;
                            Soldier.VaultDuration = FMath::Clamp(0.66 + FVector2D::Distance(Soldier.WorldPos, LandingSpot) * 0.095, 0.74, 0.94);
                            Soldier.VaultYaw = FMath::RadiansToDegrees(FMath::Atan2(Barrier.ThroughNormal.Y, Barrier.ThroughNormal.X));
                            Soldier.VaultSideSign = -1.0;
                            Soldier.StuckNearBarrierSec = 0.0;
                            ++VaultingNowCount;
                        }
                    }
                    else if ((VaultingNowCount + VaultApproachCount) < 4
                        && DistToNearFace > 1.45 && DistToNearFace <= 11.5)
                    {
                        // Drive straight toward the center wall crest takeoff spot instead of following an A* corner detour!
                        const FVector2D TakeoffSpot = Barrier.Center + Barrier.AlongWall * DesiredVaultAlong
                            - Barrier.ThroughNormal * (Barrier.HalfThick + 0.55);
                        if (Environment->CanMoveTo(TakeoffSpot, 0.16f))
                        {
                            EffectiveGoalWorld = TakeoffSpot;
                            bApproachingVault = true;
                            ++VaultApproachCount;
                        }
                    }
                }

                if (bSoldierMoving && !bApproachingVault && !Soldier.bVaulting && DistToNearFace < 6.0
                    && Environment->CanMoveTo(DestSlotWorld, 0.14f))
                {
                    EffectiveGoalWorld = DestSlotWorld;
                }
            }
            else if (bSoldierMoving && !Soldier.CoverSlot)
            {
                FRiverfrontBarrierCrossInfo Behind;
                if (Environment->FindBarrierBetween(GroundPosition, Soldier.WorldPos, Behind)
                    && Environment->CanMoveTo(DestSlotWorld, 0.14f))
                {
                    EffectiveGoalWorld = DestSlotWorld;
                }
            }

            // Route stragglers around solid obstacles instead of pushing against
            // a wall forever. Cache corners until the goal moves or the lane clears.
            if (!Soldier.bVaulting && !bApproachingVault && !bElevatedGoal && FVector2D::DistSquared(Soldier.WorldPos, EffectiveGoalWorld) > FMath::Square(0.18))
            {
                if (Environment->CanTraverse(Soldier.WorldPos, EffectiveGoalWorld, 0.14f))
                {
                    Soldier.Detour.Reset();
                }
                else
                {
                    if (Now >= Soldier.NextRouteCheck && (Soldier.Detour.IsEmpty()
                        || FVector2D::DistSquared(Soldier.DetourGoal, EffectiveGoalWorld) > 2.25
                        || !Environment->CanTraverse(Soldier.WorldPos, Soldier.Detour[0], 0.14f)))
                    {
                        Soldier.Detour = FindRiverfrontPath(*Environment, Soldier.WorldPos, EffectiveGoalWorld, 0.14f, 512);
                        Soldier.DetourGoal = EffectiveGoalWorld;
                        Soldier.NextRouteCheck = Now + (Soldier.Detour.IsEmpty() ? 1.0 : 0.35);
                    }
                    while (Soldier.Detour.Num() > 1 && Environment->CanTraverse(Soldier.WorldPos, Soldier.Detour[1], 0.14f))
                        Soldier.Detour.RemoveAt(0, 1, EAllowShrinking::No);
                    if (!Soldier.Detour.IsEmpty())
                        EffectiveGoalWorld = Soldier.Detour[0];
                }
            }
            else Soldier.Detour.Reset();

            const FVector2D ToEffWorld = EffectiveGoalWorld - Soldier.WorldPos;
            const double EffDistM = ToEffWorld.Size();

            // Independent world-space steering + inertial cornering: each soldier curves along their own organic arc
            // at their own pace & turn rate instead of rigidly pivoting like a tray when the squad changes direction!
            const FVector2D WallOut = !WallSafeNormal.IsNearlyZero()
                ? WallSafeNormal : (TeamWalls[0].bHasWall ? TeamWalls[0].SafeNormal : FVector2D::ZeroVector);
            FVector2D RawWorldDir = EffDistM > 0.02 ? (ToEffWorld / EffDistM) : FVector2D(FMath::Cos(FMath::DegreesToRadians(Soldier.WorldYaw)), FMath::Sin(FMath::DegreesToRadians(Soldier.WorldYaw)));
            const FVector2D Avoid = SteerAroundSoldiers(Index, Soldier.WorldPos, RawWorldDir, INDEX_NONE, WallOut);
            // Near a reserved place the neighbor is meant to be beside us. Fade
            // separation out and always retain progress toward the next corner.
            const double Weight = FMath::SmoothStep(0.55, 2.5, EffDistM) * 0.48;
            FVector2D SteeredWorldDir = FMath::Lerp(RawWorldDir, Avoid, Weight).GetSafeNormal();
            const double Probe = FMath::Min(0.72, EffDistM);

            // Smooth obstacle/wall corner-flow steering: probe fan angles with velocity hysteresis so soldiers flow around walls naturally!
            if (!bElevatedGoal && !Environment->CanMoveTo(Soldier.WorldPos + SteeredWorldDir * Probe, 0.14f))
            {
                const FVector2D VelBiasDir = Soldier.WorldVel.SizeSquared() > 0.09
                    ? Soldier.WorldVel.GetSafeNormal() : SteeredWorldDir;
                FVector2D BestDir = SteeredWorldDir;
                double BestScore = -1e9;
                for (const double Deg : {-32.0, 32.0, -64.0, 64.0, -96.0, 96.0, -128.0, 128.0})
                {
                    const FVector2D CandDir = SteeredWorldDir.GetRotated(Deg);
                    if (Environment->CanMoveTo(Soldier.WorldPos + CandDir * Probe, 0.14f))
                    {
                        // Favor directions closer to goal AND aligned with current velocity to avoid left/right corner oscillation
                        const double Score = FVector2D::DotProduct(CandDir, RawWorldDir) * 1.15
                            + FVector2D::DotProduct(CandDir, VelBiasDir) * 0.85;
                        if (Score > BestScore)
                        {
                            BestScore = Score;
                            BestDir = CandDir;
                        }
                    }
                }
                SteeredWorldDir = BestDir;
            }

            const double TerrainMult = Environment->GetMovementSpeedMultiplier(Soldier.WorldPos);
            const double LimpMult = bLimping ? 0.76 : 1.0;
            const double BaseTopSpeed = bSoldierMoving
                ? (bBoundingOverwatch ? 5.2 : 4.95)
                : (bAlert ? 3.55 : 2.45);
            const double MaxPersonalSpeed = BaseTopSpeed * Soldier.PaceScale * LimpMult * TerrainMult;
            const bool bWaitingReaction = Soldier.bVaulting || (bSoldierMoving && Now < Soldier.MoveReactionUntil && Soldier.WorldVel.SizeSquared() < 0.09);
            double DesiredSpeed = 0.0;
            if (!bWaitingReaction && (bApproachingVault || EffDistM > 0.04))
            {
                if (bApproachingVault)
                {
                    // Maintain crisp tactical running momentum smoothly around the corner without braking at the corner apex
                    DesiredSpeed = MaxPersonalSpeed * 0.94;
                }
                else if (bSoldierMoving && !Soldier.CoverSlot)
                {
                    // Gentle catch-up ramp so outer flankers curve smoothly into formation without ever snapping
                    DesiredSpeed = FMath::Min(MaxPersonalSpeed, EffDistM * 4.2);
                }
                else
                {
                    // Natural deceleration as each soldier's own boots arrive at their final cover/formation slot
                    DesiredSpeed = FMath::Min(MaxPersonalSpeed, EffDistM * 2.8);
                }
            }

            const FVector2D DesiredVel = SteeredWorldDir * DesiredSpeed;
            // Inertial acceleration & banking rate (varied per soldier so sharp direction changes fan out organically!)
            const double AccelRate = (bSoldierMoving ? 6.4 : 7.4) * Soldier.PaceScale;
            Soldier.WorldVel = FMath::Vector2DInterpTo(Soldier.WorldVel, DesiredVel, DeltaSeconds, AccelRate);

            const FVector2D BeforeStep = Soldier.WorldPos;
            const FVector2D NextWorld = Soldier.WorldPos + (Soldier.WorldVel * DtSafe).GetClampedToMaxSize(EffDistM);
            double DummyWreckDeck = 0.0;
            if (Environment->CanMoveTo(NextWorld, 0.14f)
                || (bElevatedGoal && (Environment->IsPointInsideElevatedWreck(NextWorld, DummyWreckDeck)
                    || FVector2D::DistSquared(NextWorld, Soldier.AngleSlotWorld) < FMath::Square(3.5))))
            {
                Soldier.WorldPos = NextWorld;
            }
            else
            {
                // Clean tangent slide if grazing a cover wall edge so velocity glides smoothly instead of halting dead
                const FVector2D VelDir = Soldier.WorldVel.GetSafeNormal();
                const double VelMag = Soldier.WorldVel.Size();
                bool bSlid = false;
                for (const double SlideDeg : {-45.0, 45.0, -85.0, 85.0})
                {
                    const FVector2D SlideDir = VelDir.GetRotated(SlideDeg);
                    const FVector2D SlidePos = Soldier.WorldPos + SlideDir * (VelMag * 0.75 * DtSafe);
                    if (Environment->CanMoveTo(SlidePos, 0.14f))
                    {
                        Soldier.WorldPos = SlidePos;
                        Soldier.WorldVel = SlideDir * (VelMag * 0.75);
                        bSlid = true;
                        break;
                    }
                }
                if (!bSlid && (TeamWalls[0].bHasWall || TeamWalls[1].bHasWall))
                {
                    const FTeamWallStack& BlockWall = TeamWalls[0].bHasWall ? TeamWalls[0] : TeamWalls[1];
                    const double AlongSign = (FVector2D::DotProduct(Soldier.WorldPos - BlockWall.SafeCenter, BlockWall.AlongWall) >= 0.0) ? 1.0 : -1.0;
                    const FVector2D DetourDir = BlockWall.AlongWall * AlongSign;
                    const FVector2D DetourPos = Soldier.WorldPos + DetourDir * (FMath::Max(1.6, VelMag) * DtSafe);
                    if (Environment->CanMoveTo(DetourPos, 0.14f))
                    {
                        Soldier.WorldPos = DetourPos;
                        Soldier.WorldVel = DetourDir * FMath::Max(1.6, VelMag);
                    }
                }
            }
            Soldier.Placement = WorldToLocal2D(Soldier.WorldPos);

            Soldier.WorldVel = (Soldier.WorldPos - BeforeStep) / DtSafe;
            const double SpeedNow = Soldier.WorldVel.Size();
            if (SpeedNow < 0.45 && EffDistM > 0.85)
            {
                Soldier.StuckNearBarrierSec += DtSafe;
            }
            else
            {
                Soldier.StuckNearBarrierSec = FMath::Max(0.0, Soldier.StuckNearBarrierSec - DtSafe * 2.0);
            }
            // Anti-treadmill: if walking to a local ground cover slot with negligible real progress, settle calmly into cover!
            if (bActuallyWalkingToSlot && !bSoldierMoving && !(bElevatedGoal && Soldier.ClimbPhase == FRiverfrontSoldierVisual::EClimbPhase::ApproachMount))
            {
                if (Soldier.NetSpeedMps < 0.22 && SpeedNow < 0.35)
                {
                    Soldier.SlotStuckSec += DtSafe;
                }
                else
                {
                    Soldier.SlotStuckSec = FMath::Max(0.0, Soldier.SlotStuckSec - DtSafe * 1.5);
                }
                if (Soldier.SlotStuckSec >= 0.55)
                {
                    const bool bDroppedAngle = Soldier.bHasAngleSlot && !bElevatedGoal;
                    if (bDroppedAngle)
                    {
                        Soldier.bHasAngleSlot = false;
                        Soldier.AngleSlotLockUntil = Now + 6.0;
                    }
                    Soldier.bSlotSettled = true;
                    Soldier.SettledGoalRef = bDroppedAngle ? BaseGoalWorld : FinalGoalWorld;
                    Soldier.SettledPosRef = Soldier.WorldPos;
                    Soldier.SlotStuckSec = 0.0;
                    Soldier.WorldVel = FVector2D::ZeroVector;
                }
            }
            else
            {
                Soldier.SlotStuckSec = 0.0;
            }
            const double StrideSpeed = FMath::Min(SpeedNow, Soldier.NetSpeedMps);
            if (StrideSpeed > 0.24)
            {
                Soldier.StrideDistance += StrideSpeed * DtSafe;
            }
            double TargetWorldYaw = Soldier.WorldYaw;
            if (SpeedNow > 0.28)
            {
                TargetWorldYaw = FMath::RadiansToDegrees(FMath::Atan2(Soldier.WorldVel.Y, Soldier.WorldVel.X));
            }
            else if (FinalDistM > 0.10)
            {
                TargetWorldYaw = FMath::RadiansToDegrees(FMath::Atan2(ToFinalWorld.Y, ToFinalWorld.X));
            }
            // Individual turn rate so soldiers bend smoothly onto their own velocity vector — never identical robot pivots!
            Soldier.WorldYaw = TurnYawSmoothly(Soldier.WorldYaw, TargetWorldYaw, DeltaSeconds,
                5.6 * Soldier.TurnRateScale, 290.0 * Soldier.TurnRateScale);
            const double YawRateDeg = FMath::FindDeltaAngleDegrees(PrevWorldYaw, Soldier.WorldYaw) / DtSafe;
            const double DesiredBank = FMath::Clamp(YawRateDeg * 0.048, -8.5, 8.5) * FMath::Clamp(SpeedNow / 3.2, 0.0, 1.0);
            Soldier.MoveTurnBank = FMath::FInterpTo(Soldier.MoveTurnBank, DesiredBank, DeltaSeconds, 7.0);
        }
        else if (bIdleWalk)
        {
            Soldier.Placement = Environment->CanMoveTo(InWorld(Goal), 0.14f) ? Goal : Soldier.Placement;
            Soldier.WorldPos = InWorld(Soldier.Placement);
            Soldier.WorldVel = FVector2D::ZeroVector;
            Soldier.MoveTurnBank = FMath::FInterpTo(Soldier.MoveTurnBank, 0.0, DeltaSeconds, 8.0);
            Soldier.WorldYaw = TurnYawSmoothly(Soldier.WorldYaw, FRotator::NormalizeAxis(ActorYawWorld + IdleYaw),
                DeltaSeconds, 6.2 * Soldier.TurnRateScale, 260.0);
        }
        else
        {
            // Planted stationary: damp any residual momentum smoothly and keep boots rooted in world space (ZERO rigid tray drag!)
            Soldier.WorldVel = FMath::Vector2DInterpTo(Soldier.WorldVel, FVector2D::ZeroVector, DeltaSeconds, 12.0);
            Soldier.MoveTurnBank = FMath::FInterpTo(Soldier.MoveTurnBank, 0.0, DeltaSeconds, 8.0);
            if (Soldier.SeatedBlend < 0.05 && FinalDistM > 0.015 && FinalDistM <= 0.18 && bUprightToWalk)
            {
                const double MicroStep = FMath::Min(FinalDistM, 0.65 * DtSafe);
                const FVector2D CandW = Soldier.WorldPos + (ToFinalWorld / FinalDistM) * MicroStep;
                if (Environment->CanMoveTo(CandW, 0.14f))
                {
                    Soldier.WorldPos = CandW;
                }
            }
            // Safety valve: if a soldier is waiting in bWalkingToSlot (e.g. rising from cover/prone/limp) with zero horizontal progress,
            // never let them stall standing upright forever — settle cleanly in place and fight!
            if (bWalkingToSlot && !bSoldierMoving && !(bElevatedGoal && Soldier.ClimbPhase == FRiverfrontSoldierVisual::EClimbPhase::ApproachMount))
            {
                if (Soldier.NetSpeedMps < 0.18)
                {
                    Soldier.SlotStuckSec += DtSafe;
                    if (Soldier.SlotStuckSec >= 0.85)
                    {
                        const bool bDroppedAngle = Soldier.bHasAngleSlot && !bElevatedGoal;
                        if (bDroppedAngle)
                        {
                            Soldier.bHasAngleSlot = false;
                            Soldier.AngleSlotLockUntil = Now + 6.0;
                        }
                        Soldier.bSlotSettled = true;
                        Soldier.SettledGoalRef = bDroppedAngle ? BaseGoalWorld : FinalGoalWorld;
                        Soldier.SettledPosRef = Soldier.WorldPos;
                        Soldier.SlotStuckSec = 0.0;
                    }
                }
            }
            Soldier.Placement = WorldToLocal2D(Soldier.WorldPos);
            if (Soldier.SeatedBlend <= 0.42)
            {
                const ARiverfrontUnit* FocusEnemy = (AttackTarget && AttackTarget->IsAlive())
                    ? AttackTarget.Get() : GetEffectiveEngagementTarget();
                FVector2D ShotDirection = FVector2D::ZeroVector;
                if (FocusEnemy && FocusEnemy->IsAlive())
                {
                    if (FocusEnemy->IsInfantry())
                    {
                        const int32 TargetSol = SelectBestTargetSoldier(Index, *FocusEnemy);
                        const FVector2D TargetPt = (TargetSol != INDEX_NONE)
                            ? FocusEnemy->GetSoldierWorldPos2D(TargetSol)
                            : FocusEnemy->GetGroundPosition();
                        ShotDirection = TargetPt - Soldier.WorldPos;
                    }
                    else
                    {
                        ShotDirection = FocusEnemy->GetGroundPosition() - Soldier.WorldPos;
                    }
                }
                const double ShotYaw = ShotDirection.IsNearlyZero() ? AimYaw
                    : FMath::RadiansToDegrees(FMath::Atan2(ShotDirection.Y, ShotDirection.X));
                const double StanceWorldYaw = bSeekShelter
                    ? FRotator::NormalizeAxis(ShotYaw + ((Soldier.CoverStance == 1) ? ((Index % 2 ? 1.0 : -1.0) * 18.0 * Soldier.CoverBlend * (1.0 - Soldier.CoverPeekBlend)) : 0.0))
                    : FRotator::NormalizeAxis(ActorYawWorld + IdleYaw);
                Soldier.WorldYaw = TurnYawSmoothly(Soldier.WorldYaw, StanceWorldYaw, DeltaSeconds,
                    5.4 * Soldier.TurnRateScale, 250.0 * Soldier.TurnRateScale);
            }
        }

        const double LiveSpeed = Soldier.WorldVel.Size();
        const double EffectiveMoveSpeed = FMath::Min(LiveSpeed, Soldier.NetSpeedMps);
        const double ActiveGaitTarget = bMedicRunning || Shifting
            ? 1.0
            : ((bUseFluidWorldMove && EffectiveMoveSpeed > 0.24) ? FMath::SmoothStep(0.24, 1.95, EffectiveMoveSpeed) : 0.0);
        Soldier.ActiveGaitBlend = FMath::FInterpConstantTo(Soldier.ActiveGaitBlend, ActiveGaitTarget, DeltaSeconds, ActiveGaitTarget > 0.5 ? 6.5 : 8.0);
        const double ActiveGait = FMath::SmoothStep(0.0, 1.0, Soldier.ActiveGaitBlend);
        // NEVER cycle legs on wall-clock time when stationary! Drive stride strictly from real ground distance traveled.
        const double ActiveRunPhase = Soldier.StrideDistance * 2.15 + Phase;
        const double ActiveStride = FMath::Sin(ActiveRunPhase);

        const bool bRPG = Spec.Weapon == ERiverfrontSquadWeapon::RPG;
        const bool bIsOpfor = IsOpforInfantry();
        const bool bPinnedDown = IsPinned(Now);
        const bool bLayingSuppressFire = IsSuppressingFire(Now) || (IsFlankBurstActive(Now) && Spec.Team == ERiverfrontTeam::Bravo);
        const bool bSuppressReload = IsSuppressReloading(Now) || Soldier.ReloadEnd > Now;

        // Asymmetric combat firing stance scheduler:
        // - US Infantry ALWAYS shoulder and aim their rifles cleanly.
        // - OPFOR / Taliban fighters mix ShoulderedAim, HipFire, and (behind cover) OverheadBlindFire!
        if (!bIsOpfor || bRPG)
        {
            Soldier.CombatFireStance = ERiverfrontFireStance::ShoulderedAim;
            Soldier.FireStanceNextAt = 0.0;
        }
        else if (bSeekShelter)
        {
            const bool bSVD = Spec.Weapon == ERiverfrontSquadWeapon::SVD;
            const bool bInWallCover = (Shelter == ERiverfrontShelter::Cover);
            if (!bInWallCover && Soldier.CombatFireStance == ERiverfrontFireStance::OverheadBlindFire)
            {
                Soldier.CombatFireStance = ERiverfrontFireStance::HipFire;
            }
            if (Soldier.FireStanceNextAt <= 0.0)
            {
                // Seed varied authentic stances immediately across the squad so every engagement displays the mix!
                if (bSVD)
                {
                    Soldier.CombatFireStance = ERiverfrontFireStance::ShoulderedAim;
                }
                else if (bInWallCover)
                {
                    if (Index % 3 == 1 || Spec.Weapon == ERiverfrontSquadWeapon::PKM)
                    {
                        Soldier.CombatFireStance = ERiverfrontFireStance::OverheadBlindFire;
                    }
                    else if (Index % 3 == 2)
                    {
                        Soldier.CombatFireStance = ERiverfrontFireStance::HipFire;
                    }
                    else
                    {
                        Soldier.CombatFireStance = ERiverfrontFireStance::ShoulderedAim;
                    }
                }
                else
                {
                    Soldier.CombatFireStance = (Index % 2 == 1 || Spec.Weapon == ERiverfrontSquadWeapon::PKM)
                        ? ERiverfrontFireStance::HipFire
                        : ERiverfrontFireStance::ShoulderedAim;
                }
                Soldier.FireStanceNextAt = Now + 2.8 + (Index % 4) * 0.95 + Soldier.WanderRandom.FRandRange(0.4f, 1.6f);
            }
            else if (Now >= Soldier.FireStanceNextAt)
            {
                const float Roll = Soldier.WanderRandom.FRand();
                if (IsSniperTeam())
                {
                    Soldier.CombatFireStance = ERiverfrontFireStance::ShoulderedAim;
                }
                else if (bSVD)
                {
                    Soldier.CombatFireStance = (!bInWallCover && Roll < 0.20f)
                        ? ERiverfrontFireStance::HipFire : ERiverfrontFireStance::ShoulderedAim;
                }
                else if (bInWallCover)
                {
                    const float BlindChance = (bPinnedDown || IsSuppressed(Now)) ? 0.72f : 0.48f;
                    const float AimChance = (bPinnedDown || IsSuppressed(Now)) ? 0.22f : 0.32f;
                    if (Roll < BlindChance)
                    {
                        Soldier.CombatFireStance = ERiverfrontFireStance::OverheadBlindFire;
                    }
                    else if (Roll < BlindChance + AimChance)
                    {
                        Soldier.CombatFireStance = ERiverfrontFireStance::ShoulderedAim;
                    }
                    else
                    {
                        Soldier.CombatFireStance = ERiverfrontFireStance::HipFire;
                    }
                }
                else
                {
                    Soldier.CombatFireStance = (Roll < 0.56f)
                        ? ERiverfrontFireStance::HipFire : ERiverfrontFireStance::ShoulderedAim;
                }
                Soldier.FireStanceNextAt = Now + Soldier.WanderRandom.FRandRange(3.4f, 5.8f);
            }
        }
        else
        {
            Soldier.FireStanceNextAt = 0.0;
        }

        const bool bOpforHipOpen = bIsOpfor && !bRPG && bSeekShelter && Shelter == ERiverfrontShelter::Open
            && Soldier.CombatFireStance == ERiverfrontFireStance::HipFire;
        const bool bOpforBlindCover = bIsOpfor && !bRPG && !bOnWallEdge && bSeekShelter && Shelter == ERiverfrontShelter::Cover
            && Soldier.CombatFireStance == ERiverfrontFireStance::OverheadBlindFire;

        // Individual-soldier stance behind rocks (prone) & trees (stand / kneel / prone), adapting under suppression
        ERiverfrontNaturalStance EffectiveNatural = NaturalStance;
        if (bRPG && (EffectiveNatural == ERiverfrontNaturalStance::RockProne || EffectiveNatural == ERiverfrontNaturalStance::TreeProne))
        {
            EffectiveNatural = ERiverfrontNaturalStance::TreeKneel; // RPG-7 never fires prone
        }
        if (EffectiveNatural == ERiverfrontNaturalStance::TreeStand && (IsSuppressed(Now) || IsPinned(Now)))
        {
            EffectiveNatural = IsPinned(Now) ? ERiverfrontNaturalStance::TreeProne : ERiverfrontNaturalStance::TreeKneel;
        }
        const bool bNaturalProne = !bRPG && bSeekShelter && Shelter == ERiverfrontShelter::Cover
            && (EffectiveNatural == ERiverfrontNaturalStance::RockProne || EffectiveNatural == ERiverfrontNaturalStance::TreeProne);
        const bool bTreeStand = bSeekShelter && Shelter == ERiverfrontShelter::Cover
            && EffectiveNatural == ERiverfrontNaturalStance::TreeStand;
        const bool bTreeLean = bSeekShelter && Shelter == ERiverfrontShelter::Cover
            && (EffectiveNatural == ERiverfrontNaturalStance::TreeStand || EffectiveNatural == ERiverfrontNaturalStance::TreeKneel);
        const bool bBehindTree = bTreeLean;
        if (bSeekShelter && Shelter == ERiverfrontShelter::Cover && static_cast<uint8>(EffectiveNatural) != Soldier.LastLoggedNaturalStance)
        {
            Soldier.LastLoggedNaturalStance = static_cast<uint8>(EffectiveNatural);
            if (EffectiveNatural != ERiverfrontNaturalStance::Default)
            {
                const TCHAR* StanceLabel = (EffectiveNatural == ERiverfrontNaturalStance::RockProne) ? TEXT("RockProne")
                    : (EffectiveNatural == ERiverfrontNaturalStance::TreeStand ? TEXT("TreeStand")
                        : (EffectiveNatural == ERiverfrontNaturalStance::TreeKneel ? TEXT("TreeKneel") : TEXT("TreeProne")));
                UE_LOG(LogTemp, Display, TEXT("RIVERFRONT_NATURAL_COVER_USE squad=%s soldier=%d stance=%s"),
                    *GetCallsign(), Index, StanceLabel);
            }
        }
        else if ((!bSeekShelter || Shelter != ERiverfrontShelter::Cover) && Soldier.LastLoggedNaturalStance != 0)
        {
            Soldier.LastLoggedNaturalStance = 0;
        }

        // RPG-7 is fired kneeling or upright (never prone); hip-firing Taliban fighters stay upright/crouched in the open;
        // Suppressed squads (except Taliban in ChargePosition) drop prone in the open after the brief initial reaction delay!
        // Sniper shooter drops PRONE whenever stationary outside house windows/tall wall slots; Spotter SITS behind tall tripod!
        const ERiverfrontSquadWeapon ActiveWeapon = GetSoldierActiveWeapon(Index);
        const bool bSpotterUsingOptics = (Spec.Role == ERiverfrontSquadRole::Spotter)
            && (ActiveWeapon == ERiverfrontSquadWeapon::LeupoldScope || ActiveWeapon == ERiverfrontSquadWeapon::Binoculars);
        const bool bSniperShooter = IsSniperTeam() && (Spec.Role == ERiverfrontSquadRole::Marksman || bSpotterPickedUpSniperRifle);
        const bool bSniperProne = bSniperShooter && !IsGarrisoned() && !bSoldierMoving && !bWalkingToSlot
            && !Soldier.CoverSlot.IsSet();
        // Stationary spotter ALWAYS stays seated behind the tall tripod spotting scope (never pops up to flop prone under suppression)
        const bool bSpotterSitTarget = bSpotterUsingOptics && !IsGarrisoned() && !bSoldierMoving && !bWalkingToSlot;
        Soldier.SpotterSitBlend = FMath::FInterpConstantTo(Soldier.SpotterSitBlend, bSpotterSitTarget ? 1.0 : 0.0, DeltaSeconds, 4.6);
        const double SpotSit = FMath::SmoothStep(0.0, 1.0, Soldier.SpotterSitBlend);

        const bool bSuppressedDropProne = !bSoldierMoving && !bSpotterUsingOptics && ((bBoundWaiting && bBoundingOverwatch)
            || (IsSuppressed(Now) && !IsChargingPosition() && Now - GetSuppressionStartedAt() >= 0.40))
            && Shelter == ERiverfrontShelter::Open;
        const bool bHoldUpright = !IsSniperTeam() && AttackPosture == ERiverfrontAttackPosture::Aggressive && !IsSuppressed(Now) && !bCoverOverflowProne;
        const bool bOpenProne = !bHoldUpright && !bOpforHipOpen && !bSpotterUsingOptics && bSeekShelter && Shelter == ERiverfrontShelter::Open;
        Soldier.ProneBlend = FMath::FInterpConstantTo(Soldier.ProneBlend,
            (!bRPG && !bSpotterUsingOptics && (bSniperProne || bSuppressedDropProne || bNaturalProne || bOpenProne)) ? 1.0 : 0.0,
            DeltaSeconds, bSniperProne ? FMath::Max(BlendSpeed, 6.4) : BlendSpeed);
        Soldier.CoverBlend = FMath::FInterpConstantTo(Soldier.CoverBlend,
            !bSniperProne && !bSpotterSitTarget && bSeekShelter && Shelter == ERiverfrontShelter::Cover && !bNaturalProne ? 1.0 : 0.0,
            DeltaSeconds, BlendSpeed);
        Soldier.ConcealmentBlend = FMath::FInterpConstantTo(Soldier.ConcealmentBlend,
            !bSniperProne && !bSpotterSitTarget && bSeekShelter && Shelter == ERiverfrontShelter::Concealment ? 1.0 : 0.0,
            DeltaSeconds, BlendSpeed);
        if (IsGarrisoned()) Soldier.ProneBlend = 0;
        const double Prone = Soldier.ProneBlend;

        // Asynchronous, staggered per-soldier tactical cover peek state machine (NO mechanical sine-wave bobbing!)
        if (bSeekShelter && Shelter == ERiverfrontShelter::Cover)
        {
            if (Soldier.CoverPeekNextSwitch <= 0.0)
            {
                Soldier.bCoverPeeking = (Soldier.CoverStance == 3) || (Index % 2 == 0);
                Soldier.CoverPeekNextSwitch = Now + 0.8 + (Index % 6) * 0.95 + Soldier.WanderRandom.FRandRange(0.2f, 1.4f);
            }
            else if (Now >= Soldier.CoverPeekNextSwitch)
            {
                Soldier.bCoverPeeking = !Soldier.bCoverPeeking;
                if (Soldier.bCoverPeeking)
                {
                    // Hold steady on target for 2.8-5.0 s (spotters hold 4.5-7.0 s)
                    Soldier.CoverPeekNextSwitch = Now + (Soldier.CoverStance == 3
                        ? Soldier.WanderRandom.FRandRange(4.5f, 7.0f)
                        : Soldier.WanderRandom.FRandRange(2.8f, 5.0f));
                }
                else
                {
                    // Brief tactical duck behind cover for 1.5-3.2 s so firefights stay brisk
                    Soldier.CoverPeekNextSwitch = Now + (Soldier.CoverStance == 3
                        ? Soldier.WanderRandom.FRandRange(1.2f, 2.2f)
                        : Soldier.WanderRandom.FRandRange(1.5f, 3.2f));
                }
            }
        }
        else
        {
            Soldier.CoverPeekNextSwitch = 0.0;
        }
        const double RecentFire = FMath::Clamp(1.0 - (ShotAge - 0.25) / 1.35, 0.0, 1.0);
        const double RPGAgePre = Now - Soldier.LastGrenadeAt;
        const bool bRPGReloading = bRPG && Soldier.LastGrenadeAt > -5.0 && RPGAgePre >= 0.50 && RPGAgePre < 3.45;
        double RawPeekTarget = bRPG ? (bRPGReloading ? 0.0 : 1.0)
            : FMath::Max(FMath::Max(Kick, RecentFire), Soldier.bCoverPeeking ? 1.0 : 0.0);
        if (bOpforBlindCover)
        {
            // Overhead blind-firing fighter keeps HEAD strictly ducked BELOW the cover wall crest!
            RawPeekTarget = 0.0;
        }
        else if (bPinnedDown)
        {
            // Heavy suppressive fire keeps enemy heads tucked deep behind cover!
            RawPeekTarget = (Kick > 0.45) ? 0.30 : 0.0;
        }
        else if (bSuppressReload)
        {
            // Squad drops down behind cover during the 2.6 s post-volley magazine/belt reload!
            RawPeekTarget = 0.0;
        }
        else if (bLayingSuppressFire && !bRPG)
        {
            // Suppressing squad braces actively over cover laying down sustained cyclic fire!
            RawPeekTarget = 1.0;
        }
        if ((IsGarrisoned() || IsSniperTeam() || bWantsToShoot) && !bPinnedDown && !bSuppressReload && !bOpforBlindCover) RawPeekTarget = 1.0;
        // Smooth, deliberate rise & tuck (fast duck when pinned, crisp rise when aiming to shoot!)
        const double PeekSpeed = bPinnedDown ? 5.6 : (bWantsToShoot ? 5.2 : (RecentFire > 0.2 || bLayingSuppressFire ? 4.2 : 2.1));
        Soldier.CoverPeekBlend = FMath::FInterpConstantTo(Soldier.CoverPeekBlend, RawPeekTarget, DeltaSeconds, PeekSpeed);
        const double Peek = FMath::SmoothStep(0.0, 1.0, Soldier.CoverPeekBlend);
        const double Duck = Soldier.CoverBlend * (1.0 - Peek);
        const double HighCoverKneel = Soldier.CoverBlend * Peek;
        const bool bCornerLeanCover = (bOnWallEdge || bTreeLean || (!Soldier.CoverSlot && Soldier.CoverStance == 2)) && !bRPG && !bOpforBlindCover;
        if (bTreeLean)
        {
            WallEdgeSign = (NaturalLeanSide != 0.0) ? NaturalLeanSide : ((Index % 2) ? 1.0 : -1.0);
        }
        const bool bLowReadyGuard = (Soldier.CoverStance == 1) && !bRPG && !bOpforBlindCover && !bWantsToShoot && !IsSniperTeam();

        // Moving-fire pose: when a non-sniper soldier relocates while actively engaging, twist upper torso toward
        // the target and raise the rifle into a canted moving-aim / braced hip-fire stance (NEVER fire with rifle down!).
        double MoveAimDeltaYaw = 0.0;
        bool bMovingFire = false;
        if (bAnimatingMove && (bWantsToShoot || RecentFire > 0.12) && !IsSniperTeam() && !bRPG && !bSuppressReload && !bLimping)
        {
            const ARiverfrontUnit* FocusEnemy = (AttackTarget && AttackTarget->IsAlive())
                ? AttackTarget.Get() : GetEffectiveEngagementTarget();
            double TargetYawWorld = AimYaw;
            if (FocusEnemy && FocusEnemy->IsAlive())
            {
                const int32 TargetSol = FocusEnemy->IsInfantry() ? SelectBestTargetSoldier(Index, *FocusEnemy) : INDEX_NONE;
                const FVector2D TargetPt = (TargetSol != INDEX_NONE)
                    ? FocusEnemy->GetSoldierWorldPos2D(TargetSol)
                    : FocusEnemy->GetGroundPosition();
                const FVector2D ToE = TargetPt - Soldier.WorldPos;
                if (!ToE.IsNearlyZero())
                {
                    TargetYawWorld = FMath::RadiansToDegrees(FMath::Atan2(ToE.Y, ToE.X));
                }
            }
            const double RawDelta = FRotator::NormalizeAxis(TargetYawWorld - Soldier.WorldYaw);
            if (FMath::Abs(RawDelta) <= 72.0)
            {
                bMovingFire = true;
                MoveAimDeltaYaw = FMath::Clamp(RawDelta, -62.0, 62.0);
            }
        }
        const bool bMovingSideHip = bMovingFire && (bIsOpfor || FMath::Abs(MoveAimDeltaYaw) > 28.0);

        // Smooth combat weapon-handling stance blends:
        // - US Infantry & Sniper Teams smoothly raise & shoulder their rifle BEFORE pulling the trigger (AimShoulderBlend -> 1.0)
        // - Relocating soldiers firing on the move twist upper torso toward target and cant/hip-fire cleanly!
        // - OPFOR blends cleanly between ShoulderedAim, HipFire, and OverheadBlindFire!
        const bool bCombatReadyToFire = (bSeekShelter || bWantsToShoot || bMovingFire) && !bRPG && !bSuppressReload && (!bAnimatingMove || bMovingFire);
        const bool bExposedToAim = bWantsToShoot || bMovingFire || (Shelter != ERiverfrontShelter::Cover) || Peek > 0.22 || RecentFire > 0.05 || bLayingSuppressFire;
        const double AimTarget = (bCombatReadyToFire && bExposedToAim && !bOpforBlindCover && !bMovingSideHip
            && (!bIsOpfor || IsSniperTeam() || Soldier.CombatFireStance == ERiverfrontFireStance::ShoulderedAim)) ? 1.0 : 0.0;
        const double HipTarget = (bCombatReadyToFire && bExposedToAim && !IsSniperTeam()
            && (bMovingSideHip || (bIsOpfor && Soldier.CombatFireStance == ERiverfrontFireStance::HipFire))) ? 1.0 : 0.0;
        const double BlindTarget = (bOpforBlindCover && !bMovingFire && bCombatReadyToFire && Soldier.CoverBlend > 0.35
            && (Soldier.bCoverPeeking || RecentFire > 0.05 || bPinnedDown)) ? 1.0 : 0.0;

        Soldier.AimShoulderBlend = FMath::FInterpConstantTo(Soldier.AimShoulderBlend, AimTarget, DeltaSeconds, AimTarget > 0.5 ? 6.4 : 3.2);
        Soldier.HipFireBlend = FMath::FInterpConstantTo(Soldier.HipFireBlend, HipTarget, DeltaSeconds, HipTarget > 0.5 ? 6.0 : 3.4);
        Soldier.OverheadBlindBlend = FMath::FInterpConstantTo(Soldier.OverheadBlindBlend, BlindTarget, DeltaSeconds, BlindTarget > 0.5 ? 3.8 : 3.2);
        const double AimT = FMath::SmoothStep(0.0, 1.0, Soldier.AimShoulderBlend) * (1.0 - Prone);
        const double ProneAimT = FMath::SmoothStep(0.0, 1.0, Soldier.AimShoulderBlend) * Prone;
        const double HipT = FMath::SmoothStep(0.0, 1.0, Soldier.HipFireBlend) * (1.0 - Prone);
        const double BlindT = FMath::SmoothStep(0.0, 1.0, Soldier.OverheadBlindBlend) * (1.0 - Prone);

        // Grounded cover rise factor (0 = deep head-down duck behind concrete; 0.35 = one-knee low-ready; 1.0 = high braced combat crouch aiming over wall!)
        // Corner-lean soldiers stay grounded on one knee and lean laterally around the wall edge instead of popping over the top!
        const bool bMortarTransitioning = IsMortar() && !bSoldierMoving
            && (MortarDeployState == EMortarDeployState::Deploying || MortarDeployState == EMortarDeployState::Undeploying);
        const int32 MortarTubeIdx = Index / 3;
        const int32 MortarCrewRole = Index % 3;
        const bool bMortarActiveStage = bMortarTransitioning && (
            (MortarCrewRole == 2 && MortarDeployProgress < 0.34) ||
            (MortarCrewRole == 1 && MortarDeployProgress >= 0.34 && MortarDeployProgress < 0.67) ||
            (MortarCrewRole == 0 && MortarDeployProgress >= 0.67));
        const double MortarShotAge = IsMortar() ? (Now - MortarTubeLastFiredAt[FMath::Clamp(MortarTubeIdx, 0, 1)]) : 99.0;
        const double MortarDuck = (IsMortar() && IsMortarDeployed() && !bSoldierMoving && MortarShotAge >= 0.0 && MortarShotAge < 1.05)
            ? FMath::Sin(FMath::Clamp(MortarShotAge / 1.05, 0.0, 1.0) * UE_DOUBLE_PI) : 0.0;
        const bool bMortarCarrying = IsMortar() && (
            (MortarCrewRole == 0 && MortarDeployProgress < 0.88) ||
            (MortarCrewRole == 1 && MortarDeployProgress < 0.56) ||
            (MortarCrewRole == 2 && MortarDeployProgress < 0.22));

        const double CoverRise = (bCornerLeanCover || IsSniperTeam())
            ? (0.35 * HighCoverKneel)
            : (bLowReadyGuard ? FMath::Lerp(0.32, 1.0, Peek) * Soldier.CoverBlend : HighCoverKneel);
        const double RPGKneel = (bRPG && bSeekShelter && (bRPGReloading || Soldier.CoverBlend < 0.35)) ? 1.0 : 0.0;
        const double SpotterKneel = (Spec.Role == ERiverfrontSquadRole::Spotter && !bSoldierMoving && !bWalkingToSlot && Prone < 0.5) ? 1.0 : 0.0;
        const double MortarKneel = IsMortar()
            ? ((!bSoldierMoving && !bWalkingToSlot && (bMortarActiveStage || (IsMortarDeployed() && (bKneels || MortarDuck > 0.1)))) ? 1.0 : 0.0)
            : 0.0;
        const double Kneel = IsMortar()
            ? MortarKneel
            : FMath::Max(FMath::Max(bKneels && !bAnimatingMove ? Idle : 0.0, FMath::Max(RPGKneel, SpotterKneel)),
                FMath::Max(Soldier.CoverBlend * (bTreeStand ? 0.0 : (bRPG && !bRPGReloading ? 0.18 : 1.0)), Soldier.ConcealmentBlend));

        // Elevated wreck Z is owned exclusively by ClimbPhase (ApproachMount -> ClimbingUp -> Perched -> StepToDismount -> ClimbingDown)
        // Ground-mode soldiers must never pop vertically while outside the climb state machine.
        if (Soldier.ClimbPhase == FRiverfrontSoldierVisual::EClimbPhase::None)
        {
            Soldier.CurrentElevM = 0.0;
            Soldier.bOnElevatedWreck = false;
        }

        if (IsGarrisoned())
        {
            Soldier.CurrentElevM = HouseFloorZ - Environment->SurfaceZ(Soldier.WorldPos);
            if (!Shifting) Soldier.WorldYaw = FMath::RadiansToDegrees(FMath::Atan2(Soldier.WindowNormal.Y,Soldier.WindowNormal.X));
        }
        // Face crew inward toward their mortar tube while assembling/disassembling or kneeling at the deployed pit
        if (IsMortar() && !bSoldierMoving && !bWalkingToSlot && (bMortarTransitioning || IsMortarDeployed()))
        {
            const FVector2D StationLocal(0.2, MortarTubeIdx == 0 ? -1.65 : 1.60);
            const FVector2D ToTubeLocal = StationLocal - Soldier.Placement;
            if (!ToTubeLocal.IsNearlyZero())
            {
                const double TubeYawWorld = FRotator::NormalizeAxis(
                    ActorYawWorld + FMath::RadiansToDegrees(FMath::Atan2(ToTubeLocal.Y, ToTubeLocal.X)));
                Soldier.WorldYaw = TurnYawSmoothly(Soldier.WorldYaw, TubeYawWorld, DeltaSeconds, 6.0, 260.0);
            }
        }
        // Apply true independent world location & heading directly (completely immune to squad-actor carousel rotation!)
        const double WorldGroundZ = Environment->SurfaceZ(Soldier.WorldPos) + Soldier.CurrentElevM;
        Soldier.Root->SetWorldLocationAndRotation(
            FVector(Soldier.WorldPos.X, Soldier.WorldPos.Y, WorldGroundZ) * Cm,
            FRotator(0.0, Soldier.WorldYaw, 0.0));
        const FVector2D Displacement = Soldier.Placement - PreviousPlacement;
        const double Distance = Displacement.Size();
        const double WalkSpeed = Distance / DtSafe;
        const double WalkTarget = bIdleWalk ? FMath::SmoothStep(0.035, 0.31, WalkSpeed) : 0.0;
        Soldier.WanderGait = FMath::FInterpTo(Soldier.WanderGait, WalkTarget, DeltaSeconds, 12.0);
        if (bIdleWalk)
        {
            Soldier.FootTravel = FMath::Fmod(Soldier.FootTravel + Distance * Cm, 54.0);
        }

        const double AtEase = IsMortar() || IsSniperTeam() || bLimping || bRPGReloading ? 0.0 :
            Idle * (1.0 - FMath::Clamp(Rest + Prone + Soldier.CoverBlend + WallSitRecovery
                + ActiveGait + Soldier.WanderGait + AimT + HipT + BlindT + Kick + Raise, 0.0, 1.0));
        const double StandingBlend = AtEase * (1.0 - Kneel);
        const bool bTrailCarry = Spec.Weapon == ERiverfrontSquadWeapon::M4A1 && Index % 3 == 1 && !bKneels;
        const FStandingIdle Stance = StandingIdle(StandingBlend, Now, Phase, Soldier.HeadScanYaw, IdleAge, bTrailCarry);
        const double Recline = FMath::SmoothStep(0.24, 1.0, Rest);
        const double Sitting = FMath::SmoothStep(0.0, 0.77, Rest);
        // Natural combat run hip motion + grounded cover HipZ (42cm deep head-down duck -> 53cm one-knee low-ready -> 76cm braced crouch!)
        const double LimpHitFlinch = bLimping ? FMath::Clamp(1.0 - (Now - Soldier.WoundedAt) / 0.55, 0.0, 1.0) : 0.0;
        const double LimpHitch = bLimping ? (-5.5 * FMath::Max(0.0, ActiveStride * LimpSign) * ActiveGait - 4.0) : 0.0;
        const double RunBounce = -3.4 * FMath::Cos(2.0 * ActiveRunPhase) * ActiveGait;
        const double RunCrouch = (bBoundingOverwatch ? 7.5 : (bWalkingToSlot && !bAlert ? 1.5 : 4.0)) * ActiveGait;
        // Overhead blind-fire sits on one grounded knee (56 cm) so head stays below the 120 cm wall while raised arms clear the crest!
        // Standard over-the-wall combat aim rises to braced chest-high stance (87.5 cm -> shouldered rifle at ~133 cm); snipers cap CoverRise=0.35 (~59 cm grounded kneel)!
        const double CoverHipZ = FMath::Lerp(FMath::Lerp(44.0, 87.5, CoverRise), 56.0, BlindT);
        const double StandardKneelHipZ = 52.0;
        const double KneelTargetHipZ = FMath::Lerp(StandardKneelHipZ, CoverHipZ, Soldier.CoverBlend);
        const double KneelDrop = (92.0 - KneelTargetHipZ) * Kneel * (1.0 - Prone);
        const double TreeStandCrouch = bTreeStand ? (7.5 * Soldier.CoverBlend * (0.45 + 0.55 * Peek)) : 0.0;
        const double HipFireStanceDrop = bOpforHipOpen ? (8.0 * HipT) : 0.0;
        const double HipZ = 92.0 - RunCrouch + RunBounce + LimpHitch - KneelDrop - TreeStandCrouch - HipFireStanceDrop;
        const double SupportedZ = FMath::Lerp(FMath::Lerp(HipZ, 16.0, Sitting), 10.5, Prone);
        const double EdgeHipShiftY = bBehindTree
            ? (WallEdgeSign * 36.0 * HighCoverKneel - WallEdgeSign * 4.0 * Duck)
            : (bCornerLeanCover ? (WallEdgeSign * 22.0 * HighCoverKneel) : 0.0);
        const double TreeStepForwardX = bBehindTree ? (5.0 * HighCoverKneel - 5.0 * Duck) : 0.0;
        const FVector MainHipsLoc(-6.0 * Sitting + (-3.0 + 6.0 * CoverRise) * Kneel * (1.0 - Prone) + TreeStepForwardX * (1.0 - Prone), EdgeHipShiftY,
            SupportedZ - 2.8 * Soldier.WanderGait);
        FVector FinalHipsLoc = FMath::Lerp(MainHipsLoc + FVector(Stance.HipX, Stance.HipY, -Stance.Drop), FVector(-6.0, 0.0, 15.0), WallSitRecovery);
        if (SpotSit > 0.001)
        {
            FinalHipsLoc = FMath::Lerp(FinalHipsLoc, FVector(-4.0, 0.0, 15.0), SpotSit);
        }
        Soldier.Hips->SetRelativeLocation(FinalHipsLoc);
        const double Breathing = FMath::Sin(Now * 2.15 + Phase) * (Rest > 0.25 ? 1.8 : 0.9);
        const double CornerLean = bCornerLeanCover
            ? (((bOnWallEdge || bTreeLean) ? WallEdgeSign : (Index % 2 ? -1.0 : 1.0)) * (bBehindTree ? 25.0 : 22.0) * HighCoverKneel)
            : (4.0 * HighCoverKneel * (Index % 2 ? -1.0 : 1.0));
        const double LimpRoll = bLimping ? (LimpSign * (10.0 + 7.5 * ActiveGait * FMath::Max(0.0, ActiveStride * LimpSign))) : 0.0;
        // Real head-down duck below concrete (-36 deg torso, -24 deg head!) vs upright/bark-hugging tree hide vs shouldered aiming!
        const double DeepDuckFactor = bBehindTree ? 0.0 : (Duck * (bLowReadyGuard ? 0.35 : 1.0) * (1.0 - BlindT));
        const double RunLeanPitch = (bBoundingOverwatch ? -17.0 : (bWalkingToSlot && !bAlert ? -5.0 : -11.5)) * ActiveGait - (bLimping ? (11.0 + 12.0 * LimpHitFlinch) : 0.0);
        const double TreePeekPitch = bBehindTree ? (-6.0 * HighCoverKneel) : 0.0;
        const double BaseUprightPitch = RunLeanPitch - 8.0 * Kneel * (1.0 - HighCoverKneel) - 28.0 * DeepDuckFactor - 4.0 * HighCoverKneel + TreePeekPitch
            - 4.0 * AimT + (4.5 + 4.5 * Kick) * HipT + (3.2 * Kick) * (1.0 - HipT);
        const double UprightPitch = FMath::Lerp(BaseUprightPitch, -5.0 + 3.0 * Kick, BlindT);
        const double RestPitch = FMath::Lerp(UprightPitch, 82.0, Recline);
        // Bladed athletic shooting torso yaw (+13 deg right-shoulder-back when shouldered; inner shoulder tucked against bark when hiding!)
        const double TreeHideTorsoYaw = bBehindTree ? (WallEdgeSign * 18.0 * Duck) : 0.0;
        const double MovingFireTorsoYaw = bMovingFire ? (MoveAimDeltaYaw * FMath::Clamp(AimT + HipT, 0.0, 1.0)) : 0.0;
        const double MovingFireCantRoll = bMovingFire ? (-7.5 * FMath::Clamp(AimT + HipT, 0.0, 1.0)) : 0.0;
        const double StanceTorsoYaw = 13.0 * AimT + 9.0 * HipT + TreeHideTorsoYaw + MovingFireTorsoYaw;
        const FRotator RawTorsoRotation(FMath::Lerp(RestPitch, -74.0 + 1.4 * Kick + 3.0 * Raise, Prone) + Breathing + Stance.Lean,
            ActiveStride * ActiveGait * 5.5 + StanceTorsoYaw + Stance.Twist,
            (2.2 * ActiveGait * ActiveStride + Soldier.MoveTurnBank * ActiveGait + CornerLean + LimpRoll + MovingFireCantRoll) * (1.0 - Prone) + 4.0 * Recline + Stance.Roll);
        FRotator TorsoRotation = LerpRotator(RawTorsoRotation, FRotator(10.0 + Breathing, 0.0, 0.0), WallSitRecovery);
        if (SpotSit > 0.001)
        {
            // Seated spotter leans gently forward into the Leupold tripod spotting scope (tucks slightly lower if pinned instead of popping prone)
            const double SpotPitch = bPinnedDown ? -14.0 : -6.0;
            TorsoRotation = LerpRotator(TorsoRotation, FRotator(SpotPitch + Breathing * 0.6, 0.0, 0.0), SpotSit);
        }
        if (IsMortar())
        {
            if (bMortarActiveStage)
            {
                // Deliberate physical assembly/breakdown motion (bolting bipod, seating baseplate, locking cannon tube)
                const double WorkWave = FMath::Sin(Now * 3.1 + Phase);
                const double TwistWave = FMath::Cos(Now * 2.2 + Phase);
                TorsoRotation = FRotator(-28.0 + 7.5 * WorkWave, 8.0 * TwistWave, 4.0 * TwistWave);
            }
            else if (bMortarTransitioning)
            {
                const double ReadyWave = FMath::Sin(Now * 1.9 + Phase);
                TorsoRotation = FRotator(-11.0 + 2.5 * ReadyWave, 4.0 * ReadyWave, 0.0);
            }
            else if (MortarDuck > 0.01)
            {
                TorsoRotation.Pitch -= 26.0 * MortarDuck;
            }
            else if (bMortarCarrying && MortarCrewRole == 0)
            {
                // Slight left counterbalance tilt while shouldering the 60mm cannon tube on the right shoulder
                TorsoRotation.Roll -= 5.0;
            }
        }
        Soldier.Torso->SetRelativeRotation(TorsoRotation);

        const double IdleHeadYaw = Soldier.HeadScanYaw * Idle * (1.0 - Rest) * (1.0 - Soldier.WanderGait) * (1.0 - Stance.Strap) - 16.0 * Stance.Strap;
        const double TreeHideHeadYaw = bBehindTree ? (-WallEdgeSign * 12.0 * Duck) : 0.0;
        const double CombatHeadYaw = (Soldier.CoverStance == 3 && HighCoverKneel > 0.4 && AimT < 0.3)
            ? (Soldier.HeadScanYaw * 0.55)
            : (FMath::Lerp(IdleHeadYaw, -StanceTorsoYaw, FMath::Clamp(AimT + HipT, 0.0, 1.0)) + TreeHideHeadYaw * (1.0 - FMath::Clamp(AimT + HipT, 0.0, 1.0)));
        // Cheek-weld head dip (-12.5 deg pitch, +20 deg roll onto stock) when shouldered; deep tuck (-32 deg) during overhead blind-fire!
        const double BaseHeadPitch = -24.0 * DeepDuckFactor + 4.0 * HighCoverKneel - 12.5 * AimT + 2.0 * HipT;
        const double CoverHeadPitch = FMath::Lerp(BaseHeadPitch, -32.0, BlindT);
        const double CheekWeldRoll = 20.0 * AimT + 14.0 * ProneAimT;
        FRotator HeadRotation(-14.0 * Recline + 59.0 * Prone + CoverHeadPitch + Stance.Nod,
            CombatHeadYaw, 9.0 * Recline + CheekWeldRoll - 0.5 * Stance.Roll);
        if (SpotSit > 0.001)
        {
            const double SpotHeadYaw = bSeekShelter ? 0.0 : FMath::Sin(Now * 0.65 + Phase) * 10.0;
            HeadRotation = LerpRotator(HeadRotation, FRotator(4.0, SpotHeadYaw, 0.0), SpotSit);
        }
        Soldier.Head->SetRelativeRotation(HeadRotation);

        const FQuat TorsoOrientation = TorsoRotation.Quaternion();
        const bool bUSRifle = !bIsOpfor && !IsMortar() && !bSpotterUsingOptics;
        const double SightBlend = bUSRifle ? AimT + ProneAimT : 0.0;
        if (SightBlend > 0.0)
        {
            Soldier.Head->SetRelativeRotation(FQuat::Slerp(Soldier.Head->GetRelativeTransform().GetRotation(),
                TorsoOrientation.Inverse() * FRotator(-5.0, 0.0, 21.0).Quaternion(), SightBlend));
        }
        const double PackSide = Index % 2 ? 1.0 : -1.0;
        const double PackDown = FMath::Max(Pack, Sitting);
        if (Soldier.PackDropBlend > 0.001 && PackDown < 0.01)
        {
            // Smoothly pull pack back onto shoulders if a seated wall break was interrupted by alert or move order
            const double SideDir = (Index % 2 == 0) ? 1.0 : -1.0;
            const double DropT = FMath::SmoothStep(0.0, 1.0, Soldier.PackDropBlend);
            const FVector PackBeside = TorsoOrientation.UnrotateVector(FVector(4.0, SideDir * 40.0, 13.0) - Soldier.Hips->GetRelativeLocation());
            const FVector PackArc = TorsoOrientation.UnrotateVector(FVector(0.0, 0.0, 14.0 * FMath::Sin(DropT * UE_DOUBLE_PI)));
            Soldier.Pack->SetRelativeLocation(FMath::Lerp(StowedPack, PackBeside, DropT) + PackArc);
            const FQuat PackBesideRot = TorsoOrientation.Inverse() * FRotator(86.0, SideDir * 15.0, 0.0).Quaternion();
            Soldier.Pack->SetRelativeRotation(FQuat::Slerp(FQuat::Identity, PackBesideRot, DropT).GetNormalized());
        }
        else
        {
            // Set the pack down while sitting, beneath the back of the helmet
            // once the rest pose is fully reclined.
            const FVector PackCenter = FMath::Lerp(FVector(12.0, PackSide * 41.0, 13.0),
                FVector(-75.0, -2.0, 14.0), Sitting);
            const FVector SetDownPack = TorsoOrientation.UnrotateVector(
                PackCenter - Soldier.Hips->GetRelativeLocation());
            FVector PackPosition = FMath::Lerp(StowedPack, SetDownPack, PackDown);
            PackPosition += TorsoOrientation.UnrotateVector(FVector(0, 0, 21.0 * FMath::Sin(Pack * UE_DOUBLE_PI)));
            Soldier.Pack->SetRelativeLocation(PackPosition);
            const FQuat PackOnSide = TorsoOrientation.Inverse() * FRotator(89, 0, 0).Quaternion();
            Soldier.Pack->SetRelativeRotation(FQuat::Slerp(FQuat::Identity, PackOnSide, PackDown));
        }

        // Distinct weapon-holding poses:
        // 1. Low-ready carry when idle/moving/ducked behind cover
        // 2. Shouldered cheek-weld aim (US ALWAYS uses this; OPFOR mixes it in)
        // 3. OPFOR Hip-Fire (rifle held low at waist with aggressive climb/recoil)
        // 4. OPFOR Overhead Blind-Fire (head stays tucked below cover while both arms hoist AK/PKM over the wall!)
        const double LowReadyDip = (!bBehindTree && bLowReadyGuard && Duck > 0.2) ? (16.0 * Duck) : 0.0;
        // Behind concrete walls, pull rifle snugly low; behind trees, hold high-ready angled away from the bark so barrel never dives into roots!
        const FVector LowReadyLoc = bBehindTree
            ? FVector(24.5 - 3.0 * Kick - 8.5 * Duck, 13.0 + WallEdgeSign * 3.5 * Duck, 29.0 - 6.0 * Idle + 5.5 * Duck)
            : FVector(24.5 - 3.0 * Kick - 11.0 * Duck, 13.0 - 2.0 * Duck,
                29.0 - 6.0 * Idle - 8.5 * DeepDuckFactor - 4.0 * (bLowReadyGuard ? Duck : 0.0));
        const FQuat LowReadyRot = bBehindTree
            ? FRotator(-24.0 * Idle - 12.0 * ActiveGait - 14.0 * (1.0 - Idle) + 6.0 * Kick + 12.0 * Duck + 14.0 * Raise,
                WallEdgeSign * 24.0 * Duck, 0.0).Quaternion()
            : FRotator(-24.0 * Idle - 12.0 * ActiveGait - 14.0 * (1.0 - Idle) + 6.0 * Kick - 26.0 * DeepDuckFactor - LowReadyDip + 14.0 * Raise,
                -32.0 * Duck, 0.0).Quaternion();

        const double ShoulderX = bIsOpfor ? 21.5 : 23.5;
        const double ShoulderZ = bIsOpfor ? 49.5 : 54.5;
        const FVector TreeBraceOffset = bBehindTree ? FVector(4.0 * AimT, WallEdgeSign * 2.5 * AimT, 0.0) : FVector::ZeroVector;
        const FVector AimLoc(ShoulderX - 4.2 * Kick + TreeBraceOffset.X, 6.8 + TreeBraceOffset.Y, ShoulderZ + 0.8 * Kick);
        const FQuat AimRot = FRotator(0.5 + 4.8 * Kick + 12.0 * Raise, -13.0, 0.0).Quaternion();

        const double HipKickSway = 6.5 * FMath::Sin(Now * 17.0 + Phase) * Kick;
        const FVector HipLoc(16.5 - 5.5 * Kick, 14.2, 20.5 + 2.5 * Kick);
        const FQuat HipRot = FRotator(4.0 + 13.5 * Kick, -9.0 + HipKickSway, -10.0).Quaternion();

        const double BlindSprayYaw = 6.5 * FMath::Sin(Now * 11.5 + Phase) * (0.35 + 0.65 * Kick);
        const FVector BlindLoc(15.5 - 4.5 * Kick, 4.0 + 3.5 * FMath::Sin(Now * 14.5 + Phase) * Kick, 80.5 + 3.2 * Kick);
        const FQuat BlindRot = FRotator(-8.5 + 14.5 * Kick, BlindSprayYaw, -26.0).Quaternion();

        FVector Carry = FMath::Lerp(LowReadyLoc, AimLoc, AimT);
        Carry = FMath::Lerp(Carry, HipLoc, HipT);
        Carry = FMath::Lerp(Carry, BlindLoc, BlindT);

        FQuat CarryRotation = FQuat::Slerp(LowReadyRot, AimRot, AimT).GetNormalized();
        CarryRotation = FQuat::Slerp(CarryRotation, HipRot, HipT).GetNormalized();
        CarryRotation = FQuat::Slerp(CarryRotation, BlindRot, BlindT).GetNormalized();

        // Carry across the vest with the trigger grip on the right and handguard on the left.
        // A resting carbine can hang muzzle-down in the right hand, freeing the left arm.
        if (AtEase > 0.0 && !bRPG)
        {
            const bool bGuard = bKneels || Index % 3 == 0;
            const FVector Position = bTrailCarry ? FVector(20, 23, 13) :
                (bGuard ? FVector(29, 0, 36) : FVector(24, 0, 23));
            const FRotator Angle = bTrailCarry ? FRotator(-58, -12, 8) :
                (bGuard ? FRotator(-8, -49, -9) : FRotator(14, -79, 5));
            Carry = FMath::Lerp(Carry, Position, AtEase);
            CarryRotation = FQuat::Slerp(CarryRotation, Angle.Quaternion(), AtEase);
        }
        const double SlingBlend = Soldier.RifleSling ? StandingBlend * FMath::SmoothStep(1.0, 2.8, IdleAge) : 0.0;
        if (SlingBlend > 0.0)
        {
            Carry = FMath::Lerp(Carry, FVector(26, 6, 11), SlingBlend);
            CarryRotation = FQuat::Slerp(CarryRotation, FRotator(-73, -60, 12).Quaternion(), SlingBlend);
        }
        const FVector RestingProp = TorsoOrientation.UnrotateVector(FVector(-14, 5, 26));
        const FVector LowProp = TorsoOrientation.UnrotateVector(FVector(FMath::Lerp(68.0, 58.0, ProneAimT) - 2.5 * Kick,
            FMath::Lerp(13.0, 7.2, ProneAimT), FMath::Lerp(12.0, 17.5, ProneAimT) + 4.0 * Raise));
        FVector WeaponPosition = FMath::Lerp(FMath::Lerp(Carry, RestingProp, Recline), LowProp, Prone);
        const FQuat RestingRotation = TorsoOrientation.Inverse() * FRotator(-4, -46, 15).Quaternion();
        const FQuat LowRotation = TorsoOrientation.Inverse() * FRotator(2.5 * Kick + 8.0 * Raise, 0, 0).Quaternion();
        FQuat WeaponOrientation = FQuat::Slerp(FQuat::Slerp(CarryRotation, RestingRotation, Recline), LowRotation, Prone);
        const double ShoulderBlend = bUSRifle ? FMath::Max3(SightBlend, Prone, Soldier.CoverBlend) : 0.0;
        if (ShoulderBlend > 0.0)
        {
            const FTransform Hold = ShoulderRifle(ActiveWeapon, TorsoOrientation, 0.0, 0.0, Prone,
                (1.0 - Prone) * (1.0 - SightBlend), Kick);
            WeaponPosition = FMath::Lerp(WeaponPosition, Hold.GetLocation(), ShoulderBlend);
            WeaponOrientation = FQuat::Slerp(WeaponOrientation, Hold.GetRotation(), ShoulderBlend);
        }
        double ReloadBlend = 0;
        FVector ReloadHand = FVector::ZeroVector;
        if (!bRPG && Now >= Soldier.ReloadStart && Now < Soldier.ReloadEnd)
        {
            const double T = (Now - Soldier.ReloadStart) / (Soldier.ReloadEnd - Soldier.ReloadStart);
            ReloadBlend = FMath::SmoothStep(0.0, 0.20, T) * (1 - FMath::SmoothStep(0.77, 1.0, T));
            const bool bBelt = Spec.Weapon == ERiverfrontSquadWeapon::M249SAW || Spec.Weapon == ERiverfrontSquadWeapon::PKM;
            const FVector Hold = FMath::Lerp(FVector(31, 3, 31), TorsoOrientation.UnrotateVector(FVector(81, 4, 10)), Prone);
            const FQuat Tilt = FQuat::Slerp(FRotator(10, -35, -32).Quaternion(),
                TorsoOrientation.Inverse() * FRotator(8, -32, -55).Quaternion(), Prone);
            WeaponOrientation = FQuat::Slerp(WeaponOrientation, Tilt, ReloadBlend);
            WeaponPosition = FMath::Lerp(WeaponPosition, Hold, ReloadBlend);
            const FVector Well = WeaponPosition + WeaponOrientation.RotateVector(Soldier.PrimaryGrip + FVector(10, -3, bBelt ? 12 : -4));
            const double Reach = FMath::SmoothStep(0.25, 0.45, T) - FMath::SmoothStep(0.53, 0.70, T);
            const FVector Pouch = FMath::Lerp(FVector(17, -18, 12), TorsoOrientation.UnrotateVector(FVector(40, -25, 4)), Prone);
            ReloadHand = FMath::Lerp(Well, Pouch, Reach);
        }
        const bool bTripodSpotterPose = bSpotterUsingOptics && !bSoldierMoving && !bWalkingToSlot && !bLimping && Recline < 0.25;
        if (bTripodSpotterPose)
        {
            const double OpticBlend = FMath::Clamp(1.0 - ActiveGait - Soldier.WanderGait, 0.0, 1.0);
            const double ScanYaw = bSeekShelter ? 0.0 : FMath::Sin(Now * 0.65 + Phase) * 14.0;
            const FVector KneelOptic = bIsOpfor ? FVector(16.0, 0.0, 61.0) : FVector(24.0, 0.0, 62.5);
            const FVector SeatedOptic = bIsOpfor ? FVector(16.0, 0.0, 61.5) : FVector(24.5, 0.0, 64.0);
            const FVector ProneOptic = TorsoOrientation.UnrotateVector(bIsOpfor ? FVector(52.0, 0.0, 24.0) : FVector(52.0, 0.0, 26.5));
            const FVector UprightOrSitOptic = FMath::Lerp(KneelOptic, SeatedOptic, SpotSit);
            const FVector OpticPos = FMath::Lerp(UprightOrSitOptic, ProneOptic, Prone);
            const FQuat OpticRot = FQuat::Slerp(
                FRotator(0.0, ScanYaw, 0.0).Quaternion(),
                TorsoOrientation.Inverse() * FRotator(2.0, ScanYaw * 0.5, 0.0).Quaternion(),
                Prone).GetNormalized();
            WeaponPosition = FMath::Lerp(WeaponPosition, OpticPos, OpticBlend);
            WeaponOrientation = FQuat::Slerp(WeaponOrientation, OpticRot, OpticBlend).GetNormalized();
        }
        if (Soldier.ScopeTripodKneelProp)
        {
            // Seated spotter uses ONLY the single clean tall 75 cm matte-black tripod planted flush on ground between splayed legs
            const bool bShowSeatedTripod = bTripodSpotterPose && (SpotSit > 0.40 || IsGarrisoned());
            Soldier.ScopeTripodKneelProp->SetVisibility(bShowSeatedTripod, true);
            Soldier.ScopeTripodKneelProp->SetHiddenInGame(!bShowSeatedTripod, true);
        }
        if (Soldier.BipodDeployedProp || Soldier.BipodFoldedProp)
        {
            const bool bUsingSniperRifle = (ActiveWeapon == ERiverfrontSquadWeapon::M40 || ActiveWeapon == ERiverfrontSquadWeapon::SVD);
            const bool bBipodDeployed = bUsingSniperRifle && !bSoldierMoving && !bWalkingToSlot && !bLimping
                && (Prone > 0.45 || (Soldier.CoverBlend > 0.45 && Peek > 0.35) || IsGarrisoned());
            const bool bShowDeployed = bUsingSniperRifle && bBipodDeployed;
            const bool bShowFolded = bUsingSniperRifle && !bBipodDeployed;
            if (Soldier.BipodDeployedProp)
            {
                Soldier.BipodDeployedProp->SetVisibility(bShowDeployed, true);
                Soldier.BipodDeployedProp->SetHiddenInGame(!bShowDeployed, true);
            }
            if (Soldier.BipodFoldedProp)
            {
                Soldier.BipodFoldedProp->SetVisibility(bShowFolded, true);
                Soldier.BipodFoldedProp->SetHiddenInGame(!bShowFolded, true);
            }
        }
        Soldier.Weapon->SetRelativeLocationAndRotation(WeaponPosition, WeaponOrientation);
        double RPGReloadArmBlend = 0.0;
        FVector RPGReloadHandTarget = FVector::ZeroVector;
        if (bRPG)
        {
            const double RPGAge = Now - Soldier.LastGrenadeAt;
            const bool bHasFired = Soldier.LastGrenadeAt > -5.0;
            const bool bEmptyTube = bHasFired && RPGAge >= 0.0 && RPGAge < 3.10;
            if (Soldier.LoadedRocket)
            {
                Soldier.LoadedRocket->SetVisibility(!bEmptyTube, true);
            }

            // Tube pose: combat shouldered vs. tilted nose-up reload across chest (0.55..3.55 s)
            const double RPGKick = (bHasFired && RPGAge >= 0.0) ? FMath::Square(FMath::Clamp(1.0 - RPGAge / 0.26, 0.0, 1.0)) : 0.0;
            double ReloadTilt = 0.0;
            if (bHasFired && RPGAge >= 0.50 && RPGAge < 3.60)
            {
                if (RPGAge < 1.05)
                {
                    ReloadTilt = FMath::SmoothStep(0.50, 1.05, RPGAge);
                }
                else if (RPGAge < 3.10)
                {
                    ReloadTilt = 1.0;
                }
                else
                {
                    ReloadTilt = 1.0 - FMath::SmoothStep(3.10, 3.60, RPGAge);
                }
            }

            const FVector ShoulderIdle(8.0, 17.0, 49.0);
            const FVector ShoulderCombat(18.0 - 8.5 * RPGKick, 15.5, 55.0 + 2.0 * RPGKick);
            const FVector CombatPos = FMath::Lerp(ShoulderIdle, ShoulderCombat, bSeekShelter ? 1.0 : 0.0);
            const FVector ReloadPos(24.0, 4.0, 26.0);
            const FQuat IdleRot = FRotator(12.0, -20.0, 0.0).Quaternion();
            const FQuat CombatRot = FRotator(1.0 + 6.5 * RPGKick, 0.0, 0.0).Quaternion();
            const FQuat BaseRot = FQuat::Slerp(IdleRot, CombatRot, bSeekShelter ? 1.0 : 0.0);
            const FQuat ReloadRot = FRotator(46.0, -30.0, 0.0).Quaternion();

            const FVector TubePos = FMath::Lerp(CombatPos, ReloadPos, ReloadTilt);
            const FQuat TubeRot = FQuat::Slerp(BaseRot, ReloadRot, ReloadTilt);
            Soldier.Weapon->SetRelativeLocation(TubePos);
            Soldier.Weapon->SetRelativeRotation(TubeRot);

            // Animate spare PG-7V rocket pulled from back pack and pushed straight into the empty muzzle!
            const bool bShowReloadRocket = bHasFired && RPGAge >= 1.15 && RPGAge < 3.10;
            if (Soldier.ReloadRocket)
            {
                Soldier.ReloadRocket->SetVisibility(bShowReloadRocket, true);
                if (bShowReloadRocket)
                {
                    const FVector TubeAxis = TubeRot.RotateVector(FVector::ForwardVector);
                    const FVector MuzzleSeat = TubePos + TubeAxis * 35.1;
                    const FVector PreInsert = TubePos + TubeAxis * 80.0;
                    const FVector PackPull(-10.0, -24.0, 56.0);
                    FVector RPos;
                    FQuat RRot;
                    if (RPGAge < 1.95)
                    {
                        // Pull fresh PG-7V from backpack and swing around in front of tilted muzzle
                        const double T = FMath::SmoothStep(1.15, 1.95, RPGAge);
                        RPos = FMath::Lerp(PackPull, PreInsert, T) + FVector(0.0, -14.0 * FMath::Sin(T * UE_DOUBLE_PI), 10.0 * FMath::Sin(T * UE_DOUBLE_PI));
                        RRot = FQuat::Slerp(FRotator(80.0, 25.0, 0.0).Quaternion(), TubeRot, T);
                    }
                    else
                    {
                        // Slide fresh PG-7V warhead straight down into the hollow RPG-7 barrel
                        const double T = FMath::SmoothStep(1.95, 3.05, RPGAge);
                        RPos = FMath::Lerp(PreInsert, MuzzleSeat, T);
                        RRot = TubeRot;
                    }
                    Soldier.ReloadRocket->SetRelativeLocation(RPos);
                    Soldier.ReloadRocket->SetRelativeRotation(RRot);
                    RPGReloadArmBlend = 1.0;
                    RPGReloadHandTarget = RPos - RRot.RotateVector(FVector::ForwardVector) * 8.0;
                }
            }
        }

        const double GripBlend = IsMortar() ? 0.0 : 1.0;
        for (int32 Limb = 0; Limb < 2; ++Limb)
        {
            const double Lateral = Limb == 0 ? -1.0 : 1.0;
            const double Swing = ActiveStride * Lateral * ActiveGait;
            // During the idle walk, the planted foot moves back by the distance
            // the character advances. The other foot lifts and swings forward.
            const double FootCycle = FMath::Fmod(Soldier.FootTravel / 54.0 + 0.5 * Limb, 1.0);
            const double SwingCycle = FMath::Clamp((FootCycle - 0.58) / 0.42, 0.0, 1.0);
            const double FootX = FootCycle < 0.58 ? 15.66 - 54.0 * FootCycle
                : FMath::Lerp(-15.66, 15.66, FMath::SmoothStep(0.0, 1.0, SwingCycle));
            const double FootLift = FMath::Sin(UE_DOUBLE_PI * SwingCycle) * 9.0;
            const double Walk = Soldier.WanderGait;
            const FVector Ankle(FootX * Walk, 0, -78.0 + (FootLift + 2.8) * Walk);
            const FVector AnkleDirection = Ankle.GetSafeNormal();
            const double Reach = Ankle.Size();
            constexpr double ThighLength = 43.0;
            constexpr double CalfLength = 36.0;
            const double KneeAlong = (FMath::Square(ThighLength) - FMath::Square(CalfLength) + Reach * Reach) / (2.0 * Reach);
            const double KneeForward = FMath::Sqrt(FMath::Max(0.0, FMath::Square(ThighLength) - FMath::Square(KneeAlong)));
            const FVector Knee = AnkleDirection * KneeAlong + FVector(-AnkleDirection.Z, 0, AnkleDirection.X) * KneeForward;
            const auto PitchFromDown = [](const FVector& Direction)
            {
                return FMath::RadiansToDegrees(FMath::Atan2(Direction.X, -Direction.Z));
            };
            const double StandThigh = FMath::Lerp(0.0, PitchFromDown(Knee), Walk);
            const double StandShin = FMath::Lerp(-9.0, PitchFromDown(Ankle - Knee) - PitchFromDown(Knee), Walk);

            // Grounded 2-bone analytical IK walking/running cycle (shorter stiff stride on injured leg when limping!)
            const bool bHurtLimb = bLimping && ((LimpSign > 0.0 && Limb == 1) || (LimpSign < 0.0 && Limb == 0));
            const double CalmWalkScale = (bWalkingToSlot && !bAlert) ? 0.68 : 1.0;
            const double StrideScale = (bHurtLimb ? 0.45 : 1.0) * CalmWalkScale;
            const double LiftScale = (bHurtLimb ? 0.40 : 1.0) * CalmWalkScale;
            const double RunCycle = FMath::Fmod(ActiveRunPhase / (2.0 * UE_DOUBLE_PI) + 0.5 * Limb, 1.0);
            const double WrappedCycle = RunCycle < 0.0 ? RunCycle + 1.0 : RunCycle;
            double RunFootX = 0.0;
            double RunFootZ = -73.0;
            if (WrappedCycle < 0.46)
            {
                // Stance phase: foot sweeps firmly back underneath the torso with shock-absorbing knee bend
                const double T = WrappedCycle / 0.46;
                RunFootX = FMath::Lerp(27.0, -29.0, T) * StrideScale;
                RunFootZ = -73.0 + 3.0 * FMath::Sin(T * UE_DOUBLE_PI);
            }
            else
            {
                // Swing / recovery phase: heel kicks up behind thigh as knee drives smoothly forward
                const double T = (WrappedCycle - 0.46) / 0.54;
                RunFootX = FMath::Lerp(-29.0, 27.0, FMath::SmoothStep(0.0, 1.0, T)) * StrideScale;
                RunFootZ = -73.0 + 23.0 * LiftScale * FMath::Sin(T * UE_DOUBLE_PI);
            }
            const FVector RunAnkle(RunFootX, 0.0, RunFootZ);
            const double RunReach = FMath::Clamp(RunAnkle.Size(), 26.0, ThighLength + CalfLength - 1.5);
            const FVector RunDir = RunAnkle.GetSafeNormal();
            const double RunKneeAlong = (FMath::Square(ThighLength) - FMath::Square(CalfLength) + RunReach * RunReach) / (2.0 * RunReach);
            const double RunKneeFwd = FMath::Sqrt(FMath::Max(0.0, FMath::Square(ThighLength) - FMath::Square(RunKneeAlong)));
            const FVector RunKnee = RunDir * RunKneeAlong + FVector(-RunDir.Z, 0.0, RunDir.X) * RunKneeFwd;
            const double RunThigh = PitchFromDown(RunKnee);
            const double RunShin = PitchFromDown(RunAnkle - RunKnee) - RunThigh;

            const double StepThigh = FMath::Lerp(StandThigh, RunThigh, ActiveGait);
            const double StepShin = FMath::Lerp(StandShin, RunShin, ActiveGait);
            const bool bFrontKnee = Limb == 0;
            // Grounded cover leg extension: boots & knees stay planted on the grass as CoverRise extends from deep duck (42cm) -> one-knee low-ready (53cm) -> high braced combat crouch (76cm)!
            const double DuckThigh = bFrontKnee ? 96.0 : 28.0;
            const double DuckShin = bFrontKnee ? -8.0 : -104.0;
            const double LowKneelThigh = bFrontKnee ? 86.0 : -8.0;
            const double LowKneelShin = bFrontKnee ? -4.0 : -96.0;
            const double HighCrouchThigh = bFrontKnee ? 24.0 : -14.0;
            const double HighCrouchShin = bFrontKnee ? -10.0 : -24.0;
            const double RawCoverLegThigh = CoverRise < 0.35
                ? FMath::Lerp(DuckThigh, LowKneelThigh, CoverRise / 0.35)
                : FMath::Lerp(LowKneelThigh, HighCrouchThigh, (CoverRise - 0.35) / 0.65);
            const double RawCoverLegShin = CoverRise < 0.35
                ? FMath::Lerp(DuckShin, LowKneelShin, CoverRise / 0.35)
                : FMath::Lerp(LowKneelShin, HighCrouchShin, (CoverRise - 0.35) / 0.65);
            const double CoverLegThigh = FMath::Lerp(RawCoverLegThigh, LowKneelThigh, BlindT);
            const double CoverLegShin = FMath::Lerp(RawCoverLegShin, LowKneelShin, BlindT);
            const double KneelingThigh = FMath::Lerp(LowKneelThigh, CoverLegThigh, Soldier.CoverBlend);
            const double KneelingShin = FMath::Lerp(LowKneelShin, CoverLegShin, Soldier.CoverBlend);
            const double HipBraceThigh = bFrontKnee ? 28.0 : -16.0;
            const double HipBraceShin = bFrontKnee ? -18.0 : -26.0;
            const double OpenHipBrace = bOpforHipOpen ? HipT : 0.0;
            const double TreeBraceThigh = bFrontKnee ? 22.0 : -14.0;
            const double TreeBraceShin = bFrontKnee ? -18.0 : -20.0;
            const double TreeStandBrace = bTreeStand ? Soldier.CoverBlend : 0.0;
            const double StanceStepThigh = FMath::Lerp(FMath::Lerp(StepThigh, HipBraceThigh, OpenHipBrace), TreeBraceThigh, TreeStandBrace);
            const double StanceStepShin = FMath::Lerp(FMath::Lerp(StepThigh + StepShin, HipBraceShin, OpenHipBrace), TreeBraceShin, TreeStandBrace);
            const double RestingThigh = bFrontKnee ? 120.0 : 89.0;
            const double RestingShin = bFrontKnee ? 52.0 : 87.0;
            double Thigh = FMath::Lerp(FMath::Lerp(FMath::Lerp(StanceStepThigh, KneelingThigh, Kneel),
                RestingThigh, Sitting), -90.0 - 1.5 * Limb, Prone);
            double Shin = FMath::Lerp(FMath::Lerp(FMath::Lerp(StanceStepShin, KneelingShin, Kneel),
                RestingShin, Sitting), -90.0 - 1.5 * Limb, Prone);
            double LegYaw = Lateral * (4.0 * Kneel + 8.0 * OpenHipBrace + (11.0 + 6.0 * Limb) * Sitting - (10.0 + 4.0 * Limb) * Prone);
            if (WallSitRecovery > 0.001)
            {
                const double SeatedThigh = bFrontKnee ? 92.0 : 122.0;
                const double SeatedShinWorld = bFrontKnee ? 80.0 : 10.0;
                Thigh = FMath::Lerp(Thigh, SeatedThigh, WallSitRecovery);
                Shin = FMath::Lerp(Shin, SeatedShinWorld, WallSitRecovery);
                LegYaw = FMath::Lerp(LegYaw, Lateral * 13.0, WallSitRecovery);
            }
            if (SpotSit > 0.001)
            {
                // Seated spotter legs splayed around the tall Leupold spotting-scope tripod with boots planted on grass
                const double SpotThigh = bFrontKnee ? 114.0 : 104.0;
                const double SpotShinWorld = bFrontKnee ? 22.0 : 34.0;
                Thigh = FMath::Lerp(Thigh, SpotThigh, SpotSit);
                Shin = FMath::Lerp(Shin, SpotShinWorld, SpotSit);
                LegYaw = FMath::Lerp(LegYaw, Lateral * 24.0, SpotSit);
            }
            const double Arm = 53.0 - 23.0 * Idle - 24.0 * Swing + 10.0 * Kick - 31.0 * Rest + 68.0 * Prone;
            FQuat ThighRotation = FRotator(Thigh, LegYaw, Lateral * (4.5 - 4.5 * Prone)).Quaternion();
            double ShinPitch = Shin - Thigh;
            if (StandingBlend > 0.0)
            {
                // Solve in a toe-out plane through the fixed boot and moving hip.
                const FVector Boot(-Lateral * Stance.Step - Stance.HipX, Lateral * Stance.Width - Stance.HipY, -78.0 + Stance.Drop);
                const FQuat Toe = FRotator(0, Lateral * (Limb == 0 ? 9.0 : 14.0), 0).Quaternion();
                const FVector Local = Toe.UnrotateVector(Boot);
                const FQuat Plane = Toe * FQuat(FVector::ForwardVector, FMath::Atan2(Local.Y, -Local.Z));
                const double D = FMath::Min(Boot.Size(), ThighLength + CalfLength);
                const double Bend = FMath::Acos((D*D - ThighLength*ThighLength - CalfLength*CalfLength) / (2.0 * ThighLength * CalfLength));
                const double Flex = FMath::Atan2(CalfLength * FMath::Sin(Bend), ThighLength + CalfLength * FMath::Cos(Bend));
                const FVector LocalBoot = Plane.UnrotateVector(Boot);
                const double Pitch = FMath::RadiansToDegrees(FMath::Atan2(LocalBoot.X, -LocalBoot.Z)) + FMath::RadiansToDegrees(Flex);
                ThighRotation = FQuat::Slerp(ThighRotation, Plane * FRotator(Pitch, 0, 0).Quaternion(), StandingBlend);
                ShinPitch = FMath::Lerp(ShinPitch, -FMath::RadiansToDegrees(Bend), StandingBlend);
            }
            Soldier.Thighs[Limb]->SetRelativeRotation(ThighRotation);
            Soldier.Shins[Limb]->SetRelativeRotation(FRotator(ShinPitch, 0, 0));
            FRotator RestArm(Arm - (Limb == 0 ? 1.0 : -1.0) * 39.0 * FMath::Sin(Pack * UE_DOUBLE_PI),
                0, Lateral * (10.0 + 18.0 * Pack));
            if (IsMortar())
            {
                if (bMortarActiveStage)
                {
                    const double WorkReach = FMath::Sin(Now * 3.1 + Phase + Limb * 1.4);
                    RestArm = FRotator(64.0 + 16.0 * WorkReach, 0.0, Lateral * (18.0 + 6.0 * WorkReach));
                }
                else if (MortarDuck > 0.05)
                {
                    // Crew ducks and shields ears beside the tube as the 60mm shell launches
                    RestArm = FRotator(FMath::Lerp(RestArm.Pitch, 96.0, MortarDuck), 0.0, Lateral * FMath::Lerp(12.0, 28.0, MortarDuck));
                }
                else if (bMortarCarrying)
                {
                    if (MortarCrewRole == 0)
                    {
                        // Right hand raised holding the 60mm mortar tube on right shoulder; left arm swings naturally
                        RestArm = (Limb == 1)
                            ? FRotator(106.0, 0.0, 14.0)
                            : FRotator(16.0 - 24.0 * Swing, 0.0, -10.0);
                    }
                    else if (MortarCrewRole == 1)
                    {
                        // Both arms cradle the folded bipod across chest/shoulder
                        RestArm = FRotator(68.0 - 5.0 * Swing, 0.0, Lateral * 22.0);
                    }
                    else
                    {
                        // Right arm hangs taut carrying the 60mm HE ammo box; left arm swings/steers pack
                        RestArm = (Limb == 1)
                            ? FRotator(12.0, 0.0, 16.0)
                            : FRotator(22.0 - 20.0 * Swing, 0.0, -12.0);
                    }
                }
            }
            if (ReloadBlend > 0 && Limb == 0)
            {
                PoseHandToTorsoPoint(Soldier, Limb, FMath::Lerp(WristTarget(Soldier, Limb), ReloadHand, ReloadBlend),
                    FMath::Lerp(FVector(-0.6, -0.7, -1), TorsoOrientation.UnrotateVector(FVector(0, -1, -0.6)), Prone));
            }
            else if (SlingBlend > 0.0)
            {
                Soldier.Hands[Limb].Target = 1.0 - SlingBlend;
                const FVector FreeHand = Limb == 0 ? FVector(12, -27, -8) : FVector(15, 25, 6);
                PoseHandToTorsoPoint(Soldier, Limb, FMath::Lerp(WristTarget(Soldier, Limb), FreeHand, SlingBlend),
                    FVector(-0.6, Lateral * 0.7, -1));
            }
            else if (Limb == 0 && bTrailCarry && StandingBlend > 0.0)
            {
                Soldier.Hands[Limb].Target = 1.0 - StandingBlend;
                const FVector Grip = WristTarget(Soldier, Limb);
                const FVector FreeHand = FMath::Lerp(FVector(15, -26, -7), FVector(17, -15, 37 - 5 * Stance.Tug), Stance.Strap);
                PoseHandToTorsoPoint(Soldier, Limb, FMath::Lerp(Grip, FreeHand, StandingBlend), FVector(-0.6, -0.7, -1));
            }
            else if (Limb == 0 && RPGReloadArmBlend > 0.5)
            {
                const FVector SavedSupport = Soldier.SupportGrip;
                Soldier.SupportGrip = Soldier.Weapon->GetRelativeTransform().InverseTransformPosition(RPGReloadHandTarget);
                PoseSoldierArm(Soldier, Limb, RestArm, 1.0, Prone);
                Soldier.SupportGrip = SavedSupport;
            }
            else
            {
                PoseSoldierArm(Soldier, Limb, RestArm, GripBlend, Prone);
            }
        }
        const uint8 MainPoseMode = (bSoldierMoving || bActuallyWalkingToSlot)
            ? PoseMode_MainMove
            : ((bSeekShelter || Soldier.CoverBlend > 0.25 || Soldier.ProneBlend > 0.25 || Soldier.ConcealmentBlend > 0.25)
                ? PoseMode_MainCover : PoseMode_MainIdle);
        // Fast crisp tracking during running/recoil (22.0); smooth human damping (8.2) across posture mode switches!
        const double MainBaseSpeed = (Kick > 0.05 || Raise > 0.05 || ActiveGait > 0.55) ? 22.0 : 14.5;
        ApplySmoothedPoseAndUpdateSkin(Soldier, DeltaSeconds, MainPoseMode, MainBaseSpeed, 8.2, 0.45);
        AlignSight(Soldier, ActiveWeapon, SightBlend * (1.0 - ReloadBlend));
        if (SlingBlend > 0.2)
        {
            const FVector StrapStart(3, -14, 50);
            const FVector StrapEnd = Soldier.Weapon->GetRelativeTransform().TransformPosition(FVector(-22, -2, 0));
            const FVector Span = StrapEnd - StrapStart;
            Soldier.RifleSling->SetRelativeTransform(FTransform(Span.Rotation(), (StrapEnd + StrapStart) * 0.5,
                FVector(Span.Size() / Cm, 1, 1)));
            Soldier.RifleSling->SetVisibility(true, true);
        }
    }

    const FVector2D WallOutNormal = TeamWalls[0].bHasWall ? TeamWalls[0].SafeNormal : FVector2D::ZeroVector;
    if (!IsGarrisoned()) ResolveSoldierPersonalSpaceCollisions(DeltaSeconds, Rotation, bMoving, bAlert, WallOutNormal);
}

void ARiverfrontUnit::ResolveSoldierPersonalSpaceCollisions(
    float DeltaSeconds, const FQuat& Rotation, bool bMoving, bool bAlert, FVector2D WallOutNormal)
{
if (!IsMortar() && Soldiers.Num() > 1)
{
    auto LocalToWorldXY = [&](FVector2D LocalOff) -> FVector2D
    {
        const FVector H = Rotation.RotateVector(FVector(LocalOff.X, LocalOff.Y, 0.0));
        return GroundPosition + FVector2D(H.X, H.Y);
    };
    auto WorldToLocalXY = [&](FVector2D WorldXY) -> FVector2D
    {
        const FVector L = Rotation.UnrotateVector(FVector(WorldXY.X - GroundPosition.X, WorldXY.Y - GroundPosition.Y, 0.0));
        return FVector2D(L.X, L.Y);
    };
    auto SoldierWorldXY = [&](int32 Idx) -> FVector2D
    {
        if (Soldiers[Idx].IsDown() && Soldiers[Idx].Root)
        {
            const FVector W = Soldiers[Idx].Root->GetComponentLocation();
            return FVector2D(W.X / Cm, W.Y / Cm);
        }
        return LocalToWorldXY(Soldiers[Idx].Placement);
    };
    auto IsAnchored = [&](int32 Idx) -> bool
    {
        if (Soldiers[Idx].IsDown()) return true;
        if (Soldiers[Idx].ClimbPhase != FRiverfrontSoldierVisual::EClimbPhase::None || Soldiers[Idx].CurrentElevM > 0.25) return true;
        if (Soldiers[Idx].bSlotSettled && bAlert && !bMoving) return true;
        if (Soldiers[Idx].CoverSlot
            && FVector2D::DistSquared(Soldiers[Idx].WorldPos, *Soldiers[Idx].CoverSlot) < FMath::Square(0.09)) return true;
        if (bRenderingAid && Idx == AidMedicIndex && bAidMedicArrived) return true;
        if (Soldiers[Idx].WallIdleBlend > 0.20 || Soldiers[Idx].CoverBlend > 0.20
            || Soldiers[Idx].ProneBlend > 0.45 || Soldiers[Idx].SpotterSitBlend > 0.25
            || Soldiers[Idx].SeatedBlend > 0.05 || Soldiers[Idx].PackDropBlend > 0.05) return true;
        return false;
    };

    TArray<bool, TInlineAllocator<12>> Dirty;
    Dirty.Init(false, Soldiers.Num());
    
    for (int32 Pass = 0; Pass < 3; ++Pass)
    {
        // 1. Intra-squad separation (skip soldiers climbing/perched on elevated wreck decks!)
        // NEVER shove soldiers locked in close-quarters melee / 2v1 rescue!
        for (int32 A = 0; A < Soldiers.Num(); ++A)
        {
            if (Soldiers[A].bInMelee || Soldiers[A].ClimbPhase != FRiverfrontSoldierVisual::EClimbPhase::None || Soldiers[A].CurrentElevM > 0.25) continue;
            for (int32 B = A + 1; B < Soldiers.Num(); ++B)
            {
                if (Soldiers[B].bInMelee || Soldiers[B].ClimbPhase != FRiverfrontSoldierVisual::EClimbPhase::None || Soldiers[B].CurrentElevM > 0.25) continue;
                if (Soldiers[A].IsDown() && Soldiers[B].IsDown()) continue;
                const bool bMedicPair = bRenderingAid
                    && ((A == AidMedicIndex && B == AidPatientIndex) || (B == AidMedicIndex && A == AidPatientIndex));
                const bool bBothSettledCover = !bMoving && bAlert && (Soldiers[A].bSlotSettled || Soldiers[A].CoverBlend > 0.25)
                    && (Soldiers[B].bSlotSettled || Soldiers[B].CoverBlend > 0.25);
                const double MinSep = bMedicPair ? 0.76 : ((Soldiers[A].IsDown() || Soldiers[B].IsDown()) ? 0.95 : (bBothSettledCover ? 0.78 : 0.92));
                const FVector2D PosA = SoldierWorldXY(A);
                const FVector2D PosB = SoldierWorldXY(B);
                FVector2D Delta = PosA - PosB;
                const double Dist = Delta.Size();
                if (Dist >= MinSep) continue;

                FVector2D PushDir = Dist > 0.01 ? (Delta / Dist) : FVector2D(FMath::Cos(A * 1.7 + B), FMath::Sin(A * 1.7 + B));
                const double Overlap = MinSep - Dist;
                const bool bAnchA = IsAnchored(A);
                const bool bAnchB = IsAnchored(B);
                double WeightA = 0.5;
                double WeightB = 0.5;
                if (Soldiers[A].IsDown()) { WeightA = 0.0; WeightB = 1.0; }
                else if (Soldiers[B].IsDown()) { WeightA = 1.0; WeightB = 0.0; }
                else if (bAnchA && !bAnchB) { WeightA = 0.0; WeightB = 1.0; }
                else if (bAnchB && !bAnchA) { WeightA = 1.0; WeightB = 0.0; }

                auto TryPush = [&](int32 Idx, FVector2D Dir, double Mag)
                {
                    if (Mag <= 0.001 || Soldiers[Idx].IsDown() || Soldiers[Idx].bInMelee || Soldiers[Idx].bVaulting || Soldiers[Idx].SeatedBlend > 0.05) return;
                    // Smoothly cap per-frame separation step so shifting around teammates glides naturally instead of snapping!
                    const double SmoothMag = FMath::Min(Mag, 2.2 * static_cast<double>(DeltaSeconds));
                    const FVector2D CurW = LocalToWorldXY(Soldiers[Idx].Placement);
                    FVector2D CandW = CurW + Dir * SmoothMag;
                    if (!Environment->CanMoveTo(CandW, 0.14f) && !WallOutNormal.IsNearlyZero())
                    {
                        // Deflect cleanly outward into open grass away from concrete wall
                        CandW = CurW + (Dir + WallOutNormal * 1.2).GetSafeNormal() * SmoothMag;
                    }
                    if (Environment->CanMoveTo(CandW, 0.14f))
                    {
                        Soldiers[Idx].WorldPos = CandW;
                        Soldiers[Idx].Placement = WorldToLocalXY(CandW);
                        if (!bMoving && bAlert && Soldiers[Idx].bSlotSettled)
                        {
                            Soldiers[Idx].SettledPosRef = CandW;
                        }
                        Dirty[Idx] = true;
                    }
                };
                TryPush(A, PushDir, Overlap * WeightA);
                TryPush(B, -PushDir, Overlap * WeightB);
            }
        }

        // 2. Cross-squad personal-space separation against nearby infantry units within 18 m
        if (Pass == 0 && Environment)
        {
            for (const TWeakObjectPtr<ARiverfrontUnit>& WeakOther : Environment->GetRegisteredUnits())
            {
                ARiverfrontUnit* OtherUnit = WeakOther.Get();
                if (!OtherUnit || OtherUnit == this || !OtherUnit->IsAlive() || !OtherUnit->IsInfantry() || OtherUnit->IsEmbarked())
                {
                    continue;
                }
                if (FVector2D::DistSquared(GroundPosition, OtherUnit->GroundPosition) > FMath::Square(18.0))
                {
                    continue;
                }
                for (int32 A = 0; A < Soldiers.Num(); ++A)
                {
                    if (Soldiers[A].IsDown() || Soldiers[A].bInMelee
                        || Soldiers[A].ClimbPhase != FRiverfrontSoldierVisual::EClimbPhase::None || Soldiers[A].CurrentElevM > 0.25
                        || (Soldiers[A].CoverSlot && IsAnchored(A))) continue;
                    const FVector2D PosA = LocalToWorldXY(Soldiers[A].Placement);
                    for (const FRiverfrontSoldierVisual& OS : OtherUnit->Soldiers)
                    {
                        if (OS.IsDown() || OS.bInMelee || !OS.Root
                            || OS.ClimbPhase != FRiverfrontSoldierVisual::EClimbPhase::None || OS.CurrentElevM > 0.25) continue;
                        const FVector2D PosB = OS.WorldPos;
                        const FVector2D Delta = PosA - PosB;
                        const double Dist = Delta.Size();
                        if (Dist < 0.88 && Dist > 0.01)
                        {
                            const FVector2D CandW = PosA + (Delta / Dist) * ((0.88 - Dist) * 0.55);
                            if (Environment->CanMoveTo(CandW, 0.14f))
                            {
                                Soldiers[A].WorldPos = CandW;
                                Soldiers[A].Placement = WorldToLocalXY(CandW);
                                Dirty[A] = true;
                            }
                        }
                    }
                }
            }
        }
    }

    for (int32 i = 0; i < Soldiers.Num(); ++i)
    {
        if (Dirty[i] && !Soldiers[i].IsDown() && Soldiers[i].Root
            && Soldiers[i].ClimbPhase == FRiverfrontSoldierVisual::EClimbPhase::None && Soldiers[i].CurrentElevM <= 0.25)
        {
            const double WorldZ = Environment->SurfaceZ(Soldiers[i].WorldPos) + Soldiers[i].CurrentElevM;
            Soldiers[i].Root->SetWorldLocation(FVector(Soldiers[i].WorldPos.X, Soldiers[i].WorldPos.Y, WorldZ) * Cm);
        }
    }
}
}

int32 ARiverfrontUnit::SelectBestTargetSoldier(int32 SoldierIndex, const ARiverfrontUnit& Target, bool* OutHasClearShot) const
{
    if (OutHasClearShot) *OutHasClearShot = false;
    if (!IsInfantry() || !Target.IsInfantry() || !Soldiers.IsValidIndex(SoldierIndex)
        || Soldiers[SoldierIndex].IsDown() || Soldiers[SoldierIndex].bInMelee)
    {
        return INDEX_NONE;
    }
    const FVector2D ShooterPos = GetSoldierWorldPos2D(SoldierIndex);
    int32 BestClearIdx = INDEX_NONE;
    double BestClearScore = TNumericLimits<double>::Max();
    int32 BestFallbackIdx = INDEX_NONE;
    double BestFallbackDistSq = TNumericLimits<double>::Max();
    const int32 TargetCount = Target.Soldiers.Num();

    for (int32 e = 0; e < TargetCount; ++e)
    {
        if (!Target.IsEnemySoldierSafeToTarget(e, ShooterPos, *this))
        {
            continue;
        }
        const FVector2D EnemyPos = Target.GetSoldierWorldPos2D(e);
        const double DistSq = FVector2D::DistSquared(ShooterPos, EnemyPos);
        if (DistSq < BestFallbackDistSq)
        {
            BestFallbackDistSq = DistSq;
            BestFallbackIdx = e;
        }
        const double Eye = Target.IsGarrisoned() && Environment
            ? Target.HouseFloorZ - Environment->SurfaceZ(EnemyPos) + (Target.HouseFloor == 2 ? 1.33 : 1.55) : 1.55;
        if (CanSoldierFireAtPoint(SoldierIndex, EnemyPos, false, Eye))
        {
            // Prefer closest clear enemy soldier, with a subtle per-soldier lane bias so squads spread fire naturally across enemy troops
            const double Dist = FMath::Sqrt(DistSq);
            const double LaneSpreadBias = (TargetCount > 1 && e == (SoldierIndex % TargetCount)) ? -2.2 : 0.0;
            const double Score = Dist + LaneSpreadBias;
            if (Score < BestClearScore)
            {
                BestClearScore = Score;
                BestClearIdx = e;
            }
        }
    }
    if (BestClearIdx != INDEX_NONE)
    {
        if (OutHasClearShot) *OutHasClearShot = true;
        return BestClearIdx;
    }
    return BestFallbackIdx;
}

bool ARiverfrontUnit::CanSoldierFireAt(int32 SoldierIndex, const ARiverfrontUnit& Target) const
{
    if (IsInfantry() && Target.IsInfantry())
    {
        bool bHasClear = false;
        SelectBestTargetSoldier(SoldierIndex, Target, &bHasClear);
        return bHasClear;
    }
    return CanSoldierFireAtPoint(SoldierIndex, Target.GetGroundPosition(), Target.IsAircraft());
}

bool ARiverfrontUnit::CanSoldierFireAtPoint(int32 SoldierIndex, FVector2D TargetGround, bool bTargetAircraft, double TargetEye) const
{
    if (!IsInfantry() || !Soldiers.IsValidIndex(SoldierIndex) || Soldiers[SoldierIndex].IsDown() || Soldiers[SoldierIndex].bInMelee || !Environment)
    {
        return false;
    }
    if (bTargetAircraft)
    {
        return true;
    }
    const FRiverfrontSoldierVisual& S = Soldiers[SoldierIndex];
    const FQuat Rot = GetActorQuat();
    const FVector Horiz = Rot.RotateVector(FVector(S.Placement.X, S.Placement.Y, 0.0));
    const FVector2D SoldierPos = S.bWorldLocomotionInit ? S.WorldPos : (GroundPosition + FVector2D(Horiz.X, Horiz.Y));
    const double Eye = HouseFloor == 2 ? 1.33 : 1.55;
    if (!WindowFaces(SoldierIndex, TargetGround) || !Environment->HasClearShot(SoldierPos, TargetGround, Eye + S.CurrentElevM, TargetEye))
    {
        return false;
    }
    FRiverfrontBarrierCrossInfo Barrier;
    if (Environment->FindBarrierBetween(SoldierPos, TargetGround, Barrier))
    {
        const double DistToBarrierCenter = FVector2D::Distance(SoldierPos, Barrier.Center);
        if (S.bOnElevatedWreck && DistToBarrierCenter < 3.6)
        {
            // Ignore the wreck hull/turret the elevated shooter is perched directly on top of!
        }
        else
        {
            const double SignedFromCenter = FVector2D::DotProduct(SoldierPos - Barrier.Center, Barrier.ThroughNormal);
            const double DistToNearFace = (-SignedFromCenter) - Barrier.HalfThick;
            // Check true 3D elevation clearance over mid-field wrecks/boulders/walls so shooters on higher ground aren't blindly blocked in 2D!
            const FVector2D ShotSeg = TargetGround - SoldierPos;
            const double ShotLenSq = ShotSeg.SizeSquared();
            const double BarFrac = ShotLenSq > 0.01
                ? FMath::Clamp(FVector2D::DotProduct(Barrier.Center - SoldierPos, ShotSeg) / ShotLenSq, 0.0, 1.0)
                : 0.0;
            const double ShooterEyeZ = Environment->SurfaceZ(SoldierPos) + S.CurrentElevM + ((S.ProneBlend > 0.45 && !S.bOnElevatedWreck) ? 0.42 : Eye);
            const double TargetEyeZ = Environment->SurfaceZ(TargetGround) + TargetEye;
            const double RayZAtBarrier = FMath::Lerp(ShooterEyeZ, TargetEyeZ, BarFrac);
            const double BarrierTopZ = Environment->SurfaceZ(Barrier.Center) + Barrier.HeightM;
            const bool bRayClearsBarrier3D = (DistToNearFace > 2.8) && (RayZAtBarrier >= BarrierTopZ - 0.15);

            const double MaxShootOverH = S.bOnElevatedWreck ? 1.55 : 1.35;
            if (!bRayClearsBarrier3D
                && (Barrier.HeightM > (S.bOnElevatedWreck ? 1.75 : 1.55) || (Barrier.HeightM > MaxShootOverH && DistToNearFace > 1.35)))
            {
                return false;
            }
            // A low cover wall only blocks a prone shooter if it sits directly in front of the shooter (<= 2.8 m),
            // NEVER when it is the distant target's own sandbag/cover wall across the valley!
            if (S.ProneBlend > 0.45 && !S.bOnElevatedWreck && DistToNearFace <= 2.8 && Barrier.HeightM > 0.55f)
            {
                return false;
            }
            const double NowTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
            if (IsPinned(NowTime) && S.CoverBlend > 0.35 && S.CoverPeekBlend < 0.25 && S.CombatFireStance != ERiverfrontFireStance::OverheadBlindFire)
            {
                return false;
            }
        }
    }

    // Physical 3D muzzle-to-target ray check: prevent a soldier (e.g. prone behind cover) from shooting into friendly-side cover
    // right in front of them, without blocking fire aimed at an enemy who is behind distant low cover.
    const double SoldierGroundZ = (Environment->SurfaceZ(SoldierPos) + S.CurrentElevM) * 100.0;
    const double MuzzleHeightCm = (S.ProneBlend > 0.45 && !S.bOnElevatedWreck) ? 40.0 : 136.0;
    const FVector ApproxMuzzleCm(SoldierPos.X * 100.0, SoldierPos.Y * 100.0, SoldierGroundZ + MuzzleHeightCm);
    const FVector ApproxTargetCm(TargetGround.X * 100.0, TargetGround.Y * 100.0, (Environment->SurfaceZ(TargetGround) + TargetEye - .20) * 100.0);
    const FRiverfrontBulletHit RayCheck = Environment->TraceBulletImpact(ApproxMuzzleCm, ApproxTargetCm);
    if (RayCheck.bHitVerticalCover)
    {
        const double HitDistSq = FVector::DistSquaredXY(ApproxMuzzleCm, RayCheck.WorldPos);
        const double TargetDistSq = FVector::DistSquaredXY(ApproxMuzzleCm, ApproxTargetCm);
        if (HitDistSq < FMath::Square(350.0) && HitDistSq < TargetDistSq * 0.65)
        {
            return false;
        }
    }
    return true;
}

bool ARiverfrontUnit::IsSoldierExposedToSmallArmsFrom(int32 SoldierIndex, const ARiverfrontUnit& Shooter) const
{
    if (!IsInfantry() || !Soldiers.IsValidIndex(SoldierIndex))
    {
        return false;
    }
    const FRiverfrontSoldierVisual& S = Soldiers[SoldierIndex];
    if (S.IsDown() || S.bEvacuated || S.bCapturedByEnemy || S.bInMelee)
    {
        return false;
    }
    if (!Environment || Shooter.IsAircraft())
    {
        return true;
    }

    const FVector2D SoldierPos = GetSoldierWorldPos2D(SoldierIndex);
    const double TargetBaseZCm = (Environment->SurfaceZ(SoldierPos) + S.CurrentElevM) * 100.0;
    double TargetHeightCm = HouseFloor == 2 ? 133.0 : 162.0;
    if (S.bOnElevatedWreck)
    {
        TargetHeightCm = 135.0;
    }
    else if (S.ProneBlend > 0.45)
    {
        TargetHeightCm = 42.0;
    }
    else if (S.CoverBlend > 0.35 && S.CoverPeekBlend < 0.25 && !S.bHasAngleSlot && !CanSoldierFireAt(SoldierIndex, Shooter))
    {
        TargetHeightCm = 88.0;
    }
    const FVector SoldierTargetCm(SoldierPos.X * 100.0, SoldierPos.Y * 100.0, TargetBaseZCm + TargetHeightCm);

    TArray<FVector, TInlineAllocator<4>> ShooterEyesCm;
    if (Shooter.IsInfantry() && !Shooter.Soldiers.IsEmpty())
    {
        const FVector2D ToTarget = (SoldierPos - Shooter.GetGroundPosition()).GetSafeNormal();
        const FVector2D Perp = ToTarget.IsNearlyZero() ? FVector2D(0.0, 1.0) : FVector2D(-ToTarget.Y, ToTarget.X);
        int32 HighestIdx = INDEX_NONE;
        double BestZ = -1e12;
        int32 LeftIdx = INDEX_NONE;
        double BestLeft = 1e12;
        int32 RightIdx = INDEX_NONE;
        double BestRight = -1e12;
        int32 ClosestIdx = INDEX_NONE;
        double BestDistSq = 1e18;

        for (int32 i = 0; i < Shooter.Soldiers.Num(); ++i)
        {
            const FRiverfrontSoldierVisual& RS = Shooter.Soldiers[i];
            if (RS.IsDown() || RS.bEvacuated || RS.bCapturedByEnemy || RS.bInMelee)
            {
                continue;
            }
            const FVector2D RPos = Shooter.GetSoldierWorldPos2D(i);
            const double RZ = Environment->SurfaceZ(RPos) + RS.CurrentElevM;
            if (RZ > BestZ)
            {
                BestZ = RZ;
                HighestIdx = i;
            }
            const double Lat = FVector2D::DotProduct(RPos - Shooter.GetGroundPosition(), Perp);
            if (Lat < BestLeft)
            {
                BestLeft = Lat;
                LeftIdx = i;
            }
            if (Lat > BestRight)
            {
                BestRight = Lat;
                RightIdx = i;
            }
            const double D2 = FVector2D::DistSquared(RPos, SoldierPos);
            if (D2 < BestDistSq)
            {
                BestDistSq = D2;
                ClosestIdx = i;
            }
        }

        TArray<int32, TInlineAllocator<4>> Chosen;
        auto AddUnique = [&](int32 Idx)
        {
            if (Idx != INDEX_NONE && !Chosen.Contains(Idx))
            {
                Chosen.Add(Idx);
            }
        };
        AddUnique(HighestIdx);
        AddUnique(LeftIdx);
        AddUnique(RightIdx);
        AddUnique(ClosestIdx);
        for (int32 Idx : Chosen)
        {
            const FRiverfrontSoldierVisual& RS = Shooter.Soldiers[Idx];
            const FVector2D RPos = Shooter.GetSoldierWorldPos2D(Idx);
            const double EyeH = (RS.ProneBlend > 0.45 && !RS.bOnElevatedWreck) ? 42.0 : 138.0;
            const double EyeZCm = (Environment->SurfaceZ(RPos) + RS.CurrentElevM) * 100.0 + EyeH;
            ShooterEyesCm.Add(FVector(RPos.X * 100.0, RPos.Y * 100.0, EyeZCm));
        }
    }

    if (ShooterEyesCm.IsEmpty())
    {
        const FVector2D SrcPos = Shooter.GetGroundPosition();
        const double SrcH = Shooter.IsVehicle() ? 200.0 : 138.0;
        ShooterEyesCm.Add(FVector(SrcPos.X * 100.0, SrcPos.Y * 100.0, Environment->SurfaceZ(SrcPos) * 100.0 + SrcH));
    }

    for (const FVector& EyeCm : ShooterEyesCm)
    {
        const FVector2D From = FVector2D(EyeCm) / 100.;
        if (!Environment->HasClearShot(From, SoldierPos, EyeCm.Z/100. - Environment->SurfaceZ(From),
            S.CurrentElevM + TargetHeightCm/100.))
        {
            continue;
        }
        const FRiverfrontBulletHit Ray = Environment->TraceBulletImpact(EyeCm, SoldierTargetCm);
        const double TargetDistXY = FVector::Dist2D(EyeCm, SoldierTargetCm);
        const double HitDistXY = FVector::Dist2D(EyeCm, Ray.WorldPos);
        bool bBlockedByCover = Ray.bHitVerticalCover && (HitDistXY + 20.0 < TargetDistXY);
        if (bBlockedByCover && S.bOnElevatedWreck && FVector::Dist2D(Ray.WorldPos, SoldierTargetCm) < 420.0)
        {
            bBlockedByCover = false; // Perched wreck shooter is exposed above their own wreck hull
        }
        if (!bBlockedByCover)
        {
            return true;
        }
    }
    return false;
}

void ARiverfrontUnit::GetSoldiersExposedToSmallArmsFrom(const ARiverfrontUnit& Shooter, TArray<int32>& OutIndices) const
{
    OutIndices.Reset();
    for (int32 i = 0; i < Soldiers.Num(); ++i)
    {
        if (IsSoldierExposedToSmallArmsFrom(i, Shooter))
        {
            OutIndices.Add(i);
        }
    }
}

void ARiverfrontUnit::DebugInflictProofKIA(int32 SoldierIndex)
{
    if (!Soldiers.IsValidIndex(SoldierIndex))
    {
        return;
    }
    FRiverfrontSoldierVisual& Victim = Soldiers[SoldierIndex];
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
    Victim.Health = ERiverfrontSoldierHealth::Killed;
    Victim.bDown = true;
    Victim.bStabilizedAwaitingEvac = false;
    Victim.DownAt = Now - 2.0;
    Victim.WoundedAt = Now - 2.0;
    const FVector WorldLoc = Victim.Root ? Victim.Root->GetComponentLocation() : GetActorLocation();
    Victim.DownWorldPos = FVector2D(WorldLoc.X / Cm, WorldLoc.Y / Cm);
    Victim.DownYaw = Victim.Root ? Victim.Root->GetComponentRotation().Yaw : GetActorRotation().Yaw;
    Victim.DownStartHipZ = 22.0;
    Victim.DownStartProne = 0.0;
    Victim.DeathStyle = 0;
    Victim.bKilledByBlast = false;
    if (Side == ERiverfrontSide::Allied && IsInfantry())
    {
        TriggerAutonomousCasualtyDrill(Victim.DownWorldPos, Now);
    }
}

void ARiverfrontUnit::DebugSnapSoldierWorldPosForProof(int32 SoldierIndex, FVector2D WorldPos, float ProneBlend)
{
    if (!Soldiers.IsValidIndex(SoldierIndex))
    {
        return;
    }
    FRiverfrontSoldierVisual& S = Soldiers[SoldierIndex];
    S.bWorldLocomotionInit = true;
    S.WorldPos = WorldPos;
    S.PrevNetAnchorPos = WorldPos;
    S.NetSpeedMps = 0.0;
    S.ProneBlend = ProneBlend;
    const FQuat Rot = GetActorQuat();
    const FVector Local3 = Rot.UnrotateVector(FVector(WorldPos.X - GroundPosition.X, WorldPos.Y - GroundPosition.Y, 0.0));
    S.Placement = FVector2D(Local3.X, Local3.Y);
    if (S.Root && Environment)
    {
        const double Z = Environment->SurfaceZ(WorldPos) + S.CurrentElevM;
        S.Root->SetWorldLocation(FVector(WorldPos.X, WorldPos.Y, Z) * Cm);
    }
}
