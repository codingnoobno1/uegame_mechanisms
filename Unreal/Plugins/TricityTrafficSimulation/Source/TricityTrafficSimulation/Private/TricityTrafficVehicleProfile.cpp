#include "TricityTrafficVehicleProfile.h"

FPrimaryAssetId UTricityTrafficVehicleProfile::GetPrimaryAssetId() const
{
    return FPrimaryAssetId(TEXT("TricityTrafficVehicleProfile"), ProfileId.IsNone() ? GetFName() : ProfileId);
}

TArray<FString> UTricityTrafficVehicleProfile::ValidateProfile() const
{
    TArray<FString> Out;
    if (ProfileId.IsNone()) Out.Add(TEXT("ProfileId must be stable and non-empty."));
    if (ActorClass.IsNull()) Out.Add(TEXT("ActorClass is required."));
    if (LengthM <= 0.0f || WidthM <= 0.0f) Out.Add(TEXT("Vehicle dimensions must be positive."));
    if (EmergencyBrakingMps2 < ComfortableBrakingMps2) Out.Add(TEXT("Emergency braking must be at least comfortable braking."));
    if (SpawnWeight < 0.0f) Out.Add(TEXT("SpawnWeight cannot be negative."));
    return Out;
}
