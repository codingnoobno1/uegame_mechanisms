#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "TricityHighwaysSettings.generated.h"

/** Config binding associating one map with one independently registered highway corridor package. */
USTRUCT(BlueprintType)
struct TRICITYHIGHWAYS_API FTricityMapCorridorBinding
{
	GENERATED_BODY()

	/** Short map name without PIE prefix (e.g. LV_Tricity_FreeRoam_Arcade_Shivalik). "*" matches any outdoor map. */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Highways")
	FString MapName;

	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Highways")
	FName CorridorId = NAME_None;

	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Highways", meta = (AllowedClasses = "/Script/TricityHighways.TricityCorridorPackage"))
	FSoftObjectPath PackageAsset;

	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Highways")
	bool bEnabled = true;
};

/** Tuning parameters for speed-aware, direction-aware, collision-first RLOD0-RLOD4 highway streaming. */
USTRUCT(BlueprintType)
struct TRICITYHIGHWAYS_API FTricityHighwayStreamingPolicy
{
	GENERATED_BODY()

	/** Collision predictive lookahead time along the travel direction (seconds). */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Collision", meta = (ClampMin = "1.0", ClampMax = "30.0"))
	float CollisionLookaheadSeconds = 8.0f;

	/** Minimum forward collision lookahead distance ahead of a streaming source (metres). */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Collision", meta = (ClampMin = "100.0", ClampMax = "2000.0"))
	float CollisionMinAheadM = 350.0f;

	/** Maximum forward collision lookahead distance at high highway speed (metres). */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Collision", meta = (ClampMin = "300.0", ClampMax = "3000.0"))
	float CollisionMaxAheadM = 1200.0f;

	/** Collision retention distance behind the streaming source (metres). */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Collision", meta = (ClampMin = "50.0", ClampMax = "600.0"))
	float CollisionBehindM = 200.0f;

	/** Lateral collision capture radius around off-corridor or parallel service-road sources (metres). */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Collision", meta = (ClampMin = "40.0", ClampMax = "500.0"))
	float CollisionLateralRadiusM = 200.0f;

	/** Safety lock radius around a streaming source within which collision may NEVER be unloaded (metres). */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Collision", meta = (ClampMin = "50.0", ClampMax = "400.0"))
	float CollisionLockRadiusM = 150.0f;

	/** RLOD0 full detail maximum distance (metres). */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "RLOD")
	float RLOD0MaxDistanceM = 220.0f;

	/** RLOD1 simplified maximum distance (metres). */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "RLOD")
	float RLOD1MaxDistanceM = 550.0f;

	/** RLOD2 coarse 500 m merged ribbon maximum distance (metres). */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "RLOD")
	float RLOD2MaxDistanceM = 1600.0f;

	/** RLOD3 merged 2 km district corridor ribbon maximum distance (metres). */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "RLOD")
	float RLOD3MaxDistanceM = 5500.0f;

	/** RLOD4 horizon corridor ribbon maximum distance (metres). */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "RLOD")
	float RLOD4MaxDistanceM = 25000.0f;

	/** Extra forward visual extension scaled by speed (seconds) so RLOD0/1 pre-warms ahead of fast vehicles. */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "RLOD")
	float VisualLookaheadSeconds = 3.5f;

	/** Distance hysteresis margin (metres) before demoting a finer RLOD to a coarser RLOD. */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "RLOD")
	float HysteresisMarginM = 35.0f;

	/** Seconds a chunk cools down after demand drops before returning components to the pool. */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Streaming")
	float UnloadCooldownSeconds = 3.0f;

	/** Maximum simultaneous async FStreamableManager requests in flight. */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Streaming", meta = (ClampMin = "2", ClampMax = "64"))
	int32 MaxConcurrentAsyncLoads = 16;

	/** Minimum interval between full residency evaluations (seconds); 0.05 = 20 Hz. */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Streaming", meta = (ClampMin = "0.01", ClampMax = "0.5"))
	float EvaluationIntervalSeconds = 0.05f;

	/** Component pool initial capacities per corridor manager. */
	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Pooling")
	int32 InitialCollisionPoolSize = 36;

	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Pooling")
	int32 InitialVisualPoolSize = 64;

	UPROPERTY(config, EditAnywhere, BlueprintReadWrite, Category = "Pooling")
	int32 InitialHismPoolSize = 24;
};

UCLASS(config = Game, defaultconfig, meta = (DisplayName = "Tricity Highways"))
class TRICITYHIGHWAYS_API UTricityHighwaysSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UTricityHighwaysSettings();

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	UPROPERTY(config, EditAnywhere, Category = "Corridors")
	TArray<FTricityMapCorridorBinding> MapCorridors;

	UPROPERTY(config, EditAnywhere, Category = "Streaming")
	FTricityHighwayStreamingPolicy StreamingPolicy;

	void FindBindingsForMap(const FString& ShortMapName, TArray<FTricityMapCorridorBinding>& OutBindings) const;
};
