#include "TricityRestoreScheduler.h"

#include "Algo/StableSort.h"
#include "Dom/JsonObject.h"
#include "TricityGameSave.h"

#define LOCTEXT_NAMESPACE "TricitySave"

const TCHAR* FTricityRestoreScheduler::PhaseName(int32 Phase)
{
	switch (Phase)
	{
	case 0:  return TEXT("environment");
	case 1:  return TEXT("placement");
	case 2:  return TEXT("pawn");
	case 3:  return TEXT("late");
	default: return TEXT("finished");
	}
}

void FTricityRestoreScheduler::Start(TArray<TSharedPtr<ITricitySaveProvider>> Providers, const UTricityGameSave& Save, float InPhaseTimeoutSeconds)
{
	Entries.Reset();
	Log.Reset();
	FailedCount = 0;
	PhaseIndex = 0;
	PhaseSeconds = 0.0;
	PhaseTimeoutSeconds = FMath::Max(0.5f, InPhaseTimeoutSeconds);

	Providers.RemoveAll([](const TSharedPtr<ITricitySaveProvider>& P) { return !P.IsValid(); });
	Algo::StableSort(Providers, [](const TSharedPtr<ITricitySaveProvider>& A, const TSharedPtr<ITricitySaveProvider>& B)
	{
		if (A->GetRestorePhase() != B->GetRestorePhase())
		{
			return static_cast<uint8>(A->GetRestorePhase()) < static_cast<uint8>(B->GetRestorePhase());
		}
		return A->GetRestoreOrder() < B->GetRestoreOrder();
	});

	for (const TSharedPtr<ITricitySaveProvider>& Provider : Providers)
	{
		FEntry& Entry = Entries.AddDefaulted_GetRef();
		Entry.Provider = Provider;
		int32 SavedVersion = 0;
		TSharedPtr<FJsonObject> Section = Save.GetSection(Provider->GetSectionId(), &SavedVersion);
		const int32 Current = Provider->GetSectionVersion();
		if (Section.IsValid() && SavedVersion != Current)
		{
			const bool bMigrated = SavedVersion < Current && Provider->MigrateSection(*Section, SavedVersion);
			Log.Add(FString::Printf(TEXT("%s: section v%d -> v%d %s"), *Provider->GetSectionId().ToString(), SavedVersion, Current,
				bMigrated ? TEXT("migrated") : TEXT("dropped")));
			if (!bMigrated)
			{
				Section.Reset();
			}
		}
		Entry.Section = Section;
	}
	bRunning = true;
}

bool FTricityRestoreScheduler::Tick(FTricityRestoreContext Context, float DeltaSeconds)
{
	if (!bRunning)
	{
		return false;
	}
	PhaseSeconds += DeltaSeconds;
	while (PhaseIndex < NumPhases)
	{
		Context.PhaseSeconds = PhaseSeconds;
		bool bPending = false;
		for (FEntry& Entry : Entries)
		{
			if (static_cast<int32>(Entry.Provider->GetRestorePhase()) != PhaseIndex || Entry.Status != ETricityRestoreStatus::Pending)
			{
				continue;
			}
			if (!Entry.bStarted)
			{
				Entry.bStarted = true;
				Entry.Provider->BeginRestore(Context, Entry.Section);
			}
			Entry.Status = Entry.Provider->TickRestore(Context, DeltaSeconds);
			if (Entry.Status == ETricityRestoreStatus::Failed)
			{
				++FailedCount;
				Log.Add(FString::Printf(TEXT("%s failed after %.1f s"), *Entry.Provider->GetSectionId().ToString(), PhaseSeconds));
			}
			bPending |= Entry.Status == ETricityRestoreStatus::Pending;
		}

		if (bPending)
		{
			if (PhaseSeconds < PhaseTimeoutSeconds)
			{
				return true;
			}
			for (FEntry& Entry : Entries)
			{
				if (static_cast<int32>(Entry.Provider->GetRestorePhase()) == PhaseIndex && Entry.Status == ETricityRestoreStatus::Pending)
				{
					Entry.Provider->AbortRestore(Context);
					Entry.Status = ETricityRestoreStatus::Failed;
					++FailedCount;
					Log.Add(FString::Printf(TEXT("%s timed out after %.1f s"), *Entry.Provider->GetSectionId().ToString(), PhaseSeconds));
				}
			}
		}
		Log.Add(FString::Printf(TEXT("phase %s finished in %.2f s"), PhaseName(PhaseIndex), PhaseSeconds));
		++PhaseIndex;
		PhaseSeconds = 0.0;
	}
	bRunning = false;
	return false;
}

void FTricityRestoreScheduler::Abort(FTricityRestoreContext Context)
{
	for (FEntry& Entry : Entries)
	{
		if (Entry.bStarted && Entry.Status == ETricityRestoreStatus::Pending)
		{
			Entry.Provider->AbortRestore(Context);
			Entry.Status = ETricityRestoreStatus::Failed;
			++FailedCount;
		}
	}
	if (bRunning)
	{
		Log.Add(FString::Printf(TEXT("aborted during %s"), PhaseName(PhaseIndex)));
	}
	bRunning = false;
}

FText FTricityRestoreScheduler::GetStatusText() const
{
	for (const FEntry& Entry : Entries)
	{
		if (Entry.bStarted && Entry.Status == ETricityRestoreStatus::Pending)
		{
			const FText Text = Entry.Provider->GetRestoreStatusText();
			if (!Text.IsEmpty())
			{
				return Text;
			}
		}
	}
	switch (PhaseIndex)
	{
	case 0:  return LOCTEXT("PhaseEnvironment", "Setting the sky");
	case 1:  return LOCTEXT("PhasePlacement", "Finding your spot");
	case 2:  return LOCTEXT("PhasePawn", "Getting you ready");
	default: return LOCTEXT("PhaseLate", "Settling in");
	}
}

#undef LOCTEXT_NAMESPACE
