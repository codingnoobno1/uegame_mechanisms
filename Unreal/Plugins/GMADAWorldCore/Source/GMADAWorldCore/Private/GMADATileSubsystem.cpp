#include "GMADATileSubsystem.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GMADAGeoSubsystem.h"
#include "GMADAProfileLibrary.h"
#include "GMADASectorStreamingSubsystem.h"
#include "GMADAWorldCore.h"
#include "GMADAWorldProfile.h"
#include "GMADAWorldSubsystem.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/OutputDevice.h"
#include "Misc/Parse.h"
#include "Scalability.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionRuntimeCell.h"
#include "WorldPartition/WorldPartitionStreamingSource.h"

namespace GMADATileSubsystemPrivate
{
	constexpr float TileSampleSeconds = 0.25f;
	/** Driving along a border must not flip the tile every sample. */
	constexpr float TileConfirmSeconds = 0.5f;
	/** One broken export can produce hundreds of issues; gmada.Tiles still reports the totals. */
	constexpr int32 MaxLoggedIssues = 50;
	constexpr int32 MaxPrintedConnectors = 30;
	/** Authored range of the road and terrain grid, the farthest one a car needs. */
	constexpr double RoadRangeMetres = 1008.0;
	constexpr double LookAheadSeconds = 20.0;
	const FName CollisionGrid(TEXT("CollisionGrid"));
	const FName RoadGrid(TEXT("TerrainRoadGrid"));
	constexpr double MaxReadyAheadMetres = 1500.0;
	/** A quarter of a 252 m cell, so no cell on the line is stepped over. */
	constexpr double ReadyStepMetres = 63.0;

	TAutoConsoleVariable<int32> CVarEnable(
		TEXT("gmada.Tiles.Enable"), 1,
		TEXT("1 loads tile descriptions when the GMADA pilot starts (report only), 0 keeps them off. Read at pilot start."),
		ECVF_Default);

	TAutoConsoleVariable<int32> CVarScaleLoading(
		TEXT("gmada.Tiles.ScaleLoading"), 0,
		TEXT("1 scales how far the world loads around the player with the View Distance setting and memory pressure. 0 keeps the map's own ranges."),
		ECVF_Default);

	TAutoConsoleVariable<float> CVarRangeScale(
		TEXT("gmada.Tiles.RangeScale"), -1.f,
		TEXT("Tuning override for the loading scale, 0.5 to 1. Negative uses the View Distance setting."),
		ECVF_Default);

	TAutoConsoleVariable<float> CVarLogInterval(
		TEXT("gmada.Tiles.LogInterval"), 0.f,
		TEXT("Seconds between [GMADA-TILES] measurement lines: tile, speed, loading scale and how far ahead the floor and road are ready. 0 is off."),
		ECVF_Default);

	/** Cells of one tile by state. The query is a circle inside the tile, so corners are not counted. */
	FString DescribeCells(const UWorld* World, const FGMADATileId& Id)
	{
		const UWorldPartition* Partition = World ? World->GetWorldPartition() : nullptr;
		if (!Partition || !Partition->IsInitialized())
		{
			return TEXT("no World Partition");
		}
		FWorldPartitionStreamingQuerySource Query(FVector(Id.GetBoundsWorldCm().GetCenter(), 0.0));
		Query.Radius = float(FGMADATileId::SizeMetres * 50.0);
		Query.bUseGridLoadingRange = false;
		Query.bSpatialQuery = true;
		Query.bDataLayersOnly = false;
		TArray<const IWorldPartitionCell*> Cells;
		Partition->GetIntersectingCells({ Query }, Cells);
		int32 Visible = 0, Resident = 0;
		for (const IWorldPartitionCell* Cell : Cells)
		{
			const UWorldPartitionRuntimeCell* Runtime = Cast<const UWorldPartitionRuntimeCell>(Cell);
			const EWorldPartitionRuntimeCellState State = Runtime ? Runtime->GetCurrentState() : EWorldPartitionRuntimeCellState::Unloaded;
			Visible += State == EWorldPartitionRuntimeCellState::Activated ? 1 : 0;
			Resident += State == EWorldPartitionRuntimeCellState::Loaded ? 1 : 0;
		}
		return Cells.Num() == 0 ? FString(TEXT("nothing built here")) : FString::Printf(TEXT("%d of %d cells visible, %d waiting"), Visible, Cells.Num(), Resident);
	}

	FString NameOrDash(const FName& Name)
	{
		return Name.IsNone() ? FString(TEXT("-")) : Name.ToString();
	}

	FString DescribeTile(const FGMADATileRecord& Tile)
	{
		return Tile.bDeclared
			? FString::Printf(TEXT("city %s, submap %s"), *NameOrDash(Tile.CityId), *NameOrDash(Tile.SubmapId))
			: FString(TEXT("not described"));
	}

	void DumpTiles(const TArray<FString>& Args, UWorld* World, FOutputDevice& Ar)
	{
		const UGMADATileSubsystem* Tiles = World ? World->GetSubsystem<UGMADATileSubsystem>() : nullptr;
		if (!Tiles)
		{
			Ar.Log(TEXT("[GMADA] tiles: no game world"));
			return;
		}
		Tiles->DumpStatus(Ar, Args.Num() > 0 ? Args[0] : FString());
	}

	FAutoConsoleCommandWithWorldArgsAndOutputDevice TilesCommand(
		TEXT("gmada.Tiles"),
		TEXT("Prints the tile the player is in and what it declares. gmada.Tiles MT_m001_p000 prints another tile."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateStatic(&DumpTiles));
}

bool UGMADATileSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UGMADATileSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (UGMADAWorldSubsystem* WorldCore = Collection.InitializeDependency<UGMADAWorldSubsystem>())
	{
		PilotHandle = WorldCore->OnPilotStateChanged.AddUObject(this, &UGMADATileSubsystem::HandlePilotStateChanged);
		if (WorldCore->IsPilotActive())
		{
			LoadTiles();
		}
	}
}

void UGMADATileSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		if (UGMADAWorldSubsystem* WorldCore = World->GetSubsystem<UGMADAWorldSubsystem>())
		{
			WorldCore->OnPilotStateChanged.Remove(PilotHandle);
		}
	}
	PilotHandle.Reset();
	Unload(TEXT("GMADA-TILES-NONE"));
	Super::Deinitialize();
}

TStatId UGMADATileSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGMADATileSubsystem, STATGROUP_Tickables);
}

bool UGMADATileSubsystem::IsTickable() const
{
	return IsActive();
}

void UGMADATileSubsystem::HandlePilotStateChanged(bool bActive, uint32 Generation)
{
	if (bActive)
	{
		LoadTiles();
	}
	else
	{
		Unload(TEXT("GMADA-TILES-NONE"));
	}
}

void UGMADATileSubsystem::Unload(FName NewStatus)
{
	RestoreLoadingScale();
	Library.Reset();
	RangePolicy = FGMADATileRangePolicy();
	Plan.Reset();
	bForeignShapesLogged = false;
	Status = NewStatus;
	PlayerTile = FGMADATileId();
	PendingTile = FGMADATileId();
	PendingSeconds = 0.f;
	SampleAccumulator = 0.f;
}

void UGMADATileSubsystem::LoadTiles()
{
	using namespace GMADATileSubsystemPrivate;
	Unload(TEXT("GMADA-TILES-NONE"));
	const UWorld* World = GetWorld();
	const UGMADAWorldSubsystem* WorldCore = World ? World->GetSubsystem<UGMADAWorldSubsystem>() : nullptr;
	const UGMADAGeoSubsystem* Geo = World ? World->GetSubsystem<UGMADAGeoSubsystem>() : nullptr;
	const UGMADAWorldProfile* Profile = WorldCore ? WorldCore->GetProfile() : nullptr;
	if (!Geo || !Profile)
	{
		return;
	}
	const FString Path = Profile->GetTilesFullPath();
	if (Path.IsEmpty())
	{
		UE_LOG(LogGMADAWorldCore, Log, TEXT("[GMADA] tiles: this map names no tile file"));
		return;
	}
	if (CVarEnable.GetValueOnGameThread() == 0 || FParse::Param(FCommandLine::Get(), TEXT("NoGMADATiles")))
	{
		Status = TEXT("GMADA-TILES-DISABLED");
		UE_LOG(LogGMADAWorldCore, Log, TEXT("[GMADA] tiles: switched off"));
		return;
	}

	FString Error;
	if (!Library.LoadFromJsonFile(Path, Geo->GetFrame(), Geo->GetRevision(), Error))
	{
		Status = TEXT("GMADA-TILES-INVALID");
		UE_LOG(LogGMADAWorldCore, Warning, TEXT("[GMADA] tiles: %s refused: %s; every tile uses the defaults"), *Path, *Error);
		return;
	}
	Status = TEXT("GMADA-TILES-REPORT");
	static const TCHAR* const ScaleKeys[] = { TEXT("range_scale_low"), TEXT("range_scale_medium"), TEXT("range_scale_high"), TEXT("range_scale_epic") };
	static_assert(UE_ARRAY_COUNT(ScaleKeys) == FGMADATileRangePolicy::Levels, "one key per quality");
	for (int32 Index = 0; Index < FGMADATileRangePolicy::Levels; ++Index)
	{
		RangePolicy.ScaleByQuality[Index] = WorldCore->GetProfiles().GetNumber(TEXT("tiles"), TEXT("default"), ScaleKeys[Index], RangePolicy.ScaleByQuality[Index]);
	}

	const TArray<FGMADATileIssue>& Issues = Library.GetIssues();
	const int32 Logged = FMath::Min(Issues.Num(), MaxLoggedIssues);
	for (int32 Index = 0; Index < Logged; ++Index)
	{
		UE_LOG(LogGMADAWorldCore, Warning, TEXT("[GMADA] tiles: %s"), *Issues[Index].ToString());
	}
	if (Issues.Num() > Logged)
	{
		UE_LOG(LogGMADAWorldCore, Warning, TEXT("[GMADA] tiles: %d more issues not shown"), Issues.Num() - Logged);
	}
	UE_LOG(LogGMADAWorldCore, Log, TEXT("[GMADA] tiles: %s loaded in report mode: %d tiles, %d crossings, %d errors, %d warnings"),
		*Library.GetRevision(), Library.GetTiles().Num(), Library.GetConnectors().Num(),
		Library.CountIssues(EGMADATileSeverity::Error), Library.CountIssues(EGMADATileSeverity::Warning));
}

FGMADATileId UGMADATileSubsystem::TileAt(const FVector& PositionCm) const
{
	// A document is accepted only when its lattice origin is the world origin, so no offset applies here.
	return IsActive() ? FGMADATileId::FromWorldCm(PositionCm) : FGMADATileId();
}

double UGMADATileSubsystem::GetWantedRangeScale() const
{
	const float Override = GMADATileSubsystemPrivate::CVarRangeScale.GetValueOnGameThread();
	if (Override >= 0.f)
	{
		return FMath::Clamp(double(Override), FGMADATileRangePolicy::MinScale, 1.0);
	}
	const UGMADASectorStreamingSubsystem* Streaming = GetWorld() ? GetWorld()->GetSubsystem<UGMADASectorStreamingSubsystem>() : nullptr;
	return RangePolicy.GetScale(Scalability::GetQualityLevels().ViewDistanceQuality, Streaming && Streaming->GetBudget().IsUnderPressure());
}

void UGMADATileSubsystem::UpdateLoadingScale(APlayerController* Player)
{
	using namespace GMADATileSubsystemPrivate;
	if (CVarScaleLoading.GetValueOnGameThread() == 0)
	{
		RestoreLoadingScale();
		return;
	}
	if (ScaledPlayer.Get() != Player)
	{
		RestoreLoadingScale();
		if (Player->StreamingSourceShapes.Num() > 0)
		{
			if (!bForeignShapesLogged)
			{
				bForeignShapesLogged = true;
				UE_LOG(LogGMADAWorldCore, Warning, TEXT("[GMADA] tiles: another system already shapes the player's loading area; its shapes are kept"));
			}
			return;
		}
	}
	const double Scale = GetWantedRangeScale();
	if (ScaledPlayer.Get() == Player && FMath::IsNearlyEqual(Scale, AppliedScale, 0.001))
	{
		return;
	}
	FStreamingSourceShape Shape;
	Shape.bUseGridLoadingRange = true;
	Shape.LoadingRangeScale = float(Scale);
	Player->StreamingSourceShapes = { Shape };
	ScaledPlayer = Player;
	AppliedScale = Scale;
	UE_LOG(LogGMADAWorldCore, Log, TEXT("[GMADA] tiles: loading distance set to %.0f%% (roads %.0f m)"), Scale * 100.0, Scale * RoadRangeMetres);
}

void UGMADATileSubsystem::RestoreLoadingScale()
{
	APlayerController* Player = ScaledPlayer.Get();
	// Only take back the shape set here; another system may have replaced it since.
	if (Player && Player->StreamingSourceShapes.Num() == 1 && Player->StreamingSourceShapes[0].bUseGridLoadingRange
		&& Player->StreamingSourceShapes[0].LoadingRangeScale == float(AppliedScale))
	{
		Player->StreamingSourceShapes.Reset();
		UE_LOG(LogGMADAWorldCore, Log, TEXT("[GMADA] tiles: loading distance back to the map's own ranges"));
	}
	ScaledPlayer.Reset();
	AppliedScale = 1.0;
}

void UGMADATileSubsystem::Tick(float DeltaTime)
{
	using namespace GMADATileSubsystemPrivate;
	SampleAccumulator += DeltaTime;
	if (SampleAccumulator < TileSampleSeconds)
	{
		return;
	}
	const float Elapsed = SampleAccumulator;
	SampleAccumulator = 0.f;

	const UGMADAWorldSubsystem* WorldCore = GetWorld() ? GetWorld()->GetSubsystem<UGMADAWorldSubsystem>() : nullptr;
	FVector Position;
	if (!WorldCore || !WorldCore->GetLocalPlayerPosition(Position))
	{
		return;
	}
	APlayerController* Player = GetWorld()->GetFirstPlayerController();
	UpdateLoadingScale(Player);
	const APawn* Pawn = Player->GetPawn();
	Plan = FGMADATilePlan::Build(Position, Pawn ? Pawn->GetVelocity() : FVector::ZeroVector, RoadRangeMetres * AppliedScale, LookAheadSeconds);

	const float LogInterval = CVarLogInterval.GetValueOnGameThread();
	TelemetryAccumulator += Elapsed;
	if (LogInterval > 0.f && TelemetryAccumulator >= LogInterval)
	{
		TelemetryAccumulator = 0.f;
		LogTelemetry(Position, *Player);
	}

	const FGMADATileId Sampled = TileAt(Position);
	if (Sampled == PlayerTile)
	{
		PendingTile = Sampled;
		PendingSeconds = 0.f;
		return;
	}
	PendingSeconds = Sampled == PendingTile ? PendingSeconds + Elapsed : 0.f;
	PendingTile = Sampled;
	if (PendingSeconds + KINDA_SMALL_NUMBER < TileConfirmSeconds)
	{
		return;
	}

	const FGMADATileId Previous = PlayerTile;
	PlayerTile = Sampled;
	PendingSeconds = 0.f;
	UE_LOG(LogGMADAWorldCore, Log, TEXT("[GMADA] player tile %s -> %s (%s)"), *Previous.ToString(), *PlayerTile.ToString(), *DescribeTile(Find(PlayerTile)));
	OnTileChanged.Broadcast(Previous, PlayerTile);
}

double UGMADATileSubsystem::MeasureReadyAhead(FName Grid, const FVector& PositionCm, const FVector& Direction) const
{
	using namespace GMADATileSubsystemPrivate;
	const UWorldPartition* Partition = GetWorld() ? GetWorld()->GetWorldPartition() : nullptr;
	if (!Partition || !Partition->IsInitialized() || Direction.IsNearlyZero())
	{
		return 0.0;
	}
	double Ready = 0.0;
	for (double Distance = 0.0; Distance <= MaxReadyAheadMetres; Distance += ReadyStepMetres)
	{
		FWorldPartitionStreamingQuerySource Query(PositionCm + Direction * Distance * 100.0);
		Query.Radius = 100.f;
		Query.bUseGridLoadingRange = false;
		Query.bSpatialQuery = true;
		Query.bDataLayersOnly = false;
		Query.TargetBehavior = EStreamingSourceTargetBehavior::Include;
		Query.TargetGrids = { Grid };
		TArray<const IWorldPartitionCell*> Cells;
		Partition->GetIntersectingCells({ Query }, Cells);
		for (const IWorldPartitionCell* Cell : Cells)
		{
			const UWorldPartitionRuntimeCell* Runtime = Cast<const UWorldPartitionRuntimeCell>(Cell);
			if (!Runtime || Runtime->GetCurrentState() != EWorldPartitionRuntimeCellState::Activated)
			{
				return Ready;
			}
		}
		Ready = Distance;
	}
	return Ready;
}

void UGMADATileSubsystem::LogTelemetry(const FVector& PositionCm, const APlayerController& Player) const
{
	using namespace GMADATileSubsystemPrivate;
	const APawn* Pawn = Player.GetPawn();
	const FVector Velocity = Pawn ? Pawn->GetVelocity() : FVector::ZeroVector;
	const double Speed = Velocity.Size2D() / 100.0;
	const FVector Direction = (Speed > 1.0 ? Velocity : Player.GetControlRotation().Vector()).GetSafeNormal2D();
	const UGMADASectorStreamingSubsystem* Streaming = GetWorld()->GetSubsystem<UGMADASectorStreamingSubsystem>();
	const FPlatformMemoryStats Memory = FPlatformMemory::GetStats();
	const FGMADATileId Tile = TileAt(PositionCm);
	UE_LOG(LogGMADAWorldCore, Log, TEXT("[GMADA-TILES] {\"t\":%.2f,\"east\":%.1f,\"north\":%.1f,\"tile\":\"%s\",\"submap\":\"%s\",\"speed_kph\":%.1f,\"scale\":%.3f,\"wanted_scale\":%.3f,\"pressure\":%s,\"floor_ahead_m\":%.0f,\"road_ahead_m\":%.0f,\"ram_process_mb\":%.0f,\"ram_free_mb\":%.0f}"),
		GetWorld()->GetTimeSeconds(), PositionCm.X / 100.0, -PositionCm.Y / 100.0, *Tile.ToString(), *NameOrDash(Find(Tile).SubmapId), Speed * 3.6,
		AppliedScale, GetWantedRangeScale(), Streaming && Streaming->GetBudget().IsUnderPressure() ? TEXT("true") : TEXT("false"),
		MeasureReadyAhead(CollisionGrid, PositionCm, Direction), MeasureReadyAhead(RoadGrid, PositionCm, Direction),
		Memory.UsedPhysical / 1048576.0, Memory.AvailablePhysical / 1048576.0);
}

void UGMADATileSubsystem::DumpPlan(FOutputDevice& Ar) const
{
	using namespace GMADATileSubsystemPrivate;
	Ar.Logf(TEXT("  loading distance: %.0f%% in use, %.0f%% fits the settings, scaling %s"),
		AppliedScale * 100.0, GetWantedRangeScale() * 100.0, IsScalingLoading() ? TEXT("on") : TEXT("off (gmada.Tiles.ScaleLoading 1)"));
	for (const FGMADAPlannedTile& Planned : Plan)
	{
		Ar.Logf(TEXT("    %-8s %s %5.0f m  %s; %s"), LexToString(Planned.Role), *Planned.Id.ToString(), Planned.DistanceMetres,
			*DescribeTile(Find(Planned.Id)), *DescribeCells(GetWorld(), Planned.Id));
	}
}

void UGMADATileSubsystem::DumpStatus(FOutputDevice& Ar, const FString& TileText) const
{
	using namespace GMADATileSubsystemPrivate;
	Ar.Logf(TEXT("[GMADA] tiles: %s, document %s, %d tiles, %d crossings, %d errors, %d warnings"),
		*Status.ToString(), IsActive() ? *Library.GetRevision() : TEXT("-"), Library.GetTiles().Num(), Library.GetConnectors().Num(),
		Library.CountIssues(EGMADATileSeverity::Error), Library.CountIssues(EGMADATileSeverity::Warning));
	if (!IsActive())
	{
		return;
	}

	FGMADATileId Id;
	if (!TileText.IsEmpty())
	{
		if (!FGMADATileId::TryParse(TileText, Id))
		{
			Ar.Logf(TEXT("  '%s' is not a tile name such as MT_m001_p000"), *TileText);
			return;
		}
	}
	else
	{
		const UGMADAWorldSubsystem* WorldCore = GetWorld() ? GetWorld()->GetSubsystem<UGMADAWorldSubsystem>() : nullptr;
		FVector Position;
		if (!WorldCore || !WorldCore->GetLocalPlayerPosition(Position))
		{
			Ar.Log(TEXT("  no local player"));
			return;
		}
		Id = TileAt(Position);
		Ar.Logf(TEXT("  player at %.1f m east, %.1f m north"), Position.X / 100.0, -Position.Y / 100.0);
		DumpPlan(Ar);
	}

	const FGMADATileRecord& Tile = Find(Id);
	Ar.Logf(TEXT("  %s: %s, content %s, revision %d"), *Id.ToString(), *DescribeTile(Tile), LexToString(Tile.ContentClass), Tile.ContentRevision);
	for (int32 Index = 0; Index < static_cast<int32>(EGMADATileFeature::Count); ++Index)
	{
		const EGMADATileFeature Feature = static_cast<EGMADATileFeature>(Index);
		const EGMADATileSupport Support = Tile.GetSupport(Feature);
		const TCHAR* Source = Support != EGMADATileSupport::Undeclared ? TEXT("tile file")
			: Feature == EGMADATileFeature::Collision ? TEXT("not proven, never assumed") : TEXT("project default");
		Ar.Logf(TEXT("    %-12s %-10s (%s)"), LexToString(Feature), LexToString(Support), Source);
	}
	Ar.Logf(TEXT("  look %s, budget %s, memory %s"),
		Tile.LookProfile.IsNone() ? TEXT("global") : *Tile.LookProfile.ToString(), *Tile.BudgetClass.ToString(), LexToString(Tile.Measurement));

	const TArray<const FGMADATileConnector*> Crossings = ConnectorsOf(Id);
	Ar.Logf(TEXT("  %d crossings"), Crossings.Num());
	for (int32 Index = 0; Index < FMath::Min(Crossings.Num(), MaxPrintedConnectors); ++Index)
	{
		const FGMADATileConnector& Crossing = *Crossings[Index];
		const FGMADATileId& Other = Crossing.TileA == Id ? Crossing.TileB : Crossing.TileA;
		Ar.Logf(TEXT("    to %s at %.1f, %.1f m: %s, %d lanes, %s"), *Other.ToString(), Crossing.PositionMetres.X, Crossing.PositionMetres.Y,
			Crossing.RoadName.IsEmpty() ? *NameOrDash(Crossing.RoadClass) : *Crossing.RoadName, Crossing.Lanes, LexToString(Crossing.Status));
	}
	if (Crossings.Num() > MaxPrintedConnectors)
	{
		Ar.Logf(TEXT("    and %d more"), Crossings.Num() - MaxPrintedConnectors);
	}
}
