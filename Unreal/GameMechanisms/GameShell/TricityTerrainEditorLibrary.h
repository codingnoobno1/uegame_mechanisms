// Tricity TerrainCompiler Editor Helper Library (WITH_EDITOR only).
// Exposes UE 5.3.2 Landscape import, Edit Layer creation, LayerInfo asset
// creation, LandscapeLayerBlend node setup, and MPC GUID binding to Python
// automation scripts (`WorldCompiler/setup_terrain_lab.py`).

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "TricityTerrainEditorLibrary.generated.h"

class ALandscape;
class ULandscapeLayerInfoObject;
class UMaterial;
class UMaterialExpression;
class UMaterialInterface;
class UPhysicalMaterial;
class UStaticMesh;

UCLASS()
class AMITYHORROR_API UTricityTerrainEditorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Create or load a ULandscapeLayerInfoObject asset and assign its PhysicalMaterial. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|TerrainEditor", meta = (DevelopmentOnly))
	static ULandscapeLayerInfoObject* CreateOrLoadLayerInfo(
		const FString& PackageDir,
		const FString& LayerName,
		bool bNoWeightBlend,
		UPhysicalMaterial* PhysMaterial);

	/** Import a native ALandscape from a compiled `terrain_manifest.json` into the current editor world. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|TerrainEditor", meta = (DevelopmentOnly, WorldContext = "WorldContextObject"))
	static ALandscape* ImportLandscapeFromManifest(
		UObject* WorldContextObject,
		const FString& ManifestJsonPath,
		UMaterialInterface* LandscapeMaterial,
		const TArray<ULandscapeLayerInfoObject*>& LayerInfos,
		const FString& ActorLabel,
		bool bEnableEditLayers = true);

	/** Configure layer names and blend type on a UMaterialExpressionLandscapeLayerBlend node. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|TerrainEditor", meta = (DevelopmentOnly))
	static bool ConfigureLandscapeLayerBlend(
		UMaterialExpression* BlendExpression,
		const TArray<FName>& LayerNames,
		bool bHeightBlend = false);

	/** Set SSM_Wrap_WorldGroupSettings (Shared: Wrap) on every TextureSample in a Material. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|TerrainEditor", meta = (DevelopmentOnly))
	static int32 SetMaterialSamplerSourceSharedWrap(UMaterial* Material);

	/** Bind ParameterId GUIDs on every MaterialExpressionCollectionParameter in a Material. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|TerrainEditor", meta = (DevelopmentOnly))
	static int32 BindMaterialMPCParameterGuids(UMaterial* Material);

	/** Switch a Material's shading model to SingleLayerWater (or DefaultLit). */
	UFUNCTION(BlueprintCallable, Category = "Tricity|TerrainEditor", meta = (DevelopmentOnly))
	static bool SetMaterialSingleLayerWater(UMaterial* Material, bool bSingleLayerWater);

	/** Save a Landscape and any LandscapeStreamingProxies in the current world. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|TerrainEditor", meta = (DevelopmentOnly))
	static bool SaveLandscapeAndProxies(ALandscape* Landscape);

	/** Spawn a lightweight container actor for tile-grouped vegetation HISM components. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|TerrainEditor", meta = (DevelopmentOnly, WorldContext = "WorldContextObject"))
	static AActor* SpawnTileVegetationActor(
		UObject* WorldContextObject,
		const FString& ActorLabel,
		FName FolderPath);

	/** Attach a serialized UHierarchicalInstancedStaticMeshComponent with strict collision/cull policy. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|TerrainEditor", meta = (DevelopmentOnly))
	static int32 AddHISMComponentToActor(
		AActor* OwnerActor,
		const FString& ComponentName,
		UStaticMesh* Mesh,
		const TArray<FTransform>& WorldTransforms,
		bool bEnableCollision,
		bool bCastShadow,
		int32 StartCullDistanceCm,
		int32 EndCullDistanceCm);

	/** Run a downward visibility line trace in the current editor world; returns true on hit. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|TerrainEditor", meta = (DevelopmentOnly, WorldContext = "WorldContextObject"))
	static bool TraceVerticalDown(
		UObject* WorldContextObject,
		double XCm,
		double YCm,
		double StartZCm,
		double EndZCm,
		double& OutHitZCm,
		FString& OutActorLabel,
		FString& OutComponentClass,
		FString& OutPhysMatName);
};
