#include "GMADADeveloperSettings.h"

UGMADADeveloperSettings::UGMADADeveloperSettings()
{
}

FName UGMADADeveloperSettings::GetCategoryName() const
{
	return TEXT("GMADA");
}

const FGMADAMapProfileBinding* UGMADADeveloperSettings::FindBinding(const FString& ShortMapName) const
{
	for (const FGMADAMapProfileBinding& Binding : MapProfiles)
	{
		if (!Binding.MapName.IsEmpty() && Binding.MapName.Equals(ShortMapName, ESearchCase::IgnoreCase))
		{
			return &Binding;
		}
	}
	return nullptr;
}
