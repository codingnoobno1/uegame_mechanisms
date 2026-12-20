#pragma once

#include "CoreMinimal.h"
#include "GMADATypes.h"

/** Safety order used for ranking: a hard demand outranks navigation, navigation outranks speculation. */
enum class EGMADADemandClass : uint8
{
	/** Teleport destination, respawn, mission start. Needs activated cells. */
	Hard,
	/** The active GPS route ahead of the player. */
	Navigation,
	/** Kinematic look-ahead; deferred first under memory pressure. */
	Speculative,
	/** Camera-only preview. Never claims collision. */
	Visual
};

enum class EGMADADemandLevel : uint8
{
	None,
	Loaded,
	Activated
};

/** What one provider can prove about one sector. */
enum class EGMADAProviderReadiness : uint8
{
	/** The provider does not stream this sector. */
	Unsupported,
	Pending,
	Loaded,
	Activated,
	/** The provider has nothing to stream there (no cells, no layer). Never admits. */
	NoContent,
	Failed
};

GMADAWORLDCORE_API const TCHAR* GMADADemandClassName(EGMADADemandClass Class);
GMADAWORLDCORE_API const TCHAR* GMADADemandLevelName(EGMADADemandLevel Level);
GMADAWORLDCORE_API const TCHAR* GMADAReadinessName(EGMADAProviderReadiness Readiness);
GMADAWORLDCORE_API const TCHAR* GMADASectorStateName(EGMADASectorState State);
/** Hard demands need activated cells; everything else is satisfied by loaded (resident, invisible) cells. */
GMADAWORLDCORE_API EGMADADemandLevel GMADARequiredLevel(EGMADADemandClass Class);
/** True when the readiness satisfies the level. */
GMADAWORLDCORE_API bool GMADAReadinessMeets(EGMADAProviderReadiness Readiness, EGMADADemandLevel Level);

/** One consumer lease. Re-acquiring the same DemandId replaces its sectors without releasing them in between. */
struct GMADAWORLDCORE_API FGMADADemandRequest
{
	FName DemandId;
	/** Owner used by ReleaseConsumer, e.g. a component path. */
	FName ConsumerId;
	EGMADADemandClass Class = EGMADADemandClass::Speculative;
	TArray<FName> SectorIds;
	/** Optional world point (cm) per sector where the consumer expects to arrive; providers stream around it. */
	TMap<FName, FVector> FocusCm;
	/** Absolute world seconds; 0 means no deadline. Orders speculative demand when slots are short. */
	double DeadlineSeconds = 0.0;
};

/** All demands on one sector merged into what the providers are asked to do. */
struct GMADAWORLDCORE_API FGMADASectorDemand
{
	FName SectorId;
	EGMADADemandLevel Level = EGMADADemandLevel::None;
	EGMADADemandClass StrongestClass = EGMADADemandClass::Visual;
	/** Distinct focus points from the merged demands, strongest class first. */
	TArray<FVector> FocusCm;
	double EarliestDeadlineSeconds = 0.0;
	TArray<FName> DemandIds;
	/** Valid only during the provider call. */
	const FGMADASectorDescriptor* Descriptor = nullptr;
};

/**
 * A streaming backend for registry sectors. World Partition sources ship with the core.
 * Game modules register others (data-layer anchors, interior portals, asset bundles) without the core depending on them.
 */
class GMADAWORLDCORE_API IGMADASectorStreamingProvider
{
public:
	virtual ~IGMADASectorStreamingProvider() = default;

	virtual FName GetProviderId() const = 0;
	virtual bool HandlesSector(const FGMADASectorDescriptor& Sector) const = 0;
	/** Level None withdraws the sector. Called whenever the merged demand for a handled sector changes. */
	virtual void ApplyDemand(const FGMADASectorDemand& Demand) = 0;
	virtual EGMADAProviderReadiness QueryReadiness(FName SectorId) const = 0;
	virtual void Tick(float DeltaSeconds) {}
	/** Withdraw everything. The provider may be destroyed right after. */
	virtual void Shutdown() = 0;
};

/** Pure demand table: leases in, one merged record per sector out. */
class GMADAWORLDCORE_API FGMADADemandLedger
{
public:
	/** Insert or replace by DemandId. Refuses an empty id, no sectors, or a None sector id. */
	bool Upsert(const FGMADADemandRequest& Request, FName& OutStatus);
	bool Release(FName DemandId);
	int32 ReleaseConsumer(FName ConsumerId);
	void Reset();

	bool Contains(FName DemandId) const { return Demands.Contains(DemandId); }
	const FGMADADemandRequest* Find(FName DemandId) const { return Demands.Find(DemandId); }
	int32 Num() const { return Demands.Num(); }
	void GetDemandIds(TArray<FName>& OutIds) const { Demands.GetKeys(OutIds); }

	/** Merge every demand into one record per sector. Demand ids in Deferred are skipped. */
	void Aggregate(const TSet<FName>& Deferred, TMap<FName, FGMADASectorDemand>& OutSectors) const;

	/** Admitted when every sector meets the level the demand's class requires. */
	static bool IsAdmitted(const FGMADADemandRequest& Request, TFunctionRef<EGMADAProviderReadiness(FName)> ReadinessOf);

	static constexpr int32 MaxFocusPerSector = 4;

private:
	TMap<FName, FGMADADemandRequest> Demands;
};
