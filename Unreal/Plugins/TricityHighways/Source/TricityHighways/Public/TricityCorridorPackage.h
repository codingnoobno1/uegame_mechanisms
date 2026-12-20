#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TricityHighwayTypes.h"
#include "TricityCorridorPackage.generated.h"

/**
 * Cooked, self-contained highway corridor package (D-H1 Option A).
 * One package represents one independent highway corridor (e.g. HWY_PILOT_2KM, HWY_NH5_V2, HWY_R01_SUKHNA_MAJRI).
 * Usable on any map without saving highway actors into World Partition levels.
 */
UCLASS(BlueprintType)
class TRICITYHIGHWAYS_API UTricityCorridorPackage : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corridor")
	FName CorridorId = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corridor")
	FString DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corridor")
	FString PackageVersion = TEXT("v1");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corridor")
	FString ContentSha256;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corridor")
	FBox CorridorBounds = FBox(ForceInit);

	/** Optional playable ENU bounds unioned into TricityMapDataSubsystem when active. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corridor|Navigation")
	bool bExtendPlayableBounds = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corridor|Navigation")
	FVector2D PlayableBoundsMinEnuM = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corridor|Navigation")
	FVector2D PlayableBoundsMaxEnuM = FVector2D::ZeroVector;

	/** Directed carriageways, service roads, flyovers, and ramps. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corridor|Geometry")
	TArray<FTricityCarriagewayTrack> Carriageways;

	/** Variable cross-section band definitions along chainage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corridor|Geometry")
	TArray<FTricityCrossSectionBand> CrossSections;

	/** Junction records owned or linked by this corridor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corridor|Infrastructure")
	TArray<FTricityHighwayJunctionRecord> Junctions;

	/** Bridge and flyover span metadata (G3 parapet & pier records). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corridor|Infrastructure")
	TArray<FTricityBridgeSpanRecord> Bridges;

	/** All streamable chunks across RLOD0/1 (100 m + collision), RLOD2 (500 m), RLOD3 (2 km), and RLOD4 (horizon). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corridor|Streaming")
	TArray<FTricityCorridorChunkRecord> Chunks;

	/** Shared single-source-of-truth navigation & Mass Traffic graph nodes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corridor|Navigation")
	TArray<FTricityHighwayNavNode> NavNodes;

	/** Shared single-source-of-truth navigation & Mass Traffic graph directed edges. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corridor|Navigation")
	TArray<FTricityHighwayNavEdge> NavEdges;

	/** Corridor-owned GPS destinations (e.g. Chokhi Dhani, Kaushalya Dam, Majri Chowk, Pinjore Gardens). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corridor|Navigation")
	TArray<FTricityHighwayDestination> Destinations;

	/** Project-relative path to the build-time non-destructive relative terrain delta JSON (never applied at runtime). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Corridor|Terrain")
	FString TerrainDeltaPatchRelativePath;

	virtual FPrimaryAssetId GetPrimaryAssetId() const override;

	const FTricityCorridorChunkRecord* FindChunk(FName ChunkId) const;
	const FTricityCarriagewayTrack* FindCarriageway(FName CarriagewayId) const;

	UFUNCTION(BlueprintCallable, Category = "Corridor")
	bool ValidatePackage(TArray<FString>& OutErrors) const;
};
