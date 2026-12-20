#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "TricityFarFieldBuildLibrary.generated.h"

class UWorld;

USTRUCT(BlueprintType)
struct TRICITYFARFIELDEDITOR_API FTricityFarFieldBuildOptions
{
	GENERATED_BODY()

	/** Runtime grids whose actors become far-field groups. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FarField")
	TArray<FName> Grids = { TEXT("BuildingMainGrid") };

	/** Also harvest actors on the default grid (runtime grid None). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FarField")
	bool bIncludeDefaultGrid = false;

	/** Also harvest Level Instance actors (e.g. the Amity campus) whatever their grid, loading their level first. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FarField")
	bool bIncludeLevelInstances = true;

	/** Write <Map>_farfield_census.csv: every actor descriptor of the map by grid, class and source package. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FarField")
	bool bWriteCensus = true;

	/** A mesh whose last LOD has more triangles than this is drawn as a box of its bounds. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FarField")
	int32 MaxProxyTriangles = 1500;

	/** Parts smaller than this (bounds sphere radius, cm) are left out: props, lamps, signs. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FarField")
	float MinPartRadiusCm = 200.f;

	/** Content folder for the data asset; the asset is named <Map>_FarField. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FarField")
	FString OutputFolder = TEXT("/Game/Tricity_UT/FarField");

	/** Audit CSV path; empty writes Saved/TricityFarField/<Map>_farfield_audit.csv. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FarField")
	FString AuditCsvPath;

	/** False only writes the audit CSV. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "FarField")
	bool bSaveAsset = true;
};

USTRUCT(BlueprintType)
struct TRICITYFARFIELDEDITOR_API FTricityFarFieldBuildResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "FarField") bool bOk = false;
	UPROPERTY(BlueprintReadOnly, Category = "FarField") FString Message;
	UPROPERTY(BlueprintReadOnly, Category = "FarField") FString AssetPath;
	UPROPERTY(BlueprintReadOnly, Category = "FarField") FString AuditCsvPath;
	UPROPERTY(BlueprintReadOnly, Category = "FarField") int32 ActorsVisited = 0;
	UPROPERTY(BlueprintReadOnly, Category = "FarField") int32 Groups = 0;
	UPROPERTY(BlueprintReadOnly, Category = "FarField") int32 MeshSets = 0;
	UPROPERTY(BlueprintReadOnly, Category = "FarField") int32 Instances = 0;
	UPROPERTY(BlueprintReadOnly, Category = "FarField") int32 Boxes = 0;
	UPROPERTY(BlueprintReadOnly, Category = "FarField") int32 SmallPartsSkipped = 0;
	UPROPERTY(BlueprintReadOnly, Category = "FarField") int32 LevelInstancesNotCovered = 0;
	UPROPERTY(BlueprintReadOnly, Category = "FarField") int32 DistinctMeshes = 0;
	UPROPERTY(BlueprintReadOnly, Category = "FarField") int32 LevelInstancesHarvested = 0;
	UPROPERTY(BlueprintReadOnly, Category = "FarField") int32 DescriptorsSeen = 0;
};

/**
 * Editor-side far-field baker and building audit. Read-only towards the map: it loads actors through World
 * Partition, reads their meshes and writes one new data asset plus a CSV. Call from the project's UE Python runner:
 *   unreal.TricityFarFieldBuildLibrary.build_far_field(world, unreal.TricityFarFieldBuildOptions())
 */
UCLASS()
class TRICITYFARFIELDEDITOR_API UTricityFarFieldBuildLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Tricity|FarField")
	static FTricityFarFieldBuildResult BuildFarField(UWorld* World, const FTricityFarFieldBuildOptions& Options);
};
