#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricityInteriorV3Types.h"
#include "TricityBuildingRegistrySubsystem.generated.h"

class UTricityBuildingConfigAsset;

/**
 * Places a building config in the world. Not spatially loaded, so the registry knows the tower even when its cells are
 * unloaded. Its transform is the building frame: yaw only, unit scale (validated). Optional: a JSON config may carry
 * its own world placement instead.
 */
UCLASS(meta = (DisplayName = "Tricity Building Anchor (Interior V3)"))
class TRICITYINTERIORV3_API ATricityBuildingAnchor : public AActor
{
	GENERATED_BODY()

public:
	ATricityBuildingAnchor();

	/** Must match the config's buildingId. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") FName BuildingId;
	/** Optional: a data-asset config (otherwise the map binding's JSON files are used). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") TSoftObjectPtr<UTricityBuildingConfigAsset> ConfigAsset;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FTricityBuildingsChanged, FName /*BuildingId*/);

/**
 * Building registry for one world (doc 01 §5): loads the map binding's configs + template libraries, resolves world
 * transforms (anchor actor or JSON placement), expands units, and classifies each building with GMADA (tile, city,
 * submap, sector; Interiors capability; EnabledSubmaps rollout). Fail-closed: a building with errors stays inactive.
 */
UCLASS()
class TRICITYINTERIORV3_API UTricityBuildingRegistrySubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

	bool IsFeatureActive() const { return bFeatureActive; }
	/** tiv3.Enable changed at runtime: loads the binding on first activation, re-evaluates every building. */
	void SetFeatureActive(bool bActive);
	FName GetStatus() const { return Status; }

	void RegisterAnchor(ATricityBuildingAnchor* Anchor);
	void UnregisterAnchor(ATricityBuildingAnchor* Anchor);

	/** Registers (or replaces) a building from a spec at runtime, e.g. from a data asset or a test. */
	bool RegisterBuilding(const FTricityBuildingSpec& Spec, const FString& SourceLabel);

	const FTricityResolvedBuilding* FindBuilding(FName BuildingId) const;
	const FTricityResolvedBuilding* FindBuildingByLegacyId(const FString& LegacyBuildingId) const;
	void GetBuildings(TArray<const FTricityResolvedBuilding*>& Out, bool bActiveOnly) const;

	/** Called by the interior subsystem tick until every building is classified (GMADA tiles load after BeginPlay). */
	void RefreshGMADAClassification();
	bool NeedsGMADAClassification() const { return bNeedsClassification; }

	void Dump(FOutputDevice& Ar) const;

	FTricityBuildingsChanged OnBuildingsChanged;

private:
	void LoadMapBinding();
	void Resolve(FTricityResolvedBuilding& Building);
	void UpdateActive(FTricityResolvedBuilding& Building);
	bool ClassifyWithGMADA(FTricityResolvedBuilding& Building);

	TMap<FName, FTricityResolvedBuilding> Buildings;
	TMap<FName, FTricityUnitTemplateSpec> Library;
	TMap<FName, TWeakObjectPtr<ATricityBuildingAnchor>> Anchors;
	TMap<FName, TArray<FString>> ConfigIssues;
	bool bFeatureActive = false;
	bool bNeedsClassification = false;
	bool bLoaded = false;
	FName Status = TEXT("TIV3-NOT-STARTED");
	FName LoadStatus = TEXT("TIV3-NOT-LOADED");
};
