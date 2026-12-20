#include "TricityResidencyPolicy.h"

namespace
{
	bool IsWaitingForCollision(ETricityResidencyPhase Phase)
	{
		return Phase == ETricityResidencyPhase::Requested
			|| Phase == ETricityResidencyPhase::LayerLoaded
			|| Phase == ETricityResidencyPhase::CellsActivated;
	}

	bool ProvesCollision(const FTricityResidencyObservation& Observation)
	{
		return Observation.bLayerPresent
			&& Observation.bLayerLoaded
			&& Observation.bCellsActivated
			&& Observation.bAssetPresent
			&& Observation.bCollisionProven
			&& !Observation.bCollisionUsesVisualProxy;
	}

	void ApplyAdmissionFlags(FTricityResidencySnapshot& Snapshot)
	{
		const ETricityResidencyPhase Phase = Snapshot.Phase;
		Snapshot.bAdmitTraversal = Phase == ETricityResidencyPhase::CollisionReady
			|| Phase == ETricityResidencyPhase::GameplayReady
			|| Phase == ETricityResidencyPhase::Visible;
		Snapshot.bAdmitGameplay = Phase == ETricityResidencyPhase::GameplayReady
			|| Phase == ETricityResidencyPhase::Visible;
		Snapshot.bVisible = Phase == ETricityResidencyPhase::Visible;
	}

	void AssignPhase(FTricityResidencyStep& Step, const FTricityResidencySnapshot& Previous, ETricityResidencyPhase Phase, FName Diagnostic)
	{
		if (Step.Snapshot.Phase != Phase || Step.Snapshot.DiagnosticId != Diagnostic || Step.Snapshot.Attempt != Previous.Attempt)
		{
			Step.bPhaseChanged = true;
		}
		Step.Snapshot.Phase = Phase;
		Step.Snapshot.DiagnosticId = Diagnostic;
		ApplyAdmissionFlags(Step.Snapshot);
	}
}

FTricityResidencySnapshot BeginTricityResidency(double NowSeconds, float TimeoutSeconds, int32 MaxAttempts)
{
	FTricityResidencySnapshot Snapshot;
	Snapshot.Phase = ETricityResidencyPhase::Requested;
	Snapshot.DiagnosticId = TricityWorldDiag::Requested();
	Snapshot.Attempt = 0;
	Snapshot.MaxAttempts = FMath::Max(1, MaxAttempts);
	Snapshot.RequestedAtSeconds = NowSeconds;
	Snapshot.TimeoutSeconds = FMath::Max(0.0, static_cast<double>(TimeoutSeconds));
	Snapshot.CollisionReadyAtSeconds = -1.0;
	Snapshot.bHoldUntilRerequest = false;
	Snapshot.bDemandReleased = false;
	ApplyAdmissionFlags(Snapshot);
	return Snapshot;
}

FTricityResidencySnapshot CancelTricityResidency(const FTricityResidencySnapshot& Current)
{
	FTricityResidencySnapshot Snapshot = Current;
	Snapshot.Phase = ETricityResidencyPhase::Cancelled;
	Snapshot.DiagnosticId = TricityWorldDiag::Cancelled();
	Snapshot.bDemandReleased = true;
	Snapshot.bHoldUntilRerequest = true;
	Snapshot.CollisionReadyAtSeconds = -1.0;
	ApplyAdmissionFlags(Snapshot);
	return Snapshot;
}

FTricityResidencyStep AdvanceTricityResidency(
	const FTricityResidencySnapshot& Current,
	const FTricityResidencyObservation& Observation,
	double NowSeconds,
	uint64 CallbackGeneration,
	uint64 LiveGeneration)
{
	FTricityResidencyStep Step;
	Step.Snapshot = Current;
	if (CallbackGeneration != LiveGeneration)
	{
		return Step;
	}
	Step.bAccepted = true;

	if (Current.Phase == ETricityResidencyPhase::Cancelled || Current.bHoldUntilRerequest)
	{
		Step.Snapshot.bAdmitTraversal = false;
		Step.Snapshot.bAdmitGameplay = false;
		Step.Snapshot.bVisible = false;
		return Step;
	}

	if (!Observation.bAssetPresent)
	{
		AssignPhase(Step, Current, ETricityResidencyPhase::SafeHold, TricityWorldDiag::MissingAsset());
		Step.Snapshot.bDemandReleased = false;
		Step.Snapshot.bHoldUntilRerequest = true;
		Step.Snapshot.CollisionReadyAtSeconds = -1.0;
		ApplyAdmissionFlags(Step.Snapshot);
		return Step;
	}

	const bool bCollision = ProvesCollision(Observation);
	const bool bWasAdmitted = Current.Phase == ETricityResidencyPhase::CollisionReady
		|| Current.Phase == ETricityResidencyPhase::GameplayReady
		|| Current.Phase == ETricityResidencyPhase::Visible;
	if (bWasAdmitted && !bCollision)
	{
		AssignPhase(Step, Current, ETricityResidencyPhase::SafeHold, TricityWorldDiag::ReadinessLost());
		Step.Snapshot.bDemandReleased = false;
		Step.Snapshot.bHoldUntilRerequest = false;
		Step.Snapshot.CollisionReadyAtSeconds = -1.0;
		ApplyAdmissionFlags(Step.Snapshot);
		return Step;
	}

	if (Current.Phase == ETricityResidencyPhase::SafeHold)
	{
		if (!bCollision)
		{
			ApplyAdmissionFlags(Step.Snapshot);
			return Step;
		}
	}
	else if (IsWaitingForCollision(Current.Phase)
		&& (NowSeconds - Current.RequestedAtSeconds) > Current.TimeoutSeconds
		&& !bCollision)
	{
		if (Current.Attempt + 1 < Current.MaxAttempts)
		{
			Step.Snapshot.Attempt = Current.Attempt + 1;
			Step.Snapshot.RequestedAtSeconds = NowSeconds;
			Step.Snapshot.CollisionReadyAtSeconds = -1.0;
			Step.Snapshot.bDemandReleased = false;
			AssignPhase(Step, Current, ETricityResidencyPhase::Requested, TricityWorldDiag::TimeoutRetry());
			return Step;
		}

		Step.Snapshot.bDemandReleased = true;
		Step.Snapshot.bHoldUntilRerequest = true;
		Step.Snapshot.CollisionReadyAtSeconds = -1.0;
		AssignPhase(Step, Current, ETricityResidencyPhase::SafeHold, TricityWorldDiag::TimeoutHold());
		return Step;
	}

	if (!Observation.bLayerPresent)
	{
		AssignPhase(Step, Current, ETricityResidencyPhase::Requested, TricityWorldDiag::MissingLayer());
		return Step;
	}
	if (!Observation.bLayerLoaded)
	{
		AssignPhase(Step, Current, ETricityResidencyPhase::Requested, TricityWorldDiag::LayerPending());
		return Step;
	}
	if (!Observation.bCellsActivated)
	{
		AssignPhase(Step, Current, ETricityResidencyPhase::LayerLoaded, TricityWorldDiag::MissingCells());
		return Step;
	}
	if (!bCollision)
	{
		const FName Diagnostic = Observation.bCollisionUsesVisualProxy
			? TricityWorldDiag::ProxyCollision()
			: TricityWorldDiag::CollisionPending();
		AssignPhase(Step, Current, ETricityResidencyPhase::CellsActivated, Diagnostic);
		return Step;
	}

	if (Step.Snapshot.CollisionReadyAtSeconds < 0.0)
	{
		Step.Snapshot.CollisionReadyAtSeconds = NowSeconds;
		Step.bPhaseChanged = true;
	}
	Step.Snapshot.bDemandReleased = false;
	Step.Snapshot.bHoldUntilRerequest = false;

	if (!Observation.bGameplayChecksPassed)
	{
		AssignPhase(Step, Current, ETricityResidencyPhase::CollisionReady, TricityWorldDiag::CollisionReady());
		return Step;
	}
	if (Observation.bVisuallyRepresented)
	{
		AssignPhase(Step, Current, ETricityResidencyPhase::Visible, TricityWorldDiag::Visible());
		return Step;
	}
	AssignPhase(Step, Current, ETricityResidencyPhase::GameplayReady, TricityWorldDiag::GameplayReady());
	return Step;
}

FTricityResidencyObservation MakeTricityObservationFromReadiness(
	ETricityReadinessFailure Failure,
	bool bCollisionProbeSubmitted,
	bool bEvidenceIsVisualProxy)
{
	FTricityResidencyObservation Observation;
	Observation.bCollisionUsesVisualProxy = bEvidenceIsVisualProxy;
	Observation.bAssetPresent = Failure != ETricityReadinessFailure::RequiredActorMissing;

	switch (Failure)
	{
	case ETricityReadinessFailure::None:
		Observation.bLayerPresent = true;
		Observation.bLayerLoaded = true;
		Observation.bCellsActivated = true;
		Observation.bCollisionProven = bCollisionProbeSubmitted && !bEvidenceIsVisualProxy;
		Observation.bGameplayChecksPassed = Observation.bCollisionProven;
		break;
	case ETricityReadinessFailure::LayerStateNotReady:
		Observation.bLayerPresent = true;
		break;
	case ETricityReadinessFailure::NoIntersectingCells:
	case ETricityReadinessFailure::CellsNotReady:
		Observation.bLayerPresent = true;
		Observation.bLayerLoaded = true;
		break;
	case ETricityReadinessFailure::CollisionProbeFailed:
		Observation.bLayerPresent = true;
		Observation.bLayerLoaded = true;
		Observation.bCellsActivated = true;
		break;
	case ETricityReadinessFailure::VisualProxyHit:
		Observation.bLayerPresent = true;
		Observation.bLayerLoaded = true;
		Observation.bCellsActivated = true;
		Observation.bCollisionUsesVisualProxy = true;
		break;
	case ETricityReadinessFailure::RequiredActorMissing:
		Observation.bAssetPresent = false;
		break;
	case ETricityReadinessFailure::MissingWorld:
	case ETricityReadinessFailure::MissingFeatureId:
	case ETricityReadinessFailure::MissingDataLayer:
	case ETricityReadinessFailure::MissingWorldPartition:
	case ETricityReadinessFailure::MissingDataLayerManager:
	case ETricityReadinessFailure::MissingDataLayerInstance:
	default:
		break;
	}

	if (bEvidenceIsVisualProxy)
	{
		Observation.bCollisionProven = false;
		Observation.bGameplayChecksPassed = false;
	}
	return Observation;
}
