#pragma once

#include "CoreMinimal.h"
#include "GMADATileLibrary.h"
#include "GMADATilePlan.h"
#include "Subsystems/WorldSubsystem.h"
#include "GMADATileSubsystem.generated.h"

class APlayerController;

/** Previous and current are invalid while the player is off the lattice. */
DECLARE_MULTICAST_DELEGATE_TwoParams(FGMADATileChanged, const FGMADATileId& /*Previous*/, const FGMADATileId& /*Current*/);

/**
 * Answers "which tile is this and what does it declare" while the GMADA pilot runs.
 * A refused or missing document leaves it empty, so every lookup returns defaults. -NoGMADATiles or
 * gmada.Tiles.Enable 0 keeps it off.
 *
 * It reports and plans by default. With gmada.Tiles.ScaleLoading 1 it also scales the local player's World Partition
 * loading circle to the View Distance setting and to memory pressure, and puts the player's own shapes back afterwards.
 */
UCLASS()
class GMADAWORLDCORE_API UGMADATileSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override;
	virtual bool IsTickableInEditor() const override { return false; }

	bool IsActive() const { return Library.IsLoaded(); }
	FName GetStatus() const { return Status; }
	const FGMADATileLibrary& GetLibrary() const { return Library; }

	/** Invalid while inactive or outside the lattice. */
	FGMADATileId TileAt(const FVector& PositionCm) const;
	const FGMADATileRecord& Find(const FGMADATileId& Id) const { return Library.Find(Id); }
	EGMADATileSupport Capability(const FGMADATileId& Id, EGMADATileFeature Feature) const { return Library.GetSupport(Id, Feature); }
	TArray<const FGMADATileConnector*> ConnectorsOf(const FGMADATileId& Id) const { return Library.FindConnectors(Id); }

	/** Tile the local player has settled in. */
	const FGMADATileId& GetPlayerTile() const { return PlayerTile; }

	/** Tiles around the player, nearest first; refreshed four times a second. */
	const TArray<FGMADAPlannedTile>& GetPlan() const { return Plan; }
	/** Share of each grid's loading range that fits the current settings, whether or not it is applied. */
	double GetWantedRangeScale() const;
	bool IsScalingLoading() const { return ScaledPlayer.IsValid(); }

	void DumpStatus(FOutputDevice& Ar, const FString& TileText) const;

	FGMADATileChanged OnTileChanged;

private:
	void HandlePilotStateChanged(bool bActive, uint32 Generation);
	void LoadTiles();
	void Unload(FName NewStatus);
	void UpdateLoadingScale(APlayerController* Player);
	void RestoreLoadingScale();
	void DumpPlan(FOutputDevice& Ar) const;
	/** Metres straight ahead over which every cell of a grid that has content is already active. */
	double MeasureReadyAhead(FName Grid, const FVector& PositionCm, const FVector& Direction) const;
	void LogTelemetry(const FVector& PositionCm, const APlayerController& Player) const;

	FGMADATileLibrary Library;
	FGMADATileRangePolicy RangePolicy;
	TArray<FGMADAPlannedTile> Plan;
	TWeakObjectPtr<APlayerController> ScaledPlayer;
	double AppliedScale = 1.0;
	bool bForeignShapesLogged = false;
	FName Status = TEXT("GMADA-TILES-NONE");
	FGMADATileId PlayerTile;
	FGMADATileId PendingTile;
	float PendingSeconds = 0.f;
	float SampleAccumulator = 0.f;
	float TelemetryAccumulator = 0.f;
	FDelegateHandle PilotHandle;
};
