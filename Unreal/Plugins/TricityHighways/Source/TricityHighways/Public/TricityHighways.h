#pragma once

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"

DECLARE_LOG_CATEGORY_EXTERN(LogTricityHighways, Log, All);

DECLARE_STATS_GROUP(TEXT("TricityHighways"), STATGROUP_TricityHighways, STATCAT_Advanced);

class FTricityHighwaysModule : public IModuleInterface
{
public:
	virtual void StartupModule() override;
	virtual void ShutdownModule() override;
};
