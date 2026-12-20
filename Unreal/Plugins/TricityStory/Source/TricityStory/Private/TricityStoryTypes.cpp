#include "TricityStoryTypes.h"

#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "TricitySaveTypes.h"

namespace TricityStoryParse
{
	bool ReadEnu(const TSharedPtr<FJsonValue>& Value, FVector2D& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Pair = nullptr;
		double X = 0.0, Y = 0.0;
		if (!Value.IsValid() || !Value->TryGetArray(Pair) || Pair->Num() != 2 || !(*Pair)[0]->TryGetNumber(X) || !(*Pair)[1]->TryGetNumber(Y))
		{
			return false;
		}
		Out = FVector2D(X, Y);
		return true;
	}
}

const FTricityStoryChapter* FTricityStoryDefinition::FindChapter(FName Id) const
{
	return Chapters.FindByPredicate([Id](const FTricityStoryChapter& Chapter) { return Chapter.Id == Id; });
}

const FTricityStoryChapter* FTricityStoryDefinition::GetFirstPlayableChapter() const
{
	return Chapters.FindByPredicate([](const FTricityStoryChapter& Chapter) { return Chapter.bPlayable; });
}

FString TricityStoryData::GetStoryDirectory()
{
	return FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Tricity_UT/Data/Story"));
}

bool TricityStoryData::ParseDefinition(const FString& JsonText, FTricityStoryDefinition& OutDefinition, TArray<FString>& OutProblems)
{
	using namespace TricityStoryParse;
	OutDefinition = FTricityStoryDefinition();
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
		OutProblems.Add(FString::Printf(TEXT("schema %d isn't supported (expected 1)"), Schema));
		return false;
	}
	Root->TryGetStringField(TEXT("title"), OutDefinition.Title);
	if (!Root->TryGetStringField(TEXT("map"), OutDefinition.MapPackage) || !FPackageName::IsValidLongPackageName(OutDefinition.MapPackage))
	{
		OutProblems.Add(FString::Printf(TEXT("\"map\" must be a long package name, got \"%s\""), *OutDefinition.MapPackage));
		return false;
	}

	bool bFatal = false;
	const TArray<TSharedPtr<FJsonValue>>* Destinations = nullptr;
	if (Root->TryGetArrayField(TEXT("destinations"), Destinations))
	{
		for (int32 Index = 0; Index < Destinations->Num(); ++Index)
		{
			const TSharedPtr<FJsonObject>* Object = nullptr;
			FString Id;
			FTricityStoryDestination Destination;
			if (!(*Destinations)[Index]->TryGetObject(Object) || !(*Object)->TryGetStringField(TEXT("id"), Id) || Id.IsEmpty()
				|| !ReadEnu((*Object)->TryGetField(TEXT("enu_m")), Destination.PositionEnuM))
			{
				OutProblems.Add(FString::Printf(TEXT("destinations[%d]: needs \"id\" and \"enu_m\": [east, north]"), Index));
				bFatal = true;
				continue;
			}
			Destination.Id = FName(*Id);
			(*Object)->TryGetStringField(TEXT("name"), Destination.DisplayName);
			(*Object)->TryGetStringField(TEXT("category"), Destination.Category);
			(*Object)->TryGetStringField(TEXT("approach_hint"), Destination.ApproachHint);
			const TArray<TSharedPtr<FJsonValue>>* Bays = nullptr;
			if ((*Object)->TryGetArrayField(TEXT("parking_bays_enu"), Bays))
			{
				for (const TSharedPtr<FJsonValue>& Bay : *Bays)
				{
					FVector2D Position;
					if (ReadEnu(Bay, Position))
					{
						Destination.ParkingBaysEnuM.Add(Position);
					}
				}
			}
			if (Destination.DisplayName.IsEmpty())
			{
				Destination.DisplayName = Id;
			}
			OutDefinition.Destinations.Add(MoveTemp(Destination));
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* Chapters = nullptr;
	if (!Root->TryGetArrayField(TEXT("chapters"), Chapters) || Chapters->Num() == 0)
	{
		OutProblems.Add(TEXT("no chapters"));
		return false;
	}
	for (int32 Index = 0; Index < Chapters->Num(); ++Index)
	{
		const FString Where = FString::Printf(TEXT("chapters[%d]"), Index);
		const TSharedPtr<FJsonObject>* Object = nullptr;
		FString Value;
		if (!(*Chapters)[Index]->TryGetObject(Object) || !(*Object)->TryGetStringField(TEXT("id"), Value) || Value.IsEmpty())
		{
			OutProblems.Add(FString::Printf(TEXT("%s: needs an \"id\""), *Where));
			bFatal = true;
			continue;
		}
		FTricityStoryChapter Chapter;
		Chapter.Id = FName(*Value);
		if (OutDefinition.FindChapter(Chapter.Id))
		{
			OutProblems.Add(FString::Printf(TEXT("%s: duplicate id %s"), *Where, *Value));
			bFatal = true;
			continue;
		}
		const FJsonObject& Json = **Object;
		Chapter.Title = FText::FromString(Json.TryGetStringField(TEXT("title"), Value) ? Value : Chapter.Id.ToString());
		Chapter.Summary = FText::FromString(Json.TryGetStringField(TEXT("summary"), Value) ? Value : FString());
		Json.TryGetStringField(TEXT("start"), Chapter.StartId);
		Json.TryGetStringField(TEXT("weather"), Chapter.StartWeather);
		double Hours = Chapter.StartHours;
		if (Json.TryGetNumberField(TEXT("hours"), Hours))
		{
			Chapter.StartHours = FMath::Clamp(static_cast<float>(Hours), 0.f, 23.99f);
		}
		if (Json.TryGetStringField(TEXT("intro_comic"), Value) && !Value.IsEmpty())
		{
			Chapter.IntroComic = FName(*Value);
		}
		Chapter.ObjectiveText = FText::FromString(Json.TryGetStringField(TEXT("objective"), Value) ? Value : FString());
		if (Json.TryGetStringField(TEXT("destination"), Value) && !Value.IsEmpty())
		{
			Chapter.ObjectiveDestination = FName(*Value);
		}
		Json.TryGetBoolField(TEXT("playable"), Chapter.bPlayable);
		if (Chapter.bPlayable && Chapter.StartId.IsEmpty())
		{
			OutProblems.Add(FString::Printf(TEXT("%s: a playable chapter needs a \"start\""), *Where));
			bFatal = true;
		}
		if (!Chapter.ObjectiveDestination.IsNone()
			&& !OutDefinition.Destinations.ContainsByPredicate([&Chapter](const FTricityStoryDestination& D) { return D.Id == Chapter.ObjectiveDestination; }))
		{
			OutProblems.Add(FString::Printf(TEXT("warning: %s: destination %s isn't in \"destinations\"; it must come from the map data"),
				*Where, *Chapter.ObjectiveDestination.ToString()));
		}
		OutDefinition.Chapters.Add(MoveTemp(Chapter));
	}
	if (!OutDefinition.GetFirstPlayableChapter())
	{
		OutProblems.Add(TEXT("warning: no playable chapter yet"));
	}
	return !bFatal;
}

bool TricityStoryData::LoadDefinition(FTricityStoryDefinition& OutDefinition, TArray<FString>& OutProblems)
{
	const FString File = GetStoryDirectory() / TEXT("story_v1.json");
	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *File))
	{
		OutProblems.Add(FString::Printf(TEXT("%s is missing"), *File));
		return false;
	}
	return ParseDefinition(Json, OutDefinition, OutProblems);
}

bool TricityStoryData::MakeNewGameRequest(const FTricityStoryDefinition& Definition, FName ChapterId, FTricityNewGameRequest& OutRequest)
{
	const FTricityStoryChapter* Chapter = ChapterId.IsNone() ? Definition.GetFirstPlayableChapter() : Definition.FindChapter(ChapterId);
	if (!Chapter || !Chapter->bPlayable)
	{
		return false;
	}
	OutRequest = FTricityNewGameRequest();
	OutRequest.PlayMode = ETricityPlayMode::Story;
	OutRequest.MapPackage = Definition.MapPackage;
	OutRequest.StartId = Chapter->StartId;
	OutRequest.TimeOfDayHours = Chapter->StartHours;
	OutRequest.Weather = Chapter->StartWeather.IsEmpty() ? FString(TEXT("ClearSummerDay")) : Chapter->StartWeather;
	OutRequest.ChapterId = Chapter->Id.ToString();
	OutRequest.IntroComicId = Chapter->IntroComic.IsNone() ? FString() : Chapter->IntroComic.ToString();
	OutRequest.DisplayName = Chapter->Title.ToString();
	OutRequest.TravelOptions.Add(FString::Printf(TEXT("TricityWeather=%s"), *OutRequest.Weather));
	return true;
}
