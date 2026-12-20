// Copyright Epic Games, Inc. All Rights Reserved.
// Tricity V0.3 — Environment Director C++ Subsystem.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricityWeatherTypes.h"
#include "TricityLightingCalibrationTypes.h"
#include "TricityEnvironmentSubsystem.generated.h"

class FJsonObject;
class ULocalLightComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;
class USceneComponent;

class ADirectionalLight;
class ASkyLight;
class ASkyAtmosphere;
class AVolumetricCloud;
class AExponentialHeightFog;
class APostProcessVolume;
class UMaterialParameterCollection;
class UMaterialParameterCollectionInstance;
class UMaterialInstanceDynamic;
class UNiagaraSystem;
class UNiagaraComponent;
class USoundBase;
class UAudioComponent;
class USpotLightComponent;
class UStaticMeshComponent;
class AWheeledVehiclePawn;
class UChaosWheeledVehicleMovementComponent;
class IConsoleObject;

/** Cached baseline dry wheel parameters so Chaos vehicles can be cleanly restored. */
struct FTricityWheelBaseline
{
	float FrictionForceMultiplier = 3.0f;
	float MaxBrakeTorque = 4500.0f;
	float MaxHandbrakeTorque = 6000.0f;
	bool bABSEnabled = false;
	bool bTractionControlEnabled = false;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTricityWeatherPresetChanged, ETricityWeatherPreset, NewPreset, float, TransitionDurationSec);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTricityTractionModeChanged, ETricitySurfaceTractionMode, NewMode);

/**
 * Reusable Tricity Environment Director subsystem.
 * - Manages six Chandigarh/Mohali/Panchkula weather presets via DataAssets + smooth blending.
 * - Drives DirectionalLight, SkyAtmosphere, SkyLight, VolumetricCloud, ExponentialHeightFog, PostProcessVolume.
 * - Updates MPC_TricityEnvironment for global wet asphalt, puddles, ripples, dust, and car wetness.
 * - Manages camera-local Niagara rain, vehicle tyre spray, vehicle headlights/fog scatter, and rain/thunder audio.
 * - Controls Chaos Vehicle dry/wet tyre friction strictly separated from visual road wetness.
 * - Applies Windows Medium/High/Cinematic and Android Low platform profiles.
 *
 * Activation guard: runs automatically in Tricity_EnvironmentLab or any world containing an actor
 * tagged "TricityEnvironmentDirector" or launched with -TricityEnvDirector; remains passive in
 * original Amity horror maps and Tricity_Master unless explicitly activated.
 */
UCLASS()
class AMITYHORROR_API UTricityEnvironmentSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Activate explicitly if needed in maps where it defaults to dormant. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Environment")
	void ActivateDirector();

	UFUNCTION(BlueprintPure, Category = "Tricity|Environment")
	bool IsDirectorActive() const { return bDirectorActive; }

	// --- Weather Presets & Transitions ---
	UFUNCTION(BlueprintCallable, Category = "Tricity|Environment")
	void SetPresetImmediate(ETricityWeatherPreset Preset);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Environment")
	void TransitionToPreset(ETricityWeatherPreset Preset, float BlendDurationSeconds = 6.0f);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Environment")
	void TransitionToDataAsset(const UTricityWeatherPresetDataAsset* PresetAsset, float BlendDurationSeconds = 6.0f);

	UFUNCTION(BlueprintPure, Category = "Tricity|Environment")
	ETricityWeatherPreset GetActivePreset() const { return TargetPreset; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Environment")
	const FTricityWeatherState& GetCurrentWeatherState() const { return CurrentState; }

	/** Weather state with the calibration preview overlay applied: what lights and lamps follow (map lighting rigs read it). */
	FTricityWeatherState GetEffectiveLightingState() const { return ComposeEffectiveState(CurrentState); }

	// --- Direct Runtime Overrides ---
	UFUNCTION(BlueprintCallable, Category = "Tricity|Environment")
	void SetTimeOfDay(float Hours0To24);

	/** Menu time box: night hours (19..5) switch to the ClearNight preset (moon, lamps, headlights); day hours
	 *  leave ClearNight for the last day preset. Then the hour is applied. Raw SetTimeOfDay is unchanged. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Environment")
	void SetTimeOfDayWithDayNight(float Hours0To24);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Environment")
	void SetSurfaceWetnessOverride(bool bEnableOverride, float RoadWetness01 = 0.0f, float PuddleIntensity01 = 0.0f);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Environment")
	void TriggerThunderStrike(bool bCloseStrike = false);

	UFUNCTION(BlueprintPure, Category = "Tricity|Environment")
	float GetCurrentRoadWetness() const { return CurrentRoadWetness; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Environment")
	float GetCurrentPuddleIntensity() const { return CurrentPuddleIntensity; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Environment")
	float GetCurrentVehicleWetness() const { return CurrentVehicleWetness; }

	// --- Separated Physical Traction Controller (Phase 5) ---
	/** Explicitly set Chaos Vehicle physical traction profile (decoupled from visual wetness). */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Traction")
	void SetSurfaceTractionMode(ETricitySurfaceTractionMode Mode);

	UFUNCTION(BlueprintPure, Category = "Tricity|Traction")
	ETricitySurfaceTractionMode GetSurfaceTractionMode() const { return ActiveTractionMode; }

	/** Optional opt-in policy: when false (default), visual wetness NEVER alters Chaos physics. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Traction")
	void SetLinkTractionToWeather(bool bLink) { bLinkTractionToWeather = bLink; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Traction")
	bool IsTractionLinkedToWeather() const { return bLinkTractionToWeather; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Traction")
	static FTricityTyreFrictionProfile GetTractionProfileConfig(ETricitySurfaceTractionMode Mode);

	// --- Platform Profiles (Phase 7) ---
	UFUNCTION(BlueprintCallable, Category = "Tricity|Platform")
	void ApplyEnvironmentProfile(ETricityEnvironmentProfile Profile);

	UFUNCTION(BlueprintPure, Category = "Tricity|Platform")
	ETricityEnvironmentProfile GetEnvironmentProfile() const { return ActiveProfile; }

	// --- Calibration & diagnostics (2026-11-28) ---
	/**
	 * Deterministic capture mode: completes any running transition, stops lightning/thunder scheduling, zeroes cloud
	 * wind and pins exposure (to FixedEV100 if >= -10, else to the eye-adaptation value measured right now).
	 * Disabling restores normal behaviour. Nothing is saved.
	 */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Calibration")
	void SetCaptureMode(bool bEnable, float FixedEV100 = -100.0f);

	UFUNCTION(BlueprintPure, Category = "Tricity|Calibration")
	bool IsCaptureMode() const { return bCaptureMode; }

	/** Runtime exposure pin for A/B work (min = max = EV100). bEnable=false returns to the preset's exposure policy. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Calibration")
	void SetExposureOverride(bool bEnable, float EV100 = 14.0f);

	/** Runtime A/B: true forces UE 5.3 native SkyAtmosphere defaults regardless of the preset. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Calibration")
	void SetNativeAtmosphereOverride(bool bEnable);

	/** true when Lumen is the effective dynamic GI method right now (r.DynamicGlobalIlluminationMethod == 1), whoever set it. */
	static bool IsLumenGIEffective();

	/** Exposure bias actually sent to the post-process volume for a state: ExposureCompensationEV, plus
	 *  LumenExposureCompensationDeltaEV for PhysicalLux states while Lumen GI is effective. */
	float EffectiveExposureBias(const FTricityWeatherState& S) const;

	/** Writes the ACTUAL runtime lighting state (components, PPVs, camera, exposure, CVars, timings) as JSON. Empty path = Saved/Diagnostics/Lighting/. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Calibration")
	FString DumpRuntimeState(const FString& OutPath);

	/** Ask for one sky-light recapture (skipped when the sky light is real-time captured). Honoured at most once per cooldown. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Calibration")
	void RequestSkyRecapture();

	UFUNCTION(BlueprintPure, Category = "Tricity|Calibration")
	int32 GetSkyRecaptureCount() const { return SkyRecaptureCount; }

	// --- Corridor day/night lighting calibration preview (2026-12-01, TricityLightingCalibration.cpp) ---
	// A runtime overlay on top of the weather state: lighting fields come from the selected profile, weather keeps
	// clouds/rain/wetness. Applied immediately (also while the menu pauses the world). Saved only by SaveCalibration().

	/** Turn the preview on (records the current state as the baseline first) or off (same as ResetCalibration). */
	UFUNCTION(BlueprintCallable, Category = "Tricity|LightCalib")
	void SetCalibrationPreview(bool bEnable);

	UFUNCTION(BlueprintPure, Category = "Tricity|LightCalib")
	bool IsCalibrationPreviewActive() const { return bCalibActive; }

	const FTricityLightCalibration& GetCalibration() const { return Calib; }

	/** Replace the preview values (clamped to FTricityLightProfileBounds) and apply now. Turns the preview on. */
	void SetCalibration(const FTricityLightCalibration& NewCalib);

	/** A/B: true shows the recorded baseline (overlay bypassed) without losing the preview values. */
	void SetCalibrationShowBaseline(bool bShowBaseline);
	bool IsCalibrationShowingBaseline() const { return bCalibShowBaseline; }

	/** Restore the state recorded when the preview started (preset, transition, exposure pin, level lights, foliage) and turn the preview off. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|LightCalib")
	void ResetCalibration();

	/** Explicit save to Saved/Config/TricityLighting/CorridorLightingCalibration.json. */
	bool SaveCalibration(FString* OutPath = nullptr);
	bool ClearSavedCalibration();
	static FString GetSavedCalibrationPath();
	static FTricityLightCalibration MakeDefaultCalibration();
	/** Clamp every field to its profile bounds; returns the number of fields that had to change. */
	static int32 SanitizeCalibration(FTricityLightCalibration& C);

	/** Transient 18% grey cube + sphere beside the tree nearest to the view (removed on Reset / map exit). */
	FString SpawnGreyCardAtNearestTree();
	/** Human-readable effective (read-back) values with units, for the Lighting panel. */
	FString GetCalibrationReadout() const;
	/** Headless checks (profiles distinct, bounds, baseline restore, luminaire layout, shadow hysteresis, no asset mutation). */
	FString RunCalibrationSelfTest(const FString& OutPath);

	// --- Chandigarh Daylight v1 (2026-12-01) ---
	/** Daylight tab read-back: effective sun angles/lux/temperature/diameter, sky, exposure, atmosphere, GI, shadow path,
	 *  internal/output resolution, GPU ms, plus daylight health warnings. */
	FString GetDaylightReadout() const;
	/** Daylight problems in the live scene: duplicate env lights, stale capture/exposure pins, camera post-process
	 *  exposure overrides, night lamps or headlights burning in daytime, competing lighting actors. */
	TArray<FString> CollectDaylightHealthWarnings() const;
	/** Daylight tab "recapture sky": one controlled RecaptureSky (reports when the sky light is real-time captured). */
	FString RequestDaylightSkyRecapture();
	/** Headless daylight checks: Preview A/B read-back, sun mode exclusivity, weather-tick survival, no per-frame writes,
	 *  review helpers, bounds, night unchanged, exact Reset, no asset mutation. */
	FString RunDaylightSelfTest(const FString& OutPath);

	// --- Multiplayer Replication Contract (Phase 7) ---
	UFUNCTION(BlueprintPure, Category = "Tricity|Replication")
	FTricityReplicatedEnvironmentState BuildReplicatedState() const;

	UFUNCTION(BlueprintCallable, Category = "Tricity|Replication")
	void ApplyReplicatedState(const FTricityReplicatedEnvironmentState& RepState);

	// --- Static Helpers ---
	static FTricityWeatherState MakeBuiltinPresetState(ETricityWeatherPreset Preset);

	/** Built-in (C++ fallback) values of a preset, for editor tooling that compares/creates DataAssets. */
	UFUNCTION(BlueprintPure, Category = "Tricity|Calibration")
	static FTricityWeatherState GetBuiltinPresetState(ETricityWeatherPreset Preset) { return MakeBuiltinPresetState(Preset); }
	static FString GetPresetName(ETricityWeatherPreset Preset);
	static FString GetProfileName(ETricityEnvironmentProfile Profile);
	static FString GetTractionModeName(ETricitySurfaceTractionMode Mode);
	static bool ParsePresetName(const FString& Name, ETricityWeatherPreset& OutPreset);
	static bool ParseProfileName(const FString& Name, ETricityEnvironmentProfile& OutProfile);
	static bool ParseTractionModeName(const FString& Name, ETricitySurfaceTractionMode& OutMode);
	static FRotator ComputeTricitySunRotation(float TimeOfDayHours, float SolarDeclinationDeg);

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Environment")
	FOnTricityWeatherPresetChanged OnWeatherPresetChanged;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Traction")
	FOnTricityTractionModeChanged OnTractionModeChanged;

private:
	/** Runtime-only environment ownership; never modifies streamed content assets. */
	void ReconcileSkyLightOwnership(bool bRestoreOnly = false);
	float SkyOwnershipPollSeconds = 0.0f;
	TMap<TWeakObjectPtr<ASkyLight>, TPair<bool, bool>> SuppressedSkyLights;
	void ReconcileStreamedEnvironment(bool bRestoreOnly = false);
	TMap<TWeakObjectPtr<USceneComponent>, bool> SuppressedEnvironmentComponents;
	TMap<TWeakObjectPtr<APostProcessVolume>, bool> SuppressedUnboundVolumes;
	void DiscoverSceneActors();
	void LoadAssetsAndPresets();
	void RegisterConsoleCommands();
	void UnregisterConsoleCommands();

	void ApplyLightingAndAtmosphere(const FTricityWeatherState& S, bool bForceSkyRecapture);
	void UpdateMaterialParameterCollection(const FTricityWeatherState& S, float DeltaTime);
	void UpdateSurfaceWetnessSimulation(const FTricityWeatherState& S, float DeltaTime);
	void UpdateCameraRainFX(const FTricityWeatherState& S, float DeltaTime);
	void UpdateVehicleWeatherAndTraction(const FTricityWeatherState& S, float DeltaTime);
	void UpdateWeatherAudio(const FTricityWeatherState& S, float DeltaTime);
	/** Night: a small pool of point lights that follows the viewer and sits on the nearest street-lamp meshes. */
	void UpdateNightLampPool(const FTricityWeatherState& S, float DeltaTime);
	static bool IsNightHours(float TimeOfDayHours) { return TimeOfDayHours >= 19.0f || TimeOfDayHours < 5.0f; }
	void ApplyTractionProfileToVehicle(UChaosWheeledVehicleMovementComponent* Mov, ETricitySurfaceTractionMode Mode);

	/** Preset lookup shared by immediate/transition/replication paths (DataAsset wins over the built-in table). */
	FTricityWeatherState ResolvePresetState(ETricityWeatherPreset Preset, const UTricityWeatherPresetDataAsset** OutDA = nullptr) const;
	/** Measured eye-adaptation exposure of player 0 (linear scale, 0 if unavailable). */
	float ReadEyeAdaptationExposure(float* OutPreExposure = nullptr) const;
	/** true when the sky's appearance moved enough since the last capture to justify a RecaptureSky(). */
	bool SkyCaptureIsStale(const FTricityWeatherState& S, const FRotator& SunRot) const;

	/** Per-profile lighting quality knobs used inside ApplyLightingAndAtmosphere (values identical to pre-v2 inline ones). */
	struct FProfileLightingQuality
	{
		float SunShadowDistanceCm = 22000.0f;
		int32 SunShadowCascades = 4;
		bool bContactShadows = true;
		bool bVolumetricFog = false;
		float VolumetricFogDistanceCm = 8000.0f;
	};
	static FProfileLightingQuality GetProfileLightingQuality(ETricityEnvironmentProfile Profile);

	bool bDirectorActive = false;

	// --- Calibration / change tracking (2026-11-28) ---
	bool bCaptureMode = false;
	bool bExposureOverride = false;
	float ExposureOverrideEV100 = 14.0f;
	bool bNativeAtmosphereOverride = false;
	/** Last values pushed to the scene; ApplyLightingAndAtmosphere skips writes when nothing changed. */
	bool bHasAppliedState = false;
	FTricityWeatherState LastAppliedState;
	ETricityEnvironmentProfile LastAppliedProfile = ETricityEnvironmentProfile::WindowsMedium;
	float LastAppliedFlash = 0.0f;
	uint32 LastAppliedOverrideHash = 0;
	/** Sky state at the last RecaptureSky(); bSkyCaptureInvalid forces the next allowed capture. */
	bool bSkyCaptureInvalid = true;
	bool bSkyRecaptureRequested = false;
	FRotator LastCaptureSunRot = FRotator::ZeroRotator;
	FTricityWeatherState LastCaptureState;
	int32 SkyRecaptureCount = 0;
	int32 SkyRecapturesSkipped = 0;
	int32 LightingApplyCount = 0;
	int32 LightingApplySkipped = 0;
	/** Names of same-class environment actors the director does NOT own (duplicate-ownership report). */
	TMap<FString, TArray<FString>> CompetingEnvActors;
	bool bSpawnedOwnPPV = false;
	bool bDirectorOwnsMotionBlur = false;
	bool bSavedMotionBlurOverride = false;
	float SavedMotionBlurAmount = 0.5f;
	float CaptureModeEV100 = 0.0f;
	bool bCaptureExplicitEV = false;
	ETricityWeatherPreset LastDayPreset = ETricityWeatherPreset::ClearSummerDay;
	bool LastAppliedLumenGI = false;        // GI tier seen by the last ApplyLightingAndAtmosphere; Tick polls it once a second
	float LumenPollAccumSec = 0.0f;
	float CapturePinCountdownSec = -1.0f;   // hard cap while waiting for auto exposure to settle
	float CapturePinElapsedSec = 0.0f;
	float CapturePinSampleAccumSec = 0.0f;
	float CapturePinLastLog2 = 0.0f;
	bool CapturePinHasLast = false;
	void RearmCapturePin();
	void PinMeasuredExposure();
	FString ActivePresetSource;   // "DataAsset:<path>" or "Builtin"
	bool bInitialized = false;

	// --- Calibration preview overlay (2026-12-01) ---
	FTricityWeatherState ComposeEffectiveState(const FTricityWeatherState& Weather) const;
	/** Manual review sun (physical profiles with bManualSun): pitch = -elevation, yaw from the compass bearing. */
	bool GetCalibManualSunRotation(FRotator& OutRot) const;
	/** Shows/hides review-map helpers (tags DaylightCalibCard, DaylightReviewTreeGroup) only when the flag changes. */
	void ApplyReviewHelperVisibility();
	int32 AppliedHelperMask = -1;
	mutable TArray<float> GpuMsRing;
	mutable int32 GpuMsRingNext = 0;
	/** -TricityDaylightCapture=<dir>: Chandigarh Daylight comparison ladder (prepared; run only with approval). */
	void ScheduleDaylightCaptureFromCommandLine(UWorld& InWorld, const FString& Dir);
	/** -TricityLeafTest=<dir>: one-tree leaf-albedo A/B at View A (source / copied master / neutral Base Color 0.18). Approval required. */
	void ScheduleLeafTestFromCommandLine(UWorld& InWorld, const FString& Dir);
	/** -TricityBeechPackTest=<dir>: compare all 17 European Beech meshes under the fixed daylight review setup. */
	void ScheduleBeechPackTestFromCommandLine(UWorld& InWorld, const FString& Dir);
	bool IsCalibOverlayApplied() const { return bCalibActive && !bCalibShowBaseline; }
	float GetCalibSunAzimuthOffsetDeg() const { return IsCalibOverlayApplied() ? Calib.Active().SunAzimuthOffsetDeg : 0.0f; }
	void RefreshCalibrationNow();
	void CaptureCalibrationBaseline();
	void LoadSavedCalibrationOnActivate();
	/** Lighting file named for this map in DefaultGame.ini [TricityMapLook]; empty for every other map. */
	FString GetMapLookPath() const;
	/** Where Save, Clear and the next start look on this map. A map with its own look never touches the shared file. */
	FString GetMapCalibrationPath() const;
	void EnforceExposureOwnership();
	void ApplyFoliageTestMaterials(bool bTest);
	void DestroyGreyCards();
	void AppendCalibrationDump(const TSharedRef<FJsonObject>& Root);
	void RegisterCalibrationConsoleCommands();
	/** -TricityLightVerify=<dir> [-TricityLightVerifyAfter=<s>]: baseline dump, self-test, night/day preview dumps, reset dump, quit. */
	void ScheduleCalibrationVerifyFromCommandLine(UWorld& InWorld);
	/** -TricityLightCapture=<dir>: same-camera A/B screenshots + GPU ms (night, noon, late afternoon, moving pass). Run only with approval. */
	void ScheduleCalibrationCaptureFromCommandLine(UWorld& InWorld, const FString& Dir);
	FVector GetViewLocation(FRotator* OutRot = nullptr) const;

	/** Weather changes while the preview holds lighting are logged and shown in the panel (never silent). */
	void NoteWeatherChangeDuringPreview(ETricityWeatherPreset NewPreset);
	FString CalibHeldWeatherNote;
	bool bCalibActive = false;
	bool bCalibShowBaseline = false;
	bool bCalibValuesInitialised = true;
	bool bCalibDayLegacyRecorded = false;
	/** Fixed view for headless checks (Simulate has no player camera): tricity.light.view x y z yaw pitch | off. */
	bool bViewOverride = false;
	FVector ViewOverrideLoc = FVector::ZeroVector;
	FRotator ViewOverrideRot = FRotator::ZeroRotator;
	FTricityLightCalibration Calib = MakeDefaultCalibration();   // real defaults from construction (a blank struct must never reach SetCalibration)
	int32 CalibRevision = 0;
	struct FCalibBaseline
	{
		bool bValid = false;
		ETricityWeatherPreset FromPreset = ETricityWeatherPreset::ClearSummerDay;
		ETricityWeatherPreset TargetPreset = ETricityWeatherPreset::ClearSummerDay;
		FTricityWeatherState FromState, TargetState, CurrentState;
		bool bInTransition = false;
		float TransitionElapsedSec = 0.0f, TransitionDurationSec = 0.0f;
		bool bExposureOverride = false;
		float ExposureOverrideEV100 = 0.0f;
		FString PresetSource;
		/** The effective legacy day preset recorded for the DayLegacy profile. */
		ETricityWeatherPreset RecordedDayPreset = ETricityWeatherPreset::ClearSummerDay;
	} CalibBaseline;
	/** Owned PPV priority raised above competing exposure volumes while the overlay owns exposure. */
	bool bOwnedPPVPriorityRaised = false;
	float SavedOwnedPPVPriority = 0.0f;
	TArray<FString> CompetingExposureVolumes;
	// Foliage A/B (component material overrides only; never the shared asset)
	UPROPERTY()
	TArray<TObjectPtr<UMaterialInterface>> FoliageTestMaterials;
	TArray<TWeakObjectPtr<UStaticMeshComponent>> FoliageSwappedComps;
	TArray<TArray<TObjectPtr<UMaterialInterface>>> FoliageSwappedOriginal;
	bool bFoliageTestApplied = false;
	TArray<TWeakObjectPtr<AActor>> GreyCards;

	// --- Street luminaires (directional spot pool at verified lens positions, 2026-12-01) ---
	struct FTricityLuminaire
	{
		FVector Pos = FVector::ZeroVector;     // lens centre (world)
		FVector ArmDir = FVector::ForwardVector; // horizontal, pole -> lens
		int32 Fixture = INDEX_NONE;
		bool bVerifiedLayout = false;
	};
	static bool GetLuminaireLayout(const UStaticMesh* Mesh, TArray<FVector>& OutLocalPos, TArray<FVector>& OutLocalArm, bool& bOutVerified);
public:
	/** Pure hysteresis step (also used by the self-test). Sorted = (score, luminaire) ascending. Returns swaps made. */
	static int32 UpdateShadowSetWithHysteresis(TArray<int32>& InOutShadowed, const TArray<TPair<float, int32>>& Sorted, int32 Budget, float HysteresisCm, bool bAllowChallenge);
private:
	bool UseDirectionalLuminaires() const;
	void GatherLuminaires();
	void UpdateStreetLuminaires(const FTricityWeatherState& S, float DeltaTime, bool bForce);
	void HideLuminairePool();
	void SetAdoptedLevelLightsHidden(bool bHide);
	TArray<FTricityLuminaire> Luminaires;
	bool bLuminairesGathered = false;
	int32 LuminaireFixtureCount = 0;
	TWeakObjectPtr<AActor> LuminairePoolActor;
	TArray<TWeakObjectPtr<USpotLightComponent>> LuminairePool;
	TArray<int32> LuminaireSlot;          // pool slot -> luminaire index (INDEX_NONE = free)
	TArray<int32> ShadowedLuminaires;
	int32 ShadowSwapCount = 0;
	float LuminaireUpdateAccum = 0.0f;
	double LastShadowSwapTime = -100.0;
	TArray<TWeakObjectPtr<ULocalLightComponent>> AdoptedLevelLights;
	TArray<bool> AdoptedPrevVisible;
	bool bAdoptedHidden = false;

	// Night street-lamp light pool (lamp heads gathered once from HISM/static meshes whose name contains "Lamp")
	TArray<FVector> LampHeadPositions;
	bool bLampsGathered = false;
	TWeakObjectPtr<AActor> LampPoolActor;
	TArray<TWeakObjectPtr<class UPointLightComponent>> LampPool;
	float LampPoolUpdateAccum = 0.0f;

	// Scene actors
	TWeakObjectPtr<ADirectionalLight> SunLight;
	TWeakObjectPtr<ASkyLight> SkyLight;
	TWeakObjectPtr<ASkyAtmosphere> SkyAtmosphere;
	TWeakObjectPtr<AVolumetricCloud> VolumetricCloud;
	TWeakObjectPtr<AExponentialHeightFog> HeightFog;
	TWeakObjectPtr<APostProcessVolume> PostProcessVolume;

	// Assets
	UPROPERTY()
	TMap<ETricityWeatherPreset, TObjectPtr<UTricityWeatherPresetDataAsset>> PresetAssets;

	UPROPERTY()
	TObjectPtr<UMaterialParameterCollection> EnvMPC = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> CloudMID = nullptr;

	UPROPERTY()
	TObjectPtr<UNiagaraSystem> RainSystemAsset = nullptr;

	UPROPERTY()
	TObjectPtr<UNiagaraSystem> TyreSpraySystemAsset = nullptr;

	UPROPERTY()
	TObjectPtr<USoundBase> RainLightSound = nullptr;

	UPROPERTY()
	TObjectPtr<USoundBase> RainHeavySound = nullptr;

	UPROPERTY()
	TObjectPtr<USoundBase> WindLoopSound = nullptr;

	UPROPERTY()
	TObjectPtr<USoundBase> ThunderDistantSound = nullptr;

	UPROPERTY()
	TObjectPtr<USoundBase> ThunderCloseSound = nullptr;

	// Live weather state & transition
	ETricityWeatherPreset FromPreset = ETricityWeatherPreset::ClearSummerDay;
	ETricityWeatherPreset TargetPreset = ETricityWeatherPreset::ClearSummerDay;
	FTricityWeatherState FromState;
	FTricityWeatherState TargetState;
	FTricityWeatherState CurrentState;
	float TransitionElapsedSec = 0.0f;
	float TransitionDurationSec = 0.0f;
	bool bInTransition = false;
	float SkyRecaptureCooldownSec = 0.0f;

	// Dynamic surface wetness (accumulates in rain, dries smoothly when rain stops)
	float CurrentRoadWetness = 0.0f;
	float CurrentPuddleIntensity = 0.0f;
	float CurrentVehicleWetness = 0.0f;
	bool bSurfaceWetnessOverride = false;
	float OverrideRoadWetness = 0.0f;
	float OverridePuddleIntensity = 0.0f;
	float RainRippleTime = 0.0f;

	// Lightning flash & thunder scheduler
	float NextThunderTimerSec = 10.0f;
	float LightningFlashIntensity = 0.0f;
	FRandomStream WeatherRng;

	// FX & Audio components
	TWeakObjectPtr<UNiagaraComponent> RainComp;
	TWeakObjectPtr<AActor> RainCurtainActor;
	TArray<TWeakObjectPtr<UStaticMeshComponent>> RainCurtainComps;
	TWeakObjectPtr<UAudioComponent> RainLightAudioComp;
	TWeakObjectPtr<UAudioComponent> RainHeavyAudioComp;
	TWeakObjectPtr<UAudioComponent> WindAudioComp;

	// Tracked vehicle runtime attachments (non-destructive!)
	TWeakObjectPtr<AWheeledVehiclePawn> TrackedVehicle;
	TArray<FTricityWheelBaseline> VehicleWheelBaselines;
	TArray<TWeakObjectPtr<UNiagaraComponent>> TyreSprayComps;
	TArray<TWeakObjectPtr<UStaticMeshComponent>> TyreMistComps;
	TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> TyreMistMIDs;
	TArray<TWeakObjectPtr<USpotLightComponent>> HeadlightSpotComps;
	TArray<TWeakObjectPtr<UStaticMeshComponent>> HeadlightConeComps;
	TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> HeadlightConeMIDs;
	TWeakObjectPtr<UMaterialInstanceDynamic> VehicleBodyMID;
	bool bVehicleSetupComplete = false;
	ETricitySurfaceTractionMode LastAppliedTractionMode = ETricitySurfaceTractionMode::Dry;
	bool bTractionAppliedOnce = false;

	// Decoupled physical traction state
	ETricitySurfaceTractionMode ActiveTractionMode = ETricitySurfaceTractionMode::Dry;
	bool bLinkTractionToWeather = false;

	// Active platform profile
	ETricityEnvironmentProfile ActiveProfile = ETricityEnvironmentProfile::WindowsMedium;

	// Registered console commands
	TArray<IConsoleObject*> ConsoleCommands;
};
