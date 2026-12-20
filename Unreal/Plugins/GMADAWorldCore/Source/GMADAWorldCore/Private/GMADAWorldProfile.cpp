#include "GMADAWorldProfile.h"

#include "GMADAProjectedFrame.h"
#include "Misc/Paths.h"

bool UGMADAWorldProfile::ResolveBindings(FName& OutStatus) const
{
	if (ProfileId.IsNone())
	{
		OutStatus = TEXT("GMADA-PROFILE-EMPTY");
		return false;
	}
	if (RegistryFile.IsEmpty())
	{
		OutStatus = TEXT("GMADA-PROFILE-NO-REGISTRY");
		return false;
	}
	if (ExpectedRevision.IsEmpty())
	{
		OutStatus = TEXT("GMADA-PROFILE-NO-REVISION");
		return false;
	}
	FGMADAProjectedFrame Frame;
	Frame.OriginMetres = FVector3d(OriginEastingMetres, OriginNorthingMetres, 0.0);
	Frame.UtmZone = UtmZone;
	Frame.bNorthernHemisphere = bNorthernHemisphere;
	if (!Frame.IsValid())
	{
		OutStatus = TEXT("GMADA-PROFILE-BAD-FRAME");
		return false;
	}
	OutStatus = TEXT("GMADA-PROFILE-OK");
	return true;
}

namespace
{
	FString ProjectFullPath(const FString& File)
	{
		if (File.IsEmpty())
		{
			return FString();
		}
		return FPaths::IsRelative(File)
			? FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), File))
			: File;
	}
}

FString UGMADAWorldProfile::GetRegistryFullPath() const
{
	return ProjectFullPath(RegistryFile);
}

FString UGMADAWorldProfile::GetProfilesFullPath() const
{
	return ProjectFullPath(ProfilesFile);
}

FString UGMADAWorldProfile::GetTilesFullPath() const
{
	return ProjectFullPath(TilesFile);
}
