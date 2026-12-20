// Start and rest points for New Game / Free Roam / Story, read from Content/Tricity_UT/Data/Story/start_points_v1.json.

#pragma once

#include "CoreMinimal.h"

struct FTricityStartPoint
{
	FString Id;
	FText DisplayName;
	/** "world" | "interior" | "m35" */
	FString Kind;
	FString BuildingId;
	FVector LocalCm = FVector::ZeroVector;
	FVector WorldCm = FVector::ZeroVector;
	float YawDegrees = 0.f;
	FString M35Tag;
	bool bFreeRoam = false;
};

struct FTricityRestPointDef
{
	FString Id;
	FText DisplayName;
	FString Kind;
	FString BuildingId;
	FVector LocalCm = FVector::ZeroVector;
	FVector WorldCm = FVector::ZeroVector;
	float YawDegrees = 0.f;
	FVector ExtentCm = FVector(200.f, 200.f, 150.f);
	FText Prompt;
};

struct FTricityStartPointsCatalog
{
	TArray<FTricityStartPoint> Starts;
	TArray<FTricityRestPointDef> RestPoints;

	const FTricityStartPoint* FindStart(const FString& Id) const;
	TArray<const FTricityStartPoint*> GetFreeRoamStarts() const;
};

namespace TricityStartPoints
{
	FString GetCatalogPath();
	bool ParseCatalog(const FString& JsonText, FTricityStartPointsCatalog& Out, TArray<FString>& OutProblems);
	bool LoadCatalog(FTricityStartPointsCatalog& Out, TArray<FString>& OutProblems);
	/** Nearest M35 tag among catalog starts that have one; empty when none are close. */
	FString NearestM35Tag(const FTricityStartPointsCatalog& Catalog, const FVector& WorldCm);
}
