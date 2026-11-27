// Copyright Epic Games, Inc. All Rights Reserved.

#include "AmityGraphicsSettings.h"

#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "JsonObjectConverter.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

void UAmityGraphicsSettingsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	if (!LoadSavedConfig())
	{
		// Default to Medium (Smooth) on first run so GPU doesn't hitch under Lumen+VSM Epic defaults.
		CurrentConfig = MakePresetConfig(EAmityGraphicsPreset::Medium);
	}

	ApplyConfig(CurrentConfig, false);
}

FString UAmityGraphicsSettingsSubsystem::GetConfigFilePath()
{
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Config"), TEXT("AmityGraphics.json"));
}

FString UAmityGraphicsSettingsSubsystem::GetPresetDisplayName(EAmityGraphicsPreset Preset)
{
	switch (Preset)
	{
	case EAmityGraphicsPreset::UltraPerformance: return TEXT("Ultra Perf");
	case EAmityGraphicsPreset::Low:              return TEXT("Low");
	case EAmityGraphicsPreset::Medium:           return TEXT("Medium");
	case EAmityGraphicsPreset::High:             return TEXT("High");
	case EAmityGraphicsPreset::Epic:             return TEXT("Epic");
	default:                                     return TEXT("Custom");
	}
}

FAmityGraphicsConfig UAmityGraphicsSettingsSubsystem::MakePresetConfig(EAmityGraphicsPreset Preset)
{
	FAmityGraphicsConfig Cfg;
	Cfg.Preset = Preset;

	switch (Preset)
	{
	case EAmityGraphicsPreset::UltraPerformance:
		Cfg.ResolutionScalePct = 67;
		Cfg.GIMode = EAmityGIMode::Off;
		Cfg.ShadowQuality = 0;
		Cfg.bVirtualShadowMaps = false;
		Cfg.AAMode = EAmityAAMode::FXAA;
		Cfg.ViewDistanceQuality = 0;
		Cfg.TextureQuality = 1;
		Cfg.PostProcessQuality = 0;
		Cfg.EffectsQuality = 0;
		Cfg.bVolumetricFog = false;
		Cfg.bVSync = false;
		Cfg.FrameRateCap = 60;
		break;

	case EAmityGraphicsPreset::Low:
		Cfg.ResolutionScalePct = 75;
		Cfg.GIMode = EAmityGIMode::Off;
		Cfg.ShadowQuality = 0;
		Cfg.bVirtualShadowMaps = false;
		Cfg.AAMode = EAmityAAMode::FXAA;
		Cfg.ViewDistanceQuality = 1;
		Cfg.TextureQuality = 1;
		Cfg.PostProcessQuality = 0;
		Cfg.EffectsQuality = 0;
		Cfg.bVolumetricFog = false;
		Cfg.bVSync = false;
		Cfg.FrameRateCap = 60;
		break;

	case EAmityGraphicsPreset::Medium:
		Cfg.ResolutionScalePct = 85;
		Cfg.GIMode = EAmityGIMode::Off;
		Cfg.ShadowQuality = 1;
		Cfg.bVirtualShadowMaps = false;
		Cfg.AAMode = EAmityAAMode::TAA;
		Cfg.ViewDistanceQuality = 2;
		Cfg.TextureQuality = 2;
		Cfg.PostProcessQuality = 1;
		Cfg.EffectsQuality = 1;
		Cfg.bVolumetricFog = false;
		Cfg.bVSync = false;
		Cfg.FrameRateCap = 60;
		break;

	case EAmityGraphicsPreset::High:
		Cfg.ResolutionScalePct = 90;
		Cfg.GIMode = EAmityGIMode::Lumen;
		Cfg.ShadowQuality = 2;
		Cfg.bVirtualShadowMaps = true;
		Cfg.AAMode = EAmityAAMode::TSR;
		Cfg.ViewDistanceQuality = 2;
		Cfg.TextureQuality = 2;
		Cfg.PostProcessQuality = 2;
		Cfg.EffectsQuality = 2;
		Cfg.bVolumetricFog = true;
		Cfg.bVSync = false;
		Cfg.FrameRateCap = 0;
		break;

	case EAmityGraphicsPreset::Epic:
	default:
		Cfg.ResolutionScalePct = 100;
		Cfg.GIMode = EAmityGIMode::Lumen;
		Cfg.ShadowQuality = 3;
		Cfg.bVirtualShadowMaps = true;
		Cfg.AAMode = EAmityAAMode::TSR;
		Cfg.ViewDistanceQuality = 3;
		Cfg.TextureQuality = 3;
		Cfg.PostProcessQuality = 3;
		Cfg.EffectsQuality = 3;
		Cfg.bVolumetricFog = true;
		Cfg.bVSync = false;
		Cfg.FrameRateCap = 0;
		break;
	}

	return Cfg;
}

void UAmityGraphicsSettingsSubsystem::ApplyPreset(EAmityGraphicsPreset Preset, bool bSaveToDisk)
{
	FAmityGraphicsConfig Next = MakePresetConfig(Preset);
	// Preserve user HUD toggles across preset changes.
	Next.bShowMinimap = CurrentConfig.bShowMinimap;
	Next.bShowPerfOverlay = CurrentConfig.bShowPerfOverlay;
	ApplyConfig(Next, bSaveToDisk);
}

void UAmityGraphicsSettingsSubsystem::SetConsoleVarInt(const TCHAR* Name, int32 Value)
{
	if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(Name))
	{
		// Use ECVF_SetByCode so runtime preset overrides actually win over DefaultEngine.ini (ECVF_SetByProjectSetting),
		// fixing the UE 5.3 priority bug where r.Shadow.Virtual.Enable remained 1 on Medium/Low presets.
		CVar->Set(Value, ECVF_SetByCode);
	}
}

void UAmityGraphicsSettingsSubsystem::SetConsoleVarFloat(const TCHAR* Name, float Value)
{
	if (IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(Name))
	{
		CVar->Set(Value, ECVF_SetByCode);
	}
}

void UAmityGraphicsSettingsSubsystem::ApplyConfig(const FAmityGraphicsConfig& NewConfig, bool bSaveToDisk)
{
	CurrentConfig = NewConfig;
	CurrentConfig.ResolutionScalePct = FMath::Clamp(CurrentConfig.ResolutionScalePct, 50, 100);
	CurrentConfig.ShadowQuality = FMath::Clamp(CurrentConfig.ShadowQuality, 0, 3);
	CurrentConfig.ViewDistanceQuality = FMath::Clamp(CurrentConfig.ViewDistanceQuality, 0, 3);
	CurrentConfig.TextureQuality = FMath::Clamp(CurrentConfig.TextureQuality, 0, 3);
	CurrentConfig.PostProcessQuality = FMath::Clamp(CurrentConfig.PostProcessQuality, 0, 3);
	CurrentConfig.EffectsQuality = FMath::Clamp(CurrentConfig.EffectsQuality, 0, 3);

	if (UGameUserSettings* UserSettings = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		UserSettings->SetResolutionScaleValueEx(static_cast<float>(CurrentConfig.ResolutionScalePct));
		UserSettings->SetViewDistanceQuality(CurrentConfig.ViewDistanceQuality);
		UserSettings->SetShadowQuality(CurrentConfig.ShadowQuality);
		UserSettings->SetTextureQuality(CurrentConfig.TextureQuality);
		UserSettings->SetPostProcessingQuality(CurrentConfig.PostProcessQuality);
		UserSettings->SetVisualEffectQuality(CurrentConfig.EffectsQuality);
		UserSettings->SetFoliageQuality(CurrentConfig.ViewDistanceQuality);
		UserSettings->SetShadingQuality(FMath::Clamp(CurrentConfig.ShadowQuality, 0, 3));

		const int32 GIQual = (CurrentConfig.GIMode == EAmityGIMode::Lumen) ? FMath::Max(2, CurrentConfig.ShadowQuality) : 0;
		UserSettings->SetGlobalIlluminationQuality(GIQual);
		UserSettings->SetReflectionQuality(GIQual);

		int32 AAQual = 0;
		switch (CurrentConfig.AAMode)
		{
		case EAmityAAMode::None: AAQual = 0; break;
		case EAmityAAMode::FXAA: AAQual = 1; break;
		case EAmityAAMode::TAA:  AAQual = 2; break;
		case EAmityAAMode::TSR:  AAQual = 3; break;
		}
		UserSettings->SetAntiAliasingQuality(AAQual);
		UserSettings->SetVSyncEnabled(CurrentConfig.bVSync);
		UserSettings->SetFrameRateLimit(static_cast<float>(CurrentConfig.FrameRateCap));

		UserSettings->ApplySettings(false);
		if (bSaveToDisk)
		{
			UserSettings->SaveSettings();
		}
	}

	// Explicit GPU stutter & feature CVars (applied after scalability so user overrides always win).
	SetConsoleVarFloat(TEXT("r.ScreenPercentage"), static_cast<float>(CurrentConfig.ResolutionScalePct));

	// GI & Reflections
	switch (CurrentConfig.GIMode)
	{
	case EAmityGIMode::Off:
		SetConsoleVarInt(TEXT("r.DynamicGlobalIlluminationMethod"), 0);
		SetConsoleVarInt(TEXT("r.ReflectionMethod"), 2); // Cheap SSR fallback
		break;
	case EAmityGIMode::SSGI:
		SetConsoleVarInt(TEXT("r.DynamicGlobalIlluminationMethod"), 2);
		SetConsoleVarInt(TEXT("r.ReflectionMethod"), 2);
		break;
	case EAmityGIMode::Lumen:
		SetConsoleVarInt(TEXT("r.DynamicGlobalIlluminationMethod"), 1);
		SetConsoleVarInt(TEXT("r.ReflectionMethod"), 1);
		// Keep Lumen software tracing lean on 8GB cards
		SetConsoleVarInt(TEXT("r.Lumen.HardwareRayTracing"), 0);
		break;
	}

	// Virtual Shadow Maps vs standard Cascaded Shadow Maps (biggest hitch lever on 8GB VRAM + WP streaming)
	SetConsoleVarInt(TEXT("r.Shadow.Virtual.Enable"), CurrentConfig.bVirtualShadowMaps ? 1 : 0);
	// Disable UE 5.3.2 buggy Landscape GPU culling compute pass (LWC tile sign error when VSM=0 & Lumen=0)
	SetConsoleVarInt(TEXT("landscape.EnableGPUCulling"), 0);
	if (CurrentConfig.bVirtualShadowMaps)
	{
		SetConsoleVarInt(TEXT("r.Shadow.Virtual.MaxPhysicalPages"), CurrentConfig.ShadowQuality >= 3 ? 4096 : 2048);
	}

	// Anti-Aliasing method: 0=None, 1=FXAA, 2=TAA, 4=TSR
	int32 AAMethod = 2;
	switch (CurrentConfig.AAMode)
	{
	case EAmityAAMode::None: AAMethod = 0; break;
	case EAmityAAMode::FXAA: AAMethod = 1; break;
	case EAmityAAMode::TAA:  AAMethod = 2; break;
	case EAmityAAMode::TSR:  AAMethod = 4; break;
	}
	SetConsoleVarInt(TEXT("r.AntiAliasingMethod"), AAMethod);

	// Texture streaming VRAM pool (fixes UE's default 1000 MB thrashing cap on 8 GB GPUs)
	static const int32 PoolSizesMb[4] = { 1536, 2048, 3584, 4608 };
	SetConsoleVarInt(TEXT("r.Streaming.PoolSize"), PoolSizesMb[CurrentConfig.TextureQuality]);

	// Volumetric fog & motion blur
	SetConsoleVarInt(TEXT("r.VolumetricFog"), CurrentConfig.bVolumetricFog ? 1 : 0);
	SetConsoleVarInt(TEXT("r.MotionBlurQuality"), CurrentConfig.PostProcessQuality >= 2 ? 3 : 0);

	// VSync & MaxFPS
	SetConsoleVarInt(TEXT("r.VSync"), CurrentConfig.bVSync ? 1 : 0);
	SetConsoleVarFloat(TEXT("t.MaxFPS"), static_cast<float>(CurrentConfig.FrameRateCap));

	if (bSaveToDisk)
	{
		SaveCurrentConfig();
	}

	UE_LOG(LogTemp, Log, TEXT("[AmityGraphics] Applied Preset=%s Res=%d%% GI=%d VSM=%d AA=%d Shadow=%d ViewDist=%d Tex=%d Pool=%dMB Cap=%d"),
		*GetPresetDisplayName(CurrentConfig.Preset),
		CurrentConfig.ResolutionScalePct,
		static_cast<int32>(CurrentConfig.GIMode),
		CurrentConfig.bVirtualShadowMaps ? 1 : 0,
		static_cast<int32>(CurrentConfig.AAMode),
		CurrentConfig.ShadowQuality,
		CurrentConfig.ViewDistanceQuality,
		CurrentConfig.TextureQuality,
		PoolSizesMb[CurrentConfig.TextureQuality],
		CurrentConfig.FrameRateCap);
}

bool UAmityGraphicsSettingsSubsystem::LoadSavedConfig()
{
	const FString FilePath = GetConfigFilePath();
	FString JsonStr;
	if (!FPaths::FileExists(FilePath) || !FFileHelper::LoadFileToString(JsonStr, *FilePath))
	{
		return false;
	}
	return FJsonObjectConverter::JsonObjectStringToUStruct(JsonStr, &CurrentConfig, 0, 0);
}

bool UAmityGraphicsSettingsSubsystem::SaveCurrentConfig() const
{
	FString JsonStr;
	if (!FJsonObjectConverter::UStructToJsonObjectString(CurrentConfig, JsonStr))
	{
		return false;
	}
	const FString FilePath = GetConfigFilePath();
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(FilePath), true);
	return FFileHelper::SaveStringToFile(JsonStr, *FilePath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

void UAmityGraphicsSettingsSubsystem::ToggleMinimapVisibility()
{
	CurrentConfig.bShowMinimap = !CurrentConfig.bShowMinimap;
	SaveCurrentConfig();
}

void UAmityGraphicsSettingsSubsystem::TogglePerfOverlayVisibility()
{
	CurrentConfig.bShowPerfOverlay = !CurrentConfig.bShowPerfOverlay;
	SaveCurrentConfig();
}
