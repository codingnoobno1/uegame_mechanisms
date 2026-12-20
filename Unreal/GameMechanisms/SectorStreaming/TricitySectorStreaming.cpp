#include "TricitySectorStreaming.h"

#include "Camera/PlayerCameraManager.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "WorldPartition/DataLayer/DataLayerAsset.h"
#include "WorldPartition/DataLayer/DataLayerInstance.h"
#include "WorldPartition/DataLayer/DataLayerManager.h"
#include "WorldPartition/WorldPartitionRuntimeCell.h"
#include "WorldPartition/WorldPartitionStreamingSource.h"
#include "WorldPartition/WorldPartitionSubsystem.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "TricityStreamingCoordinator.h"
#include "TricityWorldReadinessSubsystem.h"
#include "TricityWorldRegistrySubsystem.h"
#include "WheeledVehiclePawn.h"

DEFINE_LOG_CATEGORY_STATIC(LogTricitySector, Log, All);

static TAutoConsoleVariable<int32> CVarTricitySectorMode(
	TEXT("TricitySector.Mode"), 0,
	TEXT("EXP-01 sector representation: 0 hybrid predictive (default), 1 full detail always, 2 simplified (mid proxies only), 3 far image shells only"),
	ECVF_Default);

static TAutoConsoleVariable<int32> CVarTricitySectorFloorAdmission(
	TEXT("TricitySector.FloorAdmission"), 0,
	TEXT("GMADA floor admission: 0 uses each anchor flag, 1 requires a real road or deck under the wheels before near detail. HLOD proxies and landscape hits fail closed."),
	ECVF_Default);

static const TCHAR* StateName(uint8 S) { return S == 2 ? TEXT("Activated") : (S == 1 ? TEXT("Loaded") : TEXT("Unloaded")); }

ATricitySectorAnchor::ATricitySectorAnchor()
{
	PrimaryActorTick.bCanEverTick = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
#if WITH_EDITORONLY_DATA
	bIsSpatiallyLoaded = false;          // the anchor must exist whenever the world does
#endif
}

float ATricitySectorAnchor::DistanceToFootprintM(const FVector& P) const
{
	const FVector L = GetActorTransform().InverseTransformPositionNoScale(P);
	const double Dx = FMath::Max(FMath::Abs(L.X) - FootprintHalfExtentCm.X, 0.0);
	const double Dy = FMath::Max(FMath::Abs(L.Y) - FootprintHalfExtentCm.Y, 0.0);
	return float(FMath::Sqrt(Dx * Dx + Dy * Dy) / 100.0);
}

bool UTricitySectorStreamingSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* W = Cast<UWorld>(Outer);
	return W && (W->WorldType == EWorldType::Game || W->WorldType == EWorldType::PIE);
}

TStatId UTricitySectorStreamingSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTricitySectorStreamingSubsystem, STATGROUP_Tickables);
}

void UTricitySectorStreamingSubsystem::Discover()
{
	UWorld* World = GetWorld();
	for (TActorIterator<ATricitySectorAnchor> It(World); It; ++It)
	{
		if (Sectors.ContainsByPredicate([&](const FSectorRuntime& S) { return S.Anchor.Get() == *It; }))
		{
			continue;
		}
		FSectorRuntime S;
		S.Anchor = *It;
		Sectors.Add(S);
		UE_LOG(LogTricitySector, Display, TEXT("[TricitySector] anchor %s near_layer=%s mid=%d far=%d preload=%.0f activate=%.0f near_switch=%.0f far_switch=%.0f unload=%.0f hyst=%.0f margin=%.1fs"),
			*It->SectorId.ToString(), It->NearDataLayer ? *It->NearDataLayer->GetName() : TEXT("none"), It->MidActors.Num(), It->FarActors.Num(),
			It->PreloadRadiusM, It->ActivateRadiusM, It->NearSwitchM, It->FarSwitchM, It->UnloadRadiusM, It->HysteresisM, It->SafetyMarginS);
	}
}

namespace
{
	bool WantsFloorAdmission(const ATricitySectorAnchor* Anchor)
	{
		return Anchor && (Anchor->bRequireFloorAdmission || CVarTricitySectorFloorAdmission.GetValueOnGameThread() != 0);
	}

	void AddFloorProbe(TArray<FTricityCollisionProbe>& Probes, const ATricitySectorAnchor* Anchor, const APawn* Pawn, const FVector& Sample)
	{
		const float Drop = FMath::Max(50.0f, Anchor->FloorProbeDropCm);
		FTricityCollisionProbe Probe;
		Probe.Start = Sample + FVector(0.0f, 0.0f, 80.0f);
		Probe.End = Sample - FVector(0.0f, 0.0f, Drop);
		Probe.RequiredActorTag = Anchor->RequiredFloorTag;
		Probe.bRejectLandscape = true;
		Probe.bRejectVisualProxy = true;
		Probe.MaxDropCm = Drop + 80.0f;
		Probe.MaxSlopeDegrees = FMath::Max(0.0f, Anchor->FloorMaxSlopeDegrees);
		Probe.IgnoredActor = const_cast<APawn*>(Pawn);
		Probes.Add(Probe);
	}

	void CollectFloorProbes(const ATricitySectorAnchor* Anchor, const APawn* Pawn, TArray<FTricityCollisionProbe>& OutProbes)
	{
		if (!Anchor || !Pawn)
		{
			return;
		}
		if (const AWheeledVehiclePawn* Vehicle = Cast<AWheeledVehiclePawn>(Pawn))
		{
			if (const UChaosWheeledVehicleMovementComponent* Movement = Cast<UChaosWheeledVehicleMovementComponent>(Vehicle->GetVehicleMovementComponent()))
			{
				const int32 WheelCount = Movement->GetNumWheels();
				for (int32 Index = 0; Index < WheelCount; ++Index)
				{
					const FWheelStatus& Wheel = Movement->GetWheelState(Index);
					const FVector Sample = Wheel.bInContact ? Wheel.ContactPoint : Pawn->GetActorLocation();
					AddFloorProbe(OutProbes, Anchor, Pawn, Sample);
				}
			}
		}
		if (OutProbes.Num() > 0)
		{
			return;
		}

		const FVector Origin = Pawn->GetActorLocation();
		const FVector Forward = Pawn->GetActorForwardVector();
		const float HalfCm = FMath::Max(0.0f, Anchor->FloorProbeHalfLengthM) * 100.0f;
		AddFloorProbe(OutProbes, Anchor, Pawn, Origin);
		if (HalfCm > 1.0f)
		{
			AddFloorProbe(OutProbes, Anchor, Pawn, Origin + Forward * HalfCm);
			AddFloorProbe(OutProbes, Anchor, Pawn, Origin - Forward * HalfCm);
		}
	}
}

FTricityWorldReadinessQuery MakeReadinessQuery(const ATricitySectorAnchor* A, uint8 State, const FVector& ProbeLocation, const APawn* Pawn)
{
	FTricityWorldReadinessQuery Query;
	if (!A)
	{
		return Query;
	}
	Query.FeatureId = A->GetAdmissionFeatureId();
	Query.DataLayer = A->NearDataLayer;
	Query.RequiredLayerState = static_cast<EDataLayerRuntimeState>(FMath::Clamp<uint8>(State, 0, 2));
	Query.RequiredCellState = static_cast<EWorldPartitionRuntimeCellState>(FMath::Clamp<uint8>(State, 0, 2));
	Query.Location = ProbeLocation;
	Query.RadiusCm = FMath::Max(100.0f, A->NearSwitchM * 100.0f);
	for (const FName& Grid : A->ReadinessTargetGrids)
	{
		if (!Grid.IsNone())
		{
			Query.TargetGrids.Add(Grid);
		}
	}
	if (State == 2 && WantsFloorAdmission(A))
	{
		CollectFloorProbes(A, Pawn, Query.CollisionProbes);
	}
	return Query;
}

bool UTricitySectorStreamingSubsystem::IsReady(const FSectorRuntime& S, uint8 State, const FVector& ProbeLocation, const APawn* Pawn) const
{
	const ATricitySectorAnchor* A = S.Anchor.Get();
	UWorld* World = GetWorld();
	if (!A || !World)
	{
		return false;
	}
	if (!A->NearDataLayer)
	{
		return State == 0; // No detailed layer is a valid unloaded state; it is never valid for activation.
	}
	UTricityWorldReadinessSubsystem* Readiness = World->GetSubsystem<UTricityWorldReadinessSubsystem>();
	if (!Readiness)
	{
		return false;
	}
	if (State > 2)
	{
		return false;
	}

	FTricityWorldReadinessResult Result;
	return Readiness->Evaluate(MakeReadinessQuery(A, State, ProbeLocation, Pawn), Result);
}

bool UTricitySectorStreamingSubsystem::EnsureSectorRegistered(FName FeatureId) const
{
	UWorld* World = GetWorld();
	UTricityWorldRegistrySubsystem* Registry = World ? World->GetSubsystem<UTricityWorldRegistrySubsystem>() : nullptr;
	if (!Registry)
	{
		return false;
	}
	FTricityFeatureRecord Existing;
	if (Registry->ResolveFeature(FeatureId, Existing))
	{
		return Existing.Kind == ETricityFeatureKind::Sector;
	}
	FName Rejection = NAME_None;
	if (!Registry->RegisterFeature(FeatureId, ETricityFeatureKind::Sector, FName(TEXT("GMADA")), Rejection))
	{
		UE_LOG(LogTricitySector, Warning, TEXT("[TricitySector] feature %s rejected diag=%s"), *FeatureId.ToString(), *Rejection.ToString());
		return false;
	}
	return true;
}

void UTricitySectorStreamingSubsystem::UpdateFloorAdmission(FSectorRuntime& S, const ATricitySectorAnchor* Anchor, const APawn* Pawn, const FVector& ProbeLocation, uint8 Want, float DistM)
{
	S.bFloorAdmitted = false;
	if (!WantsFloorAdmission(Anchor))
	{
		S.bFloorHeldThisVisit = false;
		return;
	}

	UWorld* World = GetWorld();
	UTricityStreamingCoordinator* Coordinator = World ? World->GetSubsystem<UTricityStreamingCoordinator>() : nullptr;
	const FName FeatureId = Anchor->GetAdmissionFeatureId();
	if (!Coordinator || !EnsureSectorRegistered(FeatureId))
	{
		return;
	}

	if (DistM > Anchor->UnloadRadiusM || Want == 0)
	{
		if (Coordinator->HasDemand(FeatureId))
		{
			Coordinator->CancelResidency(FeatureId);
		}
		S.bFloorHeldThisVisit = false;
		return;
	}

	const FTricityWorldReadinessQuery Query = MakeReadinessQuery(Anchor, Want, ProbeLocation, Pawn);
	const bool bTimedOut = Coordinator->GetPhase(FeatureId) == ETricityResidencyPhase::SafeHold && Coordinator->IsDemandReleased(FeatureId);
	if (bTimedOut)
	{
		if (!S.bFloorHeldThisVisit)
		{
			UE_LOG(LogTricitySector, Warning, TEXT("[TricitySector] %s floor hold diag=%s"), *FeatureId.ToString(), *Coordinator->GetDiagnostic(FeatureId).ToString());
		}
		S.bFloorHeldThisVisit = true;
	}
	else if (!S.bFloorHeldThisVisit && !(Coordinator->HasDemand(FeatureId) && !Coordinator->IsDemandReleased(FeatureId)))
	{
		FTricityStreamingRequest Request;
		Request.FeatureId = FeatureId;
		Request.BuildId = FName(TEXT("gmada-sector-floor"));
		Request.TimeoutSeconds = FMath::Max(1.0f, Anchor->AdmissionTimeoutS);
		Request.MaxAttempts = FMath::Max(1, Anchor->AdmissionMaxAttempts);
		Request.bHasReadinessQuery = true;
		Request.Query = Query;
		if (!Coordinator->RequestResidency(Request))
		{
			UE_LOG(LogTricitySector, Warning, TEXT("[TricitySector] %s floor request rejected"), *FeatureId.ToString());
			return;
		}
	}
	else
	{
		Coordinator->SetReadinessQuery(FeatureId, Query);
	}

	S.bFloorAdmitted = Coordinator->IsTraversalAdmitted(FeatureId);
}

void UTricitySectorStreamingSubsystem::SetStageVisible(const TArray<TObjectPtr<AActor>>& Actors, bool bVisible)
{
	for (AActor* A : Actors)
	{
		if (A && A->IsHidden() == bVisible)
		{
			A->SetActorHiddenInGame(!bVisible);
		}
	}
}

void UTricitySectorStreamingSubsystem::Apply(FSectorRuntime& S, uint8 NewState, float DistM, float SpeedMps, float TtrS)
{
	if (NewState == S.Requested)
	{
		return;
	}
	ATricitySectorAnchor* A = S.Anchor.Get();
	UDataLayerManager* DLM = UDataLayerManager::GetDataLayerManager(GetWorld());
	if (A && A->NearDataLayer && DLM)
	{
		DLM->SetDataLayerRuntimeState(A->NearDataLayer, NewState == 2 ? EDataLayerRuntimeState::Activated : (NewState == 1 ? EDataLayerRuntimeState::Loaded : EDataLayerRuntimeState::Unloaded));
	}
	UE_LOG(LogTricitySector, Display, TEXT("[TricitySector] %s request %s -> %s t=%.2f dist=%.1f speed=%.1f closing=%.1f ttr=%.1f latency=%.2f"),
		A ? *A->SectorId.ToString() : TEXT("?"), StateName(S.Requested), StateName(NewState), Now, DistM, SpeedMps, S.ClosingMps,
		TtrS > 1e5f ? -1.f : TtrS, S.LatencySamples ? S.LatencyS : (A ? A->ExpectedLatencyS : 0.f));
	if (NewState > S.Requested)
	{
		S.PendingSince = Now;
		S.PendingState = NewState;
	}
	else
	{
		S.PendingSince = -1.0;
	}
	S.Requested = NewState;
	S.ChangedAt = Now;
	S.bReady = false;
	++S.Transitions;
}

void UTricitySectorStreamingSubsystem::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || !World->IsGameWorld())
	{
		return;
	}
	Now = World->GetRealTimeSeconds();
	if (Now >= NextDiscover)
	{
		Discover();
		NextDiscover = Now + 2.0;
	}
	if (Sectors.Num() == 0)
	{
		return;
	}
	APlayerController* PC = UGameplayStatics::GetPlayerController(World, 0);
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	// what the player SEES decides the stages: use the camera (chase cam, cinematic or test view); the pawn supplies the velocity
	FVector P = FVector::ZeroVector, Vel = FVector::ZeroVector;
	if (PC && PC->PlayerCameraManager)
	{
		P = PC->PlayerCameraManager->GetCameraLocation();
	}
	else if (Pawn)
	{
		P = Pawn->GetActorLocation();
	}
	else
	{
		return;
	}
	if (Pawn)
	{
		Vel = Pawn->GetVelocity();
	}
	const int32 Mode = FMath::Clamp(CVarTricitySectorMode.GetValueOnGameThread(), 0, 3);
	const bool bModeChanged = Mode != LastMode;
	if (bModeChanged)
	{
		UE_LOG(LogTricitySector, Display, TEXT("[TricitySector] mode %d"), Mode);
		LastMode = Mode;
	}
	const float SpeedMps = float(Vel.Size() / 100.0);
	for (FSectorRuntime& S : Sectors)
	{
		ATricitySectorAnchor* A = S.Anchor.Get();
		if (!A)
		{
			continue;
		}
		const float Dist = A->DistanceToFootprintM(P);
		if (S.LastDistM >= 0.f && DeltaTime > 0.f)
		{
			const float Inst = (S.LastDistM - Dist) / DeltaTime;
			S.ClosingMps = FMath::Lerp(S.ClosingMps, Inst, FMath::Clamp(DeltaTime * 4.f, 0.f, 1.f));
		}
		S.LastDistM = Dist;
		const float Ttr = S.ClosingMps > 0.5f ? Dist / S.ClosingMps : 1e9f;
		const float Lat = S.LatencySamples ? S.LatencyS : A->ExpectedLatencyS;
		const float Pred = Lat + A->SafetyMarginS;

		// ---- desired near-layer state
		uint8 Want = 0;
		if (Mode == 1)
		{
			Want = 2;
		}
		else if (Mode == 0)
		{
			if (Dist <= A->ActivateRadiusM || (Ttr < Pred && Dist < A->PreloadRadiusM))
			{
				Want = 2;
			}
			else if (Dist <= A->PreloadRadiusM || Ttr < 2.f * Pred + Lat)
			{
				Want = 1;
			}
			// hysteresis + dwell when lowering: hold the current state until clearly beyond its release distance
			if (Want < S.Requested)
			{
				bool bHold = (Now - S.ChangedAt) < A->MinDwellS || Ttr < 2.f * Pred + Lat;
				if (S.Requested == 2 && Dist < A->ActivateRadiusM + A->HysteresisM)
				{
					bHold = true;
				}
				if (bHold)
				{
					Want = S.Requested;
				}
				else if (Dist < A->UnloadRadiusM + A->HysteresisM)
				{
					Want = 1;                   // step down to resident-invisible while still inside the unload radius
				}
			}
			if (const uint8* External = ExternalDemand.Find(A->SectorId))
			{
				Want = FMath::Max(Want, *External);
			}
		}
		if (bModeChanged || Want != S.Requested)
		{
			Apply(S, Want, Dist, SpeedMps, Ttr);
		}

		// ---- readiness + latency. Floor admission is a second gate: cells can be loaded while the road is still unproven.
		S.bReady = IsReady(S, S.Requested, P, Pawn);
		UpdateFloorAdmission(S, A, Pawn, P, S.Requested, Dist);
		if (S.PendingSince >= 0.0 && S.bReady)
		{
			const float L = float(Now - S.PendingSince);
			S.LatencyS = S.LatencySamples ? FMath::Lerp(S.LatencyS, L, 0.5f) : L;
			S.MaxLatencyS = FMath::Max(S.MaxLatencyS, L);
			++S.LatencySamples;
			UE_LOG(LogTricitySector, Display, TEXT("[TricitySector] %s ready %s latency=%.3f t=%.2f dist=%.1f speed=%.1f"),
				*A->SectorId.ToString(), StateName(S.Requested), L, Now, Dist, SpeedMps);
			S.PendingSince = -1.0;
		}

		// ---- stage visibility (never hide the mid proxies before the detailed layer is confirmed visible)
		const bool bFloorAllowsNear = !WantsFloorAdmission(A) || S.bFloorAdmitted;
		const bool bNearShown = S.Requested == 2 && S.bReady && bFloorAllowsNear;
		bool bFar = S.bFarVisible, bMid = S.bMidVisible;
		switch (Mode)
		{
		case 1: bFar = false; bMid = !bNearShown; break;
		case 2: bFar = false; bMid = true; break;
		case 3: bFar = true; bMid = false; break;
		default:
			if (bFar ? Dist < A->FarSwitchM - A->HysteresisM : Dist > A->FarSwitchM + A->HysteresisM)
			{
				bFar = !bFar;
			}
			if (bFar)
			{
				bMid = false;
			}
			else if (bNearShown && Dist < A->NearSwitchM)
			{
				bMid = false;
			}
			else if (!bNearShown || Dist > A->NearSwitchM + A->HysteresisM)
			{
				bMid = true;
			}
			break;
		}
		if (bFar != S.bFarVisible || bMid != S.bMidVisible || bModeChanged)
		{
			SetStageVisible(A->FarActors, bFar);
			SetStageVisible(A->MidActors, bMid);
			UE_LOG(LogTricitySector, Display, TEXT("[TricitySector] %s stages far=%d mid=%d near=%d t=%.2f dist=%.1f"),
				*A->SectorId.ToString(), bFar ? 1 : 0, bMid ? 1 : 0, bNearShown ? 1 : 0, Now, Dist);
			S.bFarVisible = bFar;
			S.bMidVisible = bMid;
		}
		if (Dist <= 0.f)
		{
			++S.InsideFrames;
			if (!bNearShown && Mode <= 1)
			{
				++S.InsideNotReadyFrames;
			}
		}
	}
}

const ATricitySectorAnchor* UTricitySectorStreamingSubsystem::FindAnchor(FName SectorId) const
{
	for (const FSectorRuntime& S : Sectors)
	{
		const ATricitySectorAnchor* A = S.Anchor.Get();
		if (A && A->SectorId == SectorId)
		{
			return A;
		}
	}
	return nullptr;
}

void UTricitySectorStreamingSubsystem::SetExternalDemand(FName SectorId, uint8 MinState)
{
	const uint8 State = FMath::Min<uint8>(MinState, 2);
	const uint8* Previous = ExternalDemand.Find(SectorId);
	if (State == 0)
	{
		if (Previous)
		{
			ExternalDemand.Remove(SectorId);
			UE_LOG(LogTricitySector, Display, TEXT("[TricitySector] %s external demand released"), *SectorId.ToString());
		}
		return;
	}
	if (!Previous || *Previous != State)
	{
		ExternalDemand.Add(SectorId, State);
		UE_LOG(LogTricitySector, Display, TEXT("[TricitySector] %s external demand %s"), *SectorId.ToString(), StateName(State));
	}
}

void UTricitySectorStreamingSubsystem::ClearExternalDemand()
{
	ExternalDemand.Reset();
}

uint8 UTricitySectorStreamingSubsystem::GetConfirmedState(FName SectorId) const
{
	for (const FSectorRuntime& S : Sectors)
	{
		const ATricitySectorAnchor* A = S.Anchor.Get();
		if (!A || A->SectorId != SectorId)
		{
			continue;
		}
		if (!S.bReady)
		{
			return 0;
		}
		if (S.Requested == 2 && WantsFloorAdmission(A) && !S.bFloorAdmitted)
		{
			return 1;
		}
		return S.Requested;
	}
	return 0;
}

void UTricitySectorStreamingSubsystem::Deinitialize()
{
	ExternalDemand.Reset();
	for (const FSectorRuntime& S : Sectors)
	{
		UE_LOG(LogTricitySector, Display, TEXT("[TricitySector] summary %s transitions=%d latency_avg=%.3f latency_max=%.3f samples=%d inside_frames=%d inside_not_ready_frames=%d"),
			S.Anchor.IsValid() ? *S.Anchor->SectorId.ToString() : TEXT("?"), S.Transitions, S.LatencyS, S.MaxLatencyS, S.LatencySamples, S.InsideFrames, S.InsideNotReadyFrames);
	}
	Sectors.Reset();
	Super::Deinitialize();
}
