// Runs save providers phase by phase. Plain C++ so the ordering, timeouts and migration rules can be tested
// without a world.

#pragma once

#include "CoreMinimal.h"
#include "TricitySaveProvider.h"

class UTricityGameSave;

class TRICITYSAVELOAD_API FTricityRestoreScheduler
{
public:
	static constexpr int32 NumPhases = 4;

	struct FEntry
	{
		TSharedPtr<ITricitySaveProvider> Provider;
		TSharedPtr<FJsonObject> Section;
		ETricityRestoreStatus Status = ETricityRestoreStatus::Pending;
		bool bStarted = false;
	};

	/** Orders the providers and resolves each one's section, migrating or dropping old versions. */
	void Start(TArray<TSharedPtr<ITricitySaveProvider>> Providers, const UTricityGameSave& Save, float InPhaseTimeoutSeconds);
	/** Advances the current phase. Returns true while work remains. */
	bool Tick(FTricityRestoreContext Context, float DeltaSeconds);
	/** Tells every started, unfinished provider to stop. */
	void Abort(FTricityRestoreContext Context);

	bool IsRunning() const { return bRunning; }
	int32 GetFailureCount() const { return FailedCount; }
	/** 0..3 while running, NumPhases once finished. */
	int32 GetCurrentPhase() const { return PhaseIndex; }
	FText GetStatusText() const;
	const TArray<FString>& GetLog() const { return Log; }
	const TArray<FEntry>& GetEntries() const { return Entries; }

	static const TCHAR* PhaseName(int32 Phase);

private:
	TArray<FEntry> Entries;
	TArray<FString> Log;
	int32 PhaseIndex = 0;
	double PhaseSeconds = 0.0;
	float PhaseTimeoutSeconds = 30.f;
	int32 FailedCount = 0;
	bool bRunning = false;
};
