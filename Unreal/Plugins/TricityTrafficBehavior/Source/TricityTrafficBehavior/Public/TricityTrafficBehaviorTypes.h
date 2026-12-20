#pragma once

#include "CoreMinimal.h"
#include "TricityTrafficBehaviorTypes.generated.h"

class UTricityTrafficVehicleProfile;
class UTricityTrafficAgentComponent;

UENUM(BlueprintType)
enum class ETricityTrafficEphemeralTier : uint8
{
    InsideRetention,
    SpawnAnnulus,
    BeyondDespawn,
    Unknown
};

USTRUCT(BlueprintType)
struct TRICITYTRAFFICBEHAVIOR_API FTricityTrafficBehaviorZoneSettings
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zones", meta=(ClampMin="20")) float SpawnMinRadiusM = 80.0f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zones", meta=(ClampMin="30")) float SpawnMaxRadiusM = 220.0f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zones", meta=(ClampMin="50")) float RetentionRadiusM = 280.0f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zones", meta=(ClampMin="100")) float DespawnRadiusM = 420.0f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zones", meta=(ClampMin="5")) float ViewMaxDistanceM = 180.0f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zones", meta=(ClampMin="5", ClampMax="89")) float ViewHalfAngleDegrees = 55.0f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Zones", meta=(ClampMin="0")) float ViewGraceSeconds = 6.0f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Density", meta=(ClampMin="0")) int32 TargetVehicleCount = 28;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Density", meta=(ClampMin="0.2")) float SpawnIntervalSeconds = 0.75f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Density", meta=(ClampMin="1")) int32 MaxSpawnAttemptsPerTick = 4;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Density", meta=(ClampMin="5")) float MinimumSpawnClearanceM = 14.0f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Rules") bool bFollowLeader = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Rules") bool bRespectSignals = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Rules", meta=(ClampMin="0.1", ClampMax="1.5")) float SpeedLimitMultiplier = 1.0f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Rules", meta=(ClampMin="0.25", ClampMax="3.0")) float HeadwayMultiplier = 1.0f;
};

USTRUCT(BlueprintType)
struct TRICITYTRAFFICBEHAVIOR_API FTricityTrafficEphemeralVehicleRecord
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly) int32 EphemeralId = INDEX_NONE;
    UPROPERTY(BlueprintReadOnly) TObjectPtr<AActor> Vehicle = nullptr;
    UPROPERTY(BlueprintReadOnly) TObjectPtr<UTricityTrafficAgentComponent> Agent = nullptr;
    UPROPERTY(BlueprintReadOnly) float SpawnWorldTime = 0.0f;
    UPROPERTY(BlueprintReadOnly) float LastSeenWorldTime = 0.0f;
    UPROPERTY(BlueprintReadOnly) bool bPinned = false;
    UPROPERTY(BlueprintReadOnly) bool bInPlayerView = false;
    UPROPERTY(BlueprintReadOnly) float DistanceToFocusM = 0.0f;
    UPROPERTY(BlueprintReadOnly) ETricityTrafficEphemeralTier DistanceTier = ETricityTrafficEphemeralTier::Unknown;
};

USTRUCT(BlueprintType)
struct TRICITYTRAFFICBEHAVIOR_API FTricityTrafficBehaviorSpawnCandidate
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly) FVector WorldLocation = FVector::ZeroVector;
    UPROPERTY(BlueprintReadOnly) FName LaneId = NAME_None;
    UPROPERTY(BlueprintReadOnly) float DistanceAlongLaneM = 0.0f;
    UPROPERTY(BlueprintReadOnly) float DistanceToFocusM = 0.0f;
};

struct TRICITYTRAFFICBEHAVIOR_API FTricityTrafficEphemeralDespawnInput
{
    bool bPinned = false;
    bool bInPlayerView = false;
    float DistanceToFocusM = 0.0f;
    float RetentionRadiusM = 280.0f;
    float DespawnRadiusM = 420.0f;
    float WorldTime = 0.0f;
    float LastSeenWorldTime = 0.0f;
    float ViewGraceSeconds = 6.0f;
};

/** Pure GTA retention rule: eligible for permanent despawn once out of sight past grace. */
TRICITYTRAFFICBEHAVIOR_API bool TricityTrafficBehaviorShouldDespawnEphemeral(const FTricityTrafficEphemeralDespawnInput& Input);

TRICITYTRAFFICBEHAVIOR_API ETricityTrafficEphemeralTier TricityTrafficBehaviorClassifyDistanceTier(float DistanceM, float RetentionRadiusM, float DespawnRadiusM);

TRICITYTRAFFICBEHAVIOR_API bool TricityTrafficBehaviorIsInAnnulus(float DistanceM, float SpawnMinRadiusM, float SpawnMaxRadiusM);