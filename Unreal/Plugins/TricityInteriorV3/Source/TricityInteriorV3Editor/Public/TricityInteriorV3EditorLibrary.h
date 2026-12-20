#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "TricityInteriorV3EditorLibrary.generated.h"

/**
 * Editor validation for Interior V3 (doc 01 §5, rollout R2/R3). Callable from Python:
 *   unreal.TricityInteriorV3EditorLibrary.validate_building_file(path, library_paths)
 *   unreal.TricityInteriorV3EditorLibrary.validate_template_level(level_path, bounds_min, bounds_max)
 *   unreal.TricityInteriorV3EditorLibrary.write_unit_transforms_csv(path, library_paths, world_location, world_yaw, csv_out)
 * All are read-only for assets; only the CSV/report files are written.
 */
UCLASS()
class TRICITYINTERIORV3EDITOR_API UTricityInteriorV3EditorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Parses + validates one building JSON with optional template libraries. Returns true with no errors. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|InteriorV3")
	static bool ValidateBuildingFile(const FString& BuildingJsonPath, const TArray<FString>& TemplateLibraryPaths, FString& OutReport);

	/**
	 * Loads a unit level (read-only) and checks: no directional/sky light, sky atmosphere, height fog, clouds or unbound
	 * post (doc 01 §10); an indoor exposure zone exists; colliding geometry stays inside the expected unit bounds
	 * (+50 cm). Component placement is computed from relative transforms (the level is not registered), so treat
	 * bounds findings as approximate.
	 */
	UFUNCTION(BlueprintCallable, Category = "Tricity|InteriorV3")
	static bool ValidateTemplateLevel(const FString& LevelObjectPath, FVector ExpectedBoundsMinCm, FVector ExpectedBoundsMaxCm, FString& OutReport);

	/** Writes every unit's building-frame and world transform for review (one row per unit and opening). */
	UFUNCTION(BlueprintCallable, Category = "Tricity|InteriorV3")
	static bool WriteUnitTransformsCsv(const FString& BuildingJsonPath, const TArray<FString>& TemplateLibraryPaths, FVector WorldLocationCm, float WorldYawDeg, const FString& CsvOutPath, FString& OutReport);
};
