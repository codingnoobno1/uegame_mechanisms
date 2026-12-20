#include "TricityResidencyTracker.h"

bool FTricityResidencyTracker::Request(FName FeatureId, FName BuildId, double NowSeconds, float TimeoutSeconds, int32 MaxAttempts)
{
	if (FeatureId.IsNone())
	{
		return false;
	}

	FRecord& Record = Records.FindOrAdd(FeatureId);
	Record.FeatureId = FeatureId;
	Record.BuildId = BuildId.IsNone() ? FName(TEXT("unverified")) : BuildId;
	Record.Snapshot = BeginTricityResidency(NowSeconds, TimeoutSeconds, MaxAttempts);
	return true;
}

bool FTricityResidencyTracker::Cancel(FName FeatureId)
{
	FRecord* Record = Records.Find(FeatureId);
	if (!Record)
	{
		return false;
	}
	Record->Snapshot = CancelTricityResidency(Record->Snapshot);
	return true;
}

void FTricityResidencyTracker::ReleaseAll()
{
	for (TPair<FName, FRecord>& Pair : Records)
	{
		Pair.Value.Snapshot = CancelTricityResidency(Pair.Value.Snapshot);
	}
}

bool FTricityResidencyTracker::ApplyObservation(
	FName FeatureId,
	const FTricityResidencyObservation& Observation,
	double NowSeconds,
	uint64 CallbackGeneration)
{
	FRecord* Record = Records.Find(FeatureId);
	if (!Record)
	{
		return false;
	}

	const FTricityResidencyStep Step = AdvanceTricityResidency(
		Record->Snapshot, Observation, NowSeconds, CallbackGeneration, LiveGeneration);
	if (!Step.bAccepted)
	{
		return false;
	}
	Record->Snapshot = Step.Snapshot;
	return Step.bPhaseChanged;
}

bool FTricityResidencyTracker::Contains(FName FeatureId) const
{
	return Records.Contains(FeatureId);
}

void FTricityResidencyTracker::GetFeatureIds(TArray<FName>& OutFeatureIds) const
{
	Records.GetKeys(OutFeatureIds);
}

ETricityResidencyPhase FTricityResidencyTracker::GetPhase(FName FeatureId) const
{
	const FRecord* Record = Records.Find(FeatureId);
	return Record ? Record->Snapshot.Phase : ETricityResidencyPhase::Idle;
}

FName FTricityResidencyTracker::GetDiagnostic(FName FeatureId) const
{
	const FRecord* Record = Records.Find(FeatureId);
	return Record ? Record->Snapshot.DiagnosticId : NAME_None;
}

FName FTricityResidencyTracker::GetBuildId(FName FeatureId) const
{
	const FRecord* Record = Records.Find(FeatureId);
	return Record ? Record->BuildId : NAME_None;
}

int32 FTricityResidencyTracker::GetAttempt(FName FeatureId) const
{
	const FRecord* Record = Records.Find(FeatureId);
	return Record ? Record->Snapshot.Attempt : 0;
}

bool FTricityResidencyTracker::IsTraversalAdmitted(FName FeatureId) const
{
	const FRecord* Record = Records.Find(FeatureId);
	return Record && Record->Snapshot.bAdmitTraversal;
}

bool FTricityResidencyTracker::IsGameplayAdmitted(FName FeatureId) const
{
	const FRecord* Record = Records.Find(FeatureId);
	return Record && Record->Snapshot.bAdmitGameplay;
}

bool FTricityResidencyTracker::IsDemandReleased(FName FeatureId) const
{
	const FRecord* Record = Records.Find(FeatureId);
	return Record && Record->Snapshot.bDemandReleased;
}

const FTricityResidencySnapshot* FTricityResidencyTracker::Find(FName FeatureId) const
{
	const FRecord* Record = Records.Find(FeatureId);
	return Record ? &Record->Snapshot : nullptr;
}
