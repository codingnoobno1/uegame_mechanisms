#include "TricityInteriorPersistence.h"

#include "Kismet/GameplayStatics.h"
#include "TricityInteriorV3Types.h"

void UTricityInteriorPersistenceSubsystem::SetValue(FName BuildingId, FName UnitId, FName Key, const FString& Value)
{
	FTricityUnitPersistentState& State = Units.FindOrAdd(MakeKey(BuildingId, UnitId));
	FString& Slot = State.Values.FindOrAdd(Key);
	if (Slot == Value)
	{
		return;
	}
	Slot = Value;
	++State.Revision;
	OnUnitValueChanged.Broadcast(BuildingId, UnitId, Key);
}

bool UTricityInteriorPersistenceSubsystem::GetValue(FName BuildingId, FName UnitId, FName Key, FString& OutValue) const
{
	const FTricityUnitPersistentState* State = Units.Find(MakeKey(BuildingId, UnitId));
	const FString* Found = State ? State->Values.Find(Key) : nullptr;
	if (!Found)
	{
		return false;
	}
	OutValue = *Found;
	return true;
}

const FTricityUnitPersistentState* UTricityInteriorPersistenceSubsystem::GetUnitState(FName BuildingId, FName UnitId) const
{
	return Units.Find(MakeKey(BuildingId, UnitId));
}

bool UTricityInteriorPersistenceSubsystem::SaveToSlot(const FString& SlotName, int32 UserIndex)
{
	UTricityInteriorSaveGame* Save = Cast<UTricityInteriorSaveGame>(UGameplayStatics::CreateSaveGameObject(UTricityInteriorSaveGame::StaticClass()));
	if (!Save)
	{
		return false;
	}
	Save->Units = Units;
	const bool bOk = UGameplayStatics::SaveGameToSlot(Save, SlotName, UserIndex);
	UE_LOG(LogTricityInteriorV3, Display, TEXT("[TIV3] saved %d unit states to %s: %s"), Units.Num(), *SlotName, bOk ? TEXT("ok") : TEXT("FAILED"));
	return bOk;
}

bool UTricityInteriorPersistenceSubsystem::LoadFromSlot(const FString& SlotName, int32 UserIndex)
{
	if (!UGameplayStatics::DoesSaveGameExist(SlotName, UserIndex))
	{
		return false;
	}
	const UTricityInteriorSaveGame* Save = Cast<UTricityInteriorSaveGame>(UGameplayStatics::LoadGameFromSlot(SlotName, UserIndex));
	if (!Save || Save->Version != 1)
	{
		UE_LOG(LogTricityInteriorV3, Warning, TEXT("[TIV3] save %s missing or unsupported version"), *SlotName);
		return false;
	}
	Units = Save->Units;
	UE_LOG(LogTricityInteriorV3, Display, TEXT("[TIV3] loaded %d unit states from %s"), Units.Num(), *SlotName);
	return true;
}
