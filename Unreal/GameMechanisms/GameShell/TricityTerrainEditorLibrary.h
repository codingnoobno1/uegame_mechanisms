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
	/** Lower an existing base landscape beneath a geographically aligned replacement patch. Editor only. */
	UFUNCTION(BlueprintCallable, Category="Tricity|TerrainEditor", meta=(DevelopmentOnly))
	static int32 LowerLandscapeUnderPatch(ALandscape* ExistingLandscape, const FString& PatchManifestJsonPath,
		const FString& PreparedManifestJsonPath, float ClearanceCm = 50.0f, float EdgeBlendCm = 2000.0f);
	/** Shivalik D2: write the vertices that differ between two same-grid manifests into the landscape (raise or lower). -2 = landscape edited since import or proxy not loaded. */
	UFUNCTION(BlueprintCallable, Category="Tricity|TerrainEditor", meta=(DevelopmentOnly))
	static int32 ApplyHeightmapEditFromManifests(ALandscape* Landscape, const FString& BaseManifestJsonPath, const FString& EditedManifestJsonPath, bool bVerifyOnly = false);
	UFUNCTION(BlueprintCallable, Category="Tricity|TerrainEditor", meta=(DevelopmentOnly))
	static bool PartitionLandscapeForWorld(ALandscape* Landscape, int32 ComponentsPerCell = 2);
	/** Copy geographic meshes, HISM containers and local lights, excluding source environment/gameplay/landscape. */
	UFUNCTION(BlueprintCallable, Category="Tricity|TerrainEditor", meta=(DevelopmentOnly, WorldContext="WorldContextObject"))
	static TArray<AActor*> DuplicateGeographicMapActors(UObject* WorldContextObject, const FString& SourceMapPath);
	/** Finish pending mesh builds and refresh loaded road query bodies for editor validation. Does not save assets. */
	UFUNCTION(BlueprintCallable, Category="Tricity|TerrainEditor", meta=(DevelopmentOnly, WorldContext="WorldContextObject"))
	static FString RefreshRoadCollisionForWorld(UObject* WorldContextObject);
	/** Flush pending Chaos query broadphase updates before synchronous editor collision audits. */
	UFUNCTION(BlueprintCallable, Category="Tricity|TerrainEditor", meta=(DevelopmentOnly, WorldContext="WorldContextObject"))
	static bool FlushEditorCollisionQueries(UObject* WorldContextObject);

	/**
	 * Render and store landscape grass maps for every landscape in the world (the editor's Build > Build Grass Maps).
	 * Game worlds cannot render grass maps in UE 5.3 (ULandscapeComponent::CanRenderGrassMap), so LandscapeGrassOutput
	 * spawns nothing in -game/cooked runs until this has been done and the level saved. Returns false without a subsystem.
	 */
	UFUNCTION(BlueprintCallable, Category = "Tricity|TerrainEditor", meta = (DevelopmentOnly, WorldContext = "WorldContextObject"))
	static bool BuildLandscapeGrassMaps(UObject* WorldContextObject);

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
