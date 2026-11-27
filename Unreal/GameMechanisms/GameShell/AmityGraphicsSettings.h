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
	Custom           UMETA(DisplayName = "Custom")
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

USTRUCT(BlueprintType)
struct FAmityGraphicsConfig
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Graphics")
	EAmityGraphicsPreset Preset = EAmityGraphicsPreset::Medium;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Graphics")
	int32 ResolutionScalePct = 85; // 50..100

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

	UFUNCTION(BlueprintCallable, Category = "Amity|Graphics")
	bool LoadSavedConfig();

	UFUNCTION(BlueprintCallable, Category = "Amity|Graphics")
	bool SaveCurrentConfig() const;

	void ToggleMinimapVisibility();
	void TogglePerfOverlayVisibility();

private:
	FAmityGraphicsConfig CurrentConfig;

	static FString GetConfigFilePath();
	static void SetConsoleVarInt(const TCHAR* Name, int32 Value);
	static void SetConsoleVarFloat(const TCHAR* Name, float Value);
};
