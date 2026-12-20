#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TricityFarFieldTypes.generated.h"

class UMaterialInterface;
class UStaticMesh;

/** Copies of one mesh, drawn at one fixed LOD, all in world space. */
USTRUCT()
struct TRICITYFARFIELD_API FTricityFarFieldMeshSet
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, Category = "FarField")
	TSoftObjectPtr<UStaticMesh> Mesh;

	/** 0-based LOD index drawn for every copy (normally the mesh's last LOD). */
	UPROPERTY(VisibleAnywhere, Category = "FarField")
	int32 Lod = 0;

	/** Materials per slot as the source component drew them (component overrides included). Empty keeps the mesh's own. */
	UPROPERTY(VisibleAnywhere, Category = "FarField")
	TArray<TSoftObjectPtr<UMaterialInterface>> Materials;

	UPROPERTY()
	TArray<FTransform> Instances;
};

/**
 * Far stand-in for one World Partition actor (the unit World Partition streams).
 * Shown while the cells at the probe are not all Activated, hidden once they are.
 */
USTRUCT()
struct TRICITYFARFIELD_API FTricityFarFieldGroup
{
	GENERATED_BODY()

	/** Actor label in the editor, for reports and debugging only. */
	UPROPERTY(VisibleAnywhere, Category = "FarField")
	FName SourceLabel;

	/** Runtime grid of the source actor; None asks every grid at the probe. */
	UPROPERTY(VisibleAnywhere, Category = "FarField")
	FName RuntimeGrid;

	UPROPERTY(VisibleAnywhere, Category = "FarField")
	FVector ProbeCentre = FVector::ZeroVector;

	UPROPERTY(VisibleAnywhere, Category = "FarField")
	float ProbeRadius = 100.f;

	/** World bounds of everything the group draws; drives the screen-size cut distance. */
	UPROPERTY(VisibleAnywhere, Category = "FarField")
	FBox Bounds = FBox(ForceInit);

	UPROPERTY()
	TArray<FTricityFarFieldMeshSet> Meshes;

	/** Transforms of the 100 cm engine cube for parts whose lowest LOD is still too heavy. */
	UPROPERTY()
	TArray<FTransform> Boxes;
};

/** Baked far field of one map. Built in the editor by UTricityFarFieldBuildLibrary::BuildFarField. */
UCLASS(BlueprintType)
class TRICITYFARFIELD_API UTricityFarFieldData : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(VisibleAnywhere, Category = "FarField")
	FSoftObjectPath SourceWorld;

	UPROPERTY(VisibleAnywhere, Category = "FarField")
	FString BuiltUtc;

	UPROPERTY(VisibleAnywhere, Category = "FarField")
	int32 BuilderVersion = 2;

	UPROPERTY(VisibleAnywhere, Category = "FarField")
	int32 NumInstances = 0;

	UPROPERTY(VisibleAnywhere, Category = "FarField")
	int32 NumBoxes = 0;

	UPROPERTY(VisibleAnywhere, Category = "FarField")
	int32 NumDistinctMeshes = 0;

	UPROPERTY()
	TArray<FTricityFarFieldGroup> Groups;
};
