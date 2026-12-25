#include "RiverfrontCombat.h"
#include "RiverfrontGame.h"
#include "RiverfrontUnitSpec.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRiverfrontUnitSpecTableTest, "ModernCombatRTS.Riverfront.UnitSpecTable",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRiverfrontUnitSpecTableTest::RunTest(const FString& Parameters)
{
    const FRiverfrontUnitSpec& USInf = GetRiverfrontUnitSpec(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied);
    const FRiverfrontUnitSpec& OpInf = GetRiverfrontUnitSpec(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor);
    TestTrue(TEXT("Allied infantry has higher health than OPFOR cell"), USInf.MaxHealth > OpInf.MaxHealth);
    TestTrue(TEXT("Allied infantry has higher volley damage than OPFOR cell"), USInf.Damage > OpInf.Damage);
    TestEqual(TEXT("US frag supply matches combat constant"), USInf.FragSupply, RiverfrontUSFragSupply);
    TestEqual(TEXT("US smoke supply matches combat constant"), USInf.SmokeSupply, RiverfrontUSSmokeSupply);
    TestEqual(TEXT("US AT4 supply matches combat constant"), USInf.AT4Supply, RiverfrontUSAT4Supply);
    TestEqual(TEXT("OPFOR frag supply matches combat constant"), OpInf.FragSupply, RiverfrontOpforFragSupply);
    TestEqual(TEXT("OPFOR AT4 supply is zero"), OpInf.AT4Supply, 0);

    const FRiverfrontUnitSpec& Humvee = GetRiverfrontUnitSpec(ERiverfrontUnitType::Humvee, ERiverfrontSide::Allied);
    TestEqual(TEXT("Humvee Mk 19 max range is 1000 units"), Humvee.Range, 1000.0f);
    TestTrue(TEXT("Humvee is marked vehicle and not air"), Humvee.bIsVehicle && !Humvee.bIsAir);

    const FRiverfrontUnitSpec& Mortar = GetRiverfrontUnitSpec(ERiverfrontUnitType::Mortar, ERiverfrontSide::Allied);
    TestEqual(TEXT("Mortar direct combat damage is zero"), Mortar.Damage, 0);

    const FRiverfrontUnitSpec& Apache = GetRiverfrontUnitSpec(ERiverfrontUnitType::Apache, ERiverfrontSide::Allied);
    const FRiverfrontUnitSpec& BlackHawk = GetRiverfrontUnitSpec(ERiverfrontUnitType::BlackHawk, ERiverfrontSide::Allied);
    TestTrue(TEXT("Aircraft are marked both vehicle and air"), Apache.bIsVehicle && Apache.bIsAir && BlackHawk.bIsVehicle && BlackHawk.bIsAir);

    const FRiverfrontUnitSpec& TechAllied = GetRiverfrontUnitSpec(ERiverfrontUnitType::Technical, ERiverfrontSide::Allied);
    const FRiverfrontUnitSpec& TechOpfor = GetRiverfrontUnitSpec(ERiverfrontUnitType::Technical, ERiverfrontSide::Opfor);
    TestEqual(TEXT("Technical HP matches constant"), TechOpfor.MaxHealth, RiverfrontTechnicalMaxHealth);
    TestEqual(TEXT("Technical damage matches constant"), TechOpfor.Damage, RiverfrontTechnicalDamage);
    TestEqual(TEXT("Allied technical faces 0 deg"), TechAllied.InitialYawDeg, 0.0);
    TestEqual(TEXT("OPFOR technical faces 180 deg"), TechOpfor.InitialYawDeg, 180.0);

    const FRiverfrontUnitSpec& DShK = GetRiverfrontUnitSpec(ERiverfrontUnitType::DShK, ERiverfrontSide::Opfor);
    TestEqual(TEXT("DShK faces 180 deg"), DShK.InitialYawDeg, 180.0);

    for (const FRiverfrontUnitSpec& Spec : RiverfrontUnitSpecs)
    {
        TestTrue(TEXT("Every unit spec has positive health"), Spec.MaxHealth > 0);
        TestTrue(TEXT("Every unit spec has positive range"), Spec.Range > 0.0f);
        TestTrue(TEXT("Every unit spec has positive interval"), Spec.Interval > 0.0);
        TestNotNull(TEXT("Every unit spec has a role label"), Spec.RoleLabel);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRiverfrontCombatGeometryEdgeCasesTest, "ModernCombatRTS.Riverfront.CombatGeometryEdgeCases",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRiverfrontCombatGeometryEdgeCasesTest::RunTest(const FString& Parameters)
{
    const FBox2D Box(FVector2D(10.0, 10.0), FVector2D(20.0, 20.0));
    TestTrue(TEXT("Reversed segment crossing box still hits"), RiverfrontSegmentHitsBox({25.0, 15.0}, {5.0, 15.0}, Box));
    TestTrue(TEXT("Segment starting inside box hits"), RiverfrontSegmentHitsBox({15.0, 15.0}, {30.0, 15.0}, Box));
    TestTrue(TEXT("Segment ending inside box hits"), RiverfrontSegmentHitsBox({0.0, 15.0}, {12.0, 15.0}, Box));
    TestFalse(TEXT("Diagonal miss outside corner stays clear"), RiverfrontSegmentHitsBox({0.0, 21.0}, {21.0, 0.0}, FBox2D({15.0, 15.0}, {25.0, 25.0})));
    TestFalse(TEXT("Short segment stopping before box misses"), RiverfrontSegmentHitsBox({0.0, 15.0}, {9.5, 15.0}, Box));

    FRiverfrontCombatState State;
    State.Interval = 2.0;
    State.NextVolley = 5.0;
    TestFalse(TEXT("Volley before exact cooldown fails"), State.TryVolley(4.999));
    TestTrue(TEXT("Volley at exact cooldown succeeds"), State.TryVolley(5.0));
    TestTrue(TEXT("Negative overkill clamps health cleanly to zero"), State.ApplyDamage(State.MaxHealth + 999));
    TestEqual(TEXT("Clamped health is exactly zero"), State.Health, 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRiverfrontTacticalBalanceInvariantsTest, "ModernCombatRTS.Riverfront.TacticalBalanceInvariants",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRiverfrontTacticalBalanceInvariantsTest::RunTest(const FString& Parameters)
{
    TestTrue(TEXT("Frag min range < max range"), RiverfrontHandGrenadeMinRange < RiverfrontHandGrenadeMaxRange);
    TestTrue(TEXT("Smoke min range < max range"), RiverfrontSmokeGrenadeMinRange < RiverfrontSmokeGrenadeMaxRange);
    TestTrue(TEXT("AT4 min range < max range"), RiverfrontAT4MinRange < RiverfrontAT4MaxRange);
    TestTrue(TEXT("Smoke active window fits inside cloud duration"),
        0.0 < RiverfrontSmokeActiveStart && RiverfrontSmokeActiveStart < RiverfrontSmokeActiveEnd && RiverfrontSmokeActiveEnd < RiverfrontSmokeCloudDuration);
    TestTrue(TEXT("Pinned fire rate multiplier is in (0, 1)"),
        RiverfrontPinnedFireRateMult > 0.0f && RiverfrontPinnedFireRateMult < 1.0f);
    TestTrue(TEXT("Pinned move speed multiplier is in (0, 1)"),
        RiverfrontPinnedMoveSpeedMult > 0.0f && RiverfrontPinnedMoveSpeedMult < 1.0f);
    TestTrue(TEXT("AT4 guarantees kill on unarmored technical"),
        RiverfrontAT4TechnicalDamage >= RiverfrontTechnicalMaxHealth);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRiverfrontShipmentEdgeCasesTest, "ModernCombatRTS.Riverfront.ShipmentEdgeCases",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRiverfrontShipmentEdgeCasesTest::RunTest(const FString& Parameters)
{
    FRiverfrontShipment Shipment;
    const int32 StartAmmo = Shipment.AvailableAmmo;
    TestFalse(TEXT("Zero-second advance keeps shipment in transit"), Shipment.Advance(0.0));
    TestEqual(TEXT("Zero-second advance leaves ammo unchanged"), Shipment.AvailableAmmo, StartAmmo);
    TestFalse(TEXT("First partial step stays in transit"), Shipment.Advance(10.0));
    TestFalse(TEXT("Second partial step stays in transit"), Shipment.Advance(Shipment.TotalTravelTime - 10.5));
    TestTrue(TEXT("Final boundary step delivers cargo"), Shipment.Advance(0.5));
    TestEqual(TEXT("Delivered ammo equals start + cargo"), Shipment.AvailableAmmo, StartAmmo + Shipment.CargoAmmo);
    TestFalse(TEXT("Zero-second advance after delivery is idempotent"), Shipment.Advance(0.0));
    TestEqual(TEXT("Ammo remains unchanged after repeated advance"), Shipment.AvailableAmmo, StartAmmo + Shipment.CargoAmmo);
    return true;
}
#endif
