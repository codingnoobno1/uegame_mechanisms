#include "TricitySaveTypes.h"

#define LOCTEXT_NAMESPACE "TricitySave"

FString TricitySaveSlots::Manual(int32 Index)
{
	return FString::Printf(TEXT("manual_%02d"), FMath::Max(1, Index));
}

FString TricitySaveSlots::Auto(int32 Index)
{
	return FString::Printf(TEXT("auto_%d"), FMath::Max(1, Index));
}

bool TricitySaveSlots::IsValidSlotName(const FString& Name)
{
	if (Name.IsEmpty() || Name.Len() > 32)
	{
		return false;
	}
	for (int32 i = 0; i < Name.Len(); ++i)
	{
		const TCHAR C = Name[i];
		if (!((C >= TEXT('a') && C <= TEXT('z')) || (C >= TEXT('0') && C <= TEXT('9')) || C == TEXT('_')))
		{
			return false;
		}
	}
	return true;
}

FString TricitySaveSlots::PickAutoSlot(const TArray<FTricitySlotInfo>& Existing, int32 AutoSlotCount)
{
	const int32 Count = FMath::Max(1, AutoSlotCount);
	FString Oldest;
	FDateTime OldestTime = FDateTime::MaxValue();
	for (int32 i = 1; i <= Count; ++i)
	{
		const FString Name = Auto(i);
		const FTricitySlotInfo* Info = Existing.FindByPredicate([&Name](const FTricitySlotInfo& S) { return S.SlotName == Name; });
		if (!Info || !Info->bValid)
		{
			return Name;
		}
		if (Info->Header.SavedAtUtc < OldestTime)
		{
			OldestTime = Info->Header.SavedAtUtc;
			Oldest = Name;
		}
	}
	return Oldest;
}

FText TricitySaveSlots::DescribeKind(ETricitySaveKind Kind)
{
	switch (Kind)
	{
	case ETricitySaveKind::Quick:      return LOCTEXT("KindQuick", "Quick save");
	case ETricitySaveKind::Auto:       return LOCTEXT("KindAuto", "Autosave");
	case ETricitySaveKind::Checkpoint: return LOCTEXT("KindCheckpoint", "Checkpoint");
	case ETricitySaveKind::NewGame:    return LOCTEXT("KindNewGame", "New game");
	default:                           return LOCTEXT("KindManual", "Save");
	}
}

#undef LOCTEXT_NAMESPACE
