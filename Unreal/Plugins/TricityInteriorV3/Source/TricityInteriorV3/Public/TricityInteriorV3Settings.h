#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "TricityInteriorV3Settings.generated.h"

class UTricityBuildingConfigAsset;

/** Which building configs a map loads. Files are project-relative JSON paths (e.g. Content/Tricity_UT/Data/InteriorV3/MAR_T2.json). */
USTRUCT()
struct TRICITYINTERIORV3_API FTricityInteriorV3MapBinding
{
	GENERATED_BODY()

	/** Short map name, e.g. LV_Tricity_World. */
	UPROPERTY(EditAnywhere, Config, Category = "Tricity|InteriorV3") FString MapName;
	UPROPERTY(EditAnywhere, Config, Category = "Tricity|InteriorV3") TArray<FString> BuildingFiles;
	UPROPERTY(EditAnywhere, Config, Category = "Tricity|InteriorV3") TArray<FString> TemplateLibraryFiles;
	UPROPERTY(EditAnywhere, Config, Category = "Tricity|InteriorV3") TArray<TSoftObjectPtr<UTricityBuildingConfigAsset>> BuildingAssets;
};

/** Per View Distance quality (0 low .. 3 epic). PROPOSED values, REQUIRES BENCHMARK. Required collision never scales. */
USTRUCT()
struct TRICITYINTERIORV3_API FTricityInteriorV3QualityBudget
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Config, Category = "Tricity|InteriorV3") int32 MaxPreparedUnits = 3;
	UPROPERTY(EditAnywhere, Config, Category = "Tricity|InteriorV3") int32 NearbyDetailedFloors = 2;
	/** Multiplies the building's tower radius, clamped to [0.6, 1.25]. */
	UPROPERTY(EditAnywhere, Config, Category = "Tricity|InteriorV3") float TowerRadiusScale = 1.f;
};

/** Project settings: Game > Tricity Interior V3 ([/Script/TricityInteriorV3.TricityInteriorV3Settings] in DefaultGame.ini). */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Tricity Interior V3"))
class TRICITYINTERIORV3_API UTricityInteriorV3Settings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UTricityInteriorV3Settings();

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** Master switch. The cvar tiv3.Enable (-1 = use this, 0 = off, 1 = on) overrides it. */
	UPROPERTY(EditAnywhere, Config, Category = "Rollout") bool bEnabled = false;
	/** Only buildings whose GMADA tile names one of these submaps become active (e.g. MOH-82A). Empty = all. */
	UPROPERTY(EditAnywhere, Config, Category = "Rollout") TArray<FName> EnabledSubmaps;
	UPROPERTY(EditAnywhere, Config, Category = "Rollout") TArray<FTricityInteriorV3MapBinding> MapBindings;

	/** Remote vault: where remote unit copies are placed. Remote placement is refused until this is configured. */
	UPROPERTY(EditAnywhere, Config, Category = "Vault") bool bVaultConfigured = false;
	UPROPERTY(EditAnywhere, Config, Category = "Vault") FVector VaultOriginCm = FVector::ZeroVector;
	/** Spacing between vault slots (cm, along +X). Must exceed the largest unit. */
	UPROPERTY(EditAnywhere, Config, Category = "Vault") float VaultSpacingCm = 5000.f;
	UPROPERTY(EditAnywhere, Config, Category = "Vault") int32 VaultSlots = 8;

	UPROPERTY(EditAnywhere, Config, Category = "Streaming") TArray<FName> DefaultTowerGrids;
	/** Landing reservation base radius (cm) before fall drift. */
	UPROPERTY(EditAnywhere, Config, Category = "Streaming") float LandingBaseRadiusCm = 6000.f;
	UPROPERTY(EditAnywhere, Config, Category = "Streaming") float UnitLoadTimeoutSeconds = 25.f;
	/** Reservations and holds outlive the state that needed them by this long. */
	UPROPERTY(EditAnywhere, Config, Category = "Streaming") float ReleaseGraceSeconds = 3.f;
	/** Floor change hysteresis (cm) for the floor policy. */
	UPROPERTY(EditAnywhere, Config, Category = "Streaming") float FloorHysteresisCm = 60.f;
	UPROPERTY(EditAnywhere, Config, Category = "Streaming") TArray<FTricityInteriorV3QualityBudget> QualityBudgets;

	UPROPERTY(EditAnywhere, Config, Category = "Transition") float DestinationTimeoutSeconds = 20.f;
	UPROPERTY(EditAnywhere, Config, Category = "Transition") int32 ValidationRetries = 3;
	UPROPERTY(EditAnywhere, Config, Category = "Transition") float ValidationRetrySeconds = 0.25f;
	/** Max distance (cm) between the requested and actual pose after a transfer. */
	UPROPERTY(EditAnywhere, Config, Category = "Transition") float RelocationToleranceCm = 50.f;
	UPROPERTY(EditAnywhere, Config, Category = "Transition") float GroundedConfirmSeconds = 1.5f;
	UPROPERTY(EditAnywhere, Config, Category = "Transition") float AirborneTimeoutSeconds = 30.f;
	/** Below the landing floor by this much = fell through the world -> Recovering. */
	UPROPERTY(EditAnywhere, Config, Category = "Transition") float KillZMarginCm = 5000.f;
	UPROPERTY(EditAnywhere, Config, Category = "Transition") float SafePoseIntervalSeconds = 0.5f;

	UPROPERTY(EditAnywhere, Config, Category = "Budget") float RamPressureFraction = 0.85f;
	UPROPERTY(EditAnywhere, Config, Category = "Budget") float TextureMemorySoftCapMB = 6500.f;

	static const UTricityInteriorV3Settings* Get() { return GetDefault<UTricityInteriorV3Settings>(); }
	/** Settings + cvar. */
	static bool IsFeatureEnabled();
	const FTricityInteriorV3MapBinding* FindBinding(const FString& ShortMapName) const;
	FTricityInteriorV3QualityBudget GetQualityBudget(int32 ViewDistanceQuality) const;
	TArray<FName> ResolveTowerGrids(const TArray<FName>& BuildingGrids) const;
};
