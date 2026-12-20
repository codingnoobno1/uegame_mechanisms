#include "TricityResidencyTypes.h"

namespace TricityWorldDiag
{
	static FName Make(const TCHAR* Text)
	{
		return FName(Text);
	}

	FName Requested() { return Make(TEXT("TRT-REQUESTED")); }
	FName MissingLayer() { return Make(TEXT("TRT-MISSING-LAYER")); }
	FName LayerPending() { return Make(TEXT("TRT-LAYER-PENDING")); }
	FName MissingCells() { return Make(TEXT("TRT-MISSING-CELLS")); }
	FName MissingAsset() { return Make(TEXT("TRT-MISSING-ASSET")); }
	FName CollisionPending() { return Make(TEXT("TRT-COLLISION-PENDING")); }
	FName ProxyCollision() { return Make(TEXT("TRT-PROXY-COLLISION")); }
	FName CollisionReady() { return Make(TEXT("TRT-COLLISION-READY")); }
	FName GameplayReady() { return Make(TEXT("TRT-GAMEPLAY-READY")); }
	FName Visible() { return Make(TEXT("TRT-VISIBLE")); }
	FName TimeoutRetry() { return Make(TEXT("TRT-TIMEOUT-RETRY")); }
	FName TimeoutHold() { return Make(TEXT("TRT-TIMEOUT-HOLD")); }
	FName ReadinessLost() { return Make(TEXT("TRT-READINESS-LOST")); }
	FName Cancelled() { return Make(TEXT("TRT-CANCELLED")); }
	FName IdEmpty() { return Make(TEXT("TRT-ID-EMPTY")); }
	FName IdCell() { return Make(TEXT("TRT-ID-CELL")); }
	FName IdLabel() { return Make(TEXT("TRT-ID-LABEL")); }
	FName IdDuplicate() { return Make(TEXT("TRT-ID-DUPLICATE")); }
}

const TCHAR* TricityResidencyPhaseName(ETricityResidencyPhase Phase)
{
	switch (Phase)
	{
	case ETricityResidencyPhase::Idle: return TEXT("Idle");
	case ETricityResidencyPhase::Requested: return TEXT("Requested");
	case ETricityResidencyPhase::LayerLoaded: return TEXT("LayerLoaded");
	case ETricityResidencyPhase::CellsActivated: return TEXT("CellsActivated");
	case ETricityResidencyPhase::CollisionReady: return TEXT("CollisionReady");
	case ETricityResidencyPhase::GameplayReady: return TEXT("GameplayReady");
	case ETricityResidencyPhase::Visible: return TEXT("Visible");
	case ETricityResidencyPhase::SafeHold: return TEXT("SafeHold");
	case ETricityResidencyPhase::Cancelled: return TEXT("Cancelled");
	default: return TEXT("Unknown");
	}
}
