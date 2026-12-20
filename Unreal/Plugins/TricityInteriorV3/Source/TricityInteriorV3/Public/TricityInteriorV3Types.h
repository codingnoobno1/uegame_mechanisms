// Tricity Interior V3 - shared types, building config structs and pure math (no world access).
// Design: design/InteriorV3/01_ARCHITECTURE.md. Schema: design/InteriorV3/schemas/building-config.schema.json.

#pragma once

#include "CoreMinimal.h"
#include "TricityInteriorV3Types.generated.h"

class UWorld;

TRICITYINTERIORV3_API DECLARE_LOG_CATEGORY_EXTERN(LogTricityInteriorV3, Log, All);

UENUM(BlueprintType)
enum class ETricityInteriorMode : uint8
{
	/** Mode A: in place. */
	Physical,
	/** Mode B: vault + window portals. */
	Remote,
	/** Mode C: unit loaded at its real floor; vault copy optional, switched only at enclosed seams. */
	Hybrid
};

UENUM(BlueprintType)
enum class ETricityOpeningType : uint8
{
	ClosedWindow,
	GlassWall,
	OpenableWindow,
	Balcony,
	Terrace,
	Rooftop,
	/** Enclosed seam: remote <-> physical transfer allowed while the cab is closed. */
	LiftDoor,
	/** Enclosed seam: remote <-> physical transfer allowed while the door is closed. */
	Entrance
};

UENUM(BlueprintType)
enum class ETricityShellKind : uint8
{
	/** Facade has real openings and slabs. */
	Open,
	/** Facade openings are filled by proxy components tagged "<ProxyTagPrefix>.<UnitId>"; hidden while the unit is Ready. */
	ProxyFill,
	/** Solid facade: Mode C refused. */
	Closed
};

UENUM(BlueprintType)
enum class ETricityUnitPlacement : uint8
{
	Physical,
	Remote
};

UENUM(BlueprintType)
enum class ETricityUnitState : uint8
{
	Unloaded,
	Loading,
	Loaded,
	Ready,
	Releasing,
	Failed
};

UENUM(BlueprintType)
enum class ETricityHoldKind : uint8
{
	/** Required (occupied, transfer, mission): never evicted. */
	Active,
	/** Speculative (near): dropped first under pressure. */
	Prepared
};

UENUM(BlueprintType)
enum class ETricityTransitionState : uint8
{
	Exterior,
	RemoteInterior,
	Preparing,
	AwaitingDestination,
	Validating,
	Transferring,
	PhysicalInterior,
	Balcony,
	Airborne,
	Recovering
};

// ---------------------------------------------------------------------------------------------------------------------
// Building config (mirrors the JSON schema; also usable from a data asset)

USTRUCT(BlueprintType)
struct TRICITYINTERIORV3_API FTricityOpeningSpec
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") FName OpeningId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") ETricityOpeningType Type = ETricityOpeningType::ClosedWindow;
	/** Box centre in the unit's local frame (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") FVector CenterLocalCm = FVector::ZeroVector;
	/** Box half-extent (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") FVector ExtentCm = FVector(100.f, 100.f, 150.f);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") float YawDeg = 0.f;
	/** Only meaningful for OpenableWindow; balconies, terraces, rooftops and seams are always traversable. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") bool bTraversable = false;

	FTransform GetLocalTransform() const { return FTransform(FRotator(0.f, YawDeg, 0.f), CenterLocalCm); }
};

USTRUCT(BlueprintType)
struct TRICITYINTERIORV3_API FTricityUnitTemplateSpec
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") FName TemplateId;
	/** Bump whenever the level layout changes; remote and physical copies must match to transfer. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") int32 Revision = 1;
	/** Unit level, authored in unit-local coordinates (origin = unit anchor, +X = facade outward is NOT assumed). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") TSoftObjectPtr<UWorld> Level;
	/** Walkable volume of the unit incl. its balconies (unit-local cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") FBox BoundsLocalCm = FBox(ForceInit);
	/** Safe standing point used for recovery (unit-local, floor level). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") FVector EntryPointLocalCm = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") TArray<FTricityOpeningSpec> Openings;
};

USTRUCT(BlueprintType)
struct TRICITYINTERIORV3_API FTricityUnitSlotSpec
{
	GENERATED_BODY()

	/** Unit ids are "<SlotId>_F<floor>", e.g. "A_F12". */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") FName SlotId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") FName TemplateId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") int32 FirstFloor = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") int32 LastFloor = 0;
	/** Unit anchor in the floor frame (building frame shifted to the floor's base). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") FVector LocationLocalCm = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") float YawDeg = 0.f;
};

USTRUCT(BlueprintType)
struct TRICITYINTERIORV3_API FTricityFloorOverride
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") int32 Floor = 0;
	/** Floor base height in the building frame (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") float ZCm = 0.f;
};

USTRUCT(BlueprintType)
struct TRICITYINTERIORV3_API FTricityBuildingStreamingSpec
{
	GENERATED_BODY()

	/** Tower reservation radius (cm): shell, facade, balconies and the ground around them. REQUIRES BENCHMARK. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") float TowerRadiusCm = 12000.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") int32 NearbyDetailedFloors = 2;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") int32 MaxActiveUnits = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") int32 MaxPreparedUnits = 3;
	/** A unit is prepared only within this distance of the viewer (cm, building frame, unit bounds). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") float PrepareRadiusCm = 2500.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") float FootprintMarginCm = 300.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") float UnloadDelaySeconds = 10.f;
	/** Keep tower + landing collision reserved while the player is in / on / falling from the building. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") bool bRetainGroundCollision = true;
	/** World Partition grids the tower reservation streams. Empty = settings default. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") TArray<FName> TowerGrids;
};

USTRUCT(BlueprintType)
struct TRICITYINTERIORV3_API FTricityBuildingFeatures
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") bool bRealExterior = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") bool bWindowPortals = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") bool bPhysicalBalcony = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") bool bNativeFall = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") bool bFloorStreaming = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") bool bPersistentState = true;
};

USTRUCT(BlueprintType)
struct TRICITYINTERIORV3_API FTricityBuildingSpec
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") FName BuildingId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") int32 Revision = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") bool bEnabled = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") ETricityInteriorMode Mode = ETricityInteriorMode::Hybrid;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") ETricityShellKind ShellKind = ETricityShellKind::Open;
	/** Mode B building id this tower already uses (e.g. LUX_MAR_3BHK_T2); report/bridge only. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") FString LegacyBuildingId;
	/** World placement when no ATricityBuildingAnchor names this building. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") bool bHasWorldPlacement = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") FVector WorldLocationCm = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") float WorldYawDeg = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") int32 Floors = 1;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") float FloorHeightCm = 320.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") float GroundFloorZCm = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") TArray<FTricityFloorOverride> FloorZOverrides;
	/** Whole building volume in the building frame (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") FBox FootprintLocalCm = FBox(ForceInit);
	/** Balcony slabs and railings are part of the always-loaded shell (true) or of the unit level (false). Never both. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") bool bBalconyGeometryInShell = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") FString ProxyTagPrefix = TEXT("TIV3.Proxy");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") FTricityBuildingFeatures Features;
	/** Inline templates; they override library templates of the same id. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") TArray<FTricityUnitTemplateSpec> Templates;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") TArray<FTricityUnitSlotSpec> Units;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3") FTricityBuildingStreamingSpec Streaming;
};

// ---------------------------------------------------------------------------------------------------------------------
// Resolved runtime data (not reflected)

struct TRICITYINTERIORV3_API FTricityResolvedUnit
{
	FName UnitId;
	FName SlotId;
	FName TemplateId;
	int32 Floor = 0;
	int32 TemplateRevision = 0;
	/** Unit frame in the building frame. */
	FTransform InBuilding;
	/** Unit frame in the world (real floor). */
	FTransform PhysicalWorld;
	/** Unit bounds in the building frame (for floor policy). */
	FBox BoundsInBuilding = FBox(ForceInit);
};

struct TRICITYINTERIORV3_API FTricityResolvedBuilding
{
	FTricityBuildingSpec Spec;
	/** Templates the units use, resolved from inline + library. */
	TMap<FName, FTricityUnitTemplateSpec> Templates;
	FTransform World;
	bool bWorldValid = false;
	bool bFromAnchor = false;
	TArray<FTricityResolvedUnit> Units;
	TMap<FName, int32> UnitIndexById;

	// GMADA classification (empty until the tile layer answered)
	bool bGMADAClassified = false;
	FName CityId;
	FName SubmapId;
	FString TileId;
	FName SectorId;
	/** The GMADA tile declares Interiors: none (doc 42 §5.1: doors stay closed). */
	bool bGMADADeniesInteriors = false;

	/** Active = config valid, enabled, world placed, allowed by settings and GMADA. */
	bool bActive = false;
	FString InactiveReason;

	const FTricityResolvedUnit* FindUnit(FName UnitId) const
	{
		const int32* Index = UnitIndexById.Find(UnitId);
		return Index ? &Units[*Index] : nullptr;
	}
	const FTricityUnitTemplateSpec* FindTemplate(FName TemplateId) const { return Templates.Find(TemplateId); }
	FVector GetCentreWorld() const { return World.TransformPosition(Spec.FootprintLocalCm.IsValid ? Spec.FootprintLocalCm.GetCenter() : FVector::ZeroVector); }
};

// ---------------------------------------------------------------------------------------------------------------------
// Pure helpers

namespace TricityInteriorV3
{
	TRICITYINTERIORV3_API const TCHAR* ToString(ETricityTransitionState State);
	TRICITYINTERIORV3_API const TCHAR* ToString(ETricityUnitState State);
	TRICITYINTERIORV3_API const TCHAR* ToString(ETricityUnitPlacement Placement);
	TRICITYINTERIORV3_API const TCHAR* ToString(ETricityOpeningType Type);
	TRICITYINTERIORV3_API bool ParseOpeningType(const FString& Text, ETricityOpeningType& Out);
	TRICITYINTERIORV3_API bool ParseInteriorMode(const FString& Text, ETricityInteriorMode& Out);
	TRICITYINTERIORV3_API bool ParseShellKind(const FString& Text, ETricityShellKind& Out);

	/** Balcony, terrace, rooftop and traversable openable windows: real exterior only, player may go through. */
	TRICITYINTERIORV3_API bool IsTraversableExterior(const FTricityOpeningSpec& Opening);
	/** Enclosed seams where remote <-> physical transfers may happen. */
	TRICITYINTERIORV3_API bool IsSeam(ETricityOpeningType Type);
	/** True when a point (unit-local cm) lies in the opening box. */
	TRICITYINTERIORV3_API bool IsInsideOpening(const FTricityOpeningSpec& Opening, const FVector& UnitLocalCm);

	/** Legal edges of the per-pawn state machine (doc 01 §9). Same-state is always legal. */
	TRICITYINTERIORV3_API bool IsTransitionAllowed(ETricityTransitionState From, ETricityTransitionState To);
	/** States in which a transfer request is in flight. */
	TRICITYINTERIORV3_API bool IsTransferInFlight(ETricityTransitionState State);

	TRICITYINTERIORV3_API FName MakeUnitId(FName SlotId, int32 Floor);
	TRICITYINTERIORV3_API FName MakeInstanceKey(FName BuildingId, FName UnitId, ETricityUnitPlacement Placement);
}

/** Floor heights in the building frame. */
struct TRICITYINTERIORV3_API FTricityFloorMath
{
	static float FloorBaseZ(const FTricityBuildingSpec& Spec, int32 Floor);
	/** Floor containing a building-frame Z (clamped to [0, Floors-1]); -1 below the ground floor minus one storey. */
	static int32 FloorAt(const FTricityBuildingSpec& Spec, float LocalZ);
	/** Like FloorAt, but keeps PreviousFloor while within HysteresisCm of its boundaries (stairs, jumps). */
	static int32 FloorAtWithHysteresis(const FTricityBuildingSpec& Spec, float LocalZ, int32 PreviousFloor, float HysteresisCm);
};

struct TRICITYINTERIORV3_API FTricityMappingCheck
{
	bool bValid = false;
	FString Reason;
};

/**
 * Remote <-> physical mapping between two copies of the same unit template (doc 01 §4):
 *   Mapped = (Pose * Source^-1) * Dest,   DeltaRot = Dest.Rot * Source.Rot^-1 for velocity and control rotation.
 */
struct TRICITYINTERIORV3_API FTricitySpatialMapping
{
	static bool IsUnitScale(const FTransform& T, double Tolerance = 1e-3);
	/** Pitch and roll within ToleranceDeg of zero (character gravity stays -Z). */
	static bool IsUpright(const FTransform& T, double ToleranceDeg = 0.01);
	static FTricityMappingCheck Validate(const FTransform& Source, const FTransform& Dest, FName SourceTemplate, FName DestTemplate, int32 SourceRevision, int32 DestRevision);
	static FTransform MapPose(const FTransform& Pose, const FTransform& Source, const FTransform& Dest);
	static FVector MapPosition(const FVector& Position, const FTransform& Source, const FTransform& Dest);
	static FVector MapDirection(const FVector& Direction, const FTransform& Source, const FTransform& Dest);
	static FRotator MapRotation(const FRotator& Rotation, const FTransform& Source, const FTransform& Dest);
};

/** Keys held by named reasons; a key is held while any reason remains. */
struct TRICITYINTERIORV3_API FTricityHoldLedger
{
	/** True when the key was not held before. */
	bool Add(FName Key, FName Reason);
	/** True when the key is no longer held. */
	bool Remove(FName Key, FName Reason);
	/** Removes the reason from every key; returns how many keys became free. */
	int32 RemoveReason(FName Reason);
	bool IsHeld(FName Key) const;
	bool HasReason(FName Key, FName Reason) const;
	const TSet<FName>* GetReasons(FName Key) const { return Holds.Find(Key); }
	void GetKeys(TArray<FName>& OutKeys) const { Holds.GetKeys(OutKeys); }
	int32 Num() const { return Holds.Num(); }
	void Reset() { Holds.Reset(); }

private:
	TMap<FName, TSet<FName>> Holds;
};

/** Where to reserve ground collision for a fall (pure). */
struct TRICITYINTERIORV3_API FTricityFallMath
{
	/** Seconds to fall HeightCm under GravityZ (negative, cm/s^2) from vertical speed VzCmPerS (+ up). */
	static float TimeToFall(float HeightCm, float VzCmPerS, float GravityZ);
	/** Landing centre (XY = position + horizontal velocity * fall time, Z = GroundZ) and radius = Base + drift + margin. */
	static void LandingReservation(const FVector& PositionCm, const FVector& VelocityCmPerS, float GroundZ, float GravityZ, float BaseRadiusCm, FVector& OutCentre, float& OutRadiusCm);
};
