// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "AmityGraphicsSettings.generated.h"

UENUM(BlueprintType)
enum class EAmityGraphicsPreset : uint8
{
	UltraPerformance UMETA(DisplayName = "Ultra Performance"),
	Low              UMETA(DisplayName = "Low"),
	Medium           UMETA(DisplayName = "Medium (Smooth)"),
	High             UMETA(DisplayName = "High"),
	Epic             UMETA(DisplayName = "Epic"),
	Custom           UMETA(DisplayName = "Custom"),
	RayTracingUltra  UMETA(DisplayName = "Ray Tracing Ultra")
};

UENUM(BlueprintType)
enum class EAmityGIMode : uint8
{
	Off   UMETA(DisplayName = "Off (Fastest)"),
	SSGI  UMETA(DisplayName = "Screen Space GI"),
	Lumen UMETA(DisplayName = "Lumen GI")
};

UENUM(BlueprintType)
enum class EAmityAAMode : uint8
{
	None UMETA(DisplayName = "Off"),
	FXAA UMETA(DisplayName = "FXAA"),
	TAA  UMETA(DisplayName = "TAA"),
	TSR  UMETA(DisplayName = "TSR")
};

UENUM(BlueprintType)
enum class EAmityUpscaleMode : uint8 { Custom, Native, UltraQuality, Quality, Balanced, Performance, SuperSampling };

USTRUCT(BlueprintType)
struct FAmityGraphicsConfig
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Graphics")
	EAmityGraphicsPreset Preset = EAmityGraphicsPreset::Medium;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Graphics")
	int32 ResolutionScalePct = 85; // 50..200; >100 is supersampling, not upscaling
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Graphics") EAmityUpscaleMode UpscaleMode=EAmityUpscaleMode::Custom;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Graphics") bool bHardwareRayTracing=false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Graphics") bool bRayTracedShadows=false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Graphics") int32 TexturePoolBudgetMb=0; // 0 = VRAM-aware auto
	// Opt-in Maximum Quality streaming (UTricityRenderStreamingSubsystem policy via r.Tricity.MaxQuality). Off by default.
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Graphics") bool bMaximumQuality=false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Graphics") int32 MaxQualityRamBudgetMb=0;  // 0 = auto
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Graphics") int32 MaxQualityVramBudgetMb=0; // 0 = auto (DXGI budget)
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Display") int32 OutputWidth=0; // 0 = retain current display
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Display") int32 OutputHeight=0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Display") int32 WindowMode=2; // EWindowMode: 0 fullscreen, 1 borderless, 2 windowed
	UPROPERTY() bool bAdvancedMenuSettings=false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Graphics")
	EAmityGIMode GIMode = EAmityGIMode::Off;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Graphics")
	int32 ShadowQuality = 1; // 0..3

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Graphics")
	bool bVirtualShadowMaps = false; // Major GPU hitch driver on 8GB VRAM

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Graphics")
	EAmityAAMode AAMode = EAmityAAMode::TAA;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Graphics")
	int32 ViewDistanceQuality = 1; // 0..3

	// Landscape grass / ground-cover density: 0 Low, 1 Medium, 2 High, 3 Ultra.
	// -1 = follow View Distance (the pre-2026-12-20 behaviour; what older saved configs load as).
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Graphics")
	int32 VegetationDensity = -1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Graphics")
	int32 TextureQuality = 2; // 0..3

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Graphics")
	int32 PostProcessQuality = 1; // 0..3

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Graphics")
	int32 EffectsQuality = 1; // 0..3

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Graphics")
	bool bVolumetricFog = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Graphics")
	bool bVSync = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Graphics")
	int32 FrameRateCap = 60; // 0 = Uncapped, else 30/60/90/120

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD")
	bool bShowMinimap = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HUD")
	bool bShowPerfOverlay = true;
};

/**
 * Manages graphics quality presets, anti-stutter UE 5.3 GPU CVars
 * (Lumen GI/Reflections, Virtual Shadow Maps, VRAM streaming pool, TSR/FXAA,
 * resolution scale, FPS cap), and persistence across sessions.
 */
UCLASS()
class AMITYHORROR_API UAmityGraphicsSettingsSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintPure, Category = "Amity|Graphics")
	const FAmityGraphicsConfig& GetConfig() const { return CurrentConfig; }

	UFUNCTION(BlueprintCallable, Category = "Amity|Graphics")
	static FAmityGraphicsConfig MakePresetConfig(EAmityGraphicsPreset Preset);

	UFUNCTION(BlueprintPure, Category = "Amity|Graphics")
	static FString GetPresetDisplayName(EAmityGraphicsPreset Preset);

	UFUNCTION(BlueprintCallable, Category = "Amity|Graphics")
	void ApplyPreset(EAmityGraphicsPreset Preset, bool bSaveToDisk = true);

	UFUNCTION(BlueprintCallable, Category = "Amity|Graphics")
	void ApplyConfig(const FAmityGraphicsConfig& NewConfig, bool bSaveToDisk = true);
	void ApplyMenuConfig(const FAmityGraphicsConfig& NewConfig, bool bSaveToDisk=false);
	UFUNCTION(BlueprintPure,Category="Amity|Graphics") static int32 UpscalePercent(EAmityUpscaleMode Mode);
	UFUNCTION(BlueprintPure,Category="Amity|Graphics") static FString UpscaleLabel(EAmityUpscaleMode Mode);
	UFUNCTION(BlueprintPure,Category="Amity|Graphics") static bool HardwareRTAvailable();
	UFUNCTION(BlueprintPure,Category="Amity|Graphics") static FString HardwareRTStatus();
	UFUNCTION(BlueprintPure,Category="Amity|Graphics") static TArray<FIntPoint> SupportedOutputResolutions();
	UFUNCTION(BlueprintPure,Category="Amity|Graphics") static FIntPoint ActiveOutputResolution();
	UFUNCTION(BlueprintCallable,Category="Amity|Graphics",meta=(DevelopmentOnly)) static bool CheckConfigPersistenceContract();
	UFUNCTION(BlueprintPure,Category="Amity|Graphics") static int32 SafeTexturePoolMb(int32 RequestedMb,int32 Quality,int32 DedicatedMb,bool bRT);
	/** Effective vegetation level 0..3 (resolves -1 = follow View Distance). */
	UFUNCTION(BlueprintPure,Category="Amity|Graphics") static int32 EffectiveVegetationDensity(const FAmityGraphicsConfig& Config);
	UFUNCTION(BlueprintPure,Category="Amity|Graphics") static FString VegetationDensityLabel(int32 Level);
	UFUNCTION(BlueprintPure,Category="Amity|Graphics") bool IsDisplayConfirmationPending() const { return bDisplayPending; }
	void ConfirmDisplayChange();
	void RevertDisplayChange();
	bool UpdateDisplayConfirmation();

	UFUNCTION(BlueprintCallable, Category = "Amity|Graphics")
	bool LoadSavedConfig();

	UFUNCTION(BlueprintCallable, Category = "Amity|Graphics")
	bool SaveCurrentConfig() const;

	void ToggleMinimapVisibility();
	void TogglePerfOverlayVisibility();

private:
	FAmityGraphicsConfig CurrentConfig;
	bool bApplyingMenu=false;
	bool bDisplayPending=false;
	double DisplayDeadline=0;
	FIntPoint PreviousResolution=FIntPoint::ZeroValue;
	int32 PreviousWindowMode=2;
	int32 LastAppliedVegetation=INDEX_NONE; // grass cache is flushed only when the level actually changes

	static FString GetConfigFilePath();
	static void SetConsoleVarInt(const TCHAR* Name, int32 Value);
	static void SetConsoleVarFloat(const TCHAR* Name, float Value);
};
