#include "GMADAStreamingTypes.h"

const TCHAR* GMADADemandClassName(EGMADADemandClass Class)
{
	switch (Class)
	{
	case EGMADADemandClass::Hard: return TEXT("hard");
	case EGMADADemandClass::Navigation: return TEXT("navigation");
	case EGMADADemandClass::Speculative: return TEXT("speculative");
	case EGMADADemandClass::Visual: return TEXT("visual");
	default: return TEXT("unknown");
	}
}

const TCHAR* GMADADemandLevelName(EGMADADemandLevel Level)
{
	switch (Level)
	{
	case EGMADADemandLevel::None: return TEXT("none");
	case EGMADADemandLevel::Loaded: return TEXT("loaded");
	case EGMADADemandLevel::Activated: return TEXT("activated");
	default: return TEXT("unknown");
	}
}

const TCHAR* GMADAReadinessName(EGMADAProviderReadiness Readiness)
{
	switch (Readiness)
	{
	case EGMADAProviderReadiness::Unsupported: return TEXT("unsupported");
	case EGMADAProviderReadiness::Pending: return TEXT("pending");
	case EGMADAProviderReadiness::Loaded: return TEXT("loaded");
	case EGMADAProviderReadiness::Activated: return TEXT("activated");
	case EGMADAProviderReadiness::NoContent: return TEXT("no-content");
	case EGMADAProviderReadiness::Failed: return TEXT("failed");
	default: return TEXT("unknown");
	}
}

const TCHAR* GMADASectorStateName(EGMADASectorState State)
{
	switch (State)
	{
	case EGMADASectorState::Unregistered: return TEXT("Unregistered");
	case EGMADASectorState::Registered: return TEXT("Registered");
	case EGMADASectorState::MetadataReady: return TEXT("MetadataReady");
	case EGMADASectorState::Requested: return TEXT("Requested");
	case EGMADASectorState::Preloading: return TEXT("Preloading");
	case EGMADASectorState::AssetsReady: return TEXT("AssetsReady");
	case EGMADASectorState::Loaded: return TEXT("Loaded");
	case EGMADASectorState::Activating: return TEXT("Activating");
	case EGMADASectorState::Active: return TEXT("Active");
	case EGMADASectorState::ReducedDetail: return TEXT("ReducedDetail");
	case EGMADASectorState::HLODRepresentation: return TEXT("HLODRepresentation");
	case EGMADASectorState::CoolingDown: return TEXT("CoolingDown");
	case EGMADASectorState::Unloading: return TEXT("Unloading");
	case EGMADASectorState::Failed: return TEXT("Failed");
	case EGMADASectorState::RetryScheduled: return TEXT("RetryScheduled");
	default: return TEXT("Unknown");
	}
}

EGMADADemandLevel GMADARequiredLevel(EGMADADemandClass Class)
{
	return Class == EGMADADemandClass::Hard ? EGMADADemandLevel::Activated : EGMADADemandLevel::Loaded;
}

bool GMADAReadinessMeets(EGMADAProviderReadiness Readiness, EGMADADemandLevel Level)
{
	switch (Level)
	{
	case EGMADADemandLevel::None: return true;
	case EGMADADemandLevel::Loaded: return Readiness == EGMADAProviderReadiness::Loaded || Readiness == EGMADAProviderReadiness::Activated;
	case EGMADADemandLevel::Activated: return Readiness == EGMADAProviderReadiness::Activated;
	default: return false;
	}
}

bool FGMADADemandLedger::Upsert(const FGMADADemandRequest& Request, FName& OutStatus)
{
	if (Request.DemandId.IsNone())
	{
		OutStatus = TEXT("GMADA-DEMAND-NO-ID");
		return false;
	}
	if (Request.SectorIds.Num() == 0)
	{
		OutStatus = TEXT("GMADA-DEMAND-EMPTY");
		return false;
	}
	FGMADADemandRequest Stored = Request;
	Stored.SectorIds.Reset();
	for (const FName& SectorId : Request.SectorIds)
	{
		if (SectorId.IsNone())
		{
			OutStatus = TEXT("GMADA-DEMAND-BAD-SECTOR");
			return false;
		}
		Stored.SectorIds.AddUnique(SectorId);
	}
	for (auto It = Stored.FocusCm.CreateIterator(); It; ++It)
	{
		if (!Stored.SectorIds.Contains(It.Key()) || It.Value().ContainsNaN())
		{
			It.RemoveCurrent();
		}
	}
	Demands.Add(Stored.DemandId, MoveTemp(Stored));
	OutStatus = TEXT("GMADA-DEMAND-ACCEPTED");
	return true;
}

bool FGMADADemandLedger::Release(FName DemandId)
{
	return Demands.Remove(DemandId) > 0;
}

int32 FGMADADemandLedger::ReleaseConsumer(FName ConsumerId)
{
	if (ConsumerId.IsNone())
	{
		return 0;
	}
	int32 Released = 0;
	for (auto It = Demands.CreateIterator(); It; ++It)
	{
		if (It.Value().ConsumerId == ConsumerId)
		{
			It.RemoveCurrent();
			++Released;
		}
	}
	return Released;
}

void FGMADADemandLedger::Reset()
{
	Demands.Reset();
}

void FGMADADemandLedger::Aggregate(const TSet<FName>& Deferred, TMap<FName, FGMADASectorDemand>& OutSectors) const
{
	OutSectors.Reset();
	TArray<const FGMADADemandRequest*> Ordered;
	for (const TPair<FName, FGMADADemandRequest>& Pair : Demands)
	{
		if (!Deferred.Contains(Pair.Key))
		{
			Ordered.Add(&Pair.Value);
		}
	}
	Ordered.Sort([](const FGMADADemandRequest& A, const FGMADADemandRequest& B)
	{
		if (A.Class != B.Class)
		{
			return static_cast<uint8>(A.Class) < static_cast<uint8>(B.Class);
		}
		return A.DemandId.LexicalLess(B.DemandId);
	});

	for (const FGMADADemandRequest* Request : Ordered)
	{
		const EGMADADemandLevel Level = GMADARequiredLevel(Request->Class);
		for (const FName& SectorId : Request->SectorIds)
		{
			FGMADASectorDemand& Sector = OutSectors.FindOrAdd(SectorId);
			Sector.SectorId = SectorId;
			if (static_cast<uint8>(Level) > static_cast<uint8>(Sector.Level))
			{
				Sector.Level = Level;
			}
			if (static_cast<uint8>(Request->Class) < static_cast<uint8>(Sector.StrongestClass))
			{
				Sector.StrongestClass = Request->Class;
			}
			if (Request->DeadlineSeconds > 0.0
				&& (Sector.EarliestDeadlineSeconds <= 0.0 || Request->DeadlineSeconds < Sector.EarliestDeadlineSeconds))
			{
				Sector.EarliestDeadlineSeconds = Request->DeadlineSeconds;
			}
			Sector.DemandIds.AddUnique(Request->DemandId);
			if (const FVector* Focus = Request->FocusCm.Find(SectorId))
			{
				const bool bNearExisting = Sector.FocusCm.ContainsByPredicate([Focus](const FVector& Existing)
				{
					return FVector::DistSquared2D(Existing, *Focus) < FMath::Square(1000.0);
				});
				if (!bNearExisting && Sector.FocusCm.Num() < MaxFocusPerSector)
				{
					Sector.FocusCm.Add(*Focus);
				}
			}
		}
	}
}

bool FGMADADemandLedger::IsAdmitted(const FGMADADemandRequest& Request, TFunctionRef<EGMADAProviderReadiness(FName)> ReadinessOf)
{
	if (Request.SectorIds.Num() == 0)
	{
		return false;
	}
	const EGMADADemandLevel Level = GMADARequiredLevel(Request.Class);
	for (const FName& SectorId : Request.SectorIds)
	{
		if (!GMADAReadinessMeets(ReadinessOf(SectorId), Level))
		{
			return false;
		}
	}
	return true;
}
