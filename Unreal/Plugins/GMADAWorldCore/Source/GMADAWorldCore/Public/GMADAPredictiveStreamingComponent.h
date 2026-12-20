#pragma once

#include "Components/ActorComponent.h"
#include "GMADAStreamingTypes.h"
#include "GMADAPredictiveStreamingComponent.generated.h"

class UGMADAGeoSubsystem;
class UGMADASectorStreamingSubsystem;
struct FGMADARouteCrossing;

/** Look-ahead tuning. Lookahead = base + speed * cold-load p99 * safety, capped. */
struct GMADAWORLDCORE_API FGMADAPredictionSettings
{
	double BaseMetres = 40.0;
	double ColdP99Seconds = 2.0;
	double SafetyFactor = 1.5;
	double MaxMetres = 900.0;
	double MinSpeedMetresPerSecond = 2.0;
	double SampleSpacingMetres = 20.0;
	double MaxYawRateDegPerSecond = 45.0;
	/** Total heading change the kinematic arc may accumulate. */
	double MaxArcDegrees = 90.0;
	/** Above this yaw rate a straight branch is predicted next to the arc. */
	double StraightBranchYawDegPerSecond = 10.0;
	int32 MaxSpeculativeBranches = 2;
	double OffRouteMetres = 60.0;
	/** A sector stays requested this long after the prediction stops crossing it. */
	double GraceSeconds = 2.0;
	/** Forward direction dot product below which the motion counts as a U-turn. */
	double UTurnDot = 0.0;
	double UpdateIntervalSeconds = 0.25;
};

struct GMADAWORLDCORE_API FGMADAPredictionInput
{
	FVector PositionCm = FVector::ZeroVector;
	FVector VelocityCmPerSecond = FVector::ZeroVector;
	double YawRateDegPerSecond = 0.0;
	/** Last published travel direction; zero when unknown. */
	FVector PreviousForward = FVector::ZeroVector;
	/** Route ahead in world centimetres, e.g. the active GPS route. */
	TArray<FVector> RouteCm;
};

struct GMADAWORLDCORE_API FGMADAPredictionResult
{
	double SpeedMetresPerSecond = 0.0;
	double LookaheadMetres = 0.0;
	bool bMoving = false;
	bool bUTurn = false;
	bool bOnRoute = false;
	double RouteOffsetMetres = -1.0;
	FVector Forward = FVector::ZeroVector;
	/** Constant-turn-rate arc from the position, LookaheadMetres long. */
	TArray<FVector> KinematicPathCm;
	/** Straight continuation, only while turning and two speculative branches are allowed. */
	TArray<FVector> StraightPathCm;
	/** Route from the closest point to the position onward, clipped to LookaheadMetres. */
	TArray<FVector> RoutePathCm;
};

GMADAWORLDCORE_API double GMADALookaheadMetres(const FGMADAPredictionSettings& Settings, double SpeedMetresPerSecond);
GMADAWORLDCORE_API FGMADAPredictionResult EvaluateGMADAPrediction(const FGMADAPredictionSettings& Settings, const FGMADAPredictionInput& Input);

DECLARE_MULTICAST_DELEGATE_OneParam(FGMADAPredictionChanged, const TArray<FName>& /*SectorsAhead*/);

/**
 * Publishes the sectors the owner is about to enter as streaming demand: the route ahead as navigation demand and the
 * kinematic look-ahead as speculative demand. Velocity comes from the owner's position between samples, so it works for
 * walking, driving and attached pawns alike. A U-turn or teleport drops the speculative branch at once.
 */
UCLASS(ClassGroup = (GMADA), meta = (BlueprintSpawnableComponent))
class GMADAWORLDCORE_API UGMADAPredictiveStreamingComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UGMADAPredictiveStreamingComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Evaluates now with an externally measured direction and speed. True when the sectors ahead changed. */
	bool UpdateTrajectory(const FVector& Forward, float SpeedMetresPerSecond);
	/** Drops the speculative branch immediately. The route branch stays. */
	void CancelBranch();

	/** Fills the route ahead in world centimetres. Returns false when there is no route. */
	TFunction<bool(TArray<FVector>&)> RouteSource;

	const TArray<FName>& GetSectorsAhead() const { return SectorsAhead; }
	const FGMADAPredictionSettings& GetSettings() const { return Settings; }
	const FGMADAPredictionResult& GetLastResult() const { return LastResult; }

	FGMADAPredictionChanged OnPredictionChanged;

private:
	struct FBranchEntry
	{
		FVector FocusCm = FVector::ZeroVector;
		double DistanceMetres = 0.0;
		double LastSeenSeconds = 0.0;
	};

	struct FBranch
	{
		FName DemandId;
		EGMADADemandClass Class = EGMADADemandClass::Speculative;
		TMap<FName, FBranchEntry> Entries;
		TArray<FName> Published;
		TMap<FName, FVector> PublishedFocus;
		double PublishedAt = 0.0;
		bool bHeld = false;
		FName LastRefusal;
	};

	void HandlePilotStateChanged(bool bActive, uint32 Generation);
	void LoadSettings();
	void Sample(float ElapsedSeconds);
	bool Publish(const FVector& PositionCm, const FVector& VelocityCmPerSecond, double YawRateDegPerSecond);
	void CollectCrossings(const UGMADAGeoSubsystem& Geo, const UGMADASectorStreamingSubsystem& Streaming, const TArray<FVector>& PathCm, TMap<FName, FGMADARouteCrossing>& InOut) const;
	bool UpdateBranch(FBranch& Branch, const TMap<FName, FGMADARouteCrossing>& Crossings, double SpeedMetresPerSecond, double Now);
	void ResetBranch(FBranch& Branch);
	void RebuildSectorsAhead();
	void ReleaseAll();
	UGMADASectorStreamingSubsystem* GetStreaming() const;

	FGMADAPredictionSettings Settings;
	FGMADAPredictionResult LastResult;
	FBranch Kinematic;
	FBranch Route;
	TArray<FName> SectorsAhead;
	FName ConsumerId;
	FDelegateHandle PilotHandle;
	FVector LastPosition = FVector::ZeroVector;
	FVector SmoothedVelocity = FVector::ZeroVector;
	FVector LastForward = FVector::ZeroVector;
	double LastHeadingRadians = 0.0;
	double YawRateDegPerSecond = 0.0;
	float Accumulator = 0.f;
	bool bHasPosition = false;
	bool bHasHeading = false;
};
