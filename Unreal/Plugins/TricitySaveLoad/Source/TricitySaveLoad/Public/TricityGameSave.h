// Tricity save file: a header the menu can show without running any game code, plus one versioned JSON
// section per save provider. Sections are opaque to the save system; providers own their format.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "TricitySaveTypes.h"
#include "TricityGameSave.generated.h"

class FJsonObject;

UCLASS()
class TRICITYSAVELOAD_API UTricityGameSave : public USaveGame
{
	GENERATED_BODY()

public:
	static constexpr int32 CurrentSchemaVersion = 1;
	static const FName NewGameSectionId;

	UPROPERTY() FTricitySaveHeader Header;
	UPROPERTY() TMap<FName, FTricitySaveSection> Sections;

	/** CRC32 over section ids, versions and JSON, in lexical section order. */
	uint32 ComputePayloadCrc() const;
	void Seal() { Header.PayloadCrc = ComputePayloadCrc(); }
	bool IsIntact() const { return Header.PayloadCrc == ComputePayloadCrc(); }

	void SetSection(FName Id, int32 Version, const TSharedRef<FJsonObject>& Object);
	/** Null when the section is missing or isn't valid JSON. */
	TSharedPtr<FJsonObject> GetSection(FName Id, int32* OutVersion = nullptr) const;
	bool HasSection(FName Id) const { return Sections.Contains(Id); }

	void SetNewGameRequest(const FTricityNewGameRequest& Request);
	bool GetNewGameRequest(FTricityNewGameRequest& Out) const;
	bool IsNewGame() const { return Header.Kind == ETricitySaveKind::NewGame; }
};
