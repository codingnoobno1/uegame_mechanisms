#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "TricityHighwayPackageFactory.generated.h"

class UTricityCorridorPackage;

/**
 * Editor utility library callable from Python/Commandlets to create, populate, validate, and save
 * cooked UTricityCorridorPackage PrimaryDataAssets from offline Road Factory V4 highway corridor manifests.
 */
UCLASS()
class TRICITYHIGHWAYSEDITOR_API UTricityHighwayPackageFactory : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Build or update a UTricityCorridorPackage asset at AssetPackagePath (e.g. "/Game/Tricity_UT/Highways/Packages/DA_HWY_Pilot_2km")
	 * from a compiled corridor package JSON ("tricity-corridor-package-v1") whose mesh references point to already-imported
	 * UStaticMesh assets. Saves the DataAsset cleanly and returns it (nullptr on validation failure).
	 */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Highways|Editor", meta = (DevelopmentOnly))
	static UTricityCorridorPackage* BuildOrUpdateCorridorPackageFromJson(
		const FString& CorridorJsonPath,
		const FString& AssetPackagePath,
		FString& OutReport);

	/**
	 * Ultra-fast C++ batch cooker for highway corridor chunk StaticMeshes from mesh_import_manifest.json.
	 * Sets DistanceFieldResolutionScale = 0 BEFORE the first StaticMesh::Build (50x faster than Python GeometryScript,
	 * zero sparse distance-field build overhead, full-precision UVs, ComplexAsSimple single-sided collision on Col chunks).
	 * Returns number of static meshes cooked (>= 0), or -1 on error.
	 */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Highways|Editor", meta = (DevelopmentOnly))
	static int32 ImportStaticMeshesFastFromManifest(
		const FString& ManifestJsonPath,
		const TMap<FString, UMaterialInterface*>& MaterialMap,
		bool bForceOverwrite,
		FString& OutReport);
};
