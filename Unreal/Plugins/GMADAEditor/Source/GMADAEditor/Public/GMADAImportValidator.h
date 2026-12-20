#pragma once

#include "GMADAPopulationProfile.h"

/** Editor gate for GIS and population assets. A missing registry refuses the import. */
class GMADAEDITOR_API FGMADAImportValidator
{
public:
	static bool CanImportManifest(const FString& ManifestPath, FName& OutRejection);
	static bool ValidatePopulation(const UGMADAPopulationProfile* Profile, TArray<FName>& OutDefects);
};
