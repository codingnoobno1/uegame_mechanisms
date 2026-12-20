#include "TricityExteriorReservations.h"

#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "TricityWorldReadinessSubsystem.h"
#include "WorldPartition/HLOD/HLODActor.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionRuntimeCell.h"
#include "WorldPartition/WorldPartitionSubsystem.h"

FTricityExteriorReservations::FTricityExteriorReservations(UWorld& InWorld)
	: World(&InWorld)
{
	if (InWorld.GetWorldPartition())
	{
		if (UWorldPartitionSubsystem* Partition = InWorld.GetSubsystem<UWorldPartitionSubsystem>())
		{
			Partition->RegisterStreamingSourceProvider(this);
			bRegistered = true;
		}
	}
}

FTricityExteriorReservations::~FTricityExteriorReservations()
{
	Unregister();
}

bool FTricityExteriorReservations::Acquire(const FTricityReservationSpec& Spec, FName Reason)
{
	if (Spec.Id.IsNone() || Reason.IsNone() || Spec.RadiusCm <= 0.f || Spec.CentreCm.ContainsNaN())
	{
		return false;
	}
	const bool bNew = Ledger.Add(Spec.Id, Reason);
	FTricityReservationSpec* Existing = Specs.Find(Spec.Id);
	if (!Existing)
	{
		Specs.Add(Spec.Id, Spec);
		RebuildSources();
	}
	else if (!Existing->CentreCm.Equals(Spec.CentreCm, 50.f) || !FMath::IsNearlyEqual(Existing->RadiusCm, Spec.RadiusCm, 50.f)
		|| Existing->bActivated != Spec.bActivated || Existing->Grids != Spec.Grids)
	{
		*Existing = Spec;
		RebuildSources();
	}
	if (bNew)
	{
		UE_LOG(LogTricityInteriorV3, Display, TEXT("[TIV3] reserve %s r=%.0f m at %s (%s)"), *Spec.Id.ToString(), Spec.RadiusCm / 100.f, *Spec.CentreCm.ToCompactString(), *Reason.ToString());
	}
	return true;
}

bool FTricityExteriorReservations::Release(FName Id, FName Reason)
{
	if (!Ledger.Remove(Id, Reason))
	{
		return false;
	}
	Specs.Remove(Id);
	RebuildSources();
	UE_LOG(LogTricityInteriorV3, Display, TEXT("[TIV3] release %s (%s)"), *Id.ToString(), *Reason.ToString());
	return true;
}

int32 FTricityExteriorReservations::ReleaseReason(FName Reason)
{
	TArray<FName> Keys;
	Ledger.GetKeys(Keys);
	int32 Freed = 0;
	for (const FName& Key : Keys)
	{
		if (Ledger.HasReason(Key, Reason) && Release(Key, Reason))
		{
			++Freed;
		}
	}
	return Freed;
}

void FTricityExteriorReservations::RebuildSources()
{
	Sources.Reset();
	for (const TPair<FName, FTricityReservationSpec>& Pair : Specs)
	{
		const FTricityReservationSpec& Spec = Pair.Value;
		FWorldPartitionStreamingSource Source(
			FName(*FString::Printf(TEXT("TIV3_%s"), *Spec.Id.ToString())),
			Spec.CentreCm,
			FRotator::ZeroRotator,
			Spec.bActivated ? EStreamingSourceTargetState::Activated : EStreamingSourceTargetState::Loaded,
			false,
			EStreamingSourcePriority::High,
			false);
		Source.TargetBehavior = EStreamingSourceTargetBehavior::Include;
		for (const FName& Grid : Spec.Grids)
		{
			Source.TargetGrids.Add(Grid);
		}
		Source.DebugColor = FColor::Cyan;
		FStreamingSourceShape Shape;
		Shape.bUseGridLoadingRange = false;
		Shape.Radius = Spec.RadiusCm;
		Source.Shapes.Add(Shape);
		Sources.Add(MoveTemp(Source));
	}
}

bool FTricityExteriorReservations::GetStreamingSources(TArray<FWorldPartitionStreamingSource>& OutSources) const
{
	OutSources.Append(Sources);
	return Sources.Num() > 0;
}

ETricityReservationReadiness FTricityExteriorReservations::GetReadiness(FName Id) const
{
	const FTricityReservationSpec* Spec = Specs.Find(Id);
	if (!Spec)
	{
		return ETricityReservationReadiness::None;
	}
	const UWorld* InWorld = World.Get();
	const UWorldPartition* Partition = InWorld ? InWorld->GetWorldPartition() : nullptr;
	if (!InWorld)
	{
		return ETricityReservationReadiness::Pending;
	}
	if (!Partition)
	{
		return ETricityReservationReadiness::Ready; // plain level: everything is loaded
	}
	if (!Partition->IsInitialized())
	{
		return ETricityReservationReadiness::Pending;
	}
	FWorldPartitionStreamingQuerySource Query(Spec->CentreCm);
	Query.Radius = Spec->RadiusCm;
	Query.bUseGridLoadingRange = false;
	Query.bDataLayersOnly = false;
	Query.bSpatialQuery = true;
	Query.TargetBehavior = EStreamingSourceTargetBehavior::Include;
	for (const FName& Grid : Spec->Grids)
	{
		Query.TargetGrids.Add(Grid);
	}
	TArray<FWorldPartitionStreamingQuerySource> Queries;
	Queries.Add(Query);

	TArray<const IWorldPartitionCell*> Cells;
	if (!Partition->GetIntersectingCells(Queries, Cells))
	{
		return ETricityReservationReadiness::Pending;
	}
	if (Cells.Num() == 0)
	{
		return ETricityReservationReadiness::NoCells;
	}
	const EWorldPartitionRuntimeCellState Wanted = Spec->bActivated ? EWorldPartitionRuntimeCellState::Activated : EWorldPartitionRuntimeCellState::Loaded;
	return Partition->IsStreamingCompleted(Wanted, Queries, false) ? ETricityReservationReadiness::Ready : ETricityReservationReadiness::Pending;
}

bool FTricityExteriorReservations::IsUsable(FName Id) const
{
	const ETricityReservationReadiness R = GetReadiness(Id);
	return R == ETricityReservationReadiness::Ready || R == ETricityReservationReadiness::NoCells;
}

bool FTricityExteriorReservations::ProbeFloor(UWorld* InWorld, const FVector& Start, float MaxDropCm, const AActor* IgnoredActor, FHitResult& OutHit, FString& OutReason)
{
	if (!InWorld)
	{
		OutReason = TEXT("no_world");
		return false;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TIV3FloorProbe), false, IgnoredActor);
	const FVector End = Start - FVector(0.f, 0.f, MaxDropCm);
	const bool bHit = InWorld->LineTraceSingleByChannel(OutHit, Start, End, ECC_Pawn, Params);
	const AActor* HitActor = bHit ? OutHit.GetActor() : nullptr;
	const bool bProxy = HitActor && HitActor->IsA<AWorldPartitionHLOD>();
	const float Slope = bHit ? FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(OutHit.ImpactNormal.Z, -1.f, 1.f))) : 0.f;

	FTricityCollisionProbe Probe;
	Probe.Start = Start;
	Probe.End = End;
	Probe.Channel = ECC_Pawn;
	Probe.bRejectVisualProxy = true;
	Probe.MaxDropCm = MaxDropCm;
	Probe.MaxSlopeDegrees = 46.f;
	const FTricityFloorClassification Class = ClassifyTricityFloorHit(Probe, bHit, false, bProxy, true, true, bHit ? OutHit.Distance : 0.f, Slope);
	if (!Class.bAccept)
	{
		OutReason = Class.Reason;
		return false;
	}
	const UPrimitiveComponent* Comp = OutHit.GetComponent();
	if (!Comp || !Comp->IsPhysicsStateCreated())
	{
		OutReason = TEXT("floor_physics_not_ready");
		return false;
	}
	OutReason = TEXT("ok");
	return true;
}

void FTricityExteriorReservations::Shutdown()
{
	Ledger.Reset();
	Specs.Reset();
	Sources.Reset();
	Unregister();
}

void FTricityExteriorReservations::Unregister()
{
	if (!bRegistered)
	{
		return;
	}
	bRegistered = false;
	if (UWorld* InWorld = World.Get())
	{
		if (UWorldPartitionSubsystem* Partition = InWorld->GetSubsystem<UWorldPartitionSubsystem>())
		{
			Partition->UnregisterStreamingSourceProvider(this);
		}
	}
}

void FTricityExteriorReservations::Dump(FOutputDevice& Ar) const
{
	Ar.Logf(TEXT("  reservations: %d (provider %s)"), Specs.Num(), bRegistered ? TEXT("registered") : TEXT("not registered"));
	for (const TPair<FName, FTricityReservationSpec>& Pair : Specs)
	{
		FString Reasons;
		if (const TSet<FName>* R = Ledger.GetReasons(Pair.Key))
		{
			for (const FName& N : *R) { Reasons += N.ToString() + TEXT(" "); }
		}
		static const TCHAR* Names[] = { TEXT("none"), TEXT("pending"), TEXT("ready"), TEXT("no_cells") };
		Ar.Logf(TEXT("    %s r=%.0f m %s [%s] %s"), *Pair.Key.ToString(), Pair.Value.RadiusCm / 100.f, *Pair.Value.CentreCm.ToCompactString(),
			Names[static_cast<int32>(GetReadiness(Pair.Key))], *Reasons);
	}
}

void FTricityExteriorReservations::DrawDebug(UWorld* InWorld) const
{
#if ENABLE_DRAW_DEBUG
	for (const TPair<FName, FTricityReservationSpec>& Pair : Specs)
	{
		const FColor Color = IsUsable(Pair.Key) ? FColor::Green : FColor::Orange;
		DrawDebugCircle(InWorld, Pair.Value.CentreCm, Pair.Value.RadiusCm, 64, Color, false, 0.2f, 0, 40.f, FVector::XAxisVector, FVector::YAxisVector, false);
	}
#endif
}
