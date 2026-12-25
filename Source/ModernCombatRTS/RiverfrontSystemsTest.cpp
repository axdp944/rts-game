#include "RiverfrontCombat.h"
#include "RiverfrontGame.h"
#include "RiverfrontGameInternal.h"
#include "RiverfrontUnitSpec.h"
#include <limits>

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRiverfrontTerrainLOS3DTest, "ModernCombatRTS.Riverfront.TerrainLOS3D",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRiverfrontTerrainLOS3DTest::RunTest(const FString& Parameters)
{
    const double FlatSamples[] = { 0.0, 0.0, 0.0, 0.0 };
    TestTrue(TEXT("Flat ground sightline stays clear"), RiverfrontIsTerrainLineClear(1.65, 1.65, FlatSamples));

    const double HillSamples[] = { 1.0, 6.0, 8.0, 2.0 };
    TestFalse(TEXT("Intervening ridge blocks ground-to-ground LOS"), RiverfrontIsTerrainLineClear(1.65, 1.65, HillSamples));
    TestTrue(TEXT("High-flying aircraft clears the same ridge"), RiverfrontIsTerrainLineClear(18.0, 1.65, HillSamples));

    const TArray<double> EmptySamples;
    TestTrue(TEXT("Zero interior samples always stay clear"), RiverfrontIsTerrainLineClear(1.65, 1.65, EmptySamples));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRiverfrontDirectionalVehicleArmorTest, "ModernCombatRTS.Riverfront.DirectionalVehicleArmor",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRiverfrontDirectionalVehicleArmorTest::RunTest(const FString& Parameters)
{
    // Target at origin facing +X (yaw = 0 deg)
    TestEqual(TEXT("Threat ahead hits front arc"), RiverfrontComputeArmorArc(0.0, {0.0, 0.0}, {20.0, 0.0}), ERiverfrontArmorArc::Front);
    TestEqual(TEXT("Threat perpendicular hits flank arc"), RiverfrontComputeArmorArc(0.0, {0.0, 0.0}, {0.0, 20.0}), ERiverfrontArmorArc::Flank);
    TestEqual(TEXT("Threat behind hits rear arc"), RiverfrontComputeArmorArc(0.0, {0.0, 0.0}, {-20.0, 0.0}), ERiverfrontArmorArc::Rear);
    // Wrap-around check: target facing -175 deg, threat at -X (yaw ~ +180 deg) -> Front
    TestEqual(TEXT("Angle wrap-around across +/-180 hits front arc"), RiverfrontComputeArmorArc(-175.0, {0.0, 0.0}, {-20.0, 0.0}), ERiverfrontArmorArc::Front);

    // Heavy armor multipliers
    TestEqual(TEXT("Heavy front small-arms deflects to 0.15x"), RiverfrontArmorDamageMultiplier(true, false, ERiverfrontDamageClass::SmallArms, ERiverfrontArmorArc::Front), 0.15f);
    TestEqual(TEXT("Heavy flank AT deals 1.5x"), RiverfrontArmorDamageMultiplier(true, false, ERiverfrontDamageClass::HeavyAntiArmor, ERiverfrontArmorArc::Flank), 1.50f);
    TestEqual(TEXT("Heavy rear AT deals 2.0x"), RiverfrontArmorDamageMultiplier(true, false, ERiverfrontDamageClass::HeavyAntiArmor, ERiverfrontArmorArc::Rear), 2.00f);

    // Light armor & unarmored
    TestTrue(TEXT("Light armor rear AT exceeds front AT"),
        RiverfrontArmorDamageMultiplier(false, true, ERiverfrontDamageClass::HeavyAntiArmor, ERiverfrontArmorArc::Rear) >
        RiverfrontArmorDamageMultiplier(false, true, ERiverfrontDamageClass::HeavyAntiArmor, ERiverfrontArmorArc::Front));
    TestEqual(TEXT("Unarmored target takes 1.0x across all arcs"), RiverfrontArmorDamageMultiplier(false, false, ERiverfrontDamageClass::SmallArms, ERiverfrontArmorArc::Rear), 1.0f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRiverfrontControlAndWaypointLogicTest, "ModernCombatRTS.Riverfront.ControlAndWaypointLogic",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRiverfrontControlAndWaypointLogicTest::RunTest(const FString& Parameters)
{
    const ERiverfrontArmorArc LeftFlank = RiverfrontComputeArmorArc(90.0, {10.0, 10.0}, {30.0, 10.0});
    const ERiverfrontArmorArc RightFlank = RiverfrontComputeArmorArc(90.0, {10.0, 10.0}, {-10.0, 10.0});
    TestEqual(TEXT("Left perpendicular hit is flank"), LeftFlank, ERiverfrontArmorArc::Flank);
    TestEqual(TEXT("Right perpendicular hit is flank"), RightFlank, ERiverfrontArmorArc::Flank);
    const double MarginalCrest[] = { 1.8 };
    TestTrue(TEXT("Small undulation within clearance margin stays clear"), RiverfrontIsTerrainLineClear(1.65, 1.65, MarginalCrest, 0.25));
    TestFalse(TEXT("Crest exceeding clearance margin blocks sight"), RiverfrontIsTerrainLineClear(1.65, 1.65, MarginalCrest, 0.10));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRiverfrontHudScaleAndLayoutTest, "ModernCombatRTS.Riverfront.HudScaleAndLayout",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRiverfrontHudScaleAndLayoutTest::RunTest(const FString& Parameters)
{
    TestEqual(TEXT("Clamp low viewport to 0.75"), RiverfrontUI::ComputeHudScale(640.0, 360.0), 0.75);
    TestEqual(TEXT("1600x900 baseline is 1.0"), RiverfrontUI::ComputeHudScale(1600.0, 900.0), 1.0);
    TestEqual(TEXT("Clamp ultra-high viewport to 2.0"), RiverfrontUI::ComputeHudScale(7680.0, 4320.0), 2.0);

    const FBox2D WorldBounds(FVector2D(-100.0, -80.0), FVector2D(100.0, 80.0));
    const FVector2D ResList[] = {
        {1280.0, 720.0},
        {1600.0, 900.0},
        {1920.0, 1080.0},
        {2560.0, 1440.0},
        {3840.0, 2160.0},
    };
    for (const FVector2D Res : ResList)
    {
        const FBox2D ExitB = RiverfrontUI::ExitButtonBounds(Res.X, Res.Y);
        const FBox2D MapB = RiverfrontUI::MapSwitchButtonBounds(Res.X, Res.Y);
        const FBox2D HudB = RiverfrontUI::HudToggleButtonBounds(Res.X, Res.Y, false);
        const FBox2D Cmd3 = RiverfrontUI::CommanderSupportButtonBounds(Res.X, Res.Y, 3, 36.0);
        const FBox2D Mini = RiverfrontUI::MinimapBounds(Res.X, Res.Y);

        TestFalse(TEXT("Exit and Boards buttons do not overlap"), ExitB.Intersect(MapB));
        TestFalse(TEXT("Boards and Hide HUD buttons do not overlap"), MapB.Intersect(HudB));
        TestTrue(TEXT("Commander strip stays left of Hide HUD button"), Cmd3.Max.X < HudB.Min.X);
        TestTrue(TEXT("Minimap stays inside viewport bounds"), Mini.Min.X > 0.0 && Mini.Max.X < Res.X && Mini.Min.Y > 0.0 && Mini.Max.Y < Res.Y);
        TestFalse(TEXT("Minimap does not overlap Exit button"), Mini.Intersect(ExitB));

        const FVector2D TestWorld(25.0, -30.0);
        const FVector2D ScreenPt = RiverfrontUI::WorldToMinimapScreen(TestWorld, WorldBounds, Mini);
        const FVector2D RoundTrip = RiverfrontUI::MinimapScreenToWorld(ScreenPt, WorldBounds, Mini);
        TestTrue(TEXT("Minimap round-trip preserves world X"), FMath::IsNearlyEqual(RoundTrip.X, TestWorld.X, 1e-4));
        TestTrue(TEXT("Minimap round-trip preserves world Y"), FMath::IsNearlyEqual(RoundTrip.Y, TestWorld.Y, 1e-4));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRiverfrontFrameTimeStatsTest, "ModernCombatRTS.Riverfront.FrameTimeStats",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRiverfrontFrameTimeStatsTest::RunTest(const FString& Parameters)
{
    const TArray<double> Empty;
    const FRiverfrontFrameTimeStats EmptyStats = RiverfrontComputeFrameTimeStats(Empty);
    TestEqual(TEXT("Empty input yields zero samples"), EmptyStats.SampleCount, 0);

    const TArray<double> Dirty = { -5.0, 0.0, std::numeric_limits<double>::quiet_NaN(), 10.0, 20.0, 30.0, 40.0, 100.0 };
    const FRiverfrontFrameTimeStats Stats = RiverfrontComputeFrameTimeStats(Dirty);
    TestEqual(TEXT("Filters invalid/non-positive samples"), Stats.SampleCount, 5);
    TestEqual(TEXT("Median of 10..100 is 30"), Stats.MedianMs, 30.0);
    TestEqual(TEXT("P95 nearest rank picks max for 5 samples"), Stats.P95Ms, 100.0);
    TestEqual(TEXT("Max is 100"), Stats.MaxMs, 100.0);
    TestEqual(TEXT("Mean is 40"), Stats.MeanMs, 40.0);

    const TArray<double> Even = { 12.0, 16.0, 20.0, 24.0 };
    const FRiverfrontFrameTimeStats EvenStats = RiverfrontComputeFrameTimeStats(Even);
    TestEqual(TEXT("Even-count median averages middle pair"), EvenStats.MedianMs, 18.0);
    return true;
}
#endif
