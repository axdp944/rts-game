#include "RiverfrontCombat.h"
#include "RiverfrontGame.h"
#include "RiverfrontGameInternal.h"
#include "RiverfrontSquad.h"
#include "RiverfrontUnitSpec.h"
#include <limits>

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRiverfrontObservationTest, "ModernCombatRTS.Riverfront.Observation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRiverfrontObservationTest::RunTest(const FString& Parameters)
{
    FRiverfrontObservation Sight;
    TestFalse(TEXT("A wall beats nearby gunfire"), Sight.Observe(1, 5, 350, false, false, true));
    TestTrue(TEXT("Automatic at 30 m"), Sight.Observe(0, 30, 0, true, false, false));
    TestFalse(TEXT("Smoke breaks contact at 9 m"), Sight.Observe(1, 9, 350, true, true, true));
    TestTrue(TEXT("Smoke proximity at 8 m"), Sight.Observe(0, 8, 350, true, true, false));
    TestFalse(TEXT("Beyond threshold indefinitely"), Sight.Observe(600, 201, 200, true, false, false));
    TestFalse(TEXT("Partial detection"), Sight.Observe(1, 200, 200, true, false, false));
    TestTrue(TEXT("Sustained detection"), Sight.Observe(3, 200, 200, true, false, false));
    FRiverfrontIntelContact Intel{{10, 20}, 100, ERiverfrontContact::Located};
    TestTrue(TEXT("Area fire at nine seconds"), Intel.CanSuppress(109));
    TestFalse(TEXT("Stop after ten seconds"), Intel.CanSuppress(110));
    TestTrue(TEXT("Uncertainty grows"), Intel.Uncertainty(130) > Intel.Uncertainty(110));
    TestFalse(TEXT("Report expires from original sighting"), Intel.IsFresh(160));
    Intel.bThermal = true;
    TestFalse(TEXT("Firing estimates do not inherit thermal memory"), Intel.HasThermalMemory(101));
    Intel.State = ERiverfrontContact::Lost;
    TestTrue(TEXT("Hold the last thermal fix for five seconds"), Intel.HasThermalMemory(105));
    TestFalse(TEXT("Drop the hold after five seconds"), Intel.HasThermalMemory(105.01));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRiverfrontAreaFireTest, "ModernCombatRTS.Riverfront.AreaFire",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRiverfrontAreaFireTest::RunTest(const FString& Parameters)
{
    FRiverfrontSuppressionPattern Pattern;
    TestEqual(TEXT("Manual ground order stays fixed"), Pattern.Radius(30), 5.5);
    Pattern.ReportAt = 20;
    Pattern.Depth = 0.45;
    TestEqual(TEXT("First burst"), Pattern.Radius(21.9), 5.5);
    TestEqual(TEXT("Two seconds"), Pattern.Radius(22), 8.0);
    TestEqual(TEXT("Four seconds"), Pattern.Radius(24), 11.0);
    TestEqual(TEXT("Six seconds"), Pattern.Radius(26), 14.0);
    TestEqual(TEXT("Eight seconds"), Pattern.Radius(28), 18.0);
    FRandomStream Stream(73);
    int32 CoreEarly = 0, CoreLate = 0, Ahead = 0;
    double Rifle = 0, Automatic = 0;
    for (int32 i = 0; i < 1024; ++i)
    {
        const FVector2D Early = Pattern.Sample(20, true, Stream);
        const FVector2D Late = Pattern.Sample(28, true, Stream);
        CoreEarly += Early.Size() < 3;
        CoreLate += Late.Size() < 3;
        Rifle += Pattern.Sample(28, false, Stream).Size();
        Automatic += Late.Size();
        if (FMath::Abs(Late.Y) > 8.11 || Late.Size() > 18) return false;
    }
    TestTrue(TEXT("Wider fire dilutes the center"), CoreLate * 2 < CoreEarly);
    TestTrue(TEXT("Machine guns sweep wider"), Automatic > Rifle * 1.2);
    Pattern.bMoving = true;
    TestEqual(TEXT("Moving contact spreads sooner"), Pattern.Radius(23.5), 11.0);
    Pattern.Axis = FVector2D(0, 1);
    for (int32 i = 0; i < 1024; ++i) Ahead += Pattern.Sample(25, true, Stream).Y > 0;
    TestTrue(TEXT("Favor last observed direction"), Ahead > 700 && Ahead < 900);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRiverfrontUnitSpecTableTest, "ModernCombatRTS.Riverfront.UnitSpecTable",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRiverfrontUnitSpecTableTest::RunTest(const FString& Parameters)
{
    const FRiverfrontUnitSpec& USInf = GetRiverfrontUnitSpec(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied);
    const FRiverfrontUnitSpec& OpInf = GetRiverfrontUnitSpec(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor);
    TestEqual(TEXT("Ruler and combat metres agree"), RiverfrontTacticalMetresPerUnit, 1.0);
    TestFalse(TEXT("40mm inside minimum"), Riverfront40mmInRange({10, 0}, {49.99, 0}));
    TestTrue(TEXT("40mm at minimum"), Riverfront40mmInRange({10, 0}, {34, 32}));
    TestEqual(TEXT("Allied aimed metres"), USInf.Range * RiverfrontTacticalMetresPerUnit, 275.0);
    TestEqual(TEXT("Opfor aimed metres"), OpInf.Range * RiverfrontTacticalMetresPerUnit, 200.0);
    TestEqual(TEXT("Area fire metres"), RiverfrontSuppressMaxRange * RiverfrontTacticalMetresPerUnit, 275.0);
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
    TestEqual(TEXT("Mortar max range is 1000m"), Mortar.Range * RiverfrontTacticalMetresPerUnit, 1000.0);
    TestEqual(TEXT("Mortar controller max range is 1000m"), RiverfrontMortarMaxRange, 1000.0);
    TestEqual(TEXT("Mortar deploy duration is 20s"), RiverfrontMortarDeployDuration, 20.0);
    TestEqual(TEXT("Mortar undeploy duration is 20s"), RiverfrontMortarUndeployDuration, 20.0);
    TestTrue(TEXT("Mortar wide area dispersion exceeds targeted area dispersion"),
        RiverfrontMortarAreaDispersion > RiverfrontMortarTargetedDispersion);
    TestTrue(TEXT("Mortar wide area salvo fires more rounds than targeted salvo"),
        RiverfrontMortarAreaRounds > RiverfrontMortarTargetedRounds);
    TestEqual(TEXT("Mortar CFF radio pool has 10 full dialogues"), RiverfrontMortarDialogueCount, 10);
    TestTrue(TEXT("Mortar salvos include 2 spotting rounds plus multi-round FFE"),
        RiverfrontMortarSpottingRounds == 2 && RiverfrontMortarTargetedRounds >= 6 && RiverfrontMortarAreaRounds >= 8);

    // Task Force Commander HQ unit spec & 6-soldier roster (1 Officer + 1 JTAC + 4 security riflemen)
    const FRiverfrontUnitSpec& TFHQ = GetRiverfrontUnitSpec(ERiverfrontUnitType::TaskForceCommander, ERiverfrontSide::Allied);
    TestEqual(TEXT("Task Force Commander roster has exactly 6 soldiers"), static_cast<int32>(UE_ARRAY_COUNT(RiverfrontTaskForceCommandRoster)), 6);
    TestTrue(TEXT("Soldier 0 is TF Officer"), RiverfrontTaskForceCommandRoster[0].Role == ERiverfrontSquadRole::Officer);
    TestTrue(TEXT("Soldier 1 is JTAC radio operator"), RiverfrontTaskForceCommandRoster[1].Role == ERiverfrontSquadRole::JTAC);
    TestEqual(TEXT("Soldiers 2..5 are 4-soldier security team"),
        static_cast<int32>(RiverfrontTaskForceCommandRoster[2].Role == ERiverfrontSquadRole::Rifleman)
        + static_cast<int32>(RiverfrontTaskForceCommandRoster[3].Role == ERiverfrontSquadRole::Rifleman)
        + static_cast<int32>(RiverfrontTaskForceCommandRoster[4].Role == ERiverfrontSquadRole::Rifleman)
        + static_cast<int32>(RiverfrontTaskForceCommandRoster[5].Role == ERiverfrontSquadRole::Rifleman), 4);
    TestTrue(TEXT("Task Force Commander is softer than full rifle squad"), TFHQ.MaxHealth < USInf.MaxHealth && TFHQ.Damage < USInf.Damage);
    // Off-map 155mm Heavy Artillery ("Steel Rain") balance & cadence invariants
    TestEqual(TEXT("Off-map Steel Rain fires 2 spotting rounds"), RiverfrontOffMapArtySpottingRounds, 2);
    TestEqual(TEXT("Off-map Steel Rain fires 6 rounds per barrage"), RiverfrontOffMapArtyBarrageRounds, 6);
    TestEqual(TEXT("Off-map Steel Rain fires 2 full barrages after spotting"), RiverfrontOffMapArtyTotalBarrages, 2);
    TestTrue(TEXT("Off-map 155mm blast radius is at least 2x light mortar"),
        RiverfrontOffMapArtyEffectRadius >= RiverfrontMortarEffectRadius * 2.0);
    TestTrue(TEXT("Off-map 155mm round damage vastly exceeds light mortar"),
        RiverfrontOffMapArtyRoundDamage >= 80);
    FRiverfrontShotEffect HeavyArtyFx;
    HeavyArtyFx.Kind = ERiverfrontShotKind::HeavyArtillery;
    TestTrue(TEXT("Off-map 155mm round follows high ballistic arc"), HeavyArtyFx.HasArc());
    TestTrue(TEXT("Off-map 155mm round has longer default travel than mortar"), HeavyArtyFx.TravelTime() > RiverfrontMortarFlight);
    FRiverfrontOffMapArtyMission ArtyState;
    TestFalse(TEXT("Idle off-map artillery does not accept correction"), ArtyState.CanAcceptCorrection());
    ArtyState.Phase = EOffMapArtyPhase::Barrage1;
    TestTrue(TEXT("Barrage 1 off-map artillery accepts live next-barrage correction"), ArtyState.CanAcceptCorrection());
    ArtyState.Phase = EOffMapArtyPhase::InterBarragePause;
    TestTrue(TEXT("Inter-barrage window accepts live next-barrage correction"), ArtyState.CanAcceptCorrection());
    ArtyState.Phase = EOffMapArtyPhase::AwaitingImpact;
    TestFalse(TEXT("Awaiting final impact no longer accepts correction"), ArtyState.CanAcceptCorrection());
    // Per-tube staggered cadence invariants (6s +/- 2s, >= 4s min, never simultaneous with other tube)
    TestEqual(TEXT("Mortar min interval at u=0 is 4.0s"), ComputeNextMortarTubeFireTime(10.0, 0.0, 0.0), 14.0);
    TestEqual(TEXT("Mortar nominal interval at u=0.5 is 6.0s"), ComputeNextMortarTubeFireTime(10.0, 0.0, 0.5), 16.0);
    TestEqual(TEXT("Mortar max interval at u=1 is 8.0s"), ComputeNextMortarTubeFireTime(10.0, 0.0, 1.0), 18.0);
    const double Deconflicted = ComputeNextMortarTubeFireTime(10.0, 16.0, 0.5);
    TestTrue(TEXT("Mortar tube deconflicts when colliding with other tube schedule"),
        FMath::Abs(Deconflicted - 16.0) >= RiverfrontMortarMinTubeStagger && Deconflicted >= 14.0);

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRiverfrontSniperTeamBalanceTest, "ModernCombatRTS.Riverfront.SniperTeamBalance",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRiverfrontSniperTeamBalanceTest::RunTest(const FString& Parameters)
{
    const FRiverfrontUnitSpec& USSniper = GetRiverfrontUnitSpec(ERiverfrontUnitType::SniperTeam, ERiverfrontSide::Allied);
    const FRiverfrontUnitSpec& OpforSniper = GetRiverfrontUnitSpec(ERiverfrontUnitType::SniperTeam, ERiverfrontSide::Opfor);
    const FRiverfrontUnitSpec& USInf = GetRiverfrontUnitSpec(ERiverfrontUnitType::Infantry, ERiverfrontSide::Allied);
    const FRiverfrontUnitSpec& OpforInf = GetRiverfrontUnitSpec(ERiverfrontUnitType::Infantry, ERiverfrontSide::Opfor);

    // 2-man rosters: Marksman + Spotter with distinct equipment
    TestEqual(TEXT("US sniper roster has 2 soldiers"), static_cast<int32>(UE_ARRAY_COUNT(RiverfrontUSSniperRoster)), 2);
    TestEqual(TEXT("Taliban sniper roster has 2 soldiers"), static_cast<int32>(UE_ARRAY_COUNT(RiverfrontOpforSniperRoster)), 2);
    TestTrue(TEXT("US sniper carries M40"), RiverfrontUSSniperRoster[0].Role == ERiverfrontSquadRole::Marksman
        && RiverfrontUSSniperRoster[0].Weapon == ERiverfrontSquadWeapon::M40);
    TestTrue(TEXT("US spotter carries Leupold scope"), RiverfrontUSSniperRoster[1].Role == ERiverfrontSquadRole::Spotter
        && RiverfrontUSSniperRoster[1].Weapon == ERiverfrontSquadWeapon::LeupoldScope);
    TestTrue(TEXT("Taliban sniper carries SVD"), RiverfrontOpforSniperRoster[0].Role == ERiverfrontSquadRole::Marksman
        && RiverfrontOpforSniperRoster[0].Weapon == ERiverfrontSquadWeapon::SVD);
    TestTrue(TEXT("Taliban spotter carries binoculars"), RiverfrontOpforSniperRoster[1].Role == ERiverfrontSquadRole::Spotter
        && RiverfrontOpforSniperRoster[1].Weapon == ERiverfrontSquadWeapon::Binoculars);

    // Standoff range and bolt-action cadence invariants
    TestTrue(TEXT("US sniper outranges US rifle squad"), USSniper.Range > USInf.Range + 100.0f);
    TestTrue(TEXT("Taliban sniper outranges OPFOR rifle squad"), OpforSniper.Range > OpforInf.Range + 150.0f);
    TestTrue(TEXT("US sniper fires much slower than Taliban SVD sniper"), USSniper.Interval > OpforSniper.Interval * 1.5);
    TestTrue(TEXT("US sniper fires much slower than US rifle squad"), USSniper.Interval > USInf.Interval * 2.0);
    TestTrue(TEXT("US sniper hits harder per shot than Taliban sniper"), USSniper.Damage > OpforSniper.Damage);
    TestTrue(TEXT("Sniper teams are fragile compared to full squads"), USSniper.MaxHealth < USInf.MaxHealth / 2
        && OpforSniper.MaxHealth < OpforInf.MaxHealth / 2);

    // Asymmetric accuracy & spotter optics bonus
    for (const double Dist : {150.0, 300.0, 400.0})
    {
        const float USWithSpotter = RiverfrontSniperRangeHitChance(true, true, Dist);
        const float USNoSpotter = RiverfrontSniperRangeHitChance(true, false, Dist);
        const float OpWithSpotter = RiverfrontSniperRangeHitChance(false, true, Dist);
        const float OpNoSpotter = RiverfrontSniperRangeHitChance(false, false, Dist);
        TestTrue(TEXT("US sniper accuracy far exceeds Taliban sniper"), USWithSpotter > OpWithSpotter * 2.0f);
        TestTrue(TEXT("US spotter boosts accuracy"), USWithSpotter > USNoSpotter);
        TestTrue(TEXT("Taliban spotter boosts accuracy"), OpWithSpotter > OpNoSpotter);
    }

    // Asymmetric suppression invariants
    const float USSupHit = RiverfrontSniperSuppressionAmount(true, true);
    const float USSupMiss = RiverfrontSniperSuppressionAmount(true, false);
    const float OpSupHit = RiverfrontSniperSuppressionAmount(false, true);
    const float OpSupMiss = RiverfrontSniperSuppressionAmount(false, false);
    TestTrue(TEXT("Taliban sniper hit suppresses far harder than US sniper hit"), OpSupHit > USSupHit * 2.5f);
    TestTrue(TEXT("Taliban sniper miss suppresses far harder than US sniper miss"), OpSupMiss > USSupMiss * 3.0f);
    TestTrue(TEXT("Even Taliban sniper misses suppress harder than US sniper hits"), OpSupMiss > USSupHit);

    // Spotter close-defense carbine/AK support envelope & rifle recovery invariants
    TestTrue(TEXT("Spotter close-support range is strictly shorter than rifle ranges"),
        RiverfrontSpotterSupportRange > 20.0f && RiverfrontSpotterSupportRange < OpforInf.Range * 0.5f);
    TestTrue(TEXT("Spotter fires M4/AK support at very close range (35 m)"), RiverfrontSpotterCanProvideCloseFire(35.0));
    TestTrue(TEXT("Spotter fires M4/AK support at envelope edge (55 m)"), RiverfrontSpotterCanProvideCloseFire(55.0));
    TestFalse(TEXT("Spotter holds M4/AK fire at medium range (100 m)"), RiverfrontSpotterCanProvideCloseFire(100.0));
    TestTrue(TEXT("Sniper rifle pickup delay is short and positive"),
        RiverfrontSniperRiflePickupSec > 0.5 && RiverfrontSniperRiflePickupSec <= 2.5);

    FRiverfrontShotEffect SniperFx;
    SniperFx.Kind = ERiverfrontShotKind::Sniper;
    SniperFx.bIsTracer = true;
    TestFalse(TEXT("Sniper round is flat ballistic, not mortar/grenade arc"), SniperFx.HasArc());
    TestTrue(TEXT("Sniper round has visible in-flight travel duration"), SniperFx.TravelTime() >= 0.12);
    TestTrue(TEXT("Sniper round retains brief supersonic vapor wake after impact"), SniperFx.ImpactDuration() >= 0.30);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRiverfrontTacticalGridAndVoiceOrdersTest, "ModernCombatRTS.Riverfront.TacticalGridAndVoiceOrders",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRiverfrontTacticalGridAndVoiceOrdersTest::RunTest(const FString& Parameters)
{
    const FBox2D Bounds(FVector2D(-250.0, -250.0), FVector2D(250.0, 250.0)); // 500m x 500m valley (10..19 major)
    // SW corner maps to 100 100 (6-digit) and 10 10 (4-digit)
    TestEqual(TEXT("SW corner 6-digit grid is 100 100"), RiverfrontGrid::WorldToGrid6(Bounds.Min, Bounds), FString(TEXT("100 100")));
    TestEqual(TEXT("SW corner 4-digit grid is 10 10"), RiverfrontGrid::WorldToGrid4(Bounds.Min, Bounds), FString(TEXT("10 10")));

    // 4-digit Major Square (50m x 50m): "14 12" -> East [200..250m], North [100..150m], center = (-25, -125)
    FBox2D MajorBox;
    FVector2D MajorCenter;
    int32 Prec4 = 0;
    TestTrue(TEXT("GridToBoundsAndCenter parses 4-digit Major Square 14 12"),
        RiverfrontGrid::GridToBoundsAndCenter(TEXT("14 12"), Bounds, MajorBox, MajorCenter, Prec4));
    TestEqual(TEXT("4-digit Major Square precision is 50m"), Prec4, 50);
    TestTrue(TEXT("4-digit 14 12 centers at middle of 50m square"),
        FMath::IsNearlyEqual(MajorCenter.X, Bounds.Min.X + 225.0, 0.01) && FMath::IsNearlyEqual(MajorCenter.Y, Bounds.Min.Y + 125.0, 0.01));
    TestEqual(TEXT("WorldToGrid4 round-trips 14 12 center"), RiverfrontGrid::WorldToGrid4(MajorCenter, Bounds), FString(TEXT("14 12")));

    // 6-digit Minor Square (5m x 5m, 10x10 inside Major 14 12): "AB 143 128" -> offset (200+17.5, 100+42.5)
    FBox2D MinorBox;
    FVector2D MinorCenter;
    int32 Prec6 = 0;
    TestTrue(TEXT("GridToBoundsAndCenter parses AB-prefixed 6-digit Minor Square"),
        RiverfrontGrid::GridToBoundsAndCenter(TEXT("AB 143 128"), Bounds, MinorBox, MinorCenter, Prec6));
    TestEqual(TEXT("6-digit Minor Square precision is 5m"), Prec6, 5);
    TestTrue(TEXT("6-digit 143 128 lands inside Major 14 12 at exact minor mark"),
        MajorBox.IsInsideOrOn(MinorCenter)
        && FMath::IsNearlyEqual(MinorCenter.X, Bounds.Min.X + 217.5, 0.01)
        && FMath::IsNearlyEqual(MinorCenter.Y, Bounds.Min.Y + 142.5, 0.01));
    TestEqual(TEXT("WorldToGrid6 round-trips 143 128 center"), RiverfrontGrid::WorldToGrid6(MinorCenter, Bounds), FString(TEXT("143 128")));

    // SnapBoxToMinorGrid: snaps arbitrary drag points outward to exact 5m minor grid lines inside PlayableBounds
    const FBox2D DragBox = RiverfrontGrid::SnapBoxToMinorGrid(
        FVector2D(Bounds.Min.X + 211.2, Bounds.Min.Y + 123.7),
        FVector2D(Bounds.Min.X + 228.4, Bounds.Min.Y + 136.1),
        Bounds);
    TestTrue(TEXT("SnapBoxToMinorGrid aligns SW corner down to 5m boundary (210, 120)"),
        FMath::IsNearlyEqual(DragBox.Min.X, Bounds.Min.X + 210.0, 0.01)
        && FMath::IsNearlyEqual(DragBox.Min.Y, Bounds.Min.Y + 120.0, 0.01));
    TestTrue(TEXT("SnapBoxToMinorGrid aligns NE corner up to 5m boundary (230, 140)"),
        FMath::IsNearlyEqual(DragBox.Max.X, Bounds.Min.X + 230.0, 0.01)
        && FMath::IsNearlyEqual(DragBox.Max.Y, Bounds.Min.Y + 140.0, 0.01));

    // Strict trust boundaries: reject malformed, odd-length, and out-of-bounds grids
    TestFalse(TEXT("Rejects 3-digit grid"), RiverfrontGrid::GridToWorld(TEXT("AB 123"), Bounds, MajorCenter, Prec4));
    TestFalse(TEXT("Rejects out-of-bounds grid (99 99)"), RiverfrontGrid::GridToWorld(TEXT("99 99"), Bounds, MajorCenter, Prec4));
    TestFalse(TEXT("Rejects below-origin grid (05 05)"), RiverfrontGrid::GridToWorld(TEXT("05 05"), Bounds, MajorCenter, Prec4));

    // JSON voice order parsing with terrain feature context
    FRiverfrontVoiceOrder Order;
    TestTrue(TEXT("Parses take_and_hold JSON payload with treeline feature"), RiverfrontGrid::ParseVoiceCommandJson(
        TEXT("{\"action\":\"take_and_hold\",\"callsign\":\"ALPHA 1\",\"grid\":\"1412\",\"precision_m\":50,\"feature\":\"treeline\",\"posture\":\"tactical\",\"transcript\":\"Alpha 1, take and hold the treeline at 14 12\"}"),
        Order));
    TestEqual(TEXT("Action is TakeAndHold"), Order.Action, ERiverfrontVoiceAction::TakeAndHold);
    TestEqual(TEXT("Feature is Treeline"), Order.Feature, ERiverfrontGridFeature::Treeline);
    TestEqual(TEXT("Callsign parsed"), Order.Callsign, FString(TEXT("ALPHA 1")));
    TestEqual(TEXT("Grid parsed"), Order.GridRaw, FString(TEXT("1412")));
    TestTrue(TEXT("bHasGrid is true"), Order.bHasGrid);
    TestEqual(TEXT("Posture parsed"), Order.PostureName, FString(TEXT("tactical")));
    TestFalse(TEXT("Rejects malformed JSON"), RiverfrontGrid::ParseVoiceCommandJson(TEXT("{bad json"), Order));

    // Multi-unit batch & autonomous Cortex JSON parsing
    FRiverfrontVoiceOrder BatchOrder;
    TestTrue(TEXT("Parses multi-order autonomous batch JSON"), RiverfrontGrid::ParseVoiceCommandJson(
        TEXT("{\"action\":\"batch\",\"source\":\"autonomy\",\"skip_readback\":true,\"orders\":[{\"callsign\":\"ALPHA 1\",\"action\":\"smoke\",\"grid\":\"15 12\",\"feature\":\"\",\"posture\":\"\"},{\"callsign\":\"BRAVO 1\",\"action\":\"bound\",\"grid\":\"15 11\",\"feature\":\"treeline\",\"posture\":\"tactical\"}]}"),
        BatchOrder));
    TestEqual(TEXT("Batch action parsed"), BatchOrder.Action, ERiverfrontVoiceAction::Batch);
    TestTrue(TEXT("Batch marked from autonomy"), BatchOrder.bFromAutonomy);
    TestEqual(TEXT("Batch has 2 child orders"), BatchOrder.BatchOrders.Num(), 2);
    if (BatchOrder.BatchOrders.Num() == 2)
    {
        TestEqual(TEXT("Child 0 is Smoke"), BatchOrder.BatchOrders[0].Action, ERiverfrontVoiceAction::Smoke);
        TestTrue(TEXT("Child 0 inherits autonomy flag"), BatchOrder.BatchOrders[0].bFromAutonomy);
        TestEqual(TEXT("Child 1 is Bound"), BatchOrder.BatchOrders[1].Action, ERiverfrontVoiceAction::Bound);
        TestEqual(TEXT("Child 1 feature is Treeline"), BatchOrder.BatchOrders[1].Feature, ERiverfrontGridFeature::Treeline);
    }

    // Live AI radio caption sync packet
    FRiverfrontVoiceOrder RadioCap;
    TestTrue(TEXT("Parses live radio_caption JSON"), RiverfrontGrid::ParseVoiceCommandJson(
        TEXT("{\"action\":\"radio_caption\",\"callsign\":\"ALPHA 1\",\"caption\":\"Actual, Alpha 1 moving to treeline 14 12. Out.\",\"duration\":6.2,\"urgent\":true}"),
        RadioCap));
    TestEqual(TEXT("RadioCaption action parsed"), RadioCap.Action, ERiverfrontVoiceAction::RadioCaption);
    TestTrue(TEXT("RadioCaption urgent flag parsed"), RadioCap.bRadioUrgent);
    TestTrue(TEXT("RadioCaption text preserved"), RadioCap.RadioCaption.Contains(TEXT("treeline")));

    // Off-map heavy artillery ("Steel Rain") voice actions JSON parsing
    FRiverfrontVoiceOrder ArtyFire;
    TestTrue(TEXT("Parses artillery_fire JSON"), RiverfrontGrid::ParseVoiceCommandJson(
        TEXT("{\"action\":\"artillery_fire\",\"callsign\":\"STEEL RAIN\",\"grid\":\"1614\",\"precision_m\":50,\"transcript\":\"Steel Rain, fire mission grid 16 14\"}"),
        ArtyFire));
    TestEqual(TEXT("Action is ArtilleryFire"), ArtyFire.Action, ERiverfrontVoiceAction::ArtilleryFire);
    TestEqual(TEXT("Callsign is STEEL RAIN"), ArtyFire.Callsign, FString(TEXT("STEEL RAIN")));
    TestEqual(TEXT("Grid is 1614"), ArtyFire.GridRaw, FString(TEXT("1614")));

    FRiverfrontVoiceOrder ArtyAdj;
    TestTrue(TEXT("Parses artillery_adjust JSON"), RiverfrontGrid::ParseVoiceCommandJson(
        TEXT("{\"action\":\"artillery_adjust\",\"callsign\":\"STEEL RAIN\",\"grid\":\"1715\",\"precision_m\":50,\"transcript\":\"Steel Rain, shift fire to grid 17 15\"}"),
        ArtyAdj));
    TestEqual(TEXT("Action is ArtilleryAdjust"), ArtyAdj.Action, ERiverfrontVoiceAction::ArtilleryAdjust);

    FRiverfrontVoiceOrder ArtyCancel;
    TestTrue(TEXT("Parses artillery_cancel JSON"), RiverfrontGrid::ParseVoiceCommandJson(
        TEXT("{\"action\":\"artillery_cancel\",\"callsign\":\"STEEL RAIN\",\"transcript\":\"Steel Rain, check fire\"}"),
        ArtyCancel));
    TestEqual(TEXT("Action is ArtilleryCancel"), ArtyCancel.Action, ERiverfrontVoiceAction::ArtilleryCancel);

    // Observer-Target (OT) artillery adjustment math (each 100 = 1 minor 6-digit grid = 5m along observer's FOV!)
    const FVector2D ObsEast(-100.0, 0.0);
    const FVector2D TargetCenter(0.0, 0.0); // Looking +X (Forward=(1,0), UE Right=(0,1))
    const FVector2D ShiftedR1A2 = RiverfrontGrid::ApplyObserverTargetCorrection(ObsEast, TargetCenter, +100, +200, Bounds);
    TestTrue(TEXT("Right 100 (+Y +5m), Add 200 (+X +10m) along +X OT line"),
        FMath::IsNearlyEqual(ShiftedR1A2.X, 10.0, 0.01) && FMath::IsNearlyEqual(ShiftedR1A2.Y, 5.0, 0.01));
    const FVector2D ShiftedL2D1 = RiverfrontGrid::ApplyObserverTargetCorrection(ObsEast, TargetCenter, -200, -100, Bounds);
    TestTrue(TEXT("Left 200 (-Y -10m), Drop 100 (-X -5m) along +X OT line"),
        FMath::IsNearlyEqual(ShiftedL2D1.X, -5.0, 0.01) && FMath::IsNearlyEqual(ShiftedL2D1.Y, -10.0, 0.01));
    // Perpendicular observer looking +Y (Forward=(0,1), UE Right=(-1,0)): Right 100 -> -X 5m, Add 100 -> +Y 5m
    const FVector2D ShiftedNorth = RiverfrontGrid::ApplyObserverTargetCorrection(FVector2D(0.0, -100.0), TargetCenter, +100, +100, Bounds);
    TestTrue(TEXT("OT line rotates with observer perspective (+Y look -> Right=-X, Add=+Y)"),
        FMath::IsNearlyEqual(ShiftedNorth.X, -5.0, 0.01) && FMath::IsNearlyEqual(ShiftedNorth.Y, 5.0, 0.01));

    // OT shift JSON & FFE JSON parsing
    FRiverfrontVoiceOrder OTAdjust;
    TestTrue(TEXT("Parses artillery_adjust with OT shift_right/shift_add"), RiverfrontGrid::ParseVoiceCommandJson(
        TEXT("{\"action\":\"artillery_adjust\",\"callsign\":\"STEEL RAIN\",\"shift_right\":100,\"shift_add\":-200,\"transcript\":\"Steel Rain, right 100, drop 200\"}"),
        OTAdjust));
    TestEqual(TEXT("OT Adjust action"), OTAdjust.Action, ERiverfrontVoiceAction::ArtilleryAdjust);
    TestTrue(TEXT("bHasOTShift is true"), OTAdjust.bHasOTShift);
    TestEqual(TEXT("ShiftRight100 is +100"), OTAdjust.ShiftRight100, 100);
    TestEqual(TEXT("ShiftAdd100 is -200"), OTAdjust.ShiftAdd100, -200);

    FRiverfrontVoiceOrder FfeOrder;
    TestTrue(TEXT("Parses mortar_ffe JSON"), RiverfrontGrid::ParseVoiceCommandJson(
        TEXT("{\"action\":\"mortar_ffe\",\"callsign\":\"REDLEG\",\"transcript\":\"Redleg, fire for effect\"}"),
        FfeOrder));
    TestEqual(TEXT("Action is MortarFireForEffect"), FfeOrder.Action, ERiverfrontVoiceAction::MortarFireForEffect);

    // Combined-arms Task Force JSON parsing (form, disband, batch mission)
    TestEqual(TEXT("Slot 4 default callsign is DELTA 4"), RiverfrontGrid::DefaultTaskForceCallsign(4), FString(TEXT("DELTA 4")));

    FRiverfrontVoiceOrder FormTF;
    TestTrue(TEXT("Parses form_task_force JSON"), RiverfrontGrid::ParseVoiceCommandJson(
        TEXT("{\"action\":\"form_task_force\",\"callsign\":\"DELTA 4\",\"slot\":1,\"members\":[\"ALPHA 1\",\"MORTAR 1\"]}"),
        FormTF));
    TestEqual(TEXT("Action is FormTaskForce"), FormTF.Action, ERiverfrontVoiceAction::FormTaskForce);
    TestEqual(TEXT("Task Force callsign parsed"), FormTF.Callsign, FString(TEXT("DELTA 4")));
    TestEqual(TEXT("Task Force slot parsed"), FormTF.TaskForceSlot, 1);
    TestEqual(TEXT("Task Force has 2 members"), FormTF.MemberCallsigns.Num(), 2);

    FRiverfrontVoiceOrder TFBatch;
    TestTrue(TEXT("Parses Task Force batch with mission metadata"), RiverfrontGrid::ParseVoiceCommandJson(
        TEXT("{\"action\":\"batch\",\"source\":\"commander\",\"task_force\":\"DELTA 4\",\"mission\":\"TAKE & HOLD 15 14\",\"orders\":[{\"callsign\":\"ALPHA 1\",\"action\":\"take_and_hold\",\"grid\":\"15 14\",\"feature\":\"treeline\",\"posture\":\"tactical\"},{\"callsign\":\"MORTAR 1\",\"action\":\"mortar_area\",\"grid\":\"16 14\",\"feature\":\"\",\"posture\":\"\"}]}"),
        TFBatch));
    TestEqual(TEXT("Batch task_force preserved"), TFBatch.TaskForceCallsign, FString(TEXT("DELTA 4")));
    TestEqual(TEXT("Batch mission preserved"), TFBatch.MissionSummary, FString(TEXT("TAKE & HOLD 15 14")));
    TestEqual(TEXT("Batch child orders parsed"), TFBatch.BatchOrders.Num(), 2);
    if (TFBatch.BatchOrders.Num() == 2)
    {
        TestEqual(TEXT("Child 0 inherits batch task_force"), TFBatch.BatchOrders[0].TaskForceCallsign, FString(TEXT("DELTA 4")));
        TestEqual(TEXT("Child 1 inherits batch task_force"), TFBatch.BatchOrders[1].TaskForceCallsign, FString(TEXT("DELTA 4")));
    }

    // Phase 4: Doctrine / Tactical Constraint Delegation JSON parsing & trust-boundary clamping
    FRiverfrontVoiceOrder DocOrder;
    TestTrue(TEXT("Parses order with doctrine constraints"), RiverfrontGrid::ParseVoiceCommandJson(
        TEXT("{\"action\":\"move\",\"callsign\":\"LONGBOW 4\",\"grid\":\"14 16\",\"feature\":\"high_ground\",\"posture\":\"tactical\",\"doctrine\":\"overwatch\",\"leash_m\":42,\"pullback_m\":120,\"allow_flank\":true,\"allow_ordnance\":false,\"priority\":\"heavy\"}"),
        DocOrder));
    TestTrue(TEXT("bHasConstraints is true"), DocOrder.bHasConstraints);
    TestEqual(TEXT("DoctrineName parsed"), DocOrder.Constraints.DoctrineName, FString(TEXT("overwatch")));
    TestTrue(TEXT("LeashRadiusM parsed"), FMath::IsNearlyEqual(DocOrder.Constraints.LeashRadiusM, 42.0, 0.01));
    TestTrue(TEXT("PullbackThreatM parsed"), FMath::IsNearlyEqual(DocOrder.Constraints.PullbackThreatM, 120.0, 0.01));
    TestTrue(TEXT("bAllowLocalFlank is true"), DocOrder.Constraints.bAllowLocalFlank);
    TestFalse(TEXT("bAllowAutoOrdnance is false"), DocOrder.Constraints.bAllowAutoOrdnance);
    TestEqual(TEXT("TargetPriority is Heavy"), DocOrder.Constraints.TargetPriority, ERiverfrontTargetPriority::Heavy);

    // Extreme constraint values clamp safely
    FRiverfrontVoiceOrder ClampOrder;
    TestTrue(TEXT("Parses out-of-range constraint values safely"), RiverfrontGrid::ParseVoiceCommandJson(
        TEXT("{\"action\":\"hold_position\",\"callsign\":\"ALPHA 1\",\"doctrine\":\"hold_strict\",\"leash_m\":999,\"pullback_m\":-50,\"allow_flank\":false,\"priority\":\"sniper\"}"),
        ClampOrder));
    TestTrue(TEXT("LeashRadiusM clamped to 65m max"), FMath::IsNearlyEqual(ClampOrder.Constraints.LeashRadiusM, 65.0, 0.01));
    TestTrue(TEXT("PullbackThreatM clamped to 0m min"), FMath::IsNearlyEqual(ClampOrder.Constraints.PullbackThreatM, 0.0, 0.01));
    TestEqual(TEXT("TargetPriority is Sniper"), ClampOrder.Constraints.TargetPriority, ERiverfrontTargetPriority::Sniper);

    // Task Force radio channel caption metadata parsing
    FRiverfrontVoiceOrder TFChanCap;
    TestTrue(TEXT("Parses TF radio_caption with channel and net metadata"), RiverfrontGrid::ParseVoiceCommandJson(
        TEXT("{\"action\":\"radio_caption\",\"callsign\":\"DELTA 1 -> ALPHA 1\",\"caption\":\"Alpha 1, Delta 1, assault grid 17 15. Over.\",\"duration\":5.2,\"urgent\":true,\"channel\":\"DELTA 1\",\"net\":\"TF\"}"),
        TFChanCap));
    TestEqual(TEXT("RadioChannel parsed"), TFChanCap.RadioChannel, FString(TEXT("DELTA 1")));
    TestEqual(TEXT("RadioNetTag parsed"), TFChanCap.RadioNetTag, FString(TEXT("TF")));

    // Dynamic vocal dialogue feature-flag status sync JSON
    FRiverfrontVoiceOrder DynStatus;
    TestTrue(TEXT("Parses dynamic_dialogue status flag"), RiverfrontGrid::ParseVoiceCommandJson(
        TEXT("{\"action\":\"status\",\"dynamic_dialogue\":true,\"transcript\":\"Dynamic Dialogue ON\"}"),
        DynStatus));
    TestTrue(TEXT("bHasDynamicDialogue is true"), DynStatus.bHasDynamicDialogue);
    TestTrue(TEXT("bDynamicDialogue is true"), DynStatus.bDynamicDialogue);
    return true;
}
#endif
