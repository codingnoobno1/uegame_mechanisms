#include "TricityAudioCatalog.h"

FPrimaryAssetId UTricityAudioCatalog::GetPrimaryAssetId() const
{
	return FPrimaryAssetId(TEXT("TricityAudioCatalog"), CatalogId.IsNone() ? GetFName() : CatalogId);
}

bool UTricityAudioCatalog::FindEntry(ETricityAudioEvent Event, FTricityAudioEntry& OutEntry) const
{
	for (const FTricityAudioEntry& Entry : Entries)
	{
		if (Entry.Event == Event) { OutEntry = Entry; return true; }
	}
	return false;
}

TArray<FString> UTricityAudioCatalog::ValidateCatalog() const
{
	TArray<FString> Issues;
	TSet<ETricityAudioEvent> Seen;
	for (const FTricityAudioEntry& Entry : Entries)
	{
		if (Seen.Contains(Entry.Event)) Issues.Add(FString::Printf(TEXT("Duplicate event index %d"), static_cast<int32>(Entry.Event)));
		Seen.Add(Entry.Event);
		if (Entry.Sound.IsNull()) Issues.Add(FString::Printf(TEXT("Event index %d has no sound"), static_cast<int32>(Entry.Event)));
		if (Entry.bSpatial && Entry.MaxDistanceM <= 0.0f) Issues.Add(FString::Printf(TEXT("Spatial event index %d has no range"), static_cast<int32>(Entry.Event)));
	}
	return Issues;
}
