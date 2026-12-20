#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TricityInteriorPersistence.generated.h"

/** Key/value state of one unit (doors, ownership, moved props). Shared by its remote and physical copies. */
USTRUCT(BlueprintType)
struct TRICITYINTERIORV3_API FTricityUnitPersistentState
{
	GENERATED_BODY()

	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Tricity|InteriorV3") int32 Revision = 0;
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "Tricity|InteriorV3") TMap<FName, FString> Values;
};

UCLASS()
class TRICITYINTERIORV3_API UTricityInteriorSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	UPROPERTY(SaveGame) int32 Version = 1;
	/** Key "<BuildingId>/<UnitId>". */
	UPROPERTY(SaveGame) TMap<FString, FTricityUnitPersistentState> Units;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FTricityUnitValueChanged, FName, BuildingId, FName, UnitId, FName, Key);

/**
 * Interior state independent of loaded actors (doc 01 §5). Lives in the game instance, so it survives map travel.
 * Unit content reads it when its instance becomes Ready (OnUnitReady) and writes through SetValue.
 * The transition state itself is not saved: loading a save restores the last stable pose.
 */
UCLASS()
class TRICITYINTERIORV3_API UTricityInteriorPersistenceSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Tricity|InteriorV3")
	void SetValue(FName BuildingId, FName UnitId, FName Key, const FString& Value);

	UFUNCTION(BlueprintPure, Category = "Tricity|InteriorV3")
	bool GetValue(FName BuildingId, FName UnitId, FName Key, FString& OutValue) const;

	const FTricityUnitPersistentState* GetUnitState(FName BuildingId, FName UnitId) const;

	UFUNCTION(BlueprintCallable, Category = "Tricity|InteriorV3")
	bool SaveToSlot(const FString& SlotName = TEXT("TricityInteriorV3"), int32 UserIndex = 0);

	UFUNCTION(BlueprintCallable, Category = "Tricity|InteriorV3")
	bool LoadFromSlot(const FString& SlotName = TEXT("TricityInteriorV3"), int32 UserIndex = 0);

	UPROPERTY(BlueprintAssignable, Category = "Tricity|InteriorV3")
	FTricityUnitValueChanged OnUnitValueChanged;

	static FString MakeKey(FName BuildingId, FName UnitId) { return BuildingId.ToString() + TEXT("/") + UnitId.ToString(); }

private:
	UPROPERTY(Transient)
	TMap<FString, FTricityUnitPersistentState> Units;
};
