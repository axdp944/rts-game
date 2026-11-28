#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RiverfrontCombat.h"
#include "RiverfrontSquad.h"
#include "RiverfrontUnit.generated.h"

class ARiverfrontEnvironment;
class UMaterialInterface;
class UStaticMesh;
class USkeletalMesh;
enum class ERiverShape : uint8;

enum class ERiverfrontUnitType : uint8 { Infantry, Armor, Humvee, Mortar };

UCLASS()
class ARiverfrontUnit : public AActor
{
    GENERATED_BODY()

public:
    ARiverfrontUnit();
    void Initialize(ARiverfrontEnvironment* InEnvironment, FString Name, FVector2D Position, ERiverfrontUnitType InType, ERiverfrontSide InSide);
    bool OrderMove(FVector2D Destination);
    bool OrderAttack(ARiverfrontUnit& Target);
    void StopOrders();
    void AdvanceAttack(double Now);
    bool IsOpponent(const ARiverfrontUnit& Other) const;
    bool CanDirectFire(const ARiverfrontUnit& Target) const;
    int32 FireAt(const ARiverfrontUnit& Target, double Now);
    int32 TakeReadyGrenadier(double Now);
    void AdvanceAutomaticBurst(double NextAt);
    bool TakeVolleyDamage(int32 Amount, const ARiverfrontUnit* Source);
    FVector FireVisual(int32 SoldierIndex, const ARiverfrontUnit& Target, double Now, bool bGrenade = false);
    FVector SpeakerPosition(int32 SoldierIndex) const;
    FVector SoldierDisplayPosition(int32 SoldierIndex) const;
    const TCHAR* SoldierWeaponName(int32 SoldierIndex) const;
    FIntVector CountCombatPoses() const;
    virtual void Tick(float DeltaSeconds) override;
    FVector MarkerPosition() const;
    const FString& GetCallsign() const { return Callsign; }
    bool IsAlive() const { return Combat.IsAlive(); }
    ERiverfrontSide GetSide() const { return Side; }
    FVector2D GetGroundPosition() const { return GroundPosition; }
    const FRiverfrontCombatState& GetCombat() const { return Combat; }
    ARiverfrontUnit* GetAttackTarget() const { return AttackTarget; }
    bool IsAttackRouteBlocked() const { return bAttackRouteBlocked; }
    bool IsVehicle() const { return Type == ERiverfrontUnitType::Armor || IsHumvee(); }
    bool IsInfantry() const { return Type == ERiverfrontUnitType::Infantry; }
    bool IsOpforInfantry() const { return IsInfantry() && Side == ERiverfrontSide::Opfor; }
    bool IsMortar() const { return Type == ERiverfrontUnitType::Mortar; }
    bool IsHumvee() const { return Type == ERiverfrontUnitType::Humvee; }
    void SetMortarAttached(bool bAttached);
    bool IsMortarSplit() const { return bMortarAttached; }
    FVector2D GetMortarRallyPoint() const { return MortarRallyPoint; }
    FVector MortarReserveMarker() const { return MortarReserveTransforms[0].GetLocation() + FVector(0, 0, 190); }
    bool IsMortarReady(double Now) const { return !IsMoving() && Now >= MortarReadyAt; }
    FVector MortarLaunchPoint(int32 TeamIndex) const;
    bool IsMoving() const { return NextPoint < Path.Num(); }
    int32 GetSoldierCount() const { return Soldiers.Num(); }
    const FRiverfrontSoldierSpec& GetSoldierSpec(int32 Index) const;
    int32 GetTeamLeader(ERiverfrontTeam Team) const;
    ERiverfrontTeam GetNextAutomaticTeam() const { return NextAutomaticTeam; }
    double GetNextAutomaticBurstAt() const { return NextAutomaticBurstAt; }
    uint32 GetOrderRevision() const { return OrderRevision; }
    FVector2D GetDestination() const { return Path.IsEmpty() ? GroundPosition : Path.Last(); }

private:
    bool PlanMove(FVector2D Destination);
    void StopMoving();
    bool CanFireFrom(FVector2D From, const ARiverfrontUnit& Target) const;

    USceneComponent* Pivot(USceneComponent* Parent, FVector Location);
    void MeshPart(UStaticMesh* Geometry, UMaterialInterface* Material, const FTransform& Transform, USceneComponent* Parent);
    void Part(ERiverShape Shape, FName Material, FVector Location, FVector Size,
        FRotator Rotation = FRotator::ZeroRotator, USceneComponent* Parent = nullptr);
    void BuildSoldier(const FRiverfrontSoldierSpec& Spec, int32 Index);
    void BuildUSInfantryVisual(FRiverfrontSoldierVisual& Soldier, int32 Index);
    UPoseableMeshComponent* BuildSkinnedInfantryVisual(FRiverfrontSoldierVisual& Soldier, USkeletalMesh* Mesh, bool bOpfor);
    TConstArrayView<FRiverfrontSoldierSpec> GetSoldierRoster() const;
    void AnimateSquad(double Now, float DeltaSeconds, bool bMoving);
    void PoseSoldierArm(FRiverfrontSoldierVisual& Soldier, int32 Limb, const FRotator& RestPose, double GripBlend, double Prone);
    void BuildArmoredVehicle();
    void BuildHumvee();
    void BuildMortar();
    void UpdateMortarVisual(double Now);
    void AnimateVehicle(double Now, float DeltaSeconds);

    UPROPERTY()
    TObjectPtr<ARiverfrontEnvironment> Environment;

    UPROPERTY()
    TObjectPtr<ARiverfrontUnit> AttackTarget;

    UPROPERTY()
    TObjectPtr<USceneComponent> Turret;

    UPROPERTY()
    TObjectPtr<USceneComponent> BarrelSlide;

    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> HumveeWheels;

    UPROPERTY()
    TArray<TObjectPtr<USceneComponent>> MortarStations;

    FRiverfrontCombatState Combat;
    TArray<FRiverfrontSoldierVisual> Soldiers;
    ERiverfrontSide Side = ERiverfrontSide::Allied;
    ERiverfrontTeam NextAutomaticTeam = ERiverfrontTeam::Alpha;
    double NextAutomaticBurstAt = 0.0;
    double LastFiredAt = -10.0;
    double AlertUntil = 0.0;
    double AimYaw = 0.0;
    double IdleSince = -3.0;
    double TurretAimYaw = 0.0;
    double NextAttackPlanAt = 0.0;
    bool bAttackRouteBlocked = false;
    FString Callsign;
    FVector2D GroundPosition = FVector2D::ZeroVector;
    TArray<FVector2D> Path;
    int32 NextPoint = 0;
    uint32 OrderRevision = 0;
    ERiverfrontUnitType Type = ERiverfrontUnitType::Infantry;
    double HumveeWheelPitch = 0.0;
    double MortarReadyAt = 0.0;
    bool bMortarAttached = false;
    FVector2D MortarRallyPoint = FVector2D::ZeroVector;
    TArray<FTransform, TInlineAllocator<4>> MortarReserveTransforms;
};
