#pragma once

#include "CoreMinimal.h"
#include "GMADAProjectedFrame.h"
#include "GMADASpatialIndex.h"
#include "GMADATypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "GMADAGeoSubsystem.generated.h"

class UGMADASectorRegistry;

/** First point where a polyline enters a sector, in travel order. */
struct GMADAWORLDCORE_API FGMADARouteCrossing
{
	FName SectorId;
	FVector EntryCm = FVector::ZeroVector;
	double DistanceMetres = 0.0;
	/** The polyline starts inside this sector. */
	bool bAtStart = false;
};

/** Per-world frame. Locate and the geo conversions fail until a validated snapshot is installed. */
UCLASS()
class GMADAWORLDCORE_API UGMADAGeoSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Deinitialize() override;

	/** Takes a loaded registry (non-empty revision) and builds the lookup. False leaves no snapshot. */
	bool InstallSnapshot(UGMADASectorRegistry* InRegistry, const FGMADAProjectedFrame& InFrame);
	void ClearSnapshot();

	bool Locate(const FVector& PositionCm, FName& OutSector) const;
	TArray<FName> LocateAll(const FVector& PositionCm) const;
	/** Most specific non-parcel area and most specific parcel at a position. */
	FGMADAPlayerLocation LocateAreaAndParcel(const FVector& PositionCm) const;
	/** Sectors a world-space polyline passes through, sampled every StepMetres, ordered by first entry. */
	TArray<FGMADARouteCrossing> LocateAlong(const TArray<FVector>& PolylineCm, double StepMetres = 20.0) const;
	bool ToGeo(const FVector& PositionCm, FGMADAGeoCoordinate& OutCoordinate) const;
	bool ToWorld(const FGMADAGeoCoordinate& Coordinate, FVector& OutPositionCm) const;

	const FGMADASectorDescriptor* FindSector(FName SectorId) const;
	bool HasSnapshot() const { return Snapshot.IsValid(); }
	FString GetRevision() const;
	const FGMADAProjectedFrame& GetFrame() const { return Frame; }

private:
	TSharedPtr<const FGMADASpatialIndex, ESPMode::ThreadSafe> Snapshot;

	UPROPERTY(Transient)
	TObjectPtr<UGMADASectorRegistry> Registry;

	TMap<FName, int32> SectorIndexById;
	FGMADAProjectedFrame Frame;
};
