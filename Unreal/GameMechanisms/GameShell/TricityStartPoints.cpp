#include "TricityStartPoints.h"

#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace TricityStartPointsPrivate
{
	bool ReadVec3(const TSharedPtr<FJsonValue>& Value, FVector& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		double X = 0, Y = 0, Z = 0;
		if (!Value.IsValid() || !Value->TryGetArray(Arr) || Arr->Num() != 3
			|| !(*Arr)[0]->TryGetNumber(X) || !(*Arr)[1]->TryGetNumber(Y) || !(*Arr)[2]->TryGetNumber(Z))
		{
			return false;
		}
		Out = FVector(X, Y, Z);
		return true;
	}
}

const FTricityStartPoint* FTricityStartPointsCatalog::FindStart(const FString& Id) const
{
	return Starts.FindByPredicate([&Id](const FTricityStartPoint& S) { return S.Id.Equals(Id, ESearchCase::IgnoreCase); });
}

TArray<const FTricityStartPoint*> FTricityStartPointsCatalog::GetFreeRoamStarts() const
{
	TArray<const FTricityStartPoint*> Out;
	for (const FTricityStartPoint& S : Starts)
	{
		if (S.bFreeRoam)
		{
			Out.Add(&S);
		}
	}
	return Out;
}

FString TricityStartPoints::GetCatalogPath()
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Tricity_UT/Data/Story/start_points_v1.json"));
}

bool TricityStartPoints::ParseCatalog(const FString& JsonText, FTricityStartPointsCatalog& Out, TArray<FString>& OutProblems)
{
	using namespace TricityStartPointsPrivate;
	Out = FTricityStartPointsCatalog();
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonText);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutProblems.Add(FString::Printf(TEXT("not valid JSON: %s"), *Reader->GetErrorMessage()));
		return false;
	}
	int32 Schema = 0;
	if (!Root->TryGetNumberField(TEXT("schema"), Schema) || Schema != 1)
	{
		OutProblems.Add(FString::Printf(TEXT("schema %d isn't supported"), Schema));
		return false;
	}

	bool bFatal = false;
	const TArray<TSharedPtr<FJsonValue>>* Starts = nullptr;
	if (Root->TryGetArrayField(TEXT("starts"), Starts))
	{
		for (int32 Index = 0; Index < Starts->Num(); ++Index)
		{
			const TSharedPtr<FJsonObject>* Obj = nullptr;
			FString Id;
			if (!(*Starts)[Index]->TryGetObject(Obj) || !(*Obj)->TryGetStringField(TEXT("id"), Id) || Id.IsEmpty())
			{
				OutProblems.Add(FString::Printf(TEXT("starts[%d]: needs an id"), Index));
				bFatal = true;
				continue;
			}
			FTricityStartPoint Point;
			Point.Id = Id;
			FString Value;
			Point.DisplayName = FText::FromString((*Obj)->TryGetStringField(TEXT("name"), Value) ? Value : Id);
			(*Obj)->TryGetStringField(TEXT("kind"), Point.Kind);
			(*Obj)->TryGetStringField(TEXT("building"), Point.BuildingId);
			(*Obj)->TryGetStringField(TEXT("m35_tag"), Point.M35Tag);
			(*Obj)->TryGetBoolField(TEXT("free_roam"), Point.bFreeRoam);
			double Yaw = 0.0;
			if ((*Obj)->TryGetNumberField(TEXT("yaw"), Yaw))
			{
				Point.YawDegrees = static_cast<float>(Yaw);
			}
			ReadVec3((*Obj)->TryGetField(TEXT("local")), Point.LocalCm);
			ReadVec3((*Obj)->TryGetField(TEXT("world")), Point.WorldCm);
			if (Point.Kind.Equals(TEXT("interior"), ESearchCase::IgnoreCase) && Point.BuildingId.IsEmpty())
			{
				OutProblems.Add(FString::Printf(TEXT("starts[%d]: interior needs a building"), Index));
				bFatal = true;
			}
			if (Point.Kind.Equals(TEXT("m35"), ESearchCase::IgnoreCase) && Point.M35Tag.IsEmpty())
			{
				OutProblems.Add(FString::Printf(TEXT("starts[%d]: m35 needs m35_tag"), Index));
				bFatal = true;
			}
			Out.Starts.Add(MoveTemp(Point));
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* Rests = nullptr;
	if (Root->TryGetArrayField(TEXT("rest_points"), Rests))
	{
		for (int32 Index = 0; Index < Rests->Num(); ++Index)
		{
			const TSharedPtr<FJsonObject>* Obj = nullptr;
			FString Id;
			if (!(*Rests)[Index]->TryGetObject(Obj) || !(*Obj)->TryGetStringField(TEXT("id"), Id) || Id.IsEmpty())
			{
				OutProblems.Add(FString::Printf(TEXT("rest_points[%d]: needs an id"), Index));
				bFatal = true;
				continue;
			}
			FTricityRestPointDef Rest;
			Rest.Id = Id;
			FString Value;
			Rest.DisplayName = FText::FromString((*Obj)->TryGetStringField(TEXT("name"), Value) ? Value : Id);
			Rest.Prompt = FText::FromString((*Obj)->TryGetStringField(TEXT("prompt"), Value) ? Value : TEXT("Rest"));
			(*Obj)->TryGetStringField(TEXT("kind"), Rest.Kind);
			(*Obj)->TryGetStringField(TEXT("building"), Rest.BuildingId);
			double Yaw = 0.0;
			if ((*Obj)->TryGetNumberField(TEXT("yaw"), Yaw))
			{
				Rest.YawDegrees = static_cast<float>(Yaw);
			}
			ReadVec3((*Obj)->TryGetField(TEXT("local")), Rest.LocalCm);
			ReadVec3((*Obj)->TryGetField(TEXT("world")), Rest.WorldCm);
			ReadVec3((*Obj)->TryGetField(TEXT("extent")), Rest.ExtentCm);
			Out.RestPoints.Add(MoveTemp(Rest));
		}
	}
	return !bFatal;
}

bool TricityStartPoints::LoadCatalog(FTricityStartPointsCatalog& Out, TArray<FString>& OutProblems)
{
	FString Json;
	const FString Path = GetCatalogPath();
	if (!FFileHelper::LoadFileToString(Json, *Path))
	{
		OutProblems.Add(FString::Printf(TEXT("%s is missing"), *Path));
		return false;
	}
	return ParseCatalog(Json, Out, OutProblems);
}

FString TricityStartPoints::NearestM35Tag(const FTricityStartPointsCatalog& Catalog, const FVector& WorldCm)
{
	float BestDistSq = TNumericLimits<float>::Max();
	FString Best;
	for (const FTricityStartPoint& Start : Catalog.Starts)
	{
		if (Start.M35Tag.IsEmpty() || Start.Kind.Equals(TEXT("interior"), ESearchCase::IgnoreCase))
		{
			continue;
		}
		FVector Pos = Start.WorldCm;
		if (Start.Kind.Equals(TEXT("m35"), ESearchCase::IgnoreCase))
		{
			continue; // no world position to measure
		}
		const float DistSq = FVector::DistSquared(Pos, WorldCm);
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Start.M35Tag;
		}
	}
	return Best;
}
