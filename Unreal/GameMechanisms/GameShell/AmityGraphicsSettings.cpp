// Copyright Epic Games, Inc. All Rights Reserved.

#include "AmityGraphicsSettings.h"

#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "JsonObjectConverter.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/PlatformTime.h"
#include "RHI.h"
#include "RHIStats.h"
#include "RenderUtils.h"

static TAutoConsoleVariable<int32> CVarAmityMenuOwner(TEXT("amity.Graphics.MenuOwnsSettings"),1,TEXT("Main graphics backend present; secondary orchestrators must not overwrite it."));

void UAmityGraphicsSettingsSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	CVarAmityMenuOwner->Set(1,ECVF_SetByCode);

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

void UAmityGraphicsSettingsSubsystem::Deinitialize()
{
	RevertDisplayChange();
	Super::Deinitialize();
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
	case EAmityGraphicsPreset::RayTracingUltra: return TEXT("RT Ultra");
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
		Cfg.VegetationDensity = 0;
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
		Cfg.VegetationDensity = 0;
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
		Cfg.VegetationDensity = 1;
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
		Cfg.VegetationDensity = 2;
		Cfg.TextureQuality = 2;
		Cfg.PostProcessQuality = 2;
		Cfg.EffectsQuality = 2;
		Cfg.bVolumetricFog = true;
		Cfg.bVSync = false;
		Cfg.FrameRateCap = 0;
		break;

	case EAmityGraphicsPreset::RayTracingUltra:
	case EAmityGraphicsPreset::Epic:
	default:
		Cfg.ResolutionScalePct = 100;
		Cfg.GIMode = EAmityGIMode::Lumen;
		Cfg.ShadowQuality = 3;
		Cfg.bVirtualShadowMaps = true;
		Cfg.AAMode = EAmityAAMode::TSR;
		Cfg.ViewDistanceQuality = 3;
		Cfg.VegetationDensity = 3;
		Cfg.TextureQuality = 3;
		Cfg.PostProcessQuality = 3;
		Cfg.EffectsQuality = 3;
		Cfg.bVolumetricFog = true;
		Cfg.bVSync = false;
		Cfg.FrameRateCap = 0;
		break;
	}

	if (Preset==EAmityGraphicsPreset::RayTracingUltra)
	{
		Cfg.bHardwareRayTracing=true; Cfg.UpscaleMode=EAmityUpscaleMode::UltraQuality;
		Cfg.ResolutionScalePct=77; // TSR input resolution, output resolution stays unchanged.
	}
	return Cfg;
}

void UAmityGraphicsSettingsSubsystem::ApplyPreset(EAmityGraphicsPreset Preset, bool bSaveToDisk)
{
	FAmityGraphicsConfig Next = MakePresetConfig(Preset);
	// Preserve user HUD toggles across preset changes.
	Next.bShowMinimap = CurrentConfig.bShowMinimap;
	Next.bShowPerfOverlay = CurrentConfig.bShowPerfOverlay;
	Next.OutputWidth=CurrentConfig.OutputWidth; Next.OutputHeight=CurrentConfig.OutputHeight; Next.WindowMode=CurrentConfig.WindowMode;
	ApplyMenuConfig(Next, bSaveToDisk);
}

void UAmityGraphicsSettingsSubsystem::ApplyMenuConfig(const FAmityGraphicsConfig& Config,bool bSave)
{
	bApplyingMenu=true; auto Next=Config; Next.bAdvancedMenuSettings=true;
	ApplyConfig(Next,bSave); bApplyingMenu=false;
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
	auto Next=NewConfig;
	if (!bApplyingMenu && CurrentConfig.bAdvancedMenuSettings)
	{
		// Environment quality profiles must not silently reset explicitly chosen menu settings on map travel.
		Next=CurrentConfig;
	}
	CurrentConfig = Next;
	CurrentConfig.WindowMode=FMath::Clamp(CurrentConfig.WindowMode,0,2);
	CurrentConfig.FrameRateCap=FMath::Clamp(CurrentConfig.FrameRateCap,0,360);
	if (static_cast<uint8>(CurrentConfig.GIMode)>static_cast<uint8>(EAmityGIMode::Lumen)) CurrentConfig.GIMode=EAmityGIMode::Off;
	if (static_cast<uint8>(CurrentConfig.AAMode)>static_cast<uint8>(EAmityAAMode::TSR)) CurrentConfig.AAMode=EAmityAAMode::TAA;
	if (static_cast<uint8>(CurrentConfig.UpscaleMode)>static_cast<uint8>(EAmityUpscaleMode::SuperSampling)) CurrentConfig.UpscaleMode=EAmityUpscaleMode::Custom;
	if (CurrentConfig.UpscaleMode!=EAmityUpscaleMode::Custom) { CurrentConfig.ResolutionScalePct=UpscalePercent(CurrentConfig.UpscaleMode); CurrentConfig.AAMode=EAmityAAMode::TSR; }
	CurrentConfig.ResolutionScalePct = FMath::Clamp(CurrentConfig.ResolutionScalePct, 50, 200);
	CurrentConfig.TexturePoolBudgetMb=FMath::Clamp(CurrentConfig.TexturePoolBudgetMb,0,16384);
#if PLATFORM_ANDROID
	CurrentConfig.bHardwareRayTracing=false; CurrentConfig.bRayTracedShadows=false;
#endif
	if (CurrentConfig.bHardwareRayTracing) CurrentConfig.GIMode=EAmityGIMode::Lumen;
	CurrentConfig.ShadowQuality = FMath::Clamp(CurrentConfig.ShadowQuality, 0, 3);
	CurrentConfig.ViewDistanceQuality = FMath::Clamp(CurrentConfig.ViewDistanceQuality, 0, 3);
	CurrentConfig.VegetationDensity = FMath::Clamp(CurrentConfig.VegetationDensity, -1, 3);
	const int32 Vegetation = EffectiveVegetationDensity(CurrentConfig);
	CurrentConfig.TextureQuality = FMath::Clamp(CurrentConfig.TextureQuality, 0, 3);
	CurrentConfig.PostProcessQuality = FMath::Clamp(CurrentConfig.PostProcessQuality, 0, 3);
	CurrentConfig.EffectsQuality = FMath::Clamp(CurrentConfig.EffectsQuality, 0, 3);

	if (UGameUserSettings* UserSettings = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		FIntPoint Requested(CurrentConfig.OutputWidth,CurrentConfig.OutputHeight);
		if (Requested.X>0 && Requested.Y>0 && CurrentConfig.WindowMode==1)
		{
			Requested=UserSettings->GetDesktopResolution(); CurrentConfig.OutputWidth=Requested.X; CurrentConfig.OutputHeight=Requested.Y;
		}
		if (Requested.X>0 && Requested.Y>0 && (Requested!=UserSettings->GetScreenResolution() || CurrentConfig.WindowMode!=static_cast<int32>(UserSettings->GetFullscreenMode())))
		{
			if (SupportedOutputResolutions().Contains(Requested))
			{
				if (!bDisplayPending) { PreviousResolution=UserSettings->GetScreenResolution(); if(PreviousResolution.X<=0 || PreviousResolution.Y<=0) PreviousResolution=UserSettings->GetDesktopResolution(); PreviousWindowMode=static_cast<int32>(UserSettings->GetFullscreenMode()); }
				bDisplayPending=true; DisplayDeadline=FPlatformTime::Seconds()+15;
				UserSettings->SetScreenResolution(Requested); UserSettings->SetFullscreenMode(static_cast<EWindowMode::Type>(CurrentConfig.WindowMode));
			}
			else { CurrentConfig.OutputWidth=UserSettings->GetScreenResolution().X; CurrentConfig.OutputHeight=UserSettings->GetScreenResolution().Y; CurrentConfig.WindowMode=static_cast<int32>(UserSettings->GetFullscreenMode()); }
		}
		UserSettings->SetResolutionScaleValueEx(static_cast<float>(CurrentConfig.ResolutionScalePct));
		UserSettings->SetViewDistanceQuality(CurrentConfig.ViewDistanceQuality);
		UserSettings->SetShadowQuality(CurrentConfig.ShadowQuality);
		UserSettings->SetTextureQuality(CurrentConfig.TextureQuality);
		UserSettings->SetPostProcessingQuality(CurrentConfig.PostProcessQuality);
		UserSettings->SetVisualEffectQuality(CurrentConfig.EffectsQuality);
		UserSettings->SetFoliageQuality(Vegetation); // exact densities are set below, after scalability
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
		UserSettings->SetDynamicResolutionEnabled(false); // named TSR modes use a deterministic input scale
		UserSettings->SetFrameRateLimit(static_cast<float>(CurrentConfig.FrameRateCap));

		// ApplySettings() also saves internally. Keep trial video modes out of the INI until confirmed.
		UserSettings->ApplyResolutionSettings(false);
		UserSettings->ApplyNonResolutionSettings();
		if (bSaveToDisk && !bDisplayPending)
		{
			UserSettings->SaveSettings();
		}
	}

	// Explicit GPU stutter & feature CVars (applied after scalability so user overrides always win).
	SetConsoleVarFloat(TEXT("r.ScreenPercentage"), static_cast<float>(CurrentConfig.ResolutionScalePct));
	SetConsoleVarInt(TEXT("r.DynamicRes.OperationMode"),0);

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
		break;
	}
	const bool bRT=CurrentConfig.bHardwareRayTracing && HardwareRTAvailable();
	SetConsoleVarInt(TEXT("r.Lumen.HardwareRayTracing"),bRT?1:0);
	SetConsoleVarInt(TEXT("r.Lumen.DiffuseIndirect.Allow"),CurrentConfig.GIMode==EAmityGIMode::Lumen?1:0);
	SetConsoleVarInt(TEXT("r.Lumen.Reflections.Allow"),CurrentConfig.GIMode==EAmityGIMode::Lumen?1:0);
	SetConsoleVarInt(TEXT("r.RayTracing.Shadows"),bRT && CurrentConfig.bRayTracedShadows?1:0);

	// Virtual Shadow Maps vs standard Cascaded Shadow Maps (biggest hitch lever on 8GB VRAM + WP streaming)
	SetConsoleVarInt(TEXT("r.Shadow.Virtual.Enable"), CurrentConfig.bVirtualShadowMaps ? 1 : 0);
	// Disable UE 5.3.2 buggy Landscape GPU culling compute pass (LWC tile sign error when VSM=0 & Lumen=0)
	SetConsoleVarInt(TEXT("landscape.EnableGPUCulling"), 0);

	// Vegetation Density (Low/Medium/High/Ultra). Grass is authored at its Ultra look; lower levels thin it out and
	// shorten its draw distance. Applied after scalability so these exact values win over [FoliageQuality@N].
	// Trees and compiler-placed HISM vegetation are not affected (sightlines stay the same).
	{
		static const float DensityScale[] = { 0.25f, 0.5f, 0.75f, 1.0f };
		static const float CullScale[] = { 0.6f, 0.8f, 1.0f, 1.3f };
		SetConsoleVarFloat(TEXT("grass.densityScale"), DensityScale[Vegetation]);
		SetConsoleVarFloat(TEXT("foliage.DensityScale"), DensityScale[Vegetation]);
		SetConsoleVarFloat(TEXT("grass.CullDistanceScale"), CullScale[Vegetation]);
		if (LastAppliedVegetation != INDEX_NONE && LastAppliedVegetation != Vegetation)
		{
			// rebuild existing grass so a menu change shows immediately instead of only on newly streamed components
			IConsoleManager::Get().ProcessUserConsoleInput(TEXT("grass.FlushCache"), *GLog, nullptr);
		}
		LastAppliedVegetation = Vegetation;
	}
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
	FTextureMemoryStats Memory; if (GDynamicRHI) RHIGetTextureMemoryStats(Memory);
	const int32 DedicatedMb=Memory.DedicatedVideoMemory>0 ? static_cast<int32>(Memory.DedicatedVideoMemory/(1024*1024)):0;
	CurrentConfig.MaxQualityRamBudgetMb=FMath::Clamp(CurrentConfig.MaxQualityRamBudgetMb,0,131072);
	CurrentConfig.MaxQualityVramBudgetMb=FMath::Clamp(CurrentConfig.MaxQualityVramBudgetMb,0,65536);
	const bool bMaxQ=CurrentConfig.bMaximumQuality;
	const int32 PoolMb=SafeTexturePoolMb(CurrentConfig.TexturePoolBudgetMb,bMaxQ?3:CurrentConfig.TextureQuality,DedicatedMb,bRT);
	SetConsoleVarInt(TEXT("r.Streaming.PoolSize"),PoolMb);
	// Maximum Quality: nearer-detail LOD selection; the streaming/memory policy itself lives in TricityRendering
	// (UTricityRenderStreamingSubsystem) and only reads these switches. Never disables streaming or forces residency.
	// Off: mirror BaseScalability (Epic/Cinematic texture groups leave the pool unclamped). On: clamp to VRAM.
	SetConsoleVarInt(TEXT("r.Streaming.LimitPoolSizeToVRAM"),(bMaxQ || CurrentConfig.TextureQuality<3)?1:0);
	SetConsoleVarFloat(TEXT("r.StaticMeshLODDistanceScale"),bMaxQ?0.8f:1.0f);
	SetConsoleVarFloat(TEXT("foliage.LODDistanceScale"),bMaxQ?1.5f:1.0f);
	SetConsoleVarInt(TEXT("r.Tricity.MaxQuality.RamBudgetMb"),CurrentConfig.MaxQualityRamBudgetMb);
	SetConsoleVarInt(TEXT("r.Tricity.MaxQuality.VramBudgetMb"),CurrentConfig.MaxQualityVramBudgetMb);
	SetConsoleVarInt(TEXT("r.Tricity.MaxQuality"),bMaxQ?1:0);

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

	UE_LOG(LogTemp, Log, TEXT("[AmityGraphics] Applied Preset=%s MaxQ=%d Res=%d%% GI=%d VSM=%d AA=%d Shadow=%d ViewDist=%d Veg=%d Tex=%d Pool=%dMB Cap=%d"),
		*GetPresetDisplayName(CurrentConfig.Preset), bMaxQ ? 1 : 0,
		CurrentConfig.ResolutionScalePct,
		static_cast<int32>(CurrentConfig.GIMode),
		CurrentConfig.bVirtualShadowMaps ? 1 : 0,
		static_cast<int32>(CurrentConfig.AAMode),
		CurrentConfig.ShadowQuality,
		CurrentConfig.ViewDistanceQuality,
		Vegetation,
		CurrentConfig.TextureQuality,
		PoolMb,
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

int32 UAmityGraphicsSettingsSubsystem::UpscalePercent(EAmityUpscaleMode Mode)
{
	switch (Mode) {
	case EAmityUpscaleMode::Native:return 100;
	case EAmityUpscaleMode::UltraQuality:return 77;
	case EAmityUpscaleMode::Quality:return 67;
	case EAmityUpscaleMode::Balanced:return 58;
	case EAmityUpscaleMode::Performance:return 50;
	case EAmityUpscaleMode::SuperSampling:return 150;
	default:return 100;
	}
}
FString UAmityGraphicsSettingsSubsystem::UpscaleLabel(EAmityUpscaleMode Mode)
{
	switch (Mode) {
	case EAmityUpscaleMode::Native:return TEXT("TSR Native (100%)");
	case EAmityUpscaleMode::UltraQuality:return TEXT("TSR Ultra Quality (77%)");
	case EAmityUpscaleMode::Quality:return TEXT("TSR Quality (67%)");
	case EAmityUpscaleMode::Balanced:return TEXT("TSR Balanced (58%)");
	case EAmityUpscaleMode::Performance:return TEXT("TSR Performance (50%)");
	case EAmityUpscaleMode::SuperSampling:return TEXT("Supersampling (150%, heavier)");
	default:return TEXT("Custom render scale / AA");
	}
}
bool UAmityGraphicsSettingsSubsystem::HardwareRTAvailable()
{
#if RHI_RAYTRACING && PLATFORM_WINDOWS
	return GRHISupportsRayTracing && IsRayTracingEnabled();
#else
	return false;
#endif
}
FString UAmityGraphicsSettingsSubsystem::HardwareRTStatus()
{
	return HardwareRTAvailable()?TEXT("DXR available"):TEXT("Unavailable: needs RT GPU, DX12 and restart with RT support");
}
int32 UAmityGraphicsSettingsSubsystem::SafeTexturePoolMb(int32 Requested,int32 Quality,int32 Dedicated,bool bRT)
{
	const int32 Pools[]={1536,2048,3584,4608};
	const int32 Reserve=bRT?FMath::Max(2048,Dedicated/4):FMath::Max(1024,Dedicated/5);
	const int32 Cap=Dedicated>0?FMath::Clamp(Dedicated-Reserve,256,16384):4096;
	int32 Auto=Pools[FMath::Clamp(Quality,0,3)];
	if (bRT && Dedicated>0) Auto=FMath::Min(Auto,Dedicated/2);
	return FMath::Clamp(Requested>0?Requested:Auto,FMath::Min(512,Cap),Cap);
}
int32 UAmityGraphicsSettingsSubsystem::EffectiveVegetationDensity(const FAmityGraphicsConfig& Config)
{
	return FMath::Clamp(Config.VegetationDensity >= 0 ? Config.VegetationDensity : Config.ViewDistanceQuality, 0, 3);
}
FString UAmityGraphicsSettingsSubsystem::VegetationDensityLabel(int32 Level)
{
	switch (FMath::Clamp(Level, 0, 3)) { case 0: return TEXT("Low"); case 1: return TEXT("Medium"); case 2: return TEXT("High"); default: return TEXT("Ultra"); }
}
TArray<FIntPoint> UAmityGraphicsSettingsSubsystem::SupportedOutputResolutions()
{
	TArray<FIntPoint> Out;
#if PLATFORM_WINDOWS
	FScreenResolutionArray Modes;
	if (GDynamicRHI && RHIGetAvailableResolutions(Modes,true))
		for (const auto& Mode:Modes) if (Mode.Width>=1024 && Mode.Height>=720 && Mode.Width<=7680 && Mode.Height<=4320) Out.AddUnique(FIntPoint(Mode.Width,Mode.Height));
#endif
	if (const auto* Settings=GEngine?GEngine->GetGameUserSettings():nullptr)
	{
		const auto Desktop=Settings->GetDesktopResolution(); if (Desktop.X>0 && Desktop.Y>0) Out.AddUnique(Desktop);
		const auto Current=Settings->GetScreenResolution(); if (Current.X>0 && Current.Y>0) Out.AddUnique(Current);
	}
	Out.Sort([](FIntPoint A,FIntPoint B){return int64(A.X)*A.Y<int64(B.X)*B.Y || (int64(A.X)*A.Y==int64(B.X)*B.Y && A.X<B.X);});
	return Out;
}
FIntPoint UAmityGraphicsSettingsSubsystem::ActiveOutputResolution()
{
	if (const auto* Settings=GEngine?GEngine->GetGameUserSettings():nullptr)
	{
		const auto Current=Settings->GetScreenResolution();
		return Current.X>0 && Current.Y>0?Current:Settings->GetDesktopResolution();
	}
	return FIntPoint::ZeroValue;
}
bool UAmityGraphicsSettingsSubsystem::CheckConfigPersistenceContract()
{
	auto Config=MakePresetConfig(EAmityGraphicsPreset::RayTracingUltra);
	Config.bRayTracedShadows=true; Config.TexturePoolBudgetMb=6144; Config.OutputWidth=2560; Config.OutputHeight=1440;
	Config.WindowMode=2; Config.bAdvancedMenuSettings=true; Config.VegetationDensity=1;
	FString Json; FAmityGraphicsConfig Restored;
	if (!FJsonObjectConverter::UStructToJsonObjectString(Config,Json) || !FJsonObjectConverter::JsonObjectStringToUStruct(Json,&Restored,0,0)) return false;
	if (!(Restored.bHardwareRayTracing && Restored.bRayTracedShadows && Restored.bAdvancedMenuSettings && Restored.OutputWidth==2560 && Restored.OutputHeight==1440 && Restored.WindowMode==2 && Restored.TexturePoolBudgetMb==6144 && Restored.UpscaleMode==EAmityUpscaleMode::UltraQuality && Restored.VegetationDensity==1)) return false;
	FAmityGraphicsConfig Legacy;
	return FJsonObjectConverter::JsonObjectStringToUStruct(TEXT("{\"resolutionScalePct\":85}"),&Legacy,0,0) && Legacy.ResolutionScalePct==85 && !Legacy.bHardwareRayTracing && Legacy.OutputWidth==0 && Legacy.UpscaleMode==EAmityUpscaleMode::Custom && Legacy.VegetationDensity==-1;
}
void UAmityGraphicsSettingsSubsystem::ConfirmDisplayChange()
{
	if (!bDisplayPending) return;
	bDisplayPending=false;
	if (auto* Settings=GEngine?GEngine->GetGameUserSettings():nullptr) { Settings->ConfirmVideoMode(); Settings->SaveSettings(); }
	SaveCurrentConfig();
}
void UAmityGraphicsSettingsSubsystem::RevertDisplayChange()
{
	if (!bDisplayPending) return;
	bDisplayPending=false;
	CurrentConfig.OutputWidth=PreviousResolution.X; CurrentConfig.OutputHeight=PreviousResolution.Y; CurrentConfig.WindowMode=PreviousWindowMode;
	if (auto* Settings=GEngine?GEngine->GetGameUserSettings():nullptr)
	{
		Settings->SetScreenResolution(PreviousResolution); Settings->SetFullscreenMode(static_cast<EWindowMode::Type>(PreviousWindowMode));
		Settings->ApplyResolutionSettings(false); Settings->ConfirmVideoMode();
	}
}
bool UAmityGraphicsSettingsSubsystem::UpdateDisplayConfirmation()
{
	if (bDisplayPending && FPlatformTime::Seconds()>=DisplayDeadline) { RevertDisplayChange(); return true; }
	return false;
}

bool UAmityGraphicsSettingsSubsystem::SaveCurrentConfig() const
{
	FString JsonStr;
	auto Saved=CurrentConfig;
	if (bDisplayPending) { Saved.OutputWidth=PreviousResolution.X; Saved.OutputHeight=PreviousResolution.Y; Saved.WindowMode=PreviousWindowMode; }
	if (!FJsonObjectConverter::UStructToJsonObjectString(Saved, JsonStr))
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
