// Tricity save/load: types shared by the save file, the save subsystem and save providers.

#pragma once

#include "CoreMinimal.h"
#include "TricitySaveTypes.generated.h"

class UTricityGameSave;

TRICITYSAVELOAD_API DECLARE_LOG_CATEGORY_EXTERN(LogTricitySave, Log, All);

DECLARE_MULTICAST_DELEGATE_TwoParams(FTricityRestoreFinished, bool /*bOk*/, const UTricityGameSave* /*Payload*/);

UENUM(BlueprintType)
enum class ETricitySaveKind : uint8
{
	Manual,
	Quick,
	Auto,
	Checkpoint,
	/** Payload that starts a new game. Never written to disk. */
	NewGame
};

UENUM(BlueprintType)
enum class ETricityPlayMode : uint8
{
	FreeRoam,
	Story
};

/** Restore order. A phase starts once every provider of the previous phase has finished. */
UENUM(BlueprintType)
enum class ETricityRestorePhase : uint8
{
	Environment,
	Placement,
	Pawn,
	Late
};

enum class ETricityRestoreStatus : uint8
{
	Pending,
	Done,
	Failed
};

USTRUCT(BlueprintType)
struct TRICITYSAVELOAD_API FTricitySaveHeader
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Save") int32 SchemaVersion = 1;
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Save") ETricitySaveKind Kind = ETricitySaveKind::Manual;
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Save") ETricityPlayMode PlayMode = ETricityPlayMode::FreeRoam;
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Save") FString SlotName;
	/** Long package name of the world, e.g. /Game/Tricity_UT/MasterWorld/Dev/LV_Tricity_World. */
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Save") FString MapPackage;
	/** Travel URL options added on load, without the leading '?', e.g. TricityWeather=ClearNight. */
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Save") TArray<FString> TravelOptions;
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Save") FString PlaceName;
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Save") FString ChapterId;
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Save") FString ChapterTitle;
	/** In-game clock, 0..24. Negative when the world had no environment director. */
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Save") float TimeOfDayHours = -1.f;
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Save") FString WeatherName;
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Save") FDateTime SavedAtUtc;
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Save") double PlayTimeSeconds = 0.0;
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Save") FString BuildVersion;
	UPROPERTY() TArray<uint8> ThumbnailPng;
	/** CRC32 of every section (UTricityGameSave::ComputePayloadCrc). */
	UPROPERTY() uint32 PayloadCrc = 0;
};

USTRUCT()
struct TRICITYSAVELOAD_API FTricitySaveSection
{
	GENERATED_BODY()

	UPROPERTY() int32 Version = 1;
	UPROPERTY() FString Json;
};

/** What New Game asks for. Stored as section "newgame" of the start payload; each provider reads the part it owns. */
USTRUCT(BlueprintType)
struct TRICITYSAVELOAD_API FTricityNewGameRequest
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "Tricity|Save") ETricityPlayMode PlayMode = ETricityPlayMode::FreeRoam;
	UPROPERTY(BlueprintReadWrite, Category = "Tricity|Save") FString MapPackage;
	/** Start point id from the game's start-point data (placement). */
	UPROPERTY(BlueprintReadWrite, Category = "Tricity|Save") FString StartId;
	UPROPERTY(BlueprintReadWrite, Category = "Tricity|Save") float TimeOfDayHours = 7.f;
	/** Weather preset name (environment). */
	UPROPERTY(BlueprintReadWrite, Category = "Tricity|Save") FString Weather;
	UPROPERTY(BlueprintReadWrite, Category = "Tricity|Save") FString ChapterId;
	UPROPERTY(BlueprintReadWrite, Category = "Tricity|Save") FString IntroComicId;
	/** Loading screen text. */
	UPROPERTY(BlueprintReadWrite, Category = "Tricity|Save") FString DisplayName;
	/** Travel URL options without the leading '?'. */
	UPROPERTY(BlueprintReadWrite, Category = "Tricity|Save") TArray<FString> TravelOptions;
};

USTRUCT(BlueprintType)
struct TRICITYSAVELOAD_API FTricitySlotInfo
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Save") FString SlotName;
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Save") FTricitySaveHeader Header;
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Save") bool bValid = false;
	/** The main file is damaged; the previous good copy was read instead. */
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Save") bool bFromBackup = false;
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Save") FString Problem;
};

namespace TricitySaveSlots
{
	inline const TCHAR* const Quick = TEXT("quick");
	inline const TCHAR* const Checkpoint = TEXT("checkpoint");

	/** 1-based: manual_01 .. manual_NN. */
	TRICITYSAVELOAD_API FString Manual(int32 Index);
	/** 1-based: auto_1 .. auto_N. */
	TRICITYSAVELOAD_API FString Auto(int32 Index);
	/** Lowercase letters, digits and '_' only, 1..32 characters. */
	TRICITYSAVELOAD_API bool IsValidSlotName(const FString& Name);
	/** The auto slot to write next: the first one that has no valid save, else the oldest. */
	TRICITYSAVELOAD_API FString PickAutoSlot(const TArray<FTricitySlotInfo>& Existing, int32 AutoSlotCount);
	TRICITYSAVELOAD_API FText DescribeKind(ETricitySaveKind Kind);
}
