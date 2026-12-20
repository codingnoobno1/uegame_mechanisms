#include "TricityNpcProfile.h"

FPrimaryAssetId UTricityNpcProfile::GetPrimaryAssetId() const
{
    return FPrimaryAssetId(TEXT("TricityNpcProfile"), ProfileId.IsNone() ? GetFName() : ProfileId);
}

bool UTricityNpcProfile::IsMinorProfile() const
{
    return !AllowedAgeBands.IsEmpty() && AllowedAgeBands.ContainsByPredicate([](ETricityAgeBand A) { return A == ETricityAgeBand::Child || A == ETricityAgeBand::Teen; });
}

TArray<FString> UTricityNpcProfile::ValidateProfile() const
{
    TArray<FString> Out;
    if (ProfileId.IsNone()) Out.Add(TEXT("ProfileId is required."));
    if (AllowedAgeBands.IsEmpty()) Out.Add(TEXT("At least one allowed age band is required."));
    if (CharacterClasses.IsEmpty()) Out.Add(TEXT("At least one character class is required."));
    const bool bContainsMinor = IsMinorProfile();
    if (bContainsMinor && bAllowsAdultBehavior) Out.Add(TEXT("Minor-capable profiles cannot enable adult behavior."));
    for (const FTricityNpcUtilityBehavior& B : Behaviors)
    {
        if (bContainsMinor && B.bAdultOnly) Out.Add(TEXT("Minor-capable profile contains an adult-only behavior."));
        if (B.bIllegal && !bAllowsIllegalBehavior) Out.Add(TEXT("Illegal behavior exists but is not explicitly enabled."));
    }
    if (!Demographics.SourceCitation.IsEmpty() && Demographics.DatasetId.IsNone()) Out.Add(TEXT("Cited demographics require a DatasetId."));
    return Out;
}
