// Tricity sector streaming (EXP-01): predictive, seamless three-stage sector representation.
//
// ATricitySectorAnchor describes one reusable sector instance (footprint, entrance, distances, stage actors, near data layer).
// UTricitySectorStreamingSubsystem ticks every game world and, per anchor:
//   * predicts arrival from the player's position, speed and closing rate on the sector footprint/entrance,
//   * keeps the detailed (Stage C) runtime data layer Unloaded -> Loaded (resident, invisible) -> Activated (visible + collision)
//     early enough to cover the measured load latency plus a safety margin, with hysteresis + minimum dwell to avoid churn,
//   * only hides the mid proxies (Stage B) once the detailed layer is confirmed streamed in (readiness check), and switches
//     mid <-> far shells (Stage A) by distance with hysteresis, so there is never a frame without some representation.
// No OpenLevel, no teleport, no loading screen. Highway and sector collision stay persistent (they are not in the data layer).
// Console: TricitySector.Mode 0 = hybrid (predictive), 1 = full detail always, 2 = simplified (mid only), 3 = far image shells only.
// Log lines "[TricitySector] ..." are machine-readable for the EXP-01 reports.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricitySectorStreaming.generated.h"

class UDataLayerAsset;

UCLASS()
class AMITYHORROR_API ATricitySectorAnchor : public AActor
{
	GENERATED_BODY()

public:
	ATricitySectorAnchor();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Sector") FName SectorId = TEXT("Sector");
	/** Half extents of the sector footprint in the anchor's local XY (cm); the anchor transform is the footprint centre + yaw. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Sector") FVector2D FootprintHalfExtentCm = FVector2D(20000.f, 20000.f);
	/** World location of the main entrance (where a car leaves the highway). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Sector") FVector EntranceLocation = FVector::ZeroVector;
	/** Stage C: detailed modular geometry, signs, props (runtime data layer; collision is NOT in it). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Sector") TObjectPtr<UDataLayerAsset> NearDataLayer;
	/** Stage B proxies (always loaded, visibility switched). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Sector") TArray<TObjectPtr<AActor>> MidActors;
	/** Stage A far shells / skyline (always loaded, visibility switched). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Sector") TArray<TObjectPtr<AActor>> FarActors;
	/** Optional World Partition grids this sector's readiness query must cover. Empty means all matching grids. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Sector") TArray<FName> ReadinessTargetGrids;

	/** Distances are to the footprint edge (0 inside), metres; all configurable starting values. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Sector") float PreloadRadiusM = 650.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Sector") float ActivateRadiusM = 330.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Sector") float NearSwitchM = 230.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Sector") float FarSwitchM = 750.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Sector") float UnloadRadiusM = 1000.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Sector") float HysteresisM = 60.f;
	/** Seconds of margin on top of the measured load latency when predicting arrival. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Sector") float SafetyMarginS = 4.f;
	/** Initial latency guess until the first measured load. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Sector") float ExpectedLatencyS = 1.5f;
	/** A state must be held this long before it may be lowered again. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Sector") float MinDwellS = 3.f;

	/**
	 * GMADA floor admission. Near detail stays hidden until a downward trace hits a real road or deck.
	 * An HLOD proxy and a landscape hit under a bridge do not admit the sector.
	 * Leave this off for the EXP-01 prototype. TricitySector.FloorAdmission 1 forces it on for every anchor.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Sector|Admission") bool bRequireFloorAdmission = false;
	/** Stable registry id. Empty uses SectorId. Cell indices and actor labels are rejected. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Sector|Admission") FName AdmissionFeatureId = NAME_None;
	/** Optional actor tag the floor must carry, such as a registered GMADA road id. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Sector|Admission") FName RequiredFloorTag = NAME_None;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Sector|Admission") float FloorProbeDropCm = 350.f;
	/** Front and rear samples used when the pawn is not a wheeled vehicle. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Sector|Admission") float FloorProbeHalfLengthM = 1.5f;
	/** 0 disables the grade test. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Sector|Admission") float FloorMaxSlopeDegrees = 25.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Sector|Admission") float AdmissionTimeoutS = 8.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Sector|Admission") int32 AdmissionMaxAttempts = 3;

	/** Distance (m) from a world point to the footprint edge (0 inside). */
	float DistanceToFootprintM(const FVector& P) const;
	FName GetAdmissionFeatureId() const { return AdmissionFeatureId.IsNone() ? SectorId : AdmissionFeatureId; }
};

UCLASS()
class AMITYHORROR_API UTricitySectorStreamingSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableInEditor() const override { return false; }
	virtual void Deinitialize() override;

	/** Discovered anchor for a sector id, or null. */
	const ATricitySectorAnchor* FindAnchor(FName SectorId) const;
	/** Keeps the near layer at MinState or above (0 releases, 1 loaded, 2 activated) in hybrid mode. */
	void SetExternalDemand(FName SectorId, uint8 MinState);
	void ClearExternalDemand();
	/** The requested near state once streaming confirmed it (state 2 also needs floor admission when required); 0 otherwise. */
	uint8 GetConfirmedState(FName SectorId) const;

private:
	struct FSectorRuntime
	{
		TWeakObjectPtr<ATricitySectorAnchor> Anchor;
		uint8 Requested = 0;          // 0 unloaded, 1 loaded, 2 activated
		double ChangedAt = -1000.0;   // time of the last state change (dwell)
		double PendingSince = -1.0;   // raise waiting for readiness (latency measurement)
		uint8 PendingState = 0;
		float LatencyS = 0.f;         // EMA of measured latency
		int32 LatencySamples = 0;
		float MaxLatencyS = 0.f;
		bool bReady = false;          // requested state confirmed streamed
		bool bMidVisible = true;
		bool bFarVisible = false;
		float LastDistM = -1.f;
		float ClosingMps = 0.f;
		int32 Transitions = 0;
		int32 InsideNotReadyFrames = 0;
		int32 InsideFrames = 0;
		bool bFloorHeldThisVisit = false;
		bool bFloorAdmitted = false;
	};

	void Discover();
	void Apply(FSectorRuntime& S, uint8 NewState, float DistM, float SpeedMps, float TtrS);
	bool IsReady(const FSectorRuntime& S, uint8 State, const FVector& ProbeLocation, const APawn* Pawn) const;
	bool EnsureSectorRegistered(FName FeatureId) const;
	void UpdateFloorAdmission(FSectorRuntime& S, const ATricitySectorAnchor* Anchor, const APawn* Pawn, const FVector& ProbeLocation, uint8 Want, float DistM);
	void SetStageVisible(const TArray<TObjectPtr<AActor>>& Actors, bool bVisible);

	TArray<FSectorRuntime> Sectors;
	TMap<FName, uint8> ExternalDemand;
	double NextDiscover = 0.0;
	double Now = 0.0;
	int32 LastMode = -1;
};
