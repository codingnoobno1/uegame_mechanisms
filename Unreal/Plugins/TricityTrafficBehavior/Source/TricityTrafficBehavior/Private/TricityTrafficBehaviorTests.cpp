#include "Misc/AutomationTest.h"
#include "TricityTrafficBehaviorPolicy.h"
#include "TricityTrafficBehaviorTypes.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FTricityTrafficBehaviorDespawnRulesTest,
    "Tricity.TrafficBehavior.EphemeralDespawnRules",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTricityTrafficBehaviorDespawnRulesTest::RunTest(const FString& Parameters)
{
    FTricityTrafficEphemeralDespawnInput Input;
    Input.RetentionRadiusM = 280.0f;
    Input.DespawnRadiusM = 420.0f;
    Input.ViewGraceSeconds = 6.0f;
    Input.WorldTime = 100.0f;
    Input.LastSeenWorldTime = 90.0f;
    Input.DistanceToFocusM = 500.0f;
    Input.bPinned = false;
    Input.bInPlayerView = false;

    TestFalse(TEXT("Inside retention never despawns"), TricityTrafficBehaviorShouldDespawnEphemeral(Input));

    Input.DistanceToFocusM = 300.0f;
    TestFalse(TEXT("Between retention and despawn but inside grace"), TricityTrafficBehaviorShouldDespawnEphemeral(Input));

    Input.LastSeenWorldTime = 80.0f;
    TestTrue(TEXT("Past grace and beyond despawn radius"), TricityTrafficBehaviorShouldDespawnEphemeral(Input));

    Input.bPinned = true;
    TestFalse(TEXT("Pinned vehicle never despawns"), TricityTrafficBehaviorShouldDespawnEphemeral(Input));

    Input.bPinned = false;
    Input.bInPlayerView = true;
    TestFalse(TEXT("In view never despawns"), TricityTrafficBehaviorShouldDespawnEphemeral(Input));

    TestTrue(TEXT("Annulus membership"), TricityTrafficBehaviorIsInAnnulus(150.0f, 80.0f, 220.0f));
    TestFalse(TEXT("Too close for annulus"), TricityTrafficBehaviorIsInAnnulus(50.0f, 80.0f, 220.0f));

    TestEqual(TEXT("Retention tier"), (int32)TricityTrafficBehaviorClassifyDistanceTier(200.0f, 280.0f, 420.0f), (int32)ETricityTrafficEphemeralTier::InsideRetention);
    TestEqual(TEXT("Beyond despawn tier"), (int32)TricityTrafficBehaviorClassifyDistanceTier(500.0f, 280.0f, 420.0f), (int32)ETricityTrafficEphemeralTier::BeyondDespawn);

    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FTricityTrafficBehaviorViewConeTest,
    "Tricity.TrafficBehavior.ViewCone",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FTricityTrafficBehaviorViewConeTest::RunTest(const FString& Parameters)
{
    const FVector Cam(0.0f, 0.0f, 0.0f);
    const FVector Forward(1.0f, 0.0f, 0.0f);
    TestTrue(TEXT("Target ahead in cone"), TricityTrafficBehaviorIsActorInView(Cam, Forward, FVector(10000.0f, 0.0f, 0.0f), 200.0f, 55.0f));
    TestFalse(TEXT("Target behind not in cone"), TricityTrafficBehaviorIsActorInView(Cam, Forward, FVector(-10000.0f, 0.0f, 0.0f), 200.0f, 55.0f));
    return true;
}

#endif