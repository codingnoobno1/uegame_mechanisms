#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "TricityFarFieldSettings.generated.h"

class UMaterialInterface;
class UTricityFarFieldData;
class UWorld;

USTRUCT()
struct TRICITYFARFIELD_API FTricityFarFieldMapEntry
{
	GENERATED_BODY()

	UPROPERTY(Config, EditAnywhere, Category = "FarField")
	TSoftObjectPtr<UWorld> Map;

	UPROPERTY(Config, EditAnywhere, Category = "FarField")
	TSoftObjectPtr<UTricityFarFieldData> Data;
};

/**
 * [/Script/TricityFarField.TricityFarFieldSettings] in DefaultGame.ini.
 * A map without an entry gets no far field, so the plugin does nothing until a map is listed.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Tricity Far Field"))
class TRICITYFARFIELD_API UTricityFarFieldSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UPROPERTY(Config, EditAnywhere, Category = "Maps")
	TArray<FTricityFarFieldMapEntry> Maps;

	/** A building is drawn while its bounds cover at least this share of the screen height. tff.ScreenSize overrides. */
	UPROPERTY(Config, EditAnywhere, Category = "Distance", meta = (ClampMin = "0.0005", ClampMax = "0.1"))
	float ScreenSize = 0.006f;

	/** Field of view the cut distance is computed for. */
	UPROPERTY(Config, EditAnywhere, Category = "Distance", meta = (ClampMin = "30", ClampMax = "120"))
	float AssumedFieldOfViewDegrees = 90.f;

	/** Cut distances are clamped to this range (metres). */
	UPROPERTY(Config, EditAnywhere, Category = "Distance")
	float MinCutDistanceM = 1000.f;

	UPROPERTY(Config, EditAnywhere, Category = "Distance")
	float MaxCutDistanceM = 15000.f;

	/** Cells must stay Activated this long before a proxy hides. tff.ConfirmSeconds overrides. */
	UPROPERTY(Config, EditAnywhere, Category = "Swap", meta = (ClampMin = "0"))
	float ConfirmSeconds = 0.5f;

	/** Far proxies cast shadows. Off: distant shadows come from virtual shadow maps or distance fields. */
	UPROPERTY(Config, EditAnywhere, Category = "Look")
	bool bCastShadows = false;

	/** Material for box proxies. Empty uses /Engine/BasicShapes/BasicShapeMaterial. */
	UPROPERTY(Config, EditAnywhere, Category = "Look")
	TSoftObjectPtr<UMaterialInterface> BoxMaterial;

	/** Distinct meshes the far field may hold resident; sets beyond it are dropped and counted. */
	UPROPERTY(Config, EditAnywhere, Category = "Budget", meta = (ClampMin = "1"))
	int32 MaxDistinctMeshes = 4000;

	virtual FName GetCategoryName() const override { return TEXT("Plugins"); }
};
