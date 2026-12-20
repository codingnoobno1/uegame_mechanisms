#include "TricityHighwaysSettings.h"

UTricityHighwaysSettings::UTricityHighwaysSettings()
{
}

void UTricityHighwaysSettings::FindBindingsForMap(const FString& ShortMapName, TArray<FTricityMapCorridorBinding>& OutBindings) const
{
	OutBindings.Reset();
	for (const FTricityMapCorridorBinding& Binding : MapCorridors)
	{
		if (!Binding.bEnabled || Binding.PackageAsset.IsNull())
		{
			continue;
		}
		if (Binding.MapName == TEXT("*") || Binding.MapName.Equals(ShortMapName, ESearchCase::IgnoreCase))
		{
			OutBindings.Add(Binding);
		}
	}
}
