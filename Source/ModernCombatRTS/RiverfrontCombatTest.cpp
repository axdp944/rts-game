#include "RiverfrontCombat.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRiverfrontEngagementRulesTest, "ModernCombatRTS.Riverfront.EngagementRules",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRiverfrontEngagementRulesTest::RunTest(const FString& Parameters)
{
    FRiverfrontCombatState State;
    TestTrue(TEXT("The first volley fires"), State.TryVolley(1.0));
    TestFalse(TEXT("The cooldown blocks a second volley"), State.TryVolley(1.4));
    TestFalse(TEXT("The longer pacing leaves room between volleys"), State.TryVolley(1.0 + State.Interval - 0.1));
    TestTrue(TEXT("Another volley can fire after the cooldown"), State.TryVolley(1.0 + State.Interval + 0.05));
    TestFalse(TEXT("Nonlethal damage keeps the unit active"), State.ApplyDamage(24));
    TestEqual(TEXT("Damage lowers health"), State.Health, 76);
    TestTrue(TEXT("Lethal damage defeats the unit"), State.ApplyDamage(200));
    TestEqual(TEXT("Health stops at zero"), State.Health, 0);
    TestFalse(TEXT("Further damage cannot defeat the unit twice"), State.ApplyDamage(12));
    TestFalse(TEXT("A defeated unit cannot fire"), State.TryVolley(10.0));

    const FBox2D Warehouse(FVector2D(3, 2), FVector2D(7, 6));
    TestTrue(TEXT("A warehouse blocks a line crossing it"), RiverfrontSegmentHitsBox({0, 4}, {9, 4}, Warehouse));
    TestFalse(TEXT("A parallel line outside the warehouse stays clear"), RiverfrontSegmentHitsBox({0, 8}, {9, 8}, Warehouse));
    TestFalse(TEXT("A warehouse beyond the target does not block the shot"), RiverfrontSegmentHitsBox({0, 4}, {2, 4}, Warehouse));
    return true;
}
#endif
