#include "GMADASectorStreamingSubsystem.h"

#include "Engine/World.h"
#include "GMADAGeoSubsystem.h"
#include "GMADAWorldCore.h"
#include "GMADAWorldPartitionProvider.h"
#include "GMADAWorldSubsystem.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMemory.h"
#include "Misc/OutputDevice.h"

namespace
{
	TAutoConsoleVariable<int32> CVarStreamingEnable(
		TEXT("gmada.Streaming.Enable"), 1,
		TEXT("GMADA sector streaming: 1 publishes consumer demand to the providers, 0 withdraws all of it (leases are kept)."),
		ECVF_Default);

	TAutoConsoleVariable<int32> CVarMaxSpeculative(
		TEXT("gmada.Streaming.MaxSpeculativeSectors"), -1,
		TEXT("Speculative sector slots. -1 uses the streaming/default profile, or 6 without one."),
		ECVF_Default);

	TAutoConsoleVariable<float> CVarSummarySeconds(
		TEXT("gmada.Streaming.LogSummarySeconds"), 0.f,
		TEXT("Seconds between '[GMADA] streaming summary' log lines. 0 turns them off."),
		ECVF_Default);

	constexpr float EvaluateIntervalSeconds = 0.2f;
	constexpr float MemoryIntervalSeconds = 1.0f;
	constexpr double FocusMoveCm = 2500.0;
	const FName StreamingCategory(TEXT("streaming"));
	const FName DefaultProfileName(TEXT("default"));

	int32 ReadinessRank(EGMADAProviderReadiness Readiness)
	{
		switch (Readiness)
		{
		case EGMADAProviderReadiness::Failed: return 0;
		case EGMADAProviderReadiness::NoContent: return 1;
		case EGMADAProviderReadiness::Pending: return 2;
		case EGMADAProviderReadiness::Loaded: return 3;
		case EGMADAProviderReadiness::Activated: return 4;
		default: return 5;
		}
	}

	bool FocusChanged(const TArray<FVector>& Previous, const TArray<FVector>& Current)
	{
		if (Previous.Num() != Current.Num())
		{
			return true;
		}
		for (int32 Index = 0; Index < Previous.Num(); ++Index)
		{
			if (FVector::DistSquared2D(Previous[Index], Current[Index]) > FMath::Square(FocusMoveCm))
			{
				return true;
			}
		}
		return false;
	}

	bool IsIdle(EGMADASectorState State)
	{
		return State == EGMADASectorState::MetadataReady || State == EGMADASectorState::Unregistered;
	}

	FString JoinNames(const TArray<FName>& Names)
	{
		FString Joined;
		for (const FName& Name : Names)
		{
			if (!Joined.IsEmpty())
			{
				Joined += TEXT(",");
			}
			Joined += Name.ToString();
		}
		return Joined;
	}
}

bool UGMADASectorStreamingSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UGMADASectorStreamingSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Collection.InitializeDependency<UGMADAGeoSubsystem>();
	if (UGMADAWorldSubsystem* WorldCore = Collection.InitializeDependency<UGMADAWorldSubsystem>())
	{
		PilotHandle = WorldCore->OnPilotStateChanged.AddUObject(this, &UGMADASectorStreamingSubsystem::HandlePilotStateChanged);
		if (WorldCore->IsPilotActive())
		{
			Activate(WorldCore->GetGeneration());
		}
	}
}

void UGMADASectorStreamingSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		if (UGMADAWorldSubsystem* WorldCore = World->GetSubsystem<UGMADAWorldSubsystem>())
		{
			WorldCore->OnPilotStateChanged.Remove(PilotHandle);
		}
	}
	PilotHandle.Reset();
	Deactivate(TEXT("world ended"));
	Super::Deinitialize();
}

TStatId UGMADASectorStreamingSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UGMADASectorStreamingSubsystem, STATGROUP_Tickables);
}

bool UGMADASectorStreamingSubsystem::IsTickable() const
{
	return bActive;
}

double UGMADASectorStreamingSubsystem::NowSeconds() const
{
	const UWorld* World = GetWorld();
	return World ? World->GetRealTimeSeconds() : 0.0;
}

void UGMADASectorStreamingSubsystem::HandlePilotStateChanged(bool bPilotActive, uint32 Generation)
{
	if (bPilotActive)
	{
		Activate(Generation);
	}
	else
	{
		Deactivate(TEXT("pilot ended"));
	}
}

void UGMADASectorStreamingSubsystem::Activate(uint32 Generation)
{
	if (bActive && PilotGeneration == Generation)
	{
		return;
	}
	UWorld* World = GetWorld();
	const UGMADAWorldSubsystem* WorldCore = World ? World->GetSubsystem<UGMADAWorldSubsystem>() : nullptr;
	const UGMADAGeoSubsystem* Geo = World ? World->GetSubsystem<UGMADAGeoSubsystem>() : nullptr;
	if (!World || !WorldCore || !Geo || !Geo->HasSnapshot())
	{
		return;
	}

	const FGMADAProfileLibrary& Profiles = WorldCore->GetProfiles();
	Budget = FGMADAStreamingBudgetManager();
	Budget.MaxSlots = FMath::Clamp(FMath::RoundToInt32(Profiles.GetNumber(StreamingCategory, DefaultProfileName, TEXT("max_speculative_sectors"), 6.0)), 0, 64);
	Budget.EnterPressure = FMath::Clamp(Profiles.GetNumber(StreamingCategory, DefaultProfileName, TEXT("pressure_enter"), 0.85), 0.1, 1.0);
	Budget.ExitPressure = FMath::Clamp(Profiles.GetNumber(StreamingCategory, DefaultProfileName, TEXT("pressure_exit"), 0.70), 0.05, Budget.EnterPressure);
	Budget.EnterWindows = FMath::Clamp(FMath::RoundToInt32(Profiles.GetNumber(StreamingCategory, DefaultProfileName, TEXT("pressure_enter_windows"), 2.0)), 1, 60);
	Budget.ExitWindows = FMath::Clamp(FMath::RoundToInt32(Profiles.GetNumber(StreamingCategory, DefaultProfileName, TEXT("pressure_exit_windows"), 3.0)), 1, 120);
	GraceSeconds = FMath::Clamp(Profiles.GetNumber(StreamingCategory, DefaultProfileName, TEXT("cooldown_s"), 2.0), 0.0, 60.0);
	MaxAttempts = FMath::Clamp(FMath::RoundToInt32(Profiles.GetNumber(StreamingCategory, DefaultProfileName, TEXT("max_attempts"), 3.0)), 1, 10);

	bActive = true;
	PilotGeneration = Generation;
	bDirty = true;
	EvaluateAccumulator = 0.f;
	MemoryAccumulator = MemoryIntervalSeconds;
	SummaryAccumulator = 0.f;

	if (FGMADAWorldPartitionProvider::IsAvailable(World))
	{
		RegisterProvider(MakeShared<FGMADAWorldPartitionProvider>(*World, Profiles, Geo->GetFrame()));
	}
	else
	{
		UE_LOG(LogGMADAWorldCore, Warning, TEXT("[GMADA] sector streaming: this world has no World Partition, so no sector demand can be admitted"));
	}
	UE_LOG(LogGMADAWorldCore, Log, TEXT("[GMADA] sector streaming active: %d provider(s), %d speculative slots, cooldown %.1fs, pressure %.2f/%.2f"),
		Providers.Num(), Budget.MaxSlots, GraceSeconds, Budget.EnterPressure, Budget.ExitPressure);
}

void UGMADASectorStreamingSubsystem::Deactivate(const TCHAR* Reason)
{
	const bool bWasActive = bActive;
	bActive = false;
	const TArray<TSharedRef<IGMADASectorStreamingProvider>> Shutting = MoveTemp(Providers);
	Providers.Reset();
	for (const TSharedRef<IGMADASectorStreamingProvider>& Provider : Shutting)
	{
		Provider->Shutdown();
	}
	for (const TPair<FName, bool>& Admission : Admissions)
	{
		if (Admission.Value)
		{
			OnAdmissionChanged.Broadcast(Admission.Key, false);
		}
	}
	Admissions.Reset();
	Ledger.Reset();
	Sectors.Reset();
	Budget.ReturnAll();
	if (bWasActive)
	{
		UE_LOG(LogGMADAWorldCore, Log, TEXT("[GMADA] sector streaming stopped (%s)"), Reason);
	}
}

bool UGMADASectorStreamingSubsystem::AcquireDemand(const FGMADADemandRequest& Request, FName& OutStatus)
{
	if (!bActive)
	{
		OutStatus = TEXT("GMADA-NO-PILOT");
		return false;
	}
	const UGMADAGeoSubsystem* Geo = GetWorld() ? GetWorld()->GetSubsystem<UGMADAGeoSubsystem>() : nullptr;
	for (const FName& SectorId : Request.SectorIds)
	{
		if (!Geo || !Geo->FindSector(SectorId))
		{
			OutStatus = TEXT("GMADA-DEMAND-UNKNOWN-SECTOR");
			return false;
		}
	}
	if (!Ledger.Upsert(Request, OutStatus))
	{
		return false;
	}
	bDirty = true;
	return true;
}

void UGMADASectorStreamingSubsystem::ReleaseDemand(FName DemandId)
{
	if (Ledger.Release(DemandId))
	{
		bDirty = true;
	}
}

int32 UGMADASectorStreamingSubsystem::ReleaseConsumer(FName ConsumerId)
{
	const int32 Released = Ledger.ReleaseConsumer(ConsumerId);
	bDirty |= Released > 0;
	return Released;
}

void UGMADASectorStreamingSubsystem::RegisterProvider(const TSharedRef<IGMADASectorStreamingProvider>& Provider)
{
	const FName ProviderId = Provider->GetProviderId();
	UnregisterProvider(ProviderId);
	Providers.Add(Provider);
	bDirty = true;
	UE_LOG(LogGMADAWorldCore, Log, TEXT("[GMADA] streaming provider %s registered"), *ProviderId.ToString());
}

void UGMADASectorStreamingSubsystem::UnregisterProvider(FName ProviderId)
{
	bool bRemoved = false;
	for (int32 Index = Providers.Num() - 1; Index >= 0; --Index)
	{
		if (Providers[Index]->GetProviderId() == ProviderId)
		{
			const TSharedRef<IGMADASectorStreamingProvider> Removed = Providers[Index];
			Providers.RemoveAt(Index);
			Removed->Shutdown();
			bRemoved = true;
		}
	}
	if (bRemoved)
	{
		for (TPair<FName, FSectorRuntime>& Pair : Sectors)
		{
			Pair.Value.AppliedProviders.Remove(ProviderId);
		}
		bDirty = true;
	}
}

void UGMADASectorStreamingSubsystem::Tick(float DeltaTime)
{
	if (!bActive)
	{
		return;
	}
	const TArray<TSharedRef<IGMADASectorStreamingProvider>> Ticking = Providers;
	for (const TSharedRef<IGMADASectorStreamingProvider>& Provider : Ticking)
	{
		Provider->Tick(DeltaTime);
	}

	MemoryAccumulator += DeltaTime;
	if (MemoryAccumulator >= MemoryIntervalSeconds)
	{
		MemoryAccumulator = 0.f;
		SampleMemory();
	}

	EvaluateAccumulator += DeltaTime;
	if (bDirty || EvaluateAccumulator >= EvaluateIntervalSeconds)
	{
		EvaluateAccumulator = 0.f;
		bDirty = false;
		Evaluate(NowSeconds());
	}

	const float SummarySeconds = CVarSummarySeconds.GetValueOnGameThread();
	if (SummarySeconds > 0.f)
	{
		SummaryAccumulator += DeltaTime;
		if (SummaryAccumulator >= SummarySeconds)
		{
			SummaryAccumulator = 0.f;
			int32 Counts[static_cast<int32>(EGMADASectorState::RetryScheduled) + 1] = {};
			int32 Deferred = 0;
			for (const TPair<FName, FSectorRuntime>& Pair : Sectors)
			{
				++Counts[static_cast<int32>(Pair.Value.State)];
				Deferred += Pair.Value.bDeferred ? 1 : 0;
			}
			int32 Admitted = 0;
			for (const TPair<FName, bool>& Admission : Admissions)
			{
				Admitted += Admission.Value ? 1 : 0;
			}
			UE_LOG(LogGMADAWorldCore, Log,
				TEXT("[GMADA] streaming summary demands=%d admitted=%d sectors=%d active=%d loaded=%d preloading=%d requested=%d cooling=%d failed=%d deferred=%d slots=%d/%d pressure=%d mem=%.0f%%"),
				Ledger.Num(), Admitted, Sectors.Num(),
				Counts[static_cast<int32>(EGMADASectorState::Active)],
				Counts[static_cast<int32>(EGMADASectorState::Loaded)],
				Counts[static_cast<int32>(EGMADASectorState::Preloading)],
				Counts[static_cast<int32>(EGMADASectorState::Requested)],
				Counts[static_cast<int32>(EGMADASectorState::CoolingDown)],
				Counts[static_cast<int32>(EGMADASectorState::Failed)] + Counts[static_cast<int32>(EGMADASectorState::RetryScheduled)],
				Deferred, Budget.NumReserved(), Budget.MaxSlots, Budget.IsUnderPressure() ? 1 : 0, Budget.GetLastSample() * 100.0);
		}
	}
}

void UGMADASectorStreamingSubsystem::SampleMemory()
{
	const FPlatformMemoryStats Stats = FPlatformMemory::GetStats();
	const double Total = double(Stats.TotalPhysical);
	const double Used = Total > 0.0 ? 1.0 - double(Stats.AvailablePhysical) / Total : 0.0;
	if (Budget.Observe(Used))
	{
		bDirty = true;
		if (Budget.IsUnderPressure())
		{
			UE_LOG(LogGMADAWorldCore, Warning, TEXT("[GMADA] streaming memory pressure: %.0f%% of physical memory in use; speculative look-ahead is suspended"), Used * 100.0);
		}
		else
		{
			UE_LOG(LogGMADAWorldCore, Log, TEXT("[GMADA] streaming memory pressure cleared at %.0f%%; speculative look-ahead resumes"), Used * 100.0);
		}
	}
}

void UGMADASectorStreamingSubsystem::Evaluate(double Now)
{
	UWorld* World = GetWorld();
	const UGMADAGeoSubsystem* Geo = World ? World->GetSubsystem<UGMADAGeoSubsystem>() : nullptr;
	if (!Geo || !Geo->HasSnapshot())
	{
		return;
	}

	TMap<FName, FGMADASectorDemand> Wanted;
	Ledger.Aggregate(TSet<FName>(), Wanted);

	const bool bEnabled = CVarStreamingEnable.GetValueOnGameThread() != 0;
	const int32 SlotOverride = CVarMaxSpeculative.GetValueOnGameThread();
	if (SlotOverride >= 0)
	{
		Budget.MaxSlots = SlotOverride;
	}

	// Speculative sectors share the slots, nearest deadline first. Hard and navigation demand bypass the budget.
	TArray<FName> Speculative;
	for (const TPair<FName, FGMADASectorDemand>& Pair : Wanted)
	{
		if (Pair.Value.StrongestClass == EGMADADemandClass::Speculative || Pair.Value.StrongestClass == EGMADADemandClass::Visual)
		{
			Speculative.Add(Pair.Key);
		}
	}
	Speculative.Sort([&Wanted](const FName& A, const FName& B)
	{
		const double DeadlineA = Wanted[A].EarliestDeadlineSeconds > 0.0 ? Wanted[A].EarliestDeadlineSeconds : TNumericLimits<double>::Max();
		const double DeadlineB = Wanted[B].EarliestDeadlineSeconds > 0.0 ? Wanted[B].EarliestDeadlineSeconds : TNumericLimits<double>::Max();
		if (DeadlineA != DeadlineB)
		{
			return DeadlineA < DeadlineB;
		}
		return A.LexicalLess(B);
	});
	Budget.ReturnAll();
	TSet<FName> Deferred;
	for (const FName& SectorId : Speculative)
	{
		if (!Budget.Reserve(SectorId, 0))
		{
			Deferred.Add(SectorId);
		}
	}

	for (TPair<FName, FGMADASectorDemand>& Pair : Wanted)
	{
		const FName SectorId = Pair.Key;
		FGMADASectorDemand& Demand = Pair.Value;
		Demand.Descriptor = Geo->FindSector(SectorId);
		FSectorRuntime& Runtime = Sectors.FindOrAdd(SectorId);
		if (!Demand.Descriptor)
		{
			Runtime.Readiness = EGMADAProviderReadiness::Unsupported;
			SetState(SectorId, Runtime, EGMADASectorState::Unregistered, TEXT("GMADA-SECTOR-UNKNOWN"));
			continue;
		}

		if (IsIdle(Runtime.State) || Runtime.State == EGMADASectorState::Unloading)
		{
			Runtime.RequestedAt = Now;
			Runtime.bLatencyLogged = false;
			Runtime.Attempts = 0;
		}

		const bool bDefer = !bEnabled || Deferred.Contains(SectorId);
		Runtime.bDeferred = bDefer;
		if (bDefer)
		{
			const TCHAR* Why = !bEnabled ? TEXT("GMADA-STREAMING-DISABLED")
				: (Budget.IsUnderPressure() ? TEXT("GMADA-DEMAND-PRESSURE") : TEXT("GMADA-DEMAND-DEFERRED"));
			// Resident content losing its budget slot gets the same grace as released content, so a demand class
			// that drops for a moment (route re-plan, pawn swap) does not evict and reload it.
			const bool bResident = Runtime.State == EGMADASectorState::Loaded
				|| Runtime.State == EGMADASectorState::Active
				|| Runtime.State == EGMADASectorState::CoolingDown;
			if (bEnabled && bResident && Runtime.Applied != EGMADADemandLevel::None)
			{
				if (Runtime.State != EGMADASectorState::CoolingDown)
				{
					Runtime.CoolUntil = Now + GraceSeconds;
					SetState(SectorId, Runtime, EGMADASectorState::CoolingDown, Why);
					continue;
				}
				if (Now < Runtime.CoolUntil)
				{
					continue;
				}
			}
			if (Runtime.Applied != EGMADADemandLevel::None)
			{
				WithdrawFromProviders(SectorId, Runtime);
			}
			Runtime.Readiness = EGMADAProviderReadiness::Pending;
			SetState(SectorId, Runtime, EGMADASectorState::Requested, Why);
			continue;
		}

		if (Runtime.State == EGMADASectorState::RetryScheduled)
		{
			if (Now < Runtime.RetryAt)
			{
				continue;
			}
			WithdrawFromProviders(SectorId, Runtime);
			++Runtime.Attempts;
			Runtime.RequestedAt = Now;
			Runtime.bLatencyLogged = false;
		}
		if (Runtime.State == EGMADASectorState::Failed && Runtime.Attempts >= MaxAttempts)
		{
			continue;
		}

		ApplyToProviders(SectorId, Runtime, Demand, false);
		const EGMADAProviderReadiness Readiness = QueryProviders(SectorId);
		Runtime.Readiness = Readiness;
		switch (Readiness)
		{
		case EGMADAProviderReadiness::Unsupported:
			SetState(SectorId, Runtime, EGMADASectorState::Requested, TEXT("GMADA-STREAMING-UNPROVIDED"));
			break;
		case EGMADAProviderReadiness::NoContent:
			SetState(SectorId, Runtime, EGMADASectorState::Requested, TEXT("GMADA-STREAMING-NO-CONTENT"));
			break;
		case EGMADAProviderReadiness::Pending:
			SetState(SectorId, Runtime, EGMADASectorState::Preloading, TEXT("GMADA-STREAMING-PENDING"));
			break;
		case EGMADAProviderReadiness::Loaded:
			SetState(SectorId, Runtime, EGMADASectorState::Loaded, TEXT("GMADA-STREAMING-LOADED"));
			break;
		case EGMADAProviderReadiness::Activated:
			SetState(SectorId, Runtime, EGMADASectorState::Active, TEXT("GMADA-STREAMING-ACTIVE"));
			break;
		case EGMADAProviderReadiness::Failed:
		default:
			if (Runtime.Attempts + 1 >= MaxAttempts)
			{
				Runtime.Attempts = MaxAttempts;
				SetState(SectorId, Runtime, EGMADASectorState::Failed, TEXT("GMADA-STREAMING-FAILED-HOLD"));
			}
			else
			{
				Runtime.RetryAt = Now + FMath::Min(8.0, FMath::Pow(2.0, double(Runtime.Attempts)));
				SetState(SectorId, Runtime, EGMADASectorState::RetryScheduled, TEXT("GMADA-STREAMING-RETRY"));
			}
			break;
		}

		if (!Runtime.bLatencyLogged && GMADAReadinessMeets(Readiness, Demand.Level))
		{
			Runtime.bLatencyLogged = true;
			UE_LOG(LogGMADAWorldCore, Log, TEXT("[GMADA] sector %s %s in %.2fs (%s, %d focus)"),
				*SectorId.ToString(), GMADADemandLevelName(Demand.Level), Now - Runtime.RequestedAt,
				GMADADemandClassName(Demand.StrongestClass), Demand.FocusCm.Num());
		}
	}

	TArray<FName> Finished;
	for (TPair<FName, FSectorRuntime>& Pair : Sectors)
	{
		if (Wanted.Contains(Pair.Key))
		{
			continue;
		}
		FSectorRuntime& Runtime = Pair.Value;
		Runtime.bDeferred = false;
		if (Runtime.State == EGMADASectorState::CoolingDown)
		{
			if (Now >= Runtime.CoolUntil)
			{
				WithdrawFromProviders(Pair.Key, Runtime);
				SetState(Pair.Key, Runtime, EGMADASectorState::Unloading, TEXT("GMADA-STREAMING-RELEASED"));
			}
		}
		else if (Runtime.State == EGMADASectorState::Unloading || IsIdle(Runtime.State) || Runtime.Applied == EGMADADemandLevel::None)
		{
			WithdrawFromProviders(Pair.Key, Runtime);
			SetState(Pair.Key, Runtime, EGMADASectorState::MetadataReady, NAME_None);
			Finished.Add(Pair.Key);
		}
		else
		{
			Runtime.CoolUntil = Now + GraceSeconds;
			SetState(Pair.Key, Runtime, EGMADASectorState::CoolingDown, TEXT("GMADA-STREAMING-COOLDOWN"));
		}
	}
	for (const FName& SectorId : Finished)
	{
		Sectors.Remove(SectorId);
	}

	UpdateAdmissions();
}

void UGMADASectorStreamingSubsystem::ApplyToProviders(FName SectorId, FSectorRuntime& Runtime, const FGMADASectorDemand& Demand, bool bForce)
{
	const bool bChanged = bForce
		|| Runtime.Applied != Demand.Level
		|| Runtime.AppliedClass != Demand.StrongestClass
		|| FocusChanged(Runtime.AppliedFocus, Demand.FocusCm);
	const TArray<TSharedRef<IGMADASectorStreamingProvider>> Targets = Providers;
	for (const TSharedRef<IGMADASectorStreamingProvider>& Provider : Targets)
	{
		if (!Demand.Descriptor || !Provider->HandlesSector(*Demand.Descriptor))
		{
			continue;
		}
		const FName ProviderId = Provider->GetProviderId();
		if (bChanged || !Runtime.AppliedProviders.Contains(ProviderId))
		{
			Provider->ApplyDemand(Demand);
			Runtime.AppliedProviders.Add(ProviderId);
		}
	}
	Runtime.Applied = Demand.Level;
	Runtime.AppliedClass = Demand.StrongestClass;
	Runtime.AppliedFocus = Demand.FocusCm;
}

void UGMADASectorStreamingSubsystem::WithdrawFromProviders(FName SectorId, FSectorRuntime& Runtime)
{
	const UGMADAGeoSubsystem* Geo = GetWorld() ? GetWorld()->GetSubsystem<UGMADAGeoSubsystem>() : nullptr;
	FGMADASectorDemand Withdraw;
	Withdraw.SectorId = SectorId;
	Withdraw.Level = EGMADADemandLevel::None;
	Withdraw.Descriptor = Geo ? Geo->FindSector(SectorId) : nullptr;
	const TArray<TSharedRef<IGMADASectorStreamingProvider>> Targets = Providers;
	for (const TSharedRef<IGMADASectorStreamingProvider>& Provider : Targets)
	{
		if (Runtime.AppliedProviders.Contains(Provider->GetProviderId()))
		{
			Provider->ApplyDemand(Withdraw);
		}
	}
	Runtime.AppliedProviders.Reset();
	Runtime.Applied = EGMADADemandLevel::None;
	Runtime.AppliedClass = EGMADADemandClass::Visual;
	Runtime.AppliedFocus.Reset();
}

EGMADAProviderReadiness UGMADASectorStreamingSubsystem::QueryProviders(FName SectorId) const
{
	const UGMADAGeoSubsystem* Geo = GetWorld() ? GetWorld()->GetSubsystem<UGMADAGeoSubsystem>() : nullptr;
	const FGMADASectorDescriptor* Descriptor = Geo ? Geo->FindSector(SectorId) : nullptr;
	if (!Descriptor)
	{
		return EGMADAProviderReadiness::Unsupported;
	}
	EGMADAProviderReadiness Result = EGMADAProviderReadiness::Unsupported;
	int32 Worst = TNumericLimits<int32>::Max();
	for (const TSharedRef<IGMADASectorStreamingProvider>& Provider : Providers)
	{
		if (!Provider->HandlesSector(*Descriptor))
		{
			continue;
		}
		const EGMADAProviderReadiness Readiness = Provider->QueryReadiness(SectorId);
		const int32 Rank = ReadinessRank(Readiness);
		if (Rank < Worst)
		{
			Worst = Rank;
			Result = Readiness;
		}
	}
	return Result;
}

void UGMADASectorStreamingSubsystem::SetState(FName SectorId, FSectorRuntime& Runtime, EGMADASectorState NewState, FName Diagnostic)
{
	Runtime.Diagnostic = Diagnostic;
	if (Runtime.State == NewState)
	{
		return;
	}
	const EGMADASectorState Previous = Runtime.State;
	Runtime.State = NewState;
	UE_LOG(LogGMADAWorldCore, Log, TEXT("[GMADA] sector %s %s -> %s (%s)"),
		*SectorId.ToString(), GMADASectorStateName(Previous), GMADASectorStateName(NewState),
		Diagnostic.IsNone() ? TEXT("-") : *Diagnostic.ToString());
	OnSectorStateChanged.Broadcast(SectorId, Previous, NewState);
}

void UGMADASectorStreamingSubsystem::UpdateAdmissions()
{
	TArray<FName> DemandIds;
	Ledger.GetDemandIds(DemandIds);
	const TSet<FName> Live(DemandIds);
	for (auto It = Admissions.CreateIterator(); It; ++It)
	{
		if (!Live.Contains(It.Key()))
		{
			const FName Released = It.Key();
			const bool bWasAdmitted = It.Value();
			It.RemoveCurrent();
			if (bWasAdmitted)
			{
				UE_LOG(LogGMADAWorldCore, Log, TEXT("[GMADA] demand %s released"), *Released.ToString());
				OnAdmissionChanged.Broadcast(Released, false);
			}
		}
	}

	auto ReadinessOf = [this](FName SectorId)
	{
		const FSectorRuntime* Runtime = Sectors.Find(SectorId);
		return (Runtime && !Runtime->bDeferred) ? Runtime->Readiness : EGMADAProviderReadiness::Pending;
	};
	for (const FName& DemandId : DemandIds)
	{
		const FGMADADemandRequest* Request = Ledger.Find(DemandId);
		if (!Request)
		{
			continue;
		}
		const bool bAdmitted = FGMADADemandLedger::IsAdmitted(*Request, ReadinessOf);
		bool* Known = Admissions.Find(DemandId);
		if (!Known)
		{
			Admissions.Add(DemandId, bAdmitted);
			if (!bAdmitted)
			{
				continue;
			}
		}
		else if (*Known == bAdmitted)
		{
			continue;
		}
		else
		{
			*Known = bAdmitted;
		}
		UE_LOG(LogGMADAWorldCore, Log, TEXT("[GMADA] demand %s %s (%s: %s)"),
			*DemandId.ToString(), bAdmitted ? TEXT("admitted") : TEXT("withdrawn from admission"),
			GMADADemandClassName(Request->Class), *JoinNames(Request->SectorIds));
		OnAdmissionChanged.Broadcast(DemandId, bAdmitted);
	}
}

bool UGMADASectorStreamingSubsystem::HasProviderFor(FName SectorId) const
{
	const UGMADAGeoSubsystem* Geo = GetWorld() ? GetWorld()->GetSubsystem<UGMADAGeoSubsystem>() : nullptr;
	const FGMADASectorDescriptor* Descriptor = Geo ? Geo->FindSector(SectorId) : nullptr;
	if (!bActive || !Descriptor)
	{
		return false;
	}
	for (const TSharedRef<IGMADASectorStreamingProvider>& Provider : Providers)
	{
		if (Provider->HandlesSector(*Descriptor))
		{
			return true;
		}
	}
	return false;
}

bool UGMADASectorStreamingSubsystem::IsDemandAdmitted(FName DemandId) const
{
	const bool* Admitted = Admissions.Find(DemandId);
	return Admitted && *Admitted;
}

EGMADASectorState UGMADASectorStreamingSubsystem::GetSectorState(FName SectorId) const
{
	if (const FSectorRuntime* Runtime = Sectors.Find(SectorId))
	{
		return Runtime->State;
	}
	const UGMADAGeoSubsystem* Geo = GetWorld() ? GetWorld()->GetSubsystem<UGMADAGeoSubsystem>() : nullptr;
	return (Geo && Geo->FindSector(SectorId)) ? EGMADASectorState::MetadataReady : EGMADASectorState::Unregistered;
}

FName UGMADASectorStreamingSubsystem::GetSectorDiagnostic(FName SectorId) const
{
	const FSectorRuntime* Runtime = Sectors.Find(SectorId);
	return Runtime ? Runtime->Diagnostic : NAME_None;
}

void UGMADASectorStreamingSubsystem::DumpStatus(FOutputDevice& Ar) const
{
	Ar.Logf(TEXT("[GMADA] streaming %s generation=%u providers=%d demands=%d sectors=%d slots=%d/%d pressure=%d memory=%.0f%%"),
		bActive ? TEXT("active") : TEXT("inactive"), PilotGeneration, Providers.Num(), Ledger.Num(), Sectors.Num(),
		Budget.NumReserved(), Budget.MaxSlots, Budget.IsUnderPressure() ? 1 : 0, Budget.GetLastSample() * 100.0);
	for (const TSharedRef<IGMADASectorStreamingProvider>& Provider : Providers)
	{
		Ar.Logf(TEXT("  provider %s"), *Provider->GetProviderId().ToString());
	}
	TArray<FName> DemandIds;
	Ledger.GetDemandIds(DemandIds);
	DemandIds.Sort(FNameLexicalLess());
	for (const FName& DemandId : DemandIds)
	{
		const FGMADADemandRequest* Request = Ledger.Find(DemandId);
		Ar.Logf(TEXT("  demand %s consumer=%s class=%s admitted=%d sectors=%s"),
			*DemandId.ToString(), *Request->ConsumerId.ToString(), GMADADemandClassName(Request->Class),
			IsDemandAdmitted(DemandId) ? 1 : 0, *JoinNames(Request->SectorIds));
	}
	for (const TPair<FName, FSectorRuntime>& Pair : Sectors)
	{
		Ar.Logf(TEXT("  sector %s state=%s applied=%s readiness=%s deferred=%d diag=%s"),
			*Pair.Key.ToString(), GMADASectorStateName(Pair.Value.State), GMADADemandLevelName(Pair.Value.Applied),
			GMADAReadinessName(Pair.Value.Readiness), Pair.Value.bDeferred ? 1 : 0,
			Pair.Value.Diagnostic.IsNone() ? TEXT("-") : *Pair.Value.Diagnostic.ToString());
	}
}
