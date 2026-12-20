#pragma once

#include "CoreMinimal.h"

/** Admission lifecycle for one stable feature. Visual presence never implies collision. */
enum class ETricityResidencyPhase : uint8
{
	Idle,
	Requested,
	LayerLoaded,
	CellsActivated,
	CollisionReady,
	GameplayReady,
	Visible,
	SafeHold,
	Cancelled
};

enum class ETricityFeatureKind : uint8
{
	Sector,
	Road,
	Parcel,
	Building,
	Portal,
	Mission
};

/** What the world proved on this evaluation. Flags default closed. */
struct TRICITYWORLDRUNTIME_API FTricityResidencyObservation
{
	bool bLayerPresent = false;
	bool bLayerLoaded = false;
	bool bCellsActivated = false;
	bool bAssetPresent = true;
	bool bCollisionProven = false;
	bool bCollisionUsesVisualProxy = false;
	bool bGameplayChecksPassed = false;
	bool bVisuallyRepresented = false;
};

struct TRICITYWORLDRUNTIME_API FTricityResidencySnapshot
{
	ETricityResidencyPhase Phase = ETricityResidencyPhase::Idle;
	FName DiagnosticId = NAME_None;
	int32 Attempt = 0;
	int32 MaxAttempts = 1;
	double RequestedAtSeconds = 0.0;
	double TimeoutSeconds = 8.0;
	double CollisionReadyAtSeconds = -1.0;
	bool bAdmitTraversal = false;
	bool bAdmitGameplay = false;
	bool bDemandReleased = false;
	bool bVisible = false;
	/** Timeout exhaustion, cancellation, and missing assets wait for a new request. */
	bool bHoldUntilRerequest = false;
};

struct TRICITYWORLDRUNTIME_API FTricityResidencyStep
{
	FTricityResidencySnapshot Snapshot;
	bool bAccepted = false;
	bool bPhaseChanged = false;
};

struct TRICITYWORLDRUNTIME_API FTricityFeatureRecord
{
	FName FeatureId = NAME_None;
	ETricityFeatureKind Kind = ETricityFeatureKind::Sector;
	FName OwnerId = NAME_None;
	int32 Revision = 1;
};

namespace TricityWorldDiag
{
	TRICITYWORLDRUNTIME_API FName Requested();
	TRICITYWORLDRUNTIME_API FName MissingLayer();
	TRICITYWORLDRUNTIME_API FName LayerPending();
	TRICITYWORLDRUNTIME_API FName MissingCells();
	TRICITYWORLDRUNTIME_API FName MissingAsset();
	TRICITYWORLDRUNTIME_API FName CollisionPending();
	TRICITYWORLDRUNTIME_API FName ProxyCollision();
	TRICITYWORLDRUNTIME_API FName CollisionReady();
	TRICITYWORLDRUNTIME_API FName GameplayReady();
	TRICITYWORLDRUNTIME_API FName Visible();
	TRICITYWORLDRUNTIME_API FName TimeoutRetry();
	TRICITYWORLDRUNTIME_API FName TimeoutHold();
	TRICITYWORLDRUNTIME_API FName ReadinessLost();
	TRICITYWORLDRUNTIME_API FName Cancelled();
	TRICITYWORLDRUNTIME_API FName IdEmpty();
	TRICITYWORLDRUNTIME_API FName IdCell();
	TRICITYWORLDRUNTIME_API FName IdLabel();
	TRICITYWORLDRUNTIME_API FName IdDuplicate();
}

TRICITYWORLDRUNTIME_API const TCHAR* TricityResidencyPhaseName(ETricityResidencyPhase Phase);
