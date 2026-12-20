// Story definition, read from Content/Tricity_UT/Data/Story/story_v1.json.
//
// {
//   "schema": 1, "title": "Flat No. 1402", "map": "/Game/...",
//   "chapters": [ { "id": "prologue", "title": "...", "summary": "...", "start": "pg_amity", "hours": 9.5,
//                   "weather": "ClearSummerDay", "intro_comic": "prologue", "objective": "...",
//                   "destination": "DEST_STORY_MARBELLA", "playable": true } ],
//   "destinations": [ { "id": "DEST_STORY_MARBELLA", "name": "...", "category": "Story", "enu_m": [x, y],
//                       "parking_bays_enu": [[x, y]], "approach_hint": "..." } ]
// }

#pragma once

#include "CoreMinimal.h"

struct FTricityNewGameRequest;

struct TRICITYSTORY_API FTricityStoryChapter
{
	FName Id;
	FText Title;
	FText Summary;
	/** Start point id from the game's start point list. */
	FString StartId;
	float StartHours = 9.5f;
	/** Weather preset name; empty uses the clear day preset. */
	FString StartWeather;
	FName IntroComic;
	FText ObjectiveText;
	FName ObjectiveDestination;
	/** False lists the chapter as coming soon. */
	bool bPlayable = false;
};

struct TRICITYSTORY_API FTricityStoryDestination
{
	FName Id;
	FString DisplayName;
	FString Category;
	FVector2D PositionEnuM = FVector2D::ZeroVector;
	TArray<FVector2D> ParkingBaysEnuM;
	FString ApproachHint;
};

struct TRICITYSTORY_API FTricityStoryDefinition
{
	FString Title;
	FString MapPackage;
	TArray<FTricityStoryChapter> Chapters;
	TArray<FTricityStoryDestination> Destinations;

	const FTricityStoryChapter* FindChapter(FName Id) const;
	const FTricityStoryChapter* GetFirstPlayableChapter() const;
};

namespace TricityStoryData
{
	/** <Content>/Tricity_UT/Data/Story */
	TRICITYSTORY_API FString GetStoryDirectory();
	TRICITYSTORY_API bool ParseDefinition(const FString& JsonText, FTricityStoryDefinition& OutDefinition, TArray<FString>& OutProblems);
	/** story_v1.json */
	TRICITYSTORY_API bool LoadDefinition(FTricityStoryDefinition& OutDefinition, TArray<FString>& OutProblems);
	/** A New Game request that starts the chapter (the first playable one for None). False if it isn't playable. */
	TRICITYSTORY_API bool MakeNewGameRequest(const FTricityStoryDefinition& Definition, FName ChapterId, FTricityNewGameRequest& OutRequest);
}
