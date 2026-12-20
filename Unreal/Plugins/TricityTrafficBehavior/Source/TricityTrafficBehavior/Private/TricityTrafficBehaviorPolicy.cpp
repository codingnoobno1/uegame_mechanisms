#include "TricityTrafficBehaviorPolicy.h"

bool TricityTrafficBehaviorShouldDespawnEphemeral(const FTricityTrafficEphemeralDespawnInput& Input)
{
    if (Input.bPinned) return false;
    if (Input.DistanceToFocusM <= Input.RetentionRadiusM) return false;
    if (Input.bInPlayerView) return false;
    const float GraceEnd = Input.LastSeenWorldTime + Input.ViewGraceSeconds;
    if (Input.WorldTime <= GraceEnd) return false;
  return Input.DistanceToFocusM >= Input.DespawnRadiusM;
}

ETricityTrafficEphemeralTier TricityTrafficBehaviorClassifyDistanceTier(float DistanceM, float RetentionRadiusM, float DespawnRadiusM)
{
    if (DistanceM <= RetentionRadiusM) return ETricityTrafficEphemeralTier::InsideRetention;
    if (DistanceM >= DespawnRadiusM) return ETricityTrafficEphemeralTier::BeyondDespawn;
    return ETricityTrafficEphemeralTier::SpawnAnnulus;
}

bool TricityTrafficBehaviorIsInAnnulus(float DistanceM, float SpawnMinRadiusM, float SpawnMaxRadiusM)
{
    const float MinR = FMath::Min(SpawnMinRadiusM, SpawnMaxRadiusM);
    const float MaxR = FMath::Max(SpawnMinRadiusM, SpawnMaxRadiusM);
    return DistanceM >= MinR && DistanceM <= MaxR;
}

bool TricityTrafficBehaviorIsActorInView(
    const FVector& CameraLocation,
    const FVector& CameraForward,
    const FVector& TargetLocation,
    float MaxDistanceM,
    float HalfAngleDegrees)
{
    const FVector ToTarget = TargetLocation - CameraLocation;
    const float DistCm = ToTarget.Size2D();
    if (DistCm <= KINDA_SMALL_NUMBER || DistCm > FMath::Max(1.0f, MaxDistanceM) * 100.0f) return false;
    const FVector FlatForward = CameraForward.GetSafeNormal2D();
    const FVector FlatToTarget = ToTarget.GetSafeNormal2D();
    if (FlatForward.IsNearlyZero() || FlatToTarget.IsNearlyZero()) return false;
    const float Dot = FVector::DotProduct(FlatForward, FlatToTarget);
    const float MinDot = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(HalfAngleDegrees, 1.0f, 89.0f)));
    return Dot >= MinDot;
}