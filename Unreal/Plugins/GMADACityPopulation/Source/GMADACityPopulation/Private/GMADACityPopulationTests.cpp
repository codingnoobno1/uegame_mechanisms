#include "GMADAPopulationPlanner.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	FGMADAPopulationSchedule TestSchedule()
	{
		FGMADAPopulationSchedule Schedule;
		Schedule.ZoneId = TEXT("zone_test");
		Schedule.HourSlot = 6;
		Schedule.MaxAmbient = 4;
		Schedule.MaxScenario = 10;
		Schedule.MaxDriving = 20;
		Schedule.MaxParked = 5;
		FGMADAPopulationGroupWeight Street;
		Street.GroupId = TEXT("street");
		Street.Percent = 70;
		FGMADAPopulationGroupWeight Campus;
		Campus.GroupId = TEXT("campus");
		Campus.Percent = 30;
		Schedule.PedGroups.Add(Street);
		Schedule.PedGroups.Add(Campus);
		return Schedule;
	}

	FGMADAScenarioPoint TestPoint(const TCHAR* Id, const FVector& Position, int32 Probability)
	{
		FGMADAScenarioPoint Point;
		Point.PointId = Id;
		Point.ZoneId = TEXT("zone_test");
		Point.GroupId = TEXT("street");
		Point.PositionCm = Position;
		Point.Probability = Probability;
		Point.HourStart = 9;
		Point.HourEnd = 18;
		return Point;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FGMADAPopulationScheduleTest,
	"GMADA.CityPopulation.ScheduleAdmitsAhead",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGMADAPopulationScheduleTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	const FGMADAPopulationSchedule Schedule = TestSchedule();
	const TArray<FGMADAScenarioPoint> Points = {
		TestPoint(TEXT("point_behind"), FVector(-2000.f, 0.f, 0.f), 255),
		TestPoint(TEXT("point_near"), FVector(400.f, 0.f, 0.f), 255),
		TestPoint(TEXT("point_ahead"), FVector(2000.f, 0.f, 0.f), 255)
	};
	FGMADAPopulationFocus Focus;
	Focus.Hour = 12;
	Focus.VelocityCmPerSecond = FVector(400.f, 0.f, 0.f);

	FRandomStream Random(1);
	FGMADAPopulationAdmission Admission;
	TestTrue(TEXT("ahead scenario"), FGMADAPopulationPlanner::TryAdmit(TEXT("zone_test"), { Schedule }, Points, Focus, 0, 0, Random, Admission));
	TestTrue(TEXT("placement ready"), Admission.bPlacementReady);
	TestEqual(TEXT("scenario kind"), Admission.Kind, EGMADAPopulationKind::Scenario);
	TestEqual(TEXT("street group"), Admission.GroupId, FName(TEXT("street")));
	TestEqual(TEXT("ahead index"), Admission.ScenarioPointIndex, 2);
	TestEqual(TEXT("driving cap carried"), Admission.DrivingCap, 20);

	FGMADAPopulationSchedule Closed = Schedule;
	Closed.MaxAmbient = 0;
	Closed.MaxScenario = 1;
	const TArray<FGMADAScenarioPoint> Behind = { TestPoint(TEXT("point_behind"), FVector(-2000.f, 0.f, 0.f), 255) };
	TestFalse(TEXT("behind is full"), FGMADAPopulationPlanner::TryAdmit(TEXT("zone_test"), { Closed }, Behind, Focus, 0, 0, Random, Admission));
	TestEqual(TEXT("full rejection"), Admission.Rejection, FName(TEXT("GMADA-POPULATION-FULL")));

	FGMADAPopulationSchedule Short = Schedule;
	Short.PedGroups.Reset();
	FGMADAPopulationGroupWeight Street;
	Street.GroupId = TEXT("street");
	Street.Percent = 40;
	Short.PedGroups.Add(Street);
	TestFalse(TEXT("short weights"), FGMADAPopulationPlanner::TryAdmit(TEXT("zone_test"), { Short }, Points, Focus, 0, 0, Random, Admission));
	TestEqual(TEXT("weight rejection"), Admission.Rejection, FName(TEXT("GMADA-POPULATION-WEIGHTS")));

	TestFalse(TEXT("duplicate slot"), FGMADAPopulationPlanner::TryAdmit(TEXT("zone_test"), { Schedule, Schedule }, Points, Focus, 0, 0, Random, Admission));
	TestEqual(TEXT("duplicate rejection"), Admission.Rejection, FName(TEXT("GMADA-POPULATION-DUPLICATE")));

	TestFalse(TEXT("unbound zone"), FGMADAPopulationPlanner::TryAdmit(NAME_None, { Schedule }, Points, Focus, 0, 0, Random, Admission));
	TestEqual(TEXT("unbound rejection"), Admission.Rejection, FName(TEXT("GMADA-POPULATION-UNBOUND")));

	Focus.VelocityCmPerSecond = FVector::ZeroVector;
	TestTrue(TEXT("standing still still uses a legal point"), FGMADAPopulationPlanner::TryAdmit(TEXT("zone_test"), { Schedule }, Points, Focus, 0, 0, Random, Admission));
	TestNotEqual(TEXT("near point stays out"), Admission.ScenarioPointIndex, 1);
	return true;
}

#endif
