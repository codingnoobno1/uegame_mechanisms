#include "GMADAWorldPartitionProvider.h"

#include "Engine/World.h"
#include "GMADAProfileLibrary.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionRuntimeCell.h"
#include "WorldPartition/WorldPartitionSubsystem.h"

namespace
{
	const FName StreamCategory(TEXT("stream"));
	const FName EntryRadiusKey(TEXT("entry_radius_m"));
	const FName ActivatedRadiusKey(TEXT("activated_radius_m"));
	const FName MaxFocusKey(TEXT("max_focus_points"));
	const FName TargetGridsKey(TEXT("target_grids"));

	TSet<FName> ParseGrids(const FString& Text)
	{
		TSet<FName> Grids;
		if (Text.TrimStartAndEnd() == TEXT("*"))
		{
			return Grids;
		}
		TArray<FString> Parts;
		Text.ParseIntoArray(Parts, TEXT(","), true);
		for (FString& Part : Parts)
		{
			Part.TrimStartAndEndInline();
			if (!Part.IsEmpty())
			{
				Grids.Add(FName(*Part));
			}
		}
		return Grids;
	}

	EStreamingSourcePriority PriorityFor(EGMADADemandClass Class)
	{
		switch (Class)
		{
		case EGMADADemandClass::Hard: return EStreamingSourcePriority::High;
		case EGMADADemandClass::Navigation: return EStreamingSourcePriority::Normal;
		default: return EStreamingSourcePriority::Low;
		}
	}
}

FGMADAWorldPartitionProvider::FGMADAWorldPartitionProvider(UWorld& InWorld, const FGMADAProfileLibrary& Profiles, const FGMADAProjectedFrame& InFrame)
	: World(&InWorld)
	, Frame(InFrame)
{
	// Roads and collision first: a car must never outrun its floor. Foliage stays with the player's own source.
	DefaultProfile.Grids = { FName(TEXT("TerrainRoadGrid")), FName(TEXT("CollisionGrid")) };

	TArray<FName> Names;
	Profiles.GetProfileNames(StreamCategory, Names);
	for (const FName& Name : Names)
	{
		FStreamProfile Profile = DefaultProfile;
		Profile.EntryRadiusCm = float(FMath::Clamp(Profiles.GetNumber(StreamCategory, Name, EntryRadiusKey, Profile.EntryRadiusCm / 100.0), 25.0, 1500.0) * 100.0);
		Profile.ActivatedRadiusCm = float(FMath::Clamp(Profiles.GetNumber(StreamCategory, Name, ActivatedRadiusKey, Profile.ActivatedRadiusCm / 100.0), 25.0, 1000.0) * 100.0);
		Profile.MaxFocus = FMath::Clamp(FMath::RoundToInt32(Profiles.GetNumber(StreamCategory, Name, MaxFocusKey, Profile.MaxFocus)), 1, FGMADADemandLedger::MaxFocusPerSector);
		const FString Grids = Profiles.GetString(StreamCategory, Name, TargetGridsKey, FString());
		if (!Grids.IsEmpty())
		{
			Profile.Grids = ParseGrids(Grids);
		}
		StreamProfiles.Add(Name, MoveTemp(Profile));
	}

	if (UWorldPartitionSubsystem* Partition = InWorld.GetSubsystem<UWorldPartitionSubsystem>())
	{
		Partition->RegisterStreamingSourceProvider(this);
		bRegistered = true;
	}
}

FGMADAWorldPartitionProvider::~FGMADAWorldPartitionProvider()
{
	Unregister();
}

bool FGMADAWorldPartitionProvider::IsAvailable(const UWorld* InWorld)
{
	return InWorld && InWorld->GetWorldPartition() && InWorld->GetSubsystem<UWorldPartitionSubsystem>();
}

FName FGMADAWorldPartitionProvider::GetProviderId() const
{
	return TEXT("gmada.world_partition");
}

bool FGMADAWorldPartitionProvider::HandlesSector(const FGMADASectorDescriptor& Sector) const
{
	return bRegistered
		&& Sector.Polygons.Num() > 0
		&& Sector.Role != EGMADASectorRole::Parcel
		&& Sector.Role != EGMADASectorRole::Administrative;
}

const FGMADAWorldPartitionProvider::FStreamProfile& FGMADAWorldPartitionProvider::ResolveProfile(FName StreamProfile) const
{
	const FStreamProfile* Found = StreamProfiles.Find(StreamProfile);
	return Found ? *Found : DefaultProfile;
}

void FGMADAWorldPartitionProvider::ApplyDemand(const FGMADASectorDemand& Demand)
{
	if (Demand.Level == EGMADADemandLevel::None || !Demand.Descriptor)
	{
		if (Sectors.Remove(Demand.SectorId) > 0)
		{
			RebuildSources();
		}
		return;
	}

	const FStreamProfile& Profile = ResolveProfile(Demand.Descriptor->StreamProfile);
	FSectorShapes Shapes;
	Shapes.Level = Demand.Level;
	Shapes.Class = Demand.StrongestClass;
	Shapes.RadiusCm = Demand.Level == EGMADADemandLevel::Activated ? Profile.ActivatedRadiusCm : Profile.EntryRadiusCm;
	Shapes.Grids = Profile.Grids;
	for (const FVector& Focus : Demand.FocusCm)
	{
		if (Shapes.CentresCm.Num() >= Profile.MaxFocus)
		{
			break;
		}
		Shapes.CentresCm.Add(Focus);
	}
	if (Shapes.CentresCm.Num() == 0 && Demand.Descriptor->bHasCentroid)
	{
		const FVector2D& C = Demand.Descriptor->ProjectedCentroid;
		Shapes.CentresCm.Add(FVector(Frame.ToWorldCm(FVector3d(C.X, C.Y, Frame.OriginMetres.Z))));
	}
	if (Shapes.CentresCm.Num() == 0)
	{
		if (Sectors.Remove(Demand.SectorId) > 0)
		{
			RebuildSources();
		}
		return;
	}
	Sectors.Add(Demand.SectorId, MoveTemp(Shapes));
	RebuildSources();
}

void FGMADAWorldPartitionProvider::RebuildSources()
{
	Sources.Reset();
	for (const TPair<FName, FSectorShapes>& Pair : Sectors)
	{
		const FSectorShapes& Shapes = Pair.Value;
		for (int32 Index = 0; Index < Shapes.CentresCm.Num(); ++Index)
		{
			FWorldPartitionStreamingSource Source(
				FName(*FString::Printf(TEXT("GMADA_%s_%d"), *Pair.Key.ToString(), Index)),
				Shapes.CentresCm[Index],
				FRotator::ZeroRotator,
				Shapes.Level == EGMADADemandLevel::Activated ? EStreamingSourceTargetState::Activated : EStreamingSourceTargetState::Loaded,
				false,
				PriorityFor(Shapes.Class),
				false);
			Source.TargetBehavior = EStreamingSourceTargetBehavior::Include;
			Source.TargetGrids = Shapes.Grids;
			Source.DebugColor = FColor::Orange;
			FStreamingSourceShape Shape;
			Shape.bUseGridLoadingRange = false;
			Shape.Radius = Shapes.RadiusCm;
			Source.Shapes.Add(Shape);
			Sources.Add(MoveTemp(Source));
		}
	}
}

EGMADAProviderReadiness FGMADAWorldPartitionProvider::QueryReadiness(FName SectorId) const
{
	const FSectorShapes* Shapes = Sectors.Find(SectorId);
	if (!Shapes)
	{
		return EGMADAProviderReadiness::Pending;
	}
	const UWorld* InWorld = World.Get();
	const UWorldPartition* Partition = InWorld ? InWorld->GetWorldPartition() : nullptr;
	if (!Partition || !Partition->IsInitialized())
	{
		return EGMADAProviderReadiness::Failed;
	}

	TArray<FWorldPartitionStreamingQuerySource> Queries;
	for (const FVector& Centre : Shapes->CentresCm)
	{
		FWorldPartitionStreamingQuerySource Query(Centre);
		Query.Radius = Shapes->RadiusCm;
		Query.bUseGridLoadingRange = false;
		Query.bDataLayersOnly = false;
		Query.bSpatialQuery = true;
		Query.TargetBehavior = EStreamingSourceTargetBehavior::Include;
		Query.TargetGrids = Shapes->Grids;
		Queries.Add(MoveTemp(Query));
	}

	TArray<const IWorldPartitionCell*> Cells;
	if (!Partition->GetIntersectingCells(Queries, Cells))
	{
		return EGMADAProviderReadiness::Pending;
	}
	if (Cells.Num() == 0)
	{
		return EGMADAProviderReadiness::NoContent;
	}
	const bool bActivated = Shapes->Level == EGMADADemandLevel::Activated;
	const EWorldPartitionRuntimeCellState Wanted = bActivated ? EWorldPartitionRuntimeCellState::Activated : EWorldPartitionRuntimeCellState::Loaded;
	if (!Partition->IsStreamingCompleted(Wanted, Queries, false))
	{
		return EGMADAProviderReadiness::Pending;
	}
	return bActivated ? EGMADAProviderReadiness::Activated : EGMADAProviderReadiness::Loaded;
}

bool FGMADAWorldPartitionProvider::GetStreamingSources(TArray<FWorldPartitionStreamingSource>& OutSources) const
{
	OutSources.Append(Sources);
	return Sources.Num() > 0;
}

void FGMADAWorldPartitionProvider::Shutdown()
{
	Sectors.Reset();
	Sources.Reset();
	Unregister();
}

void FGMADAWorldPartitionProvider::Unregister()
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
