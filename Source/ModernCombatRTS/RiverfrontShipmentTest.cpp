#include "RiverfrontGame.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRiverfrontShipmentTest, "ModernCombatRTS.Riverfront.ShipmentCreditsOnce",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRiverfrontShipmentTest::RunTest(const FString& Parameters)
{
    FRiverfrontShipment Shipment;
    TestFalse(TEXT("Shipment remains in transit before ETA"), Shipment.Advance(Shipment.TotalTravelTime - 1));
    TestEqual(TEXT("Cargo is unavailable before delivery"), Shipment.AvailableAmmo, 18);
    TestTrue(TEXT("The ETA boundary completes the shipment"), Shipment.Advance(1));
    TestEqual(TEXT("Delivery credits the cargo"), Shipment.AvailableAmmo, 38);
    TestFalse(TEXT("Additional time cannot complete the shipment again"), Shipment.Advance(60));
    TestEqual(TEXT("Delivery is credited exactly once"), Shipment.AvailableAmmo, 38);
    return true;
}
#endif
