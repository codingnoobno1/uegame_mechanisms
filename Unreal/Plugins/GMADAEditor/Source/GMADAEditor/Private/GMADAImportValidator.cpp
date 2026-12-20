#include "GMADAImportValidator.h"

#include "GMADAPopulationPlanner.h"
#include "Misc/Paths.h"

bool FGMADAImportValidator::CanImportManifest(const FString& ManifestPath, FName& OutRejection)
{
	if (ManifestPath.IsEmpty() || !FPaths::FileExists(ManifestPath))
	{
		OutRejection = TEXT("GMADA-IMPORT-UNBOUND");
		return false;
	}
	OutRejection = TEXT("GMADA-IMPORT-NO-REGISTRY");
	return false;
}

bool FGMADAImportValidator::ValidatePopulation(const UGMADAPopulationProfile* Profile, TArray<FName>& OutDefects)
{
	OutDefects.Reset();
	if (!Profile || !Profile->HasSchedules())
	{
		OutDefects.Add(TEXT("GMADA-POPULATION-UNBOUND"));
		return false;
	}
	FGMADAPopulationPlanner::CollectDefects(Profile->Schedules, Profile->ScenarioPoints, OutDefects);
	return OutDefects.IsEmpty();
}
