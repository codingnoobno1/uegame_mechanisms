#include "TricityStartMap.h"

#include "GameMapsSettings.h"
#include "HAL/PlatformProperties.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogTricityStartMap, Log, All);

void UTricityStartMapSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	FString MapPath;
	FString MapOptions;
	const bool bExplicitMap = FParse::Value(FCommandLine::Get(), TEXT("TricityStartMap="), MapPath) && !MapPath.IsEmpty();
	if (!bExplicitMap && FPlatformProperties::RequiresCookedData() && !IsRunningDedicatedServer())
	{
		FConfigFile DriveProfile;
		DriveProfile.Read(FPaths::Combine(FPaths::ProjectDir(), TEXT("TricityDriveLaunch.ini")));
		DriveProfile.GetString(TEXT("Drive"), TEXT("Map"), MapPath);
		DriveProfile.GetString(TEXT("Drive"), TEXT("MapOptions"), MapOptions);
	}
	if (MapPath.IsEmpty())
	{
		return;
	}
	MapPath = FPackageName::ObjectPathToPackageName(MapPath);   // accept /Game/X or /Game/X.X
	if (!FPackageName::IsValidLongPackageName(MapPath) || !FPackageName::DoesPackageExist(MapPath))
	{
		UE_LOG(LogTricityStartMap, Warning, TEXT("Start map %s not found; keeping %s"), *MapPath, *UGameMapsSettings::GetGameDefaultMap());
		return;
	}
	UE_LOG(LogTricityStartMap, Log, TEXT("Start map %s (default was %s)"), *MapPath, *UGameMapsSettings::GetGameDefaultMap());
	UGameMapsSettings::SetGameDefaultMap(MapPath);
	if (!bExplicitMap)
	{
		GetMutableDefault<UGameMapsSettings>()->LocalMapOptions = MapOptions;
		bDriveEdition = true;
	}
}
