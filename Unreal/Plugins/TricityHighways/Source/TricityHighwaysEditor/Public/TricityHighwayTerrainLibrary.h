#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "TricityHighwayTerrainLibrary.generated.h"

class ALandscape;

/**
 * Non-destructive, reversible live-landscape terrain modification library for highway corridors.
 *
 * Key safety guarantees:
 *   1. NEVER reimports an original .r16 heightmap.
 *   2. Samples the LIVE heightmap directly inside the loaded World Partition level (preserving all
 *      prior in-place edits such as Sukhna lake-edge and RoadRepair_v001).
 *   3. Saves a complete per-vertex reversible undo snapshot before writing any delta so any corridor's
 *      terrain modification can be cleanly verified or reverted bit-for-bit.
 *   4. Supports hard exclusion boxes (ENU metres) so protected areas like Sukhna lake-edge or
 *      RoadRepair_v001 can never be modified even accidentally.
 */
UCLASS()
class TRICITYHIGHWAYSEDITOR_API UTricityHighwayTerrainLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Sample live landscape world Z heights (in cm) at a list of Unreal world XY points (cm).
	 * Streaming proxies covering the points must be loaded. OutHeightsCm is set to -1e9 where unavailable.
	 * Returns count of successfully sampled points.
	 */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Highways|Terrain", meta = (DevelopmentOnly))
	static int32 SampleLiveLandscapeHeights(
		ALandscape* Landscape,
		const TArray<FVector2D>& WorldXYCm,
		TArray<double>& OutHeightsCm);

	/**
	 * Apply a non-destructive relative height-delta patch JSON to a live landscape.
	 * Patch JSON schema ("tricity-highway-terrain-delta-v1"):
	 *   {
	 *     "corridor_id": "...",
	 *     "protected_boxes_enu_m": [[x0, y0, x1, y1], ...],
	 *     "edits": [
	 *       {"vx": int, "vy": int, "mode": "delta_cm"|"target_below_cm"|"lower_only_cm", "value_cm": float},
	 *       ...
	 *     ]
	 *   }
	 * Before mutating any vertex, writes exact pre-edit (vx, vy, old_u16, new_u16) records to ReversibleBackupJsonPath.
	 * When bVerifyOnly=true, writes nothing and returns count of vertices not matching expected target/delta (0 = verified).
	 * Returns count of changed vertices (>= 0), or negative error code (-1 bad input, -2 proxy not loaded, -3 protected box violation).
	 */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Highways|Terrain", meta = (DevelopmentOnly))
	static int32 ApplyRelativeTerrainDeltaPatch(
		ALandscape* Landscape,
		const FString& DeltaPatchJsonPath,
		const FString& ReversibleBackupJsonPath,
		bool bVerifyOnly = false);

	/**
	 * Bit-exact reversal of a previously applied ApplyRelativeTerrainDeltaPatch call using its saved backup JSON.
	 * Returns count of restored vertices (>= 0), or negative error code.
	 */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Highways|Terrain", meta = (DevelopmentOnly))
	static int32 RevertTerrainDeltaPatch(
		ALandscape* Landscape,
		const FString& ReversibleBackupJsonPath);
};
