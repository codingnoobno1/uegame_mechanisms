#include "GMADAImportValidator.h"
#include "GMADAPopulationProfile.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FGMADAImportClosedTest,
	"GMADA.Editor.ImportStaysClosed",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGMADAImportClosedTest::RunTest(const FString& Parameters)
{
	(void)Parameters;
	FName Rejection;
	TestFalse(TEXT("empty manifest"), FGMADAImportValidator::CanImportManifest(FString(), Rejection));
	TestEqual(TEXT("unbound import"), Rejection, FName(TEXT("GMADA-IMPORT-UNBOUND")));

	UGMADAPopulationProfile* Profile = NewObject<UGMADAPopulationProfile>();
	TArray<FName> Defects;
	TestFalse(TEXT("empty profile"), FGMADAImportValidator::ValidatePopulation(Profile, Defects));
	TestTrue(TEXT("unbound defect"), Defects.Contains(TEXT("GMADA-POPULATION-UNBOUND")));

	FGMADAPopulationSchedule Schedule;
	Schedule.ZoneId = TEXT("zone_test");
	Schedule.HourSlot = 6;
	FGMADAPopulationGroupWeight Street;
	Street.GroupId = TEXT("street");
	Street.Percent = 100;
	Schedule.PedGroups.Add(Street);
	Profile->Schedules.Add(Schedule);
	Profile->Schedules.Add(Schedule);
	TestFalse(TEXT("duplicate schedule"), FGMADAImportValidator::ValidatePopulation(Profile, Defects));
	TestTrue(TEXT("duplicate defect"), Defects.Contains(TEXT("GMADA-POPULATION-DUPLICATE")));
	return true;
}

#endif
