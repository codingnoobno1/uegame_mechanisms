#include "TricityGraphicsOrchestrator.h"
#include "Engine/Engine.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/IConsoleManager.h"

void UTricityGraphicsOrchestratorSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	// The main menu's persisted graphics backend is authoritative when present.
	if (const auto* Owner=IConsoleManager::Get().FindConsoleVariable(TEXT("amity.Graphics.MenuOwnsSettings")))
		if (Owner->GetInt()!=0) return;
	if (IsRunningDedicatedServer())
	{
		return;
	}
#if PLATFORM_ANDROID
	CurrentSettings = MakeProfileSettings(ETricityGraphicsProfile::AndroidLow);
#else
	CurrentSettings = MakeProfileSettings(ETricityGraphicsProfile::WindowsMedium);
#endif
	ApplySettings(CurrentSettings, false);
}

FTricityGraphicsSettings UTricityGraphicsOrchestratorSubsystem::MakeProfileSettings(ETricityGraphicsProfile Profile)
{
	FTricityGraphicsSettings S;
	S.Profile = Profile;
	switch (Profile)
	{
	case ETricityGraphicsProfile::AndroidLow:
		S.FrameRateLimit = 30; S.ResolutionScalePct = 65; S.AntiAliasingMethod = 0; S.TextureQuality = 0;
		S.ViewDistanceQuality = 0; S.ShadowQuality = 0; S.FoliageQuality = 0; S.EffectsQuality = 0;
		S.PostProcessQuality = 0; S.ReflectionMethod = 0; S.GlobalIlluminationMethod = 0; S.WaterQuality = 0;
		S.AmbientOcclusionLevels = 0; S.bVolumetricFog = false; S.CloudQuality = 0; break;
	case ETricityGraphicsProfile::AndroidMedium:
		S.FrameRateLimit = 60; S.ResolutionScalePct = 80; S.AntiAliasingMethod = 1; S.TextureQuality = 1;
		S.ViewDistanceQuality = 1; S.ShadowQuality = 1; S.FoliageQuality = 1; S.EffectsQuality = 1;
		S.PostProcessQuality = 1; S.ReflectionMethod = 2; S.GlobalIlluminationMethod = 0; S.WaterQuality = 1;
		S.AmbientOcclusionLevels = 1; S.bVolumetricFog = false; S.CloudQuality = 0; break;
	case ETricityGraphicsProfile::WindowsLow:
		S.FrameRateLimit = 60; S.ResolutionScalePct = 75; S.AntiAliasingMethod = 1; S.TextureQuality = 1;
		S.ViewDistanceQuality = 1; S.ShadowQuality = 0; S.FoliageQuality = 1; S.EffectsQuality = 0;
		S.PostProcessQuality = 0; S.ReflectionMethod = 2; S.GlobalIlluminationMethod = 0; S.WaterQuality = 1;
		S.AmbientOcclusionLevels = 1; S.bVolumetricFog = false; S.CloudQuality = 0; break;
	case ETricityGraphicsProfile::WindowsMedium:
		S.FrameRateLimit = 60; S.ResolutionScalePct = 90; S.AntiAliasingMethod = 2; S.TextureQuality = 2;
		S.ViewDistanceQuality = 2; S.ShadowQuality = 1; S.FoliageQuality = 2; S.EffectsQuality = 1;
		S.PostProcessQuality = 1; S.ReflectionMethod = 2; S.GlobalIlluminationMethod = 0; S.WaterQuality = 2;
		S.AmbientOcclusionLevels = 2; S.bVolumetricFog = false; S.CloudQuality = 1; break;
	case ETricityGraphicsProfile::WindowsHigh:
		S.FrameRateLimit = 60; S.ResolutionScalePct = 100; S.AntiAliasingMethod = 4; S.TextureQuality = 2;
		S.ViewDistanceQuality = 2; S.ShadowQuality = 2; S.FoliageQuality = 2; S.EffectsQuality = 2;
		S.PostProcessQuality = 2; S.ReflectionMethod = 1; S.GlobalIlluminationMethod = 1; S.WaterQuality = 2;
		S.MotionBlurQuality = 2; S.AmbientOcclusionLevels = 2; S.bVolumetricFog = true; S.CloudQuality = 1; break;
	case ETricityGraphicsProfile::WindowsEpic:
		S.FrameRateLimit = 0; S.ResolutionScalePct = 100; S.AntiAliasingMethod = 4; S.TextureQuality = 3;
		S.ViewDistanceQuality = 3; S.ShadowQuality = 3; S.FoliageQuality = 3; S.EffectsQuality = 3;
		S.PostProcessQuality = 3; S.ReflectionMethod = 1; S.GlobalIlluminationMethod = 1; S.WaterQuality = 3;
		S.MotionBlurQuality = 3; S.AmbientOcclusionLevels = 3; S.bVolumetricFog = true; S.CloudQuality = 1; break;
	case ETricityGraphicsProfile::WindowsCinematic:
	default:
		S.DisplayResolution = FIntPoint(2560, 1440); S.FrameRateLimit = 0; S.bVSync = true; S.ResolutionScalePct = 100;
		S.AntiAliasingMethod = 4; S.TextureQuality = 3; S.ViewDistanceQuality = 3; S.ShadowQuality = 3;
		S.FoliageQuality = 3; S.EffectsQuality = 3; S.PostProcessQuality = 3; S.ReflectionMethod = 1;
		S.GlobalIlluminationMethod = 1; S.WaterQuality = 3; S.MotionBlurQuality = 4; S.AmbientOcclusionLevels = 3;
		S.bVolumetricFog = true; S.CloudQuality = 1; break;
	}
	return S;
}

void UTricityGraphicsOrchestratorSubsystem::SetCVarInt(const TCHAR* Name, int32 Value)
{
	if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		Var->Set(Value, ECVF_SetByCode);
}

void UTricityGraphicsOrchestratorSubsystem::SetCVarFloat(const TCHAR* Name, float Value)
{
	if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		Var->Set(Value, ECVF_SetByCode);
}

void UTricityGraphicsOrchestratorSubsystem::ApplySettings(const FTricityGraphicsSettings& InSettings, bool bSaveToDisk)
{
	if (const auto* Owner=IConsoleManager::Get().FindConsoleVariable(TEXT("amity.Graphics.MenuOwnsSettings")))
		if (Owner->GetInt()!=0) return;
	CurrentSettings = InSettings;
	if (IsRunningDedicatedServer())
	{
		return;
	}
#if PLATFORM_ANDROID
	// Guard: never enable unsupported Lumen GI/VSM on Android mobile pipeline
	CurrentSettings.GlobalIlluminationMethod = 0;
	CurrentSettings.ReflectionMethod = FMath::Min(CurrentSettings.ReflectionMethod, 2);
#endif
	if (UGameUserSettings* UGS = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		UGS->SetScreenResolution(CurrentSettings.DisplayResolution);
		UGS->SetFullscreenMode(static_cast<EWindowMode::Type>(FMath::Clamp<uint8>(CurrentSettings.WindowMode, 0, 2)));
		UGS->SetVSyncEnabled(CurrentSettings.bVSync);
		UGS->SetFrameRateLimit(static_cast<float>(CurrentSettings.FrameRateLimit));
		UGS->SetViewDistanceQuality(FMath::Clamp(CurrentSettings.ViewDistanceQuality, 0, 3));
		UGS->SetShadowQuality(FMath::Clamp(CurrentSettings.ShadowQuality, 0, 3));
		UGS->SetTextureQuality(FMath::Clamp(CurrentSettings.TextureQuality, 0, 3));
		UGS->SetFoliageQuality(FMath::Clamp(CurrentSettings.FoliageQuality, 0, 3));
		UGS->SetVisualEffectQuality(FMath::Clamp(CurrentSettings.EffectsQuality, 0, 3));
		UGS->SetPostProcessingQuality(FMath::Clamp(CurrentSettings.PostProcessQuality, 0, 3));
		UGS->ApplySettings(false);
		if (bSaveToDisk) UGS->SaveSettings();
	}
	SetCVarFloat(TEXT("r.ScreenPercentage"), static_cast<float>(FMath::Clamp(CurrentSettings.ResolutionScalePct, 50, 100)));
	SetCVarInt(TEXT("r.AntiAliasingMethod"), CurrentSettings.AntiAliasingMethod);
	SetCVarInt(TEXT("r.DynamicGlobalIlluminationMethod"), CurrentSettings.GlobalIlluminationMethod);
	SetCVarInt(TEXT("r.ReflectionMethod"), CurrentSettings.ReflectionMethod);
	SetCVarInt(TEXT("r.Shadow.Virtual.Enable"), CurrentSettings.ShadowQuality >= 2 ? 1 : 0);
	SetCVarInt(TEXT("r.MotionBlurQuality"), FMath::Clamp(CurrentSettings.MotionBlurQuality, 0, 4));
	SetCVarInt(TEXT("r.AmbientOcclusionLevels"), FMath::Clamp(CurrentSettings.AmbientOcclusionLevels, 0, 3));
	SetCVarInt(TEXT("r.VolumetricFog"), CurrentSettings.bVolumetricFog ? 1 : 0);
	SetCVarInt(TEXT("r.VolumetricCloud"), CurrentSettings.CloudQuality > 0 ? 1 : 0);
	// PERMANENT UE 5.3.2 TERRAIN STABILIZATION INVARIANT (prevents LWC tile-origin voids!)
	SetCVarInt(TEXT("landscape.SupportGPUCulling"), 0);
	SetCVarInt(TEXT("landscape.EnableGPUCulling"), 0);
}

void UTricityGraphicsOrchestratorSubsystem::TickAdaptiveController(float DeltaSec, float GpuMs, float GameMs, float VramPressure01)
{
	if (!CurrentSettings.bAdaptiveScalingEnabled) return;
	const int32 Prev = AdaptiveCtrl.ScreenPct();
	const int32 Next = AdaptiveCtrl.Update(DeltaSec, GpuMs, GameMs, VramPressure01);
	if (Next != Prev)
	{
		CurrentSettings.ResolutionScalePct = Next;
		SetCVarFloat(TEXT("r.ScreenPercentage"), static_cast<float>(Next));
	}
}
