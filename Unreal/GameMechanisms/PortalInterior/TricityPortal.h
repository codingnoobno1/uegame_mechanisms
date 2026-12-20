// Tricity MODE B (expanded interiors, PG_Streaming_V4 — G1 hardened runtime):
//
// UTricityPortalSubsystem          O(1) world registry replacing repeated world-wide TActorIterator scans, plus authoritative
//                                  occupant tracking and player-disconnection / actor-destruction / EndPlay retention cleanup.
// ATricityExteriorStreamingSource  lives in the persistent world at a building's exterior; World Partition streaming source
//                                  retained by request ID while mapped windows or interior occupants need exterior cells,
//                                  with independent exterior streaming + collision readiness validation before exit.
// ATricityPortalWindow             lives in the expanded interior at the interior window anchor. Maps the local player camera
//                                  rigidly from interior anchor frame to exterior anchor frame, matches the exact player
//                                  projection matrix & aspect ratio, clips at the exterior window plane, captures linear HDR
//                                  (SCS_FinalColorHDR -> single ACES tonemap via EyeAdaptationInverse), and cleans up in EndPlay.
// ATricityPersistentTrafficDriver  drives a real persistent Chaos AWheeledVehiclePawn along the exterior road past the window.
// ATricityPortalEntrance           paired pedestrian doorway triggers; rejects vehicles/unsupported pawns, triggers async interior
//                                  load if needed, validates interior/exterior readiness, floor collision, capsule clearance and
//                                  relocation success, registers authoritative interior occupancy, and prevents ping-pong loops.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricityPortal.generated.h"

class AController;
class AGameModeBase;
class APawn;
class AWheeledVehiclePawn;
class UBoxComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USceneCaptureComponent2D;
class UStaticMeshComponent;
class UTextureRenderTarget2D;
class UWorldPartitionStreamingSourceComponent;
class ATricityBuildingInterior;
class ATricityExteriorStreamingSource;
class ATricityPortalEntrance;
class ATricityPortalWindow;
class ATricityPersistentTrafficDriver;

struct FTricityPortalOccupantRecord
{
	FString BuildingId;
	TWeakObjectPtr<APawn> Pawn;
	TWeakObjectPtr<AController> Controller;
	FName RetainRequestId = NAME_None;
	double EnteredAtSeconds = 0.0;
};

/** Shared coordinate interface (minimap / GPS / missions / saves): physical Unreal position -> logical geographic position.
 *  Inside a REMOTE expanded interior the physical coordinates are a reserved lab location, not geography. */
USTRUCT(BlueprintType)
struct AMITYHORROR_API FTricityLogicalLocation
{
	GENERATED_BODY()

	/** true when the physical point lies inside a remote (expanded, Mode B) interior's occupancy bounds */
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Portal") bool bInExpandedInterior = false;
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Portal") FString BuildingId;
	/** raw Unreal world position (what the pawn's transform says) */
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Portal") FVector PhysicalLocation = FVector::ZeroVector;
	/** geographic position to show on maps: the building's exterior location while inside it, else = PhysicalLocation */
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Portal") FVector LogicalLocation = FVector::ZeroVector;
	/** position in the interior's own frame (cm), valid when bInExpandedInterior */
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Portal") FVector InteriorLocal = FVector::ZeroVector;
	/** yaw offset to rotate a physical heading into the logical (exterior) frame, degrees */
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Portal") float LogicalYawOffset = 0.f;
};

/** O(1) per-world registry for portal actors + authoritative occupant/disconnection lifecycle cleanup. */
UCLASS()
class AMITYHORROR_API UTricityPortalSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Shared interface for the minimap / GPS (Antigravity) and missions/saves: resolve a physical position to the logical
	 *  geographic one. Never modifies anything; cheap (iterates the few interior streamers). */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Portal", meta = (WorldContext = "WorldContextObject"))
	static FTricityLogicalLocation ResolveLogicalLocation(const UObject* WorldContextObject, FVector PhysicalLocation);

	// ---- Registry (O(1) TMap lookups; zero TActorIterator in hot paths)
	void RegisterExteriorSource(ATricityExteriorStreamingSource* SourceActor);
	void UnregisterExteriorSource(ATricityExteriorStreamingSource* SourceActor);

	void RegisterInterior(ATricityBuildingInterior* InteriorActor);
	void UnregisterInterior(ATricityBuildingInterior* InteriorActor);

	void RegisterEntrance(ATricityPortalEntrance* EntranceActor);
	void UnregisterEntrance(ATricityPortalEntrance* EntranceActor);

	void RegisterWindow(ATricityPortalWindow* WindowActor);
	void UnregisterWindow(ATricityPortalWindow* WindowActor);

	void RegisterTrafficDriver(ATricityPersistentTrafficDriver* DriverActor);
	void UnregisterTrafficDriver(ATricityPersistentTrafficDriver* DriverActor);

	ATricityExteriorStreamingSource* FindExteriorSource(const FString& BuildingId) const;
	ATricityBuildingInterior* FindInterior(const FString& BuildingId) const;
	ATricityPortalEntrance* FindEntrance(const FString& EntranceId) const;
	void GetWindowsForBuilding(const FString& BuildingId, TArray<ATricityPortalWindow*>& OutWindows) const;
	void GetAllEntrances(TArray<ATricityPortalEntrance*>& OutEntrances) const;
	void GetAllWindows(TArray<ATricityPortalWindow*>& OutWindows) const;
	void GetAllExteriorSources(TArray<ATricityExteriorStreamingSource*>& OutSources) const;
	void GetAllInteriors(TArray<ATricityBuildingInterior*>& OutInteriors) const;
	ATricityPersistentTrafficDriver* GetPrimaryTrafficDriver() const;

	// ---- Authoritative occupancy & disconnection/destruction cleanup
	void RegisterInteriorOccupant(const FString& BuildingId, APawn* Pawn, FName RetainRequestId);
	void ReleaseInteriorOccupant(const FString& BuildingId, APawn* Pawn, const TCHAR* Reason);
	void ReleaseAllOccupantsForController(AController* Controller, const TCHAR* Reason);
	int32 CleanupStaleOccupants(const TCHAR* Reason = TEXT("stale_prune"));
	int32 GetActiveOccupantCount(const FString& BuildingId = FString()) const;
	int32 GetDisconnectCleanupCount() const { return DisconnectCleanupCount; }
	int32 GetEndPlayCleanupCount() const { return EndPlayCleanupCount; }
	void NoteEndPlayCleanup() { ++EndPlayCleanupCount; }

	/** Automated validation helper: exercises the exact GameMode logout cleanup path for a pawn/controller. */
	int32 SimulatePlayerDisconnectCleanup(APawn* Pawn);

	// ---- Lookup telemetry
	int64 GetRegistryLookupCount() const { return RegistryLookupCount; }
	int64 GetRegistryHitCount() const { return RegistryHitCount; }
	int64 GetWorldFallbackCount() const { return WorldFallbackCount; }
	double GetAverageLookupMicroseconds() const { return RegistryLookupCount > 0 ? (RegistryLookupTotalUs / (double)RegistryLookupCount) : 0.0; }
	bool HasAnyRegisteredPortalActors() const;

private:
	void OnGameModeLogout(AGameModeBase* GameMode, AController* Exiting);

	UFUNCTION()
	void OnTrackedActorDestroyed(AActor* DestroyedActor);

	void ReleaseRecordAt(int32 Index, const TCHAR* Reason);
	void EnsureDebugHudWidget();
	FText GetDebugHudText() const;

	TSharedPtr<class SWidget> DebugHudWidget;
	TMap<FString, TWeakObjectPtr<ATricityExteriorStreamingSource>> ExteriorSources;
	TMap<FString, TWeakObjectPtr<ATricityBuildingInterior>> Interiors;
	TMap<FString, TWeakObjectPtr<ATricityPortalEntrance>> Entrances;
	TMap<FString, TArray<TWeakObjectPtr<ATricityPortalWindow>>> Windows;
	TArray<TWeakObjectPtr<ATricityPersistentTrafficDriver>> TrafficDrivers;

	TArray<FTricityPortalOccupantRecord> ActiveOccupants;
	FDelegateHandle LogoutDelegateHandle;

	mutable int64 RegistryLookupCount = 0;
	mutable int64 RegistryHitCount = 0;
	mutable int64 WorldFallbackCount = 0;
	mutable double RegistryLookupTotalUs = 0.0;
	int32 DisconnectCleanupCount = 0;
	int32 EndPlayCleanupCount = 0;
};

UCLASS()
class AMITYHORROR_API ATricityExteriorStreamingSource : public AActor
{
	GENERATED_BODY()

public:
	ATricityExteriorStreamingSource();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Portal")
	FString BuildingId;

	/** Optional reference to the building's exterior shell actor (hidden in mapped-window captures as defense-in-depth with clip plane). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Portal")
	TSoftObjectPtr<AActor> ExteriorBuildingActor;

	UPROPERTY(VisibleAnywhere, Category = "Tricity|Portal")
	TObjectPtr<UWorldPartitionStreamingSourceComponent> Source;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	UFUNCTION(BlueprintCallable, Category = "Tricity|Portal")
	void SetRetain(FName RequestId, bool bRetain);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Portal")
	void ClearAllRetainRequests(const FString& Reason = TEXT("clear"));

	UFUNCTION(BlueprintPure, Category = "Tricity|Portal")
	bool IsRetaining() const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Portal")
	bool IsStreamingSourceEnabled() const;

	/** True only when WP streaming is actively enabled and completed (or non-WP world). Never returns true when disabled in a WP world. */
	UFUNCTION(BlueprintPure, Category = "Tricity|Portal")
	bool IsExteriorStreamingCompleted() const;

	/** Independently validates exterior WP streaming completion AND physical floor/primitive collision readiness at ExitLocation. */
	bool ValidateExteriorExitReadiness(const FVector& ExitLocation, float CapsuleRadius, float CapsuleHalfHeight, const AActor* IgnoreActor, FString& OutReason) const;

	int32 GetActiveRequestCount() const { return Requests.Num(); }
	TArray<FString> GetActiveRequestNames() const;
	int32 GetEnableCount() const { return EnableCount; }
	int32 GetDisableCount() const { return DisableCount; }

	static ATricityExteriorStreamingSource* FindForBuilding(UWorld* World, const FString& BuildingId);

private:
	TSet<FName> Requests;
	int32 EnableCount = 0;
	int32 DisableCount = 0;
};

UCLASS()
class AMITYHORROR_API ATricityPortalWindow : public AActor
{
	GENERATED_BODY()

public:
	ATricityPortalWindow();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Portal") FString BuildingId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Portal") FString WindowId;
	/** Exterior window anchor (world transform, from the window mapping registry). +X points outward from facade to street. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Portal") FTransform ExteriorAnchor;
	/** Aperture size in cm (X = width, Y = height); interior and exterior apertures match in G1. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Portal") FVector2D ApertureCm = FVector2D(150.f, 140.f);
	UPROPERTY(EditAnywhere, Category = "Tricity|Portal") TObjectPtr<UMaterialInterface> PortalMaterial;
	/** Optional tag/label prefix identifying the building's own exterior actor so it can also be hidden as defense-in-depth. */
	UPROPERTY(EditAnywhere, Category = "Tricity|Portal") FString ExteriorActorLabelPrefix;
	/** Outward offset (cm) along ExteriorAnchor +X for the oblique clip plane so exterior wall/glass are strictly behind it. */
	UPROPERTY(EditAnywhere, Category = "Tricity|Portal") float ClipPlaneOffsetCm = 4.0f;
	/** Fallback shell detection (when ExteriorBuildingActor is unset/unloaded): hide actors whose bounds contain a point this far
	 *  behind the exterior window, inside the building. Runtime-verified in G1 run_v41_140506. */
	UPROPERTY(EditAnywhere, Category = "Tricity|Portal") float ShellProbeDepthCm = 60.f;
	/** Capture profile: render-target scale of the viewport, max long side, update rate. */
	UPROPERTY(EditAnywhere, Category = "Tricity|Portal") float ResolutionScale = 0.5f;
	UPROPERTY(EditAnywhere, Category = "Tricity|Portal") int32 MaxResolution = 1024;
	UPROPERTY(EditAnywhere, Category = "Tricity|Portal") float UpdateHz = 30.f;
	UPROPERTY(EditAnywhere, Category = "Tricity|Portal") float MaxActiveDistanceCm = 3500.f;
	/** When true, window stays hidden/inactive unless tricity.Portal.EnableBenchmarkWindows=1 (used for 0/1/4-window scaling benchmarks). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Portal") bool bBenchmarkOnly = false;
	UPROPERTY(EditAnywhere, Category = "Tricity|Portal") bool bDebugLog = true;

	/** Open balcony backdrop: one mapped capture shared by the front and its four returns. */
	bool bBalconyBackdrop = false;
	float BalconyReturnDepthCm = 900.f;

	UPROPERTY(VisibleAnywhere, Category = "Tricity|Portal") TObjectPtr<UStaticMeshComponent> Surface;
	UPROPERTY(VisibleAnywhere, Category = "Tricity|Portal") TObjectPtr<USceneCaptureComponent2D> Capture;

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	UFUNCTION(BlueprintPure, Category = "Tricity|Portal") bool IsCaptureActive() const { return bActive; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Portal") FIntPoint GetCaptureSize() const { return CaptureSize; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Portal") int32 GetCaptureCount() const { return CaptureCount; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Portal") FTransform GetMappedCameraTransform() const { return MappedCamera; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Portal") FVector GetLastCameraLocalOffset() const { return LastCamLocal; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Portal") double GetLastCaptureCpuMs() const { return LastCaptureCpuMs; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Portal") double GetAverageCaptureCpuMs() const { return CaptureCount > 0 ? (TotalCaptureCpuMs / (double)CaptureCount) : 0.0; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Portal") double GetMaxCaptureCpuMs() const { return MaxCaptureCpuMs; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Portal") float GetLastViewportAspect() const { return LastViewportAspect; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Portal") float GetLastRenderTargetAspect() const { return LastRenderTargetAspect; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Portal") bool IsGlobalClipPlaneEnabled() const { return bGlobalClipPlaneEnabled; }
	FString GetCaptureSourceName() const;
	/** Test hook: dump the render target (+ pose sidecar JSON) after the next two captures (needs -TricityPortalDiag=<dir>). */
	void RequestDiagDump(const FString& Tag) { PendingDumpTag = Tag; PendingDumpCaptures = 2; }

private:
	void EnsureTarget(const FIntPoint& ViewportSize);
	void ConfigureCapturePostProcess(int32 Mode);
	void ReleaseResourcesAndRetention(const TCHAR* Reason);
	void TryHideExteriorBuildingActor();
	bool HideShellByBoundsProbe();
	void ApplyWindowNearClip(FMatrix& Projection) const;
	void DumpTarget(const FString& Tag);
	void CaptureExteriorReference();
	void BuildBalconyReturns();
	void SetPortalSurfacesVisible(bool bVisible);
	FName GetRetainRequestId() const;

	FString DiagDir;                 // -TricityPortalDiag=<dir>: raw render-target PNG dumps + one exterior reference capture
	int32 NextDumpAt = 30;
	int32 Dumps = 0;
	double LastShellProbeTime = -100.0;
	float LastNearClipCm = 0.f;
	float LastCaptureFov = 90.f;
	FString PendingDumpTag;
	int32 PendingDumpCaptures = 0;

	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> Target;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Mid;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> BalconyReturns;
	bool bActive = false;
	bool bRetainingExterior = false;
	bool bGlobalClipPlaneEnabled = false;
	bool bExteriorActorResolved = false;
	int32 AppliedCaptureMode = -1;
	float SinceCapture = 100.f;      // capture immediately on first active frame
	float SinceLog = 0.f;
	float SinceProbe = 10.f;
	int32 CaptureCount = 0;
	double LastCaptureCpuMs = 0.0;
	double TotalCaptureCpuMs = 0.0;
	double MaxCaptureCpuMs = 0.0;
	float LastViewportAspect = 0.f;
	float LastRenderTargetAspect = 0.f;
	FIntPoint CaptureSize = FIntPoint::ZeroValue;
	FTransform MappedCamera;
	FVector LastCamLocal = FVector::ZeroVector;
};

/** Drives a real persistent Chaos AWheeledVehiclePawn along the exterior road past the mapped window (replaces traffic shuttle). */
UCLASS()
class AMITYHORROR_API ATricityPersistentTrafficDriver : public AActor
{
	GENERATED_BODY()

public:
	ATricityPersistentTrafficDriver();

	/** Real Chaos wheeled vehicle pawn blueprint class (e.g. SportsCar_Pawn_C). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Traffic")
	TSoftClassPtr<AWheeledVehiclePawn> VehicleClass;

	/** Patrol half-length along actor's +X axis (cm). Vehicle cruises from -HalfLength to +HalfLength along the road. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Traffic")
	float HalfLengthCm = 3500.f;

	/** Lateral offset (cm) for the return lane (+Y in driver-local frame) so both passes drive forward like two-way traffic. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Traffic")
	float ReturnLaneOffsetCm = 320.f;

	/** Target cruising speed (km/h) driven through real Chaos throttle/brake/steering physics. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Traffic")
	float TargetSpeedKph = 24.f;

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	UFUNCTION(BlueprintPure, Category = "Tricity|Traffic")
	AWheeledVehiclePawn* GetVehicle() const { return SpawnedVehicle.Get(); }

	float GetCurrentSpeedKph() const;
	int32 GetWheelsInContact() const;
	float GetEngineRpm() const;
	double GetTotalDistanceMovedMeters() const { return TotalDistanceMovedCm / 100.0; }

private:
	void SpawnTrafficVehicle();
	void PlaceOnLaneStart(int32 InLaneIndex);

	UPROPERTY(Transient)
	TWeakObjectPtr<AWheeledVehiclePawn> SpawnedVehicle;

	int32 LaneIndex = 0;            // 0 = +X near lane, 1 = -X return lane
	double TotalDistanceMovedCm = 0.0;
	FVector LastVehicleLoc = FVector::ZeroVector;
	bool bHasLastLoc = false;
	float StuckSeconds = 0.f;
};

/** Legacy lab shuttle kept only for UClass asset compatibility (replaced in G1 by ATricityPersistentTrafficDriver). */
UCLASS()
class AMITYHORROR_API ATricityTrafficShuttle : public AActor
{
	GENERATED_BODY()

public:
	ATricityTrafficShuttle();
	UPROPERTY(EditAnywhere, Category = "Tricity|Lab") TObjectPtr<class USkeletalMesh> SkeletalMesh;
	UPROPERTY(EditAnywhere, Category = "Tricity|Lab") float HalfLengthCm = 1800.f;
	UPROPERTY(EditAnywhere, Category = "Tricity|Lab") float SpeedCmPerS = 600.f;
	UPROPERTY(VisibleAnywhere, Category = "Tricity|Lab") TObjectPtr<class USkeletalMeshComponent> Body;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	FVector Origin;
	float Phase = 0.f;
};

UCLASS()
class AMITYHORROR_API ATricityPortalEntrance : public AActor
{
	GENERATED_BODY()

public:
	ATricityPortalEntrance();

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Portal") FString BuildingId;
	/** This entrance's stable ID and the ID of its pair (e.g. EXP_PG_001/ENT_EXT <-> EXP_PG_001/ENT_INT). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Portal") FString EntranceId;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Portal") FString PairId;
	/** true on the exterior side: transfer only when the expanded interior is entry-safe; retain exterior while inside. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Portal") bool bLeadsIntoInterior = true;
	/** Pedestrian portals reject wheeled vehicle pawns by default. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Portal") bool bAllowVehicles = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Portal") bool bRequireCharacterPawn = true;
	UPROPERTY(EditAnywhere, Category = "Tricity|Portal") FVector TriggerExtent = FVector(60.f, 90.f, 110.f);
	/** Off (default): a pawn arriving here keeps its mirrored offset from the source trigger (lands on the threshold).
	 *  On: it lands on a fixed, authored spot (ArrivalAnchorLocal, in this entrance's frame) facing ArrivalYawLocal
	 *  (relative to this entrance's yaw). Use it for doors in walls, where the mirrored offset leaves the wall right behind
	 *  the pawn and the third-person camera collapses into the character. The anchor still passes the floor + capsule checks. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Portal") bool bUseArrivalAnchor = false;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Portal", meta = (EditCondition = "bUseArrivalAnchor")) FVector ArrivalAnchorLocal = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Portal", meta = (EditCondition = "bUseArrivalAnchor")) float ArrivalYawLocal = 0.f;

	UPROPERTY(VisibleAnywhere, Category = "Tricity|Portal") TObjectPtr<UBoxComponent> Trigger;

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	/** Called by the pair when it delivers a pawn here: ignore it until it leaves this trigger (no ping-pong). */
	void SuppressUntilExit(APawn* Pawn) { Suppressed.Add(Pawn); }
	void ClearSuppression(APawn* Pawn) { Suppressed.Remove(Pawn); }
	bool IsPawnSupported(const APawn* Pawn, FString& OutReason) const;

	// Fault-injection hooks for runtime validation (Requirement 16)
	void SetPairIdOverride(const FString& InOverride) { PairIdOverride = InOverride; Pair.Reset(); }
	void ClearPairIdOverride() { PairIdOverride.Empty(); Pair.Reset(); }
	FString GetEffectivePairId() const { return PairIdOverride.IsEmpty() ? PairId : PairIdOverride; }

	// Telemetry getters
	int32 GetTransferCount() const { return Transfers; }
	int32 GetRejectedVehicleCount() const { return RejectedVehicleCount; }
	int32 GetRejectedUnsupportedPawnCount() const { return RejectedUnsupportedPawnCount; }
	int32 GetRejectedBlockedCount() const { return RejectedBlockedCount; }
	int32 GetRejectedNoFloorCount() const { return RejectedNoFloorCount; }
	int32 GetRejectedMissingPairCount() const { return RejectedMissingPairCount; }
	int32 GetRejectedNotReadyCount() const { return RejectedNotReadyCount; }
	int32 GetRejectedExteriorNotReadyCount() const { return RejectedExteriorNotReadyCount; }
	int32 GetRejectedRelocationFailedCount() const { return RejectedRelocationFailedCount; }

private:
	UFUNCTION() void OnEnd(UPrimitiveComponent* Comp, AActor* Other, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);
	ATricityPortalEntrance* FindPair() const;
	ATricityBuildingInterior* FindInterior() const;
	ATricityExteriorStreamingSource* FindExteriorSource() const;
	bool ValidateDestinationPlacement(const ATricityPortalEntrance* Dest, const APawn* Pawn, const FVector& DesiredLoc, float Radius, float HalfHeight, FVector& OutSafeLoc, FString& OutFailReason) const;
	bool TryTransfer(APawn* Pawn);
	bool ShouldLogReject(const APawn* Pawn);

	TSet<TWeakObjectPtr<APawn>> Suppressed;
	TMap<TWeakObjectPtr<const APawn>, double> LastRejectLogTime;
	TWeakObjectPtr<ATricityPortalEntrance> Pair;
	FString PairIdOverride;

	int32 Transfers = 0;
	int32 RejectedVehicleCount = 0;
	int32 RejectedUnsupportedPawnCount = 0;
	int32 RejectedBlockedCount = 0;
	int32 RejectedNoFloorCount = 0;
	int32 RejectedMissingPairCount = 0;
	int32 RejectedNotReadyCount = 0;
	int32 RejectedExteriorNotReadyCount = 0;
	int32 RejectedRelocationFailedCount = 0;
};

/** Portal perspective-validation hooks (test only; created only when one of its command-line switches is present):
 *  -TricityPortalFirstPerson                  spring arm 0, own mesh hidden from the owner camera, explicit eye height
 *  -TricityPortalCamProgram="t:yaw:eye;..."   timed control-yaw (deg, relative) + eye height (cm above standing eye) steps,
 *                                             t in seconds after the first mapped window becomes active; each step requests a
 *                                             render-target dump + pose sidecar on every active window
 *  -TricityPortalDepthMarkers                 coloured poles at 2/5/10/25/50 m outside each exterior window (no collision) */
UCLASS()
class AMITYHORROR_API UTricityPortalTestSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UTricityPortalTestSubsystem, STATGROUP_Tickables); }

private:
	/** t:yaw:eye[:dist:lat] - with dist/lat (cm) the viewer is placed dist in front of the program window's interior anchor,
	 *  lat to its right, facing it (yaw relative to facing). Deterministic poses; walking keys stay for entry/exit only. */
	struct FStep { float T = 0.f; float Yaw = 0.f; float Eye = 0.f; float Dist = -1.f; float Lat = 0.f; };
	void ApplyFirstPerson(APawn* Pawn);
	void SpawnMarkers(ATricityPortalWindow* Window);

	bool bFirstPerson = false;
	bool bMarkers = false;
	TArray<FStep> Program;
	TSet<FString> MarkedWindows;
	int32 NextStep = 0;
	double T0 = -1.0;
	double Now = 0.0;
	float BaseYaw = 0.f;
	float EyeOffsetCm = 0.f;       // relative to standing eye (crouch = negative)
	float SinceScan = 1.f;
};
