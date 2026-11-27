#include "TricityStartMap.h"

#include "GameMapsSettings.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"

DEFINE_LOG_CATEGORY_STATIC(LogTricityStartMap, Log, All);

void UTricityStartMapSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	FString MapPath;
	if (!FParse::Value(FCommandLine::Get(), TEXT("TricityStartMap="), MapPath) || MapPath.IsEmpty())
	{
		return;
	}
	MapPath = FPackageName::ObjectPathToPackageName(MapPath);   // accept /Game/X or /Game/X.X
	if (!FPackageName::IsValidLongPackageName(MapPath) || !FPackageName::DoesPackageExist(MapPath))
	{
		UE_LOG(LogTricityStartMap, Warning, TEXT("-TricityStartMap=%s not found; keeping %s"), *MapPath, *UGameMapsSettings::GetGameDefaultMap());
		return;
	}
	UE_LOG(LogTricityStartMap, Log, TEXT("Start map %s (default was %s)"), *MapPath, *UGameMapsSettings::GetGameDefaultMap());
	UGameMapsSettings::SetGameDefaultMap(MapPath);
}
