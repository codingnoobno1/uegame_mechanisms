// Copyright Epic Games, Inc. All Rights Reserved.
// Tricity V0.3 — Environment Director C++ Subsystem.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricityWeatherTypes.h"
#include "TricityEnvironmentSubsystem.generated.h"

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

	// --- Direct Runtime Overrides ---
	UFUNCTION(BlueprintCallable, Category = "Tricity|Environment")
	void SetTimeOfDay(float Hours0To24);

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

	// --- Multiplayer Replication Contract (Phase 7) ---
	UFUNCTION(BlueprintPure, Category = "Tricity|Replication")
	FTricityReplicatedEnvironmentState BuildReplicatedState() const;

	UFUNCTION(BlueprintCallable, Category = "Tricity|Replication")
	void ApplyReplicatedState(const FTricityReplicatedEnvironmentState& RepState);

	// --- Static Helpers ---
	static FTricityWeatherState MakeBuiltinPresetState(ETricityWeatherPreset Preset);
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
	void ApplyTractionProfileToVehicle(UChaosWheeledVehicleMovementComponent* Mov, ETricitySurfaceTractionMode Mode);

	bool bDirectorActive = false;
	bool bInitialized = false;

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
