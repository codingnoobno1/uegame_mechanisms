// Copyright Epic Games, Inc. All Rights Reserved.
// Tricity V0.3 — Environment Director C++ Subsystem implementation.

#include "TricityEnvironmentSubsystem.h"

#include "AmityGraphicsSettings.h"
#include "Camera/PlayerCameraManager.h"
#include "ChaosVehicleWheel.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/AudioComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/GameInstance.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "WheeledVehiclePawn.h"
// 2026-11-28 calibration / runtime dump
#include "Camera/CameraComponent.h"
#include "Dom/JsonObject.h"
#include "DynamicRHI.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/TextureCube.h"
#include "TimerManager.h"
#include "GameFramework/GameUserSettings.h"
#include "HAL/FileManager.h"
#include "JsonObjectConverter.h"
#include "Misc/App.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RHI.h"
#include "RenderTimer.h"
#include "Scalability.h"
#include "SceneManagement.h"
#include "SceneView.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogTricityEnv, Log, All);

namespace
{
	TAutoConsoleVariable<int32> CVarSingleSkyLight(TEXT("tricity.env.SingleSkyLight"), 1,
		TEXT("Active environment director suppresses competing streamed SkyLights at runtime. 0 restores their original states for A/B."));
	TAutoConsoleVariable<int32> CVarSingleEnvironment(TEXT("tricity.env.SingleEnvironment"), 1,
		TEXT("On map-look worlds only, suppress streamed global fog/atmosphere and unbound PPVs. Bounded interior volumes and local lights remain intact. 0 restores for A/B."));
	constexpr float TricityLatitudeDeg = 30.7046f;

	const TCHAR* EnvMpcPath = TEXT("/Game/Tricity_UT/Environment/Materials/MPC_TricityEnvironment.MPC_TricityEnvironment");
	const TCHAR* EnvCloudMatPath = TEXT("/Game/Tricity_UT/Environment/Materials/MI_TricityVolumetricCloud.MI_TricityVolumetricCloud");
	const TCHAR* EngineCloudMatPath = TEXT("/Engine/EngineSky/VolumetricClouds/m_SimpleVolumetricCloud_Inst.m_SimpleVolumetricCloud_Inst");
	const TCHAR* HeadlightConeMatPath = TEXT("/Game/Tricity_UT/Environment/Materials/M_TricityHeadlightCone.M_TricityHeadlightCone");
	const TCHAR* RainCurtainMatPath = TEXT("/Game/Tricity_UT/Environment/Materials/M_TricityRainCurtain.M_TricityRainCurtain");
	const TCHAR* TyreSprayMatPath = TEXT("/Game/Tricity_UT/Environment/Materials/M_TricityTyreSpray.M_TricityTyreSpray");
	const TCHAR* ConeMeshPath = TEXT("/Engine/BasicShapes/Cone.Cone");
	const TCHAR* CylinderMeshPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");

	const TCHAR* RainNiagaraPath = TEXT("/Game/Tricity_UT/Environment/FX/NS_TricityRain.NS_TricityRain");
	const TCHAR* TyreSprayNiagaraPath = TEXT("/Game/Tricity_UT/Environment/FX/NS_TricityTyreSpray.NS_TricityTyreSpray");

	const TCHAR* RainLightAudioPath = TEXT("/Game/Tricity_UT/Environment/Audio/SW_TricityRain_Light.SW_TricityRain_Light");
	const TCHAR* RainHeavyAudioPath = TEXT("/Game/Tricity_UT/Environment/Audio/SW_TricityRain_Heavy.SW_TricityRain_Heavy");
	const TCHAR* WindLoopAudioPath = TEXT("/Game/Tricity_UT/Environment/Audio/SW_TricityWind_Loop.SW_TricityWind_Loop");
	const TCHAR* ThunderDistAudioPath = TEXT("/Game/Tricity_UT/Environment/Audio/SW_TricityThunder_Distant.SW_TricityThunder_Distant");
	const TCHAR* ThunderCloseAudioPath = TEXT("/Game/Tricity_UT/Environment/Audio/SW_TricityThunder_Close.SW_TricityThunder_Close");

	FString PresetAssetPath(ETricityWeatherPreset Preset)
	{
		switch (Preset)
		{
		case ETricityWeatherPreset::ClearSummerDay:    return TEXT("/Game/Tricity_UT/Environment/Presets/DA_Weather_ClearSummerDay.DA_Weather_ClearSummerDay");
		case ETricityWeatherPreset::DrySummerHaze:     return TEXT("/Game/Tricity_UT/Environment/Presets/DA_Weather_DrySummerHaze.DA_Weather_DrySummerHaze");
		case ETricityWeatherPreset::OvercastMonsoon:   return TEXT("/Game/Tricity_UT/Environment/Presets/DA_Weather_OvercastMonsoon.DA_Weather_OvercastMonsoon");
		case ETricityWeatherPreset::ActiveMonsoonRain: return TEXT("/Game/Tricity_UT/Environment/Presets/DA_Weather_ActiveMonsoonRain.DA_Weather_ActiveMonsoonRain");
		case ETricityWeatherPreset::WinterFog:         return TEXT("/Game/Tricity_UT/Environment/Presets/DA_Weather_WinterFog.DA_Weather_WinterFog");
		case ETricityWeatherPreset::GoldenHourEvening: return TEXT("/Game/Tricity_UT/Environment/Presets/DA_Weather_GoldenHourEvening.DA_Weather_GoldenHourEvening");
		// Isolated experimental asset folder; the built-in table is the fallback when the asset does not exist.
		case ETricityWeatherPreset::ExpPhysicalDaylight: return TEXT("/Game/Tricity_UT/Environment/Presets/Experimental/DA_Weather_Exp_PhysicalDaylight_v1.DA_Weather_Exp_PhysicalDaylight_v1");
		// ClearNight has no DataAsset (built-in only). Never fall back to another preset's asset.
		default:                                       return FString();
		}
	}

	/** Sun elevation (deg) the director will use for a state (night mirrors the sun by 12 h, as in ApplyLightingAndAtmosphere). */
	float LightElevationDeg(const FTricityWeatherState& S)
	{
		const bool bNight = S.TimeOfDayHours >= 19.0f || S.TimeOfDayHours < 5.0f;
		const float Hours = bNight ? FMath::Fmod(S.TimeOfDayHours + 12.0f, 24.0f) : S.TimeOfDayHours;
		return -UTricityEnvironmentSubsystem::ComputeTricitySunRotation(Hours, S.SolarDeclinationDeg).Pitch;
	}

	/**
	 * Approximate horizontal ground irradiance (lux) for PhysicalLux states: direct sun * sin(elevation) plus a
	 * clear-sky diffuse term of 20% of the direct value. INFERRED approximation used only to turn the
	 * LowerHemisphereBounceColor albedo into radiance; it is reported in the runtime dump.
	 */
	float ApproxGroundIrradianceLux(const FTricityWeatherState& S)
	{
		const float Sun = FMath::Max(0.0f, S.GetDirectionalLightValue());
		const float SinElev = FMath::Max(0.0f, FMath::Sin(FMath::DegreesToRadians(LightElevationDeg(S))));
		return Sun * SinElev + 0.2f * Sun;
	}

	/** Lower-hemisphere radiance the SkyLight receives: legacy = raw colour, physical = albedo * E / pi. */
	FLinearColor LowerHemisphereRadiance(const FTricityWeatherState& S)
	{
		if (S.CalibrationMode != ETricityLightingCalibration::PhysicalLux)
		{
			return S.LowerHemisphereBounceColor;
		}
		const float Scale = ApproxGroundIrradianceLux(S) / PI;
		FLinearColor C = S.LowerHemisphereBounceColor * Scale;
		C.A = 1.0f;
		return C;
	}

	TSharedRef<FJsonObject> ColorJson(const FLinearColor& C)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetNumberField(TEXT("r"), C.R); O->SetNumberField(TEXT("g"), C.G); O->SetNumberField(TEXT("b"), C.B); O->SetNumberField(TEXT("a"), C.A);
		return O;
	}

	TSharedRef<FJsonObject> RotJson(const FRotator& R)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetNumberField(TEXT("pitch"), R.Pitch); O->SetNumberField(TEXT("yaw"), R.Yaw); O->SetNumberField(TEXT("roll"), R.Roll);
		return O;
	}

	TSharedRef<FJsonObject> VecJson(const FVector& V)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetNumberField(TEXT("x"), V.X); O->SetNumberField(TEXT("y"), V.Y); O->SetNumberField(TEXT("z"), V.Z);
		return O;
	}

	/** Reads a console variable as string, "<missing>" if it does not exist in this build. */
	FString CVarString(const TCHAR* Name)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			return Var->GetString();
		}
		return TEXT("<missing>");
	}

	/** Relative difference helper for the sky-capture significance test. */
	bool RelChanged(float A, float B, float Rel, float AbsFloor)
	{
		return FMath::Abs(A - B) > FMath::Max(AbsFloor, Rel * FMath::Max(FMath::Abs(A), FMath::Abs(B)));
	}

	bool ColorChanged(const FLinearColor& A, const FLinearColor& B, float Tol)
	{
		return !A.Equals(B, Tol);
	}


	void SetCVarInt(const TCHAR* Name, int32 Val)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			Var->Set(Val, ECVF_SetByCode);
		}
	}

	void SetCVarFloat(const TCHAR* Name, float Val)
	{
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(Name))
		{
			Var->Set(Val, ECVF_SetByCode);
		}
	}

	float LerpAngleDeg(float A, float B, float T)
	{
		const float Delta = FMath::FindDeltaAngleDegrees(A, B);
		return FMath::Fmod(A + Delta * T + 360.0f, 360.0f);
	}
}

// ============================================================================
// FTricityWeatherState::Lerp
// ============================================================================
FTricityWeatherState FTricityWeatherState::Lerp(const FTricityWeatherState& A, const FTricityWeatherState& B, float Alpha)
{
	const float T = FMath::Clamp(Alpha, 0.0f, 1.0f);
	FTricityWeatherState O;
	O.TimeOfDayHours = FMath::Lerp(A.TimeOfDayHours, B.TimeOfDayHours, T);
	O.SolarDeclinationDeg = FMath::Lerp(A.SolarDeclinationDeg, B.SolarDeclinationDeg, T);
	O.SunIntensity = FMath::Lerp(A.SunIntensity, B.SunIntensity, T);
	O.SunTemperatureK = FMath::Lerp(A.SunTemperatureK, B.SunTemperatureK, T);
	O.SunColor = FMath::Lerp(A.SunColor, B.SunColor, T);
	O.SunSourceAngleDeg = FMath::Lerp(A.SunSourceAngleDeg, B.SunSourceAngleDeg, T);
	O.ContactShadowLength = FMath::Lerp(A.ContactShadowLength, B.ContactShadowLength, T);

	O.SkyLightIntensity = FMath::Lerp(A.SkyLightIntensity, B.SkyLightIntensity, T);
	O.SkyLightTint = FMath::Lerp(A.SkyLightTint, B.SkyLightTint, T);
	O.LowerHemisphereBounceColor = FMath::Lerp(A.LowerHemisphereBounceColor, B.LowerHemisphereBounceColor, T);
	O.RayleighScatteringScale = FMath::Lerp(A.RayleighScatteringScale, B.RayleighScatteringScale, T);
	O.MieScatteringScale = FMath::Lerp(A.MieScatteringScale, B.MieScatteringScale, T);
	O.MieAnisotropy = FMath::Lerp(A.MieAnisotropy, B.MieAnisotropy, T);
	O.AerialPerspectiveViewDistanceScale = FMath::Lerp(A.AerialPerspectiveViewDistanceScale, B.AerialPerspectiveViewDistanceScale, T);

	O.CloudCoverage = FMath::Lerp(A.CloudCoverage, B.CloudCoverage, T);
	O.CloudDensity = FMath::Lerp(A.CloudDensity, B.CloudDensity, T);
	O.CloudLayerBottomKm = FMath::Lerp(A.CloudLayerBottomKm, B.CloudLayerBottomKm, T);
	O.CloudLayerHeightKm = FMath::Lerp(A.CloudLayerHeightKm, B.CloudLayerHeightKm, T);
	O.CloudAlbedoTint = FMath::Lerp(A.CloudAlbedoTint, B.CloudAlbedoTint, T);

	O.FogDensity = FMath::Lerp(A.FogDensity, B.FogDensity, T);
	O.FogHeightFalloff = FMath::Lerp(A.FogHeightFalloff, B.FogHeightFalloff, T);
	O.FogStartDistance = FMath::Lerp(A.FogStartDistance, B.FogStartDistance, T);
	O.FogMaxOpacity = FMath::Lerp(A.FogMaxOpacity, B.FogMaxOpacity, T);
	O.FogInscatteringColor = FMath::Lerp(A.FogInscatteringColor, B.FogInscatteringColor, T);
	O.VolumetricFogExtinctionScale = FMath::Lerp(A.VolumetricFogExtinctionScale, B.VolumetricFogExtinctionScale, T);
	O.SecondFogDensity = FMath::Lerp(A.SecondFogDensity, B.SecondFogDensity, T);
	O.SecondFogHeightFalloff = FMath::Lerp(A.SecondFogHeightFalloff, B.SecondFogHeightFalloff, T);

	O.RainIntensity = FMath::Lerp(A.RainIntensity, B.RainIntensity, T);
	O.WindIntensity = FMath::Lerp(A.WindIntensity, B.WindIntensity, T);
	O.WindDirectionDeg = LerpAngleDeg(A.WindDirectionDeg, B.WindDirectionDeg, T);
	O.TargetRoadWetness = FMath::Lerp(A.TargetRoadWetness, B.TargetRoadWetness, T);
	O.TargetPuddleIntensity = FMath::Lerp(A.TargetPuddleIntensity, B.TargetPuddleIntensity, T);
	O.SurfaceDust = FMath::Lerp(A.SurfaceDust, B.SurfaceDust, T);
	O.WetnessAccumulationRate = FMath::Lerp(A.WetnessAccumulationRate, B.WetnessAccumulationRate, T);
	O.WetnessDryingRate = FMath::Lerp(A.WetnessDryingRate, B.WetnessDryingRate, T);

	O.AutoExposureMinEV100 = FMath::Lerp(A.AutoExposureMinEV100, B.AutoExposureMinEV100, T);
	O.AutoExposureMaxEV100 = FMath::Lerp(A.AutoExposureMaxEV100, B.AutoExposureMaxEV100, T);
	O.ExposureCompensationEV = FMath::Lerp(A.ExposureCompensationEV, B.ExposureCompensationEV, T);
	O.BloomIntensity = FMath::Lerp(A.BloomIntensity, B.BloomIntensity, T);

	O.HeadlightIntensityMultiplier = FMath::Lerp(A.HeadlightIntensityMultiplier, B.HeadlightIntensityMultiplier, T);
	O.HeadlightFogScatteringBoost = FMath::Lerp(A.HeadlightFogScatteringBoost, B.HeadlightFogScatteringBoost, T);

	O.RainAudioVolume = FMath::Lerp(A.RainAudioVolume, B.RainAudioVolume, T);
	O.WindAudioVolume = FMath::Lerp(A.WindAudioVolume, B.WindAudioVolume, T);
	O.ThunderEventsPerMinute = FMath::Lerp(A.ThunderEventsPerMinute, B.ThunderEventsPerMinute, T);

	// --- Schema v2 fields ---
	O.LocalExposureHighlightContrastScale = FMath::Lerp(A.LocalExposureHighlightContrastScale, B.LocalExposureHighlightContrastScale, T);
	O.LocalExposureShadowContrastScale = FMath::Lerp(A.LocalExposureShadowContrastScale, B.LocalExposureShadowContrastScale, T);
	O.LocalExposureDetailStrength = FMath::Lerp(A.LocalExposureDetailStrength, B.LocalExposureDetailStrength, T);
	O.AutoExposureSpeedUp = FMath::Lerp(A.AutoExposureSpeedUp, B.AutoExposureSpeedUp, T);
	O.AutoExposureSpeedDown = FMath::Lerp(A.AutoExposureSpeedDown, B.AutoExposureSpeedDown, T);
	O.LumenExposureCompensationDeltaEV = FMath::Lerp(A.LumenExposureCompensationDeltaEV, B.LumenExposureCompensationDeltaEV, T);
	// "-1 = not overridden" must not blend into a fractional override.
	O.MotionBlurAmount = (A.MotionBlurAmount < 0.0f || B.MotionBlurAmount < 0.0f)
		? (T < 0.5f ? A.MotionBlurAmount : B.MotionBlurAmount)
		: FMath::Lerp(A.MotionBlurAmount, B.MotionBlurAmount, T);
	O.bUseNativeAtmosphereDefaults = (T < 0.5f) ? A.bUseNativeAtmosphereDefaults : B.bUseNativeAtmosphereDefaults;
	O.PresetSchemaVersion = FMath::Max(A.PresetSchemaVersion, B.PresetSchemaVersion);

	const bool bAPhys = A.CalibrationMode == ETricityLightingCalibration::PhysicalLux;
	const bool bBPhys = B.CalibrationMode == ETricityLightingCalibration::PhysicalLux;
	if (!bAPhys && !bBPhys)
	{
		// Legacy <-> legacy: exactly the pre-v2 blend (exposure policy follows the nearer endpoint).
		O.CalibrationMode = ETricityLightingCalibration::LegacyArtistic;
		O.ExposureMode = (T < 0.5f) ? A.ExposureMode : B.ExposureMode;
		O.FixedExposureEV100 = FMath::Lerp(A.FixedExposureEV100, B.FixedExposureEV100, T);
		O.SunIlluminanceLux = FMath::Lerp(A.SunIlluminanceLux, B.SunIlluminanceLux, T);
		return O;
	}
	if (T <= 0.0f) { return A; }
	if (T >= 1.0f) { return B; }

	// Physical involved: blend the light value in log2 and the exposure clamp in EV, so exposed brightness
	// (log2 L - EV) moves linearly. Lower-hemisphere bounce is carried as albedo (legacy radiance converted).
	O.CalibrationMode = ETricityLightingCalibration::PhysicalLux;
	O.ExposureMode = ETricityExposureMode::AutoBounded;
	const float LA = FMath::Max(1.0e-3f, A.GetDirectionalLightValue());
	const float LB = FMath::Max(1.0e-3f, B.GetDirectionalLightValue());
	O.SunIlluminanceLux = FMath::Exp2(FMath::Lerp(FMath::Log2(LA), FMath::Log2(LB), T));
	O.AutoExposureMinEV100 = FMath::Lerp(A.GetEffectiveMinEV100(), B.GetEffectiveMinEV100(), T);
	O.AutoExposureMaxEV100 = FMath::Lerp(A.GetEffectiveMaxEV100(), B.GetEffectiveMaxEV100(), T);
	O.FixedExposureEV100 = FMath::Lerp(A.FixedExposureEV100, B.FixedExposureEV100, T);
	auto AsAlbedo = [](const FTricityWeatherState& S) -> FLinearColor
	{
		if (S.CalibrationMode == ETricityLightingCalibration::PhysicalLux) { return S.LowerHemisphereBounceColor; }
		const float E = FMath::Max(1.0e-3f, ApproxGroundIrradianceLux(S));
		FLinearColor C = S.LowerHemisphereBounceColor * (PI / E);
		C.A = 1.0f;
		return C;
	};
	O.LowerHemisphereBounceColor = FMath::Lerp(AsAlbedo(A), AsAlbedo(B), T);
	return O;
}

// ============================================================================
// Built-in Chandigarh / Mohali / Panchkula Climate Presets
// ============================================================================
FTricityWeatherState UTricityEnvironmentSubsystem::MakeBuiltinPresetState(ETricityWeatherPreset Preset)
{
	FTricityWeatherState S;
	switch (Preset)
	{
	case ETricityWeatherPreset::ClearSummerDay:
		// Crisp late-morning Chandigarh / Mohali sunshine (May, 10:45 IST, clear post-dust air)
		S.TimeOfDayHours = 10.75f;
		S.SolarDeclinationDeg = 20.0f;
		S.SunIntensity = 11.5f;
		S.SunTemperatureK = 5850.0f;
		S.SunColor = FLinearColor(1.0f, 0.98f, 0.94f, 1.0f);
		S.SunSourceAngleDeg = 0.54f;
		S.ContactShadowLength = 0.08f;
		S.SkyLightIntensity = 1.05f;
		S.SkyLightTint = FLinearColor(0.92f, 0.96f, 1.0f, 1.0f);
		S.LowerHemisphereBounceColor = FLinearColor(0.09f, 0.085f, 0.072f, 1.0f);
		S.RayleighScatteringScale = 0.0331f;
		S.MieScatteringScale = 0.0042f;
		S.MieAnisotropy = 0.78f;
		S.AerialPerspectiveViewDistanceScale = 1.0f;
		S.CloudCoverage = 0.22f;
		S.CloudDensity = 0.85f;
		S.CloudLayerBottomKm = 5.0f;
		S.CloudLayerHeightKm = 8.0f;
		S.CloudAlbedoTint = FLinearColor(0.98f, 0.98f, 0.99f, 1.0f);
		S.FogDensity = 0.0022f;
		S.FogHeightFalloff = 0.24f;
		S.FogStartDistance = 3500.0f;
		S.FogMaxOpacity = 0.65f;
		S.FogInscatteringColor = FLinearColor(0.55f, 0.70f, 0.90f, 1.0f);
		S.VolumetricFogExtinctionScale = 0.6f;
		S.SecondFogDensity = 0.0f;
		S.RainIntensity = 0.0f;
		S.WindIntensity = 0.16f;
		S.WindDirectionDeg = 290.0f;
		S.TargetRoadWetness = 0.0f;
		S.TargetPuddleIntensity = 0.0f;
		S.SurfaceDust = 0.16f;
		S.AutoExposureMinEV100 = -0.8f;
		S.AutoExposureMaxEV100 = 1.8f;
		S.ExposureCompensationEV = 0.25f;
		S.BloomIntensity = 0.35f;
		S.HeadlightIntensityMultiplier = 0.0f;
		S.HeadlightFogScatteringBoost = 0.0f;
		S.RainAudioVolume = 0.0f;
		S.WindAudioVolume = 0.12f;
		S.ThunderEventsPerMinute = 0.0f;
		break;

	case ETricityWeatherPreset::DrySummerHaze:
		// Peak June North-Indian dry heat + suspended Punjabi alluvial dust ("Loo" afternoon, 14:30)
		S.TimeOfDayHours = 14.5f;
		S.SolarDeclinationDeg = 22.5f;
		S.SunIntensity = 9.2f;
		S.SunTemperatureK = 5100.0f;
		S.SunColor = FLinearColor(1.0f, 0.93f, 0.80f, 1.0f);
		S.SunSourceAngleDeg = 1.35f; // Scattered solar disc through dust
		S.ContactShadowLength = 0.07f;
		S.SkyLightIntensity = 1.15f;
		S.SkyLightTint = FLinearColor(1.0f, 0.93f, 0.82f, 1.0f);
		S.LowerHemisphereBounceColor = FLinearColor(0.14f, 0.115f, 0.085f, 1.0f);
		S.RayleighScatteringScale = 0.028f;
		S.MieScatteringScale = 0.024f; // Heavy forward dust scattering
		S.MieAnisotropy = 0.84f;
		S.AerialPerspectiveViewDistanceScale = 1.8f;
		S.CloudCoverage = 0.14f;
		S.CloudDensity = 0.60f;
		S.CloudLayerBottomKm = 5.5f;
		S.CloudLayerHeightKm = 6.5f;
		S.CloudAlbedoTint = FLinearColor(0.95f, 0.88f, 0.78f, 1.0f);
		S.FogDensity = 0.0135f;
		S.FogHeightFalloff = 0.14f;
		S.FogStartDistance = 1200.0f;
		S.FogMaxOpacity = 0.88f;
		S.FogInscatteringColor = FLinearColor(0.84f, 0.74f, 0.58f, 1.0f);
		S.VolumetricFogExtinctionScale = 1.4f;
		S.SecondFogDensity = 0.004f;
		S.SecondFogHeightFalloff = 0.45f;
		S.RainIntensity = 0.0f;
		S.WindIntensity = 0.42f;
		S.WindDirectionDeg = 265.0f;
		S.TargetRoadWetness = 0.0f;
		S.TargetPuddleIntensity = 0.0f;
		S.SurfaceDust = 0.82f;
		S.AutoExposureMinEV100 = -0.8f;
		S.AutoExposureMaxEV100 = 1.8f;
		S.ExposureCompensationEV = 0.20f;
		S.BloomIntensity = 0.45f;
		S.HeadlightIntensityMultiplier = 0.0f;
		S.HeadlightFogScatteringBoost = 0.0f;
		S.RainAudioVolume = 0.0f;
		S.WindAudioVolume = 0.38f;
		S.ThunderEventsPerMinute = 0.0f;
		break;

	case ETricityWeatherPreset::OvercastMonsoon:
		// Pre-rain / post-shower July monsoon canopy, humid overcast sky, damp road sheen (13:30)
		S.TimeOfDayHours = 13.5f;
		S.SolarDeclinationDeg = 18.0f;
		S.SunIntensity = 3.4f;
		S.SunTemperatureK = 6800.0f;
		S.SunColor = FLinearColor(0.88f, 0.92f, 0.98f, 1.0f);
		S.SunSourceAngleDeg = 4.2f; // Soft diffused cloud-deck shadows
		S.ContactShadowLength = 0.09f;
		S.SkyLightIntensity = 1.25f;
		S.SkyLightTint = FLinearColor(0.76f, 0.81f, 0.88f, 1.0f);
		S.LowerHemisphereBounceColor = FLinearColor(0.06f, 0.065f, 0.07f, 1.0f);
		S.RayleighScatteringScale = 0.022f;
		S.MieScatteringScale = 0.011f;
		S.MieAnisotropy = 0.65f;
		S.AerialPerspectiveViewDistanceScale = 1.3f;
		S.CloudCoverage = 0.82f;
		S.CloudDensity = 1.95f;
		S.CloudLayerBottomKm = 2.6f;
		S.CloudLayerHeightKm = 9.0f;
		S.CloudAlbedoTint = FLinearColor(0.56f, 0.59f, 0.64f, 1.0f);
		S.FogDensity = 0.0085f;
		S.FogHeightFalloff = 0.18f;
		S.FogStartDistance = 1800.0f;
		S.FogMaxOpacity = 0.85f;
		S.FogInscatteringColor = FLinearColor(0.52f, 0.57f, 0.63f, 1.0f);
		S.VolumetricFogExtinctionScale = 1.35f;
		S.SecondFogDensity = 0.002f;
		S.SecondFogHeightFalloff = 0.5f;
		S.RainIntensity = 0.0f;
		S.WindIntensity = 0.48f;
		S.WindDirectionDeg = 135.0f; // SE monsoon wind
		S.TargetRoadWetness = 0.42f;
		S.TargetPuddleIntensity = 0.20f;
		S.SurfaceDust = 0.05f;
		S.AutoExposureMinEV100 = -1.4f;
		S.AutoExposureMaxEV100 = 1.0f;
		S.ExposureCompensationEV = 0.15f;
		S.BloomIntensity = 0.38f;
		S.HeadlightIntensityMultiplier = 0.65f;
		S.HeadlightFogScatteringBoost = 1.2f;
		S.RainAudioVolume = 0.0f;
		S.WindAudioVolume = 0.45f;
		S.ThunderEventsPerMinute = 0.8f;
		break;

	case ETricityWeatherPreset::ActiveMonsoonRain:
		// Heavy Chandigarh monsoon downpour: dark slate cloud deck, drenched asphalt, deep puddles, rain + thunder
		S.TimeOfDayHours = 15.25f;
		S.SolarDeclinationDeg = 16.0f;
		S.SunIntensity = 2.6f;
		S.SunTemperatureK = 7200.0f;
		S.SunColor = FLinearColor(0.80f, 0.86f, 0.96f, 1.0f);
		S.SunSourceAngleDeg = 5.0f;
		S.ContactShadowLength = 0.10f;
		S.SkyLightIntensity = 1.35f;
		S.SkyLightTint = FLinearColor(0.66f, 0.73f, 0.84f, 1.0f);
		S.LowerHemisphereBounceColor = FLinearColor(0.08f, 0.085f, 0.10f, 1.0f);
		S.RayleighScatteringScale = 0.018f;
		S.MieScatteringScale = 0.018f;
		S.MieAnisotropy = 0.60f;
		S.AerialPerspectiveViewDistanceScale = 1.6f;
		S.CloudCoverage = 0.96f;
		S.CloudDensity = 2.80f;
		S.CloudLayerBottomKm = 1.8f;
		S.CloudLayerHeightKm = 10.0f;
		S.CloudAlbedoTint = FLinearColor(0.32f, 0.36f, 0.42f, 1.0f);
		S.FogDensity = 0.019f;
		S.FogHeightFalloff = 0.16f;
		S.FogStartDistance = 600.0f;
		S.FogMaxOpacity = 0.94f;
		S.FogInscatteringColor = FLinearColor(0.34f, 0.39f, 0.46f, 1.0f);
		S.VolumetricFogExtinctionScale = 2.4f;
		S.SecondFogDensity = 0.008f;
		S.SecondFogHeightFalloff = 0.45f;
		S.RainIntensity = 0.92f;
		S.WindIntensity = 0.78f;
		S.WindDirectionDeg = 145.0f;
		S.TargetRoadWetness = 0.96f;
		S.TargetPuddleIntensity = 0.88f;
		S.SurfaceDust = 0.0f;
		S.WetnessAccumulationRate = 0.14f;
		S.WetnessDryingRate = 0.014f;
		S.AutoExposureMinEV100 = -1.8f;
		S.AutoExposureMaxEV100 = 0.8f;
		S.ExposureCompensationEV = 0.10f;
		S.BloomIntensity = 0.52f;
		S.HeadlightIntensityMultiplier = 2.4f;
		S.HeadlightFogScatteringBoost = 3.8f;
		S.RainAudioVolume = 0.95f;
		S.WindAudioVolume = 0.68f;
		S.ThunderEventsPerMinute = 3.5f;
		break;

	case ETricityWeatherPreset::WinterFog:
		// Iconic January Chandigarh / Mohali dense morning radiation fog (07:45 IST, <80m visibility, cool damp roads)
		S.TimeOfDayHours = 7.75f;
		S.SolarDeclinationDeg = -20.5f;
		S.SunIntensity = 3.8f;
		S.SunTemperatureK = 4800.0f;
		S.SunColor = FLinearColor(0.98f, 0.93f, 0.86f, 1.0f);
		S.SunSourceAngleDeg = 3.8f;
		S.ContactShadowLength = 0.08f;
		S.SkyLightIntensity = 1.45f;
		S.SkyLightTint = FLinearColor(0.78f, 0.83f, 0.90f, 1.0f);
		S.LowerHemisphereBounceColor = FLinearColor(0.11f, 0.115f, 0.125f, 1.0f);
		S.RayleighScatteringScale = 0.024f;
		S.MieScatteringScale = 0.045f; // Heavy forward fog glow around low winter sun
		S.MieAnisotropy = 0.86f;
		S.AerialPerspectiveViewDistanceScale = 2.4f;
		S.CloudCoverage = 0.45f;
		S.CloudDensity = 1.1f;
		S.CloudLayerBottomKm = 3.0f;
		S.CloudLayerHeightKm = 6.0f;
		S.CloudAlbedoTint = FLinearColor(0.76f, 0.80f, 0.84f, 1.0f);
		S.FogDensity = 0.068f; // Thick ground fog cutting clear sightlines to ~60-90 m
		S.FogHeightFalloff = 0.22f;
		S.FogStartDistance = 120.0f;
		S.FogMaxOpacity = 0.99f;
		S.FogInscatteringColor = FLinearColor(0.68f, 0.73f, 0.78f, 1.0f);
		S.VolumetricFogExtinctionScale = 4.2f;
		S.SecondFogDensity = 0.042f; // Low-lying road-level valley mist
		S.SecondFogHeightFalloff = 0.75f;
		S.RainIntensity = 0.0f;
		S.WindIntensity = 0.08f;
		S.WindDirectionDeg = 315.0f;
		S.TargetRoadWetness = 0.28f; // Winter dew condensation
		S.TargetPuddleIntensity = 0.04f;
		S.SurfaceDust = 0.06f;
		S.AutoExposureMinEV100 = -1.4f;
		S.AutoExposureMaxEV100 = 1.0f;
		S.ExposureCompensationEV = 0.15f;
		S.BloomIntensity = 0.48f;
		S.HeadlightIntensityMultiplier = 3.2f; // Fog beams cut clearly through mist!
		S.HeadlightFogScatteringBoost = 6.5f;
		S.RainAudioVolume = 0.0f;
		S.WindAudioVolume = 0.14f;
		S.ThunderEventsPerMinute = 0.0f;
		break;

	case ETricityWeatherPreset::GoldenHourEvening:
		// Natural Chandigarh Sukhna sunset (soft dusty-gold dusk haze, vivid green bund — NOT excessively orange!)
		S.TimeOfDayHours = 16.92f;
		S.SolarDeclinationDeg = -8.0f;
		S.SunIntensity = 8.4f;
		S.SunTemperatureK = 4650.0f;
		S.SunColor = FLinearColor(1.0f, 0.91f, 0.80f, 1.0f);
		S.SunSourceAngleDeg = 0.85f;
		S.ContactShadowLength = 0.10f;
		S.SkyLightIntensity = 1.20f;
		S.SkyLightTint = FLinearColor(0.84f, 0.87f, 0.96f, 1.0f); // Balanced dusk fill so grass stays crisp green
		S.LowerHemisphereBounceColor = FLinearColor(0.085f, 0.080f, 0.070f, 1.0f);
		S.RayleighScatteringScale = 0.034f;
		S.MieScatteringScale = 0.012f;
		S.MieAnisotropy = 0.82f;
		S.AerialPerspectiveViewDistanceScale = 1.25f;
		S.CloudCoverage = 0.28f;
		S.CloudDensity = 0.95f;
		S.CloudLayerBottomKm = 4.4f;
		S.CloudLayerHeightKm = 7.5f;
		S.CloudAlbedoTint = FLinearColor(0.98f, 0.90f, 0.80f, 1.0f);
		S.FogDensity = 0.0062f;
		S.FogHeightFalloff = 0.22f;
		S.FogStartDistance = 2200.0f;
		S.FogMaxOpacity = 0.72f;
		S.FogInscatteringColor = FLinearColor(0.75f, 0.67f, 0.58f, 1.0f);
		S.VolumetricFogExtinctionScale = 1.0f;
		S.SecondFogDensity = 0.0012f;
		S.SecondFogHeightFalloff = 0.55f;
		S.RainIntensity = 0.0f;
		S.WindIntensity = 0.20f;
		S.WindDirectionDeg = 280.0f;
		S.TargetRoadWetness = 0.0f;
		S.TargetPuddleIntensity = 0.0f;
		S.SurfaceDust = 0.16f;
		S.AutoExposureMinEV100 = -1.0f;
		S.AutoExposureMaxEV100 = 1.5f;
		S.ExposureCompensationEV = 0.22f;
		S.BloomIntensity = 0.38f;
		S.HeadlightIntensityMultiplier = 1.2f;
		S.HeadlightFogScatteringBoost = 1.2f;
		S.RainAudioVolume = 0.0f;
		S.WindAudioVolume = 0.18f;
		S.ThunderEventsPerMinute = 0.0f;
		break;

	case ETricityWeatherPreset::ClearNight:
		// Clear Chandigarh night (22:30): cool moonlight, deep navy sky, sodium street-lamp pools, headlights on.
		// The DirectionalLight becomes the moon (ApplyLightingAndAtmosphere mirrors the sun position by 12 h at night).
		S.TimeOfDayHours = 22.5f;
		S.SolarDeclinationDeg = 12.0f;
		S.SunIntensity = 0.14f;
		S.SunTemperatureK = 8600.0f;
		S.SunColor = FLinearColor(0.72f, 0.80f, 1.0f, 1.0f);
		S.SunSourceAngleDeg = 0.53f;
		S.ContactShadowLength = 0.04f;
		S.SkyLightIntensity = 0.16f;
		S.SkyLightTint = FLinearColor(0.42f, 0.52f, 0.78f, 1.0f);
		S.LowerHemisphereBounceColor = FLinearColor(0.010f, 0.010f, 0.014f, 1.0f);
		S.RayleighScatteringScale = 0.012f;
		S.MieScatteringScale = 0.0030f;
		S.MieAnisotropy = 0.76f;
		S.AerialPerspectiveViewDistanceScale = 0.6f;
		S.CloudCoverage = 0.12f;
		S.CloudDensity = 0.7f;
		S.CloudLayerBottomKm = 4.6f;
		S.CloudLayerHeightKm = 7.0f;
		S.CloudAlbedoTint = FLinearColor(0.35f, 0.38f, 0.48f, 1.0f);
		S.FogDensity = 0.0030f;
		S.FogHeightFalloff = 0.24f;
		S.FogStartDistance = 3000.0f;
		S.FogMaxOpacity = 0.60f;
		S.FogInscatteringColor = FLinearColor(0.035f, 0.045f, 0.080f, 1.0f);
		S.VolumetricFogExtinctionScale = 1.0f;
		S.SecondFogDensity = 0.0f;
		S.SecondFogHeightFalloff = 0.65f;
		S.RainIntensity = 0.0f;
		S.WindIntensity = 0.08f;
		S.WindDirectionDeg = 300.0f;
		S.TargetRoadWetness = 0.0f;
		S.TargetPuddleIntensity = 0.0f;
		S.SurfaceDust = 0.10f;
		S.AutoExposureMinEV100 = -1.6f;
		S.AutoExposureMaxEV100 = -0.6f;
		S.ExposureCompensationEV = 0.0f;
		S.BloomIntensity = 0.75f;
		S.HeadlightIntensityMultiplier = 4.0f;
		S.HeadlightFogScatteringBoost = 1.6f;
		S.RainAudioVolume = 0.0f;
		S.WindAudioVolume = 0.06f;
		S.ThunderEventsPerMinute = 0.0f;
		break;

	case ETricityWeatherPreset::ExpPhysicalDaylight:
		// 2026-11-28 calibration candidate "PhysicalDaylight_v1" (Reference/Lighting/daylight_audit_and_candidate.json).
		// UNVALIDATED. Isolated: not in menus, never auto-selected, does not touch the six legacy presets.
		// Sun lux and EV100 are a coherent pair: 60 000 lux at 40 deg elevation, reference EV100 13 (v1.1; v1 used a fixed 14).
		S = MakeBuiltinPresetState(ETricityWeatherPreset::ClearSummerDay); // clouds/wind/surface/audio stay as ClearSummerDay
		S.PresetSchemaVersion = 2;
		S.CalibrationMode = ETricityLightingCalibration::PhysicalLux;
		S.TimeOfDayHours = 15.64f;          // with declination 20 deg -> sun elevation 40.0 deg at 30.70 N (fixed review)
		S.SolarDeclinationDeg = 20.0f;
		S.SunIlluminanceLux = 60000.0f;
		S.SunIntensity = 11.5f;             // legacy-equivalent value; only feeds the road-drying heat factor
		S.SunTemperatureK = 5800.0f;
		S.SunColor = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);
		S.SunSourceAngleDeg = 0.75f;
		S.SkyLightIntensity = 1.0f;
		S.SkyLightTint = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);
		S.LowerHemisphereBounceColor = FLinearColor(0.16f, 0.15f, 0.12f, 1.0f); // ALBEDO in PhysicalLux (dry grass/asphalt)
		S.bUseNativeAtmosphereDefaults = true;  // UE 5.3 CDO values; the four fields below mirror them for readability
		S.RayleighScatteringScale = 0.0331f;
		S.MieScatteringScale = 0.003996f;
		S.MieAnisotropy = 0.8f;
		S.AerialPerspectiveViewDistanceScale = 1.0f;
		S.FogDensity = 0.001f;
		S.FogStartDistance = 10000.0f;
		S.FogMaxOpacity = 0.35f;
		// Engine default inscattering colour. At EV100 ~13 its own contribution is ~0; fog colour comes from the atmosphere.
		S.FogInscatteringColor = FLinearColor(0.447f, 0.638f, 1.0f, 1.0f);
		S.SecondFogDensity = 0.0f;
		// v1.1 (2026-12-03) exposure policy, from the 2026-11-28/29 captures:
		//  - fixed EV100 14 was ~1 stop too dark on the arcade road and ~2.5 stops on the corridor: no single fixed EV
		//    matches the legacy look, because legacy brightness comes from per-scene auto exposure.
		//  - bounded auto [10.5, 15] metered 13.96 outdoors on the arcade road, where EV 13 matched legacy -> +1 EV bias.
		//  - leaving an interior flashed near-white for ~2 s -> faster dark-to-bright adaptation (SpeedUp 4 stops/s).
		// Gameplay = bounded auto; FixedExposureEV100 13 is the calibration reference (capture mode / tricity.exposure).
		// v1.2 (same day, after the Lumen-tier captures): on Lumen (player menu settings) +1 EV was ~1 stop too bright
		// (18% card 203 vs mid-grey ~118; road 1.6-1.8x legacy) -> -1 EV delta when Lumen GI is effective. Floor 10 left the
		// PG interior near-black (mean 0.03) -> floor 8 (the 2026-11-29 review needed EV 7-9 there).
		S.ExposureMode = ETricityExposureMode::AutoBounded;
		S.FixedExposureEV100 = 13.0f;
		S.ExposureCompensationEV = 1.0f;
		S.LumenExposureCompensationDeltaEV = -1.0f;
		S.AutoExposureMinEV100 = 8.0f;
		S.AutoExposureMaxEV100 = 14.5f;
		S.AutoExposureSpeedUp = 4.0f;
		S.AutoExposureSpeedDown = 1.5f;
		S.BloomIntensity = 0.1f;
		S.LocalExposureHighlightContrastScale = 1.0f;
		S.LocalExposureShadowContrastScale = 1.0f;
		S.LocalExposureDetailStrength = 1.0f;
		S.MotionBlurAmount = 0.0f;           // review captures only
		break;
	}
	return S;
}

// ============================================================================
// Decoupled Chaos Tyre-Friction Profiles
// ============================================================================
FTricityTyreFrictionProfile UTricityEnvironmentSubsystem::GetTractionProfileConfig(ETricitySurfaceTractionMode Mode)
{
	FTricityTyreFrictionProfile P;
	P.Mode = Mode;
	switch (Mode)
	{
	case ETricitySurfaceTractionMode::Dry:
		P.FrictionScale = 1.00f;
		P.SlipGraphScale = 1.00f;
		P.BrakeTorqueScale = 1.00f;
		P.HandbrakeTorqueScale = 1.00f;
		P.bEnableABS = false;
		P.bEnableTractionControl = false;
		P.Description = TEXT("Baseline dry asphalt grip (100% baseline Chaos wheel friction & brake torque).");
		break;

	case ETricitySurfaceTractionMode::Damp:
		P.FrictionScale = 0.55f;
		P.SlipGraphScale = 0.80f;
		P.BrakeTorqueScale = 0.78f;
		P.HandbrakeTorqueScale = 0.82f;
		P.bEnableABS = true;
		P.bEnableTractionControl = false;
		P.Description = TEXT("Damp/dewy asphalt: 45% reduced SportsCar peak friction multiplier (~1.65F/2.20R), ABS engaged.");
		break;

	case ETricitySurfaceTractionMode::Wet:
		P.FrictionScale = 0.30f;
		P.SlipGraphScale = 0.65f;
		P.BrakeTorqueScale = 0.60f;
		P.HandbrakeTorqueScale = 0.65f;
		P.bEnableABS = true;
		P.bEnableTractionControl = true;
		P.Description = TEXT("Wet monsoon asphalt: 70% reduced peak friction multiplier (~0.90F/1.20R), active ABS/TC modulation.");
		break;

	case ETricitySurfaceTractionMode::StandingWater:
		P.FrictionScale = 0.18f;
		P.SlipGraphScale = 0.48f;
		P.BrakeTorqueScale = 0.45f;
		P.HandbrakeTorqueScale = 0.50f;
		P.bEnableABS = true;
		P.bEnableTractionControl = true;
		P.Description = TEXT("Deep monsoon standing water / hydroplaning: 82% reduced peak friction (~0.54F/0.72R), extended ABS braking.");
		break;
	}
	return P;
}

// ============================================================================
// Solar Position Math (Mohali / Chandigarh: 30.7046 deg N)
// ============================================================================
FRotator UTricityEnvironmentSubsystem::ComputeTricitySunRotation(float TimeOfDayHours, float SolarDeclinationDeg)
{
	// Hour angle H: 0 deg at solar noon (12.0h), -15 deg/hr morning, +15 deg/hr afternoon
	const float HourAngleDeg = (TimeOfDayHours - 12.0f) * 15.0f;
	const float LatRad = FMath::DegreesToRadians(TricityLatitudeDeg);
	const float DecRad = FMath::DegreesToRadians(SolarDeclinationDeg);
	const float HRad = FMath::DegreesToRadians(HourAngleDeg);

	const float SinAlt = FMath::Clamp(
		FMath::Sin(LatRad) * FMath::Sin(DecRad) + FMath::Cos(LatRad) * FMath::Cos(DecRad) * FMath::Cos(HRad),
		-1.0f, 1.0f);
	const float AltRad = FMath::Asin(SinAlt);
	const float AltDeg = FMath::RadiansToDegrees(AltRad);

	// Azimuth measured clockwise from North: morning in East (90), noon in South (180), evening in West (270)
	const float CosAlt = FMath::Max(0.001f, FMath::Cos(AltRad));
	const float CosAz = FMath::Clamp(
		(FMath::Sin(DecRad) - FMath::Sin(LatRad) * SinAlt) / (FMath::Cos(LatRad) * CosAlt),
		-1.0f, 1.0f);
	float AzFromNorthDeg = FMath::RadiansToDegrees(FMath::Acos(CosAz));
	if (HourAngleDeg > 0.0f)
	{
		AzFromNorthDeg = 360.0f - AzFromNorthDeg;
	}

	// Tricity world frame: +X = East, +Y = South, -Y = North, +Z = Up.
	// A DirectionalLight shines ALONG its forward vector (+X when rot = 0).
	// If sun is at azimuth AzFromNorthDeg (0=N/-Y, 90=E/+X, 180=S/+Y, 270=W/-X),
	// light travels FROM sun TO ground => reverse horizontal direction (+180 deg), Pitch = -AltDeg.
	const float SunDirYawInUE = AzFromNorthDeg - 90.0f; // 0=East(+X), 90=South(+Y), -90=North(-Y), 180=West(-X)
	const float LightTravelYaw = FMath::UnwindDegrees(SunDirYawInUE + 180.0f);
	const float LightPitch = -FMath::Clamp(AltDeg, -15.0f, 85.0f);
	return FRotator(LightPitch, LightTravelYaw, 0.0f);
}

// ============================================================================
// String Helpers
// ============================================================================
FString UTricityEnvironmentSubsystem::GetPresetName(ETricityWeatherPreset Preset)
{
	switch (Preset)
	{
	case ETricityWeatherPreset::ClearSummerDay:    return TEXT("ClearSummerDay");
	case ETricityWeatherPreset::DrySummerHaze:     return TEXT("DrySummerHaze");
	case ETricityWeatherPreset::OvercastMonsoon:   return TEXT("OvercastMonsoon");
	case ETricityWeatherPreset::ActiveMonsoonRain: return TEXT("ActiveMonsoonRain");
	case ETricityWeatherPreset::WinterFog:         return TEXT("WinterFog");
	case ETricityWeatherPreset::GoldenHourEvening: return TEXT("GoldenHourEvening");
	case ETricityWeatherPreset::ClearNight:        return TEXT("ClearNight");
	case ETricityWeatherPreset::ExpPhysicalDaylight: return TEXT("ExpPhysicalDaylight");
	default:                                       return TEXT("ClearSummerDay");
	}
}

FString UTricityEnvironmentSubsystem::GetProfileName(ETricityEnvironmentProfile Profile)
{
	switch (Profile)
	{
	case ETricityEnvironmentProfile::WindowsMedium:    return TEXT("WindowsMedium");
	case ETricityEnvironmentProfile::WindowsHigh:      return TEXT("WindowsHigh");
	case ETricityEnvironmentProfile::WindowsCinematic: return TEXT("WindowsCinematic");
	case ETricityEnvironmentProfile::AndroidLow:       return TEXT("AndroidLow");
	default:                                           return TEXT("WindowsMedium");
	}
}

FString UTricityEnvironmentSubsystem::GetTractionModeName(ETricitySurfaceTractionMode Mode)
{
	switch (Mode)
	{
	case ETricitySurfaceTractionMode::Dry:           return TEXT("Dry");
	case ETricitySurfaceTractionMode::Damp:          return TEXT("Damp");
	case ETricitySurfaceTractionMode::Wet:           return TEXT("Wet");
	case ETricitySurfaceTractionMode::StandingWater: return TEXT("StandingWater");
	default:                                         return TEXT("Dry");
	}
}

bool UTricityEnvironmentSubsystem::ParsePresetName(const FString& Name, ETricityWeatherPreset& OutPreset)
{
	const FString S = Name.TrimStartAndEnd();
	if (S.Equals(TEXT("0")) || S.Equals(TEXT("ClearSummerDay"), ESearchCase::IgnoreCase) || S.Equals(TEXT("Clear"), ESearchCase::IgnoreCase))
	{
		OutPreset = ETricityWeatherPreset::ClearSummerDay;
		return true;
	}
	if (S.Equals(TEXT("1")) || S.Equals(TEXT("DrySummerHaze"), ESearchCase::IgnoreCase) || S.Equals(TEXT("Haze"), ESearchCase::IgnoreCase))
	{
		OutPreset = ETricityWeatherPreset::DrySummerHaze;
		return true;
	}
	if (S.Equals(TEXT("2")) || S.Equals(TEXT("OvercastMonsoon"), ESearchCase::IgnoreCase) || S.Equals(TEXT("Overcast"), ESearchCase::IgnoreCase))
	{
		OutPreset = ETricityWeatherPreset::OvercastMonsoon;
		return true;
	}
	if (S.Equals(TEXT("3")) || S.Equals(TEXT("ActiveMonsoonRain"), ESearchCase::IgnoreCase) || S.Equals(TEXT("Rain"), ESearchCase::IgnoreCase))
	{
		OutPreset = ETricityWeatherPreset::ActiveMonsoonRain;
		return true;
	}
	if (S.Equals(TEXT("4")) || S.Equals(TEXT("WinterFog"), ESearchCase::IgnoreCase) || S.Equals(TEXT("Fog"), ESearchCase::IgnoreCase))
	{
		OutPreset = ETricityWeatherPreset::WinterFog;
		return true;
	}
	if (S.Equals(TEXT("5")) || S.Equals(TEXT("GoldenHourEvening"), ESearchCase::IgnoreCase) || S.Equals(TEXT("GoldenHour"), ESearchCase::IgnoreCase) || S.Equals(TEXT("Evening"), ESearchCase::IgnoreCase))
	{
		OutPreset = ETricityWeatherPreset::GoldenHourEvening;
		return true;
	}
	if (S.Equals(TEXT("6")) || S.Equals(TEXT("ClearNight"), ESearchCase::IgnoreCase) || S.Equals(TEXT("Night"), ESearchCase::IgnoreCase))
	{
		OutPreset = ETricityWeatherPreset::ClearNight;
		return true;
	}
	// Experimental: full name only (no index / short alias) so nothing selects it by accident.
	if (S.Equals(TEXT("ExpPhysicalDaylight"), ESearchCase::IgnoreCase) || S.Equals(TEXT("PhysicalDaylightV1"), ESearchCase::IgnoreCase))
	{
		OutPreset = ETricityWeatherPreset::ExpPhysicalDaylight;
		return true;
	}
	return false;
}

bool UTricityEnvironmentSubsystem::ParseProfileName(const FString& Name, ETricityEnvironmentProfile& OutProfile)
{
	const FString S = Name.TrimStartAndEnd();
	if (S.Equals(TEXT("0")) || S.Equals(TEXT("WindowsMedium"), ESearchCase::IgnoreCase) || S.Equals(TEXT("Medium"), ESearchCase::IgnoreCase))
	{
		OutProfile = ETricityEnvironmentProfile::WindowsMedium;
		return true;
	}
	if (S.Equals(TEXT("1")) || S.Equals(TEXT("WindowsHigh"), ESearchCase::IgnoreCase) || S.Equals(TEXT("High"), ESearchCase::IgnoreCase))
	{
		OutProfile = ETricityEnvironmentProfile::WindowsHigh;
		return true;
	}
	if (S.Equals(TEXT("2")) || S.Equals(TEXT("WindowsCinematic"), ESearchCase::IgnoreCase) || S.Equals(TEXT("Cinematic"), ESearchCase::IgnoreCase))
	{
		OutProfile = ETricityEnvironmentProfile::WindowsCinematic;
		return true;
	}
	if (S.Equals(TEXT("3")) || S.Equals(TEXT("AndroidLow"), ESearchCase::IgnoreCase) || S.Equals(TEXT("Android"), ESearchCase::IgnoreCase))
	{
		OutProfile = ETricityEnvironmentProfile::AndroidLow;
		return true;
	}
	return false;
}

bool UTricityEnvironmentSubsystem::ParseTractionModeName(const FString& Name, ETricitySurfaceTractionMode& OutMode)
{
	const FString S = Name.TrimStartAndEnd();
	if (S.Equals(TEXT("Dry"), ESearchCase::IgnoreCase) || S.Equals(TEXT("0")))
	{
		OutMode = ETricitySurfaceTractionMode::Dry;
		return true;
	}
	if (S.Equals(TEXT("Damp"), ESearchCase::IgnoreCase) || S.Equals(TEXT("1")))
	{
		OutMode = ETricitySurfaceTractionMode::Damp;
		return true;
	}
	if (S.Equals(TEXT("Wet"), ESearchCase::IgnoreCase) || S.Equals(TEXT("2")))
	{
		OutMode = ETricitySurfaceTractionMode::Wet;
		return true;
	}
	if (S.Equals(TEXT("StandingWater"), ESearchCase::IgnoreCase) || S.Equals(TEXT("3")))
	{
		OutMode = ETricitySurfaceTractionMode::StandingWater;
		return true;
	}
	return false;
}

// ============================================================================
// Lifecycle
// ============================================================================
bool UTricityEnvironmentSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld();
}

TStatId UTricityEnvironmentSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTricityEnvironmentSubsystem, STATGROUP_Tickables);
}

void UTricityEnvironmentSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	WeatherRng.Initialize(1337);
	RegisterConsoleCommands();
	ScheduleCalibrationVerifyFromCommandLine(InWorld);   // 2026-12-01 headless lighting-calibration verification (CLI only)

	// 2026-11-28 runtime extraction on ANY map (director active or not; the activation guards below are unchanged):
	//   -TricityEnvDumpAfter=<seconds> [-TricityEnvDumpPath=<file.json>] [-TricityEnvDumpQuit]
	{
		float DumpAfterSec = 0.0f;
		if (FParse::Value(FCommandLine::Get(), TEXT("TricityEnvDumpAfter="), DumpAfterSec) && DumpAfterSec > 0.0f)
		{
			FString DumpPath;
			FParse::Value(FCommandLine::Get(), TEXT("TricityEnvDumpPath="), DumpPath);
			const bool bQuit = FParse::Param(FCommandLine::Get(), TEXT("TricityEnvDumpQuit"));
			// -TricityEnvDumpShot: viewport screenshot (no UI) next to the JSON, then the dump 2 s later.
			const bool bShot = FParse::Param(FCommandLine::Get(), TEXT("TricityEnvDumpShot")) && !DumpPath.IsEmpty();
			FTimerHandle Handle;
			InWorld.GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateWeakLambda(this, [this, DumpPath, bQuit, bShot]()
			{
				if (bShot)
				{
					FScreenshotRequest::RequestScreenshot(FPaths::ChangeExtension(DumpPath, TEXT("png")), false, false);
				}
				FTimerHandle Later;
				if (UWorld* W = GetWorld())
				{
					W->GetTimerManager().SetTimer(Later, FTimerDelegate::CreateWeakLambda(this, [this, DumpPath, bQuit]()
					{
						DumpRuntimeState(DumpPath);
						if (bQuit)
						{
							FPlatformMisc::RequestExit(false);
						}
					}), bShot ? 2.0f : 0.01f, false);
				}
			}), DumpAfterSec, false);
		}
	}

	const FString MapName = InWorld.GetMapName();
	bool bShouldAutoActivate = MapName.Contains(TEXT("Tricity_EnvironmentLab"), ESearchCase::IgnoreCase)
		|| MapName.Contains(TEXT("Tricity_SukhnaLake_Realism"), ESearchCase::IgnoreCase)
		|| FParse::Param(FCommandLine::Get(), TEXT("TricityEnvDirector"));
	// Map URL option from the start menu, e.g. LV_Tricity_FreeRoam_Arcade_Sukhna?M35Start=Amity82A?TricityWeather=Night
	const FString UrlWeather = InWorld.URL.GetOption(TEXT("TricityWeather="), TEXT(""));
	bShouldAutoActivate |= !UrlWeather.IsEmpty();
	{
		FString CliWeatherProbe;   // launcher .bat: -TricityWeather=Night on any map
		bShouldAutoActivate |= FParse::Value(FCommandLine::Get(), TEXT("TricityWeather="), CliWeatherProbe);
	}

	bShouldAutoActivate |= !GetMapLookPath().IsEmpty();

	if (!bShouldAutoActivate)
	{
		for (TActorIterator<AActor> It(&InWorld); It; ++It)
		{
			if (It->ActorHasTag(FName(TEXT("TricityEnvironmentDirector"))))
			{
				bShouldAutoActivate = true;
				break;
			}
		}
	}

	if (bShouldAutoActivate)
	{
		ActivateDirector();

		// Optional CLI overrides: -TricityWeather=<Preset> -TricityEnvProfile=<Profile> -TricityTraction=<Mode>
		FString CliProfile;
		if (FParse::Value(FCommandLine::Get(), TEXT("TricityEnvProfile="), CliProfile))
		{
			ETricityEnvironmentProfile ParsedProfile;
			if (ParseProfileName(CliProfile, ParsedProfile))
			{
				ApplyEnvironmentProfile(ParsedProfile);
			}
		}

		FString CliPreset = UrlWeather;
		if (!CliPreset.IsEmpty() || FParse::Value(FCommandLine::Get(), TEXT("TricityWeather="), CliPreset))
		{
			ETricityWeatherPreset ParsedPreset;
			if (ParsePresetName(CliPreset, ParsedPreset))
			{
				SetPresetImmediate(ParsedPreset);
			}
		}

		FString CliTraction;
		if (FParse::Value(FCommandLine::Get(), TEXT("TricityTraction="), CliTraction))
		{
			ETricitySurfaceTractionMode ParsedMode;
			if (ParseTractionModeName(CliTraction, ParsedMode))
			{
				SetSurfaceTractionMode(ParsedMode);
			}
		}
	}
}

void UTricityEnvironmentSubsystem::Deinitialize()
{
	ReconcileStreamedEnvironment(true);
	ReconcileSkyLightOwnership(true);
	// 2026-12-01 calibration preview: give level lights / foliage / PPV priority back and drop transient helpers.
	SetAdoptedLevelLightsHidden(false);
	ApplyFoliageTestMaterials(false);
	if (bOwnedPPVPriorityRaised && PostProcessVolume.IsValid()) { PostProcessVolume->Priority = SavedOwnedPPVPriority; bOwnedPPVPriorityRaised = false; }
	DestroyGreyCards();
	if (LuminairePoolActor.IsValid()) { LuminairePoolActor->Destroy(); }
	UnregisterConsoleCommands();
	if (RainComp.IsValid()) { RainComp->DestroyComponent(); }
	if (RainCurtainActor.IsValid()) { RainCurtainActor->Destroy(); }
	RainCurtainComps.Reset();
	if (RainLightAudioComp.IsValid()) { RainLightAudioComp->Stop(); RainLightAudioComp->DestroyComponent(); }
	if (RainHeavyAudioComp.IsValid()) { RainHeavyAudioComp->Stop(); RainHeavyAudioComp->DestroyComponent(); }
	if (WindAudioComp.IsValid()) { WindAudioComp->Stop(); WindAudioComp->DestroyComponent(); }
	for (auto& C : TyreSprayComps) { if (C.IsValid()) { C->DestroyComponent(); } }
	for (auto& M : TyreMistComps) { if (M.IsValid()) { M->DestroyComponent(); } }
	for (auto& S : HeadlightSpotComps) { if (S.IsValid()) { S->DestroyComponent(); } }
	for (auto& M : HeadlightConeComps) { if (M.IsValid()) { M->DestroyComponent(); } }
	TyreSprayComps.Reset();
	TyreMistComps.Reset();
	TyreMistMIDs.Reset();
	HeadlightSpotComps.Reset();
	HeadlightConeComps.Reset();
	HeadlightConeMIDs.Reset();
	Super::Deinitialize();
}

void UTricityEnvironmentSubsystem::ActivateDirector()
{
	if (bDirectorActive && bInitialized)
	{
		return;
	}
	bDirectorActive = true;
	bInitialized = true;

	DiscoverSceneActors();
	ReconcileSkyLightOwnership();
	ReconcileStreamedEnvironment();
	LoadAssetsAndPresets();
	SetPresetImmediate(ETricityWeatherPreset::ClearSummerDay);
	LoadSavedCalibrationOnActivate();   // applies only a calibration the user explicitly saved with "apply on start"

	UE_LOG(LogTricityEnv, Display, TEXT("[TricityEnv] Director activated on %s (Sun=%d Sky=%d Atmos=%d Cloud=%d Fog=%d PPV=%d MPC=%d RainFX=%d SprayFX=%d)"),
		GetWorld() ? *GetWorld()->GetMapName() : TEXT("?"),
		SunLight.IsValid(), SkyLight.IsValid(), SkyAtmosphere.IsValid(), VolumetricCloud.IsValid(),
		HeightFog.IsValid(), PostProcessVolume.IsValid(), EnvMPC != nullptr,
		RainSystemAsset != nullptr, TyreSpraySystemAsset != nullptr);
}

void UTricityEnvironmentSubsystem::ReconcileStreamedEnvironment(bool bRestoreOnly)
{
	UWorld* World = GetWorld();
	const bool bEnforce = !bRestoreOnly && World && bDirectorActive && !GetMapLookPath().IsEmpty()
		&& CVarSingleEnvironment.GetValueOnGameThread() != 0;
	if (!bEnforce)
	{
		for (const auto& P : SuppressedEnvironmentComponents) { if (P.Key.IsValid()) { P.Key->SetVisibility(P.Value); } }
		for (const auto& P : SuppressedUnboundVolumes) { if (P.Key.IsValid()) { P.Key->bEnabled = P.Value; } }
		SuppressedEnvironmentComponents.Reset(); SuppressedUnboundVolumes.Reset();
		return;
	}
	auto Suppress = [&](AActor* A, USceneComponent* C)
	{
		if (!C || A->GetLevel() == World->PersistentLevel || A->ActorHasTag(TEXT("TricityEnvOwner"))) { return; }
		if (!SuppressedEnvironmentComponents.Contains(C))
		{
			SuppressedEnvironmentComponents.Add(C, C->IsVisible());
			UE_LOG(LogTricityEnv, Display, TEXT("[TricityEnv] Suppressing streamed global environment %s (runtime only)"), *A->GetPathName());
		}
		C->SetVisibility(false);
	};
	for (TActorIterator<AExponentialHeightFog> It(World); It; ++It) { if (*It != HeightFog.Get()) { Suppress(*It, It->GetComponent()); } }
	for (TActorIterator<ASkyAtmosphere> It(World); It; ++It) { if (*It != SkyAtmosphere.Get()) { Suppress(*It, It->GetComponent()); } }
	for (TActorIterator<APostProcessVolume> It(World); It; ++It)
	{
		APostProcessVolume* P = *It;
		if (P == PostProcessVolume.Get() || !P->bUnbound || P->GetLevel() == World->PersistentLevel || P->ActorHasTag(TEXT("TricityEnvOwner"))) { continue; }
		if (!SuppressedUnboundVolumes.Contains(P)) { SuppressedUnboundVolumes.Add(P, P->bEnabled != 0); }
		P->bEnabled = false;
	}
	for (auto It = SuppressedEnvironmentComponents.CreateIterator(); It; ++It) { if (!It.Key().IsValid()) { It.RemoveCurrent(); } }
	for (auto It = SuppressedUnboundVolumes.CreateIterator(); It; ++It) { if (!It.Key().IsValid()) { It.RemoveCurrent(); } }
}

void UTricityEnvironmentSubsystem::ReconcileSkyLightOwnership(bool bRestoreOnly)
{
	UWorld* World = GetWorld();
	const bool bEnforce = !bRestoreOnly && World && bDirectorActive && CVarSingleSkyLight.GetValueOnGameThread() != 0;
	if (!bEnforce)
	{
		for (const auto& Pair : SuppressedSkyLights)
		{
			if (ASkyLight* A = Pair.Key.Get())
			{
				if (USkyLightComponent* C = A->GetLightComponent())
				{
					C->SetVisibility(Pair.Value.Key);
					C->SetRealTimeCaptureEnabled(Pair.Value.Value);
				}
			}
		}
		SuppressedSkyLights.Reset();
		return;
	}
	// Explicit ownership first, then the persistent level. Stable path tie-break avoids stream-order selection.
	ASkyLight* Owner = nullptr;
	int32 BestRank = -1;
	for (TActorIterator<ASkyLight> It(World); It; ++It)
	{
		ASkyLight* A = *It;
		const int32 Rank = (A->ActorHasTag(TEXT("TricityEnvOwner")) ? 2 : 0) + (A->GetLevel() == World->PersistentLevel ? 1 : 0);
		if (!Owner || Rank > BestRank || (Rank == BestRank && A->GetPathName() < Owner->GetPathName())) { Owner = A; BestRank = Rank; }
	}
	if (!Owner) { return; }
	if (const TPair<bool, bool>* Saved = SuppressedSkyLights.Find(Owner))
	{
		Owner->GetLightComponent()->SetVisibility(Saved->Key);
		Owner->GetLightComponent()->SetRealTimeCaptureEnabled(Saved->Value);
		SuppressedSkyLights.Remove(Owner);
	}
	if (SkyLight.Get() != Owner) { SkyLight = Owner; bSkyCaptureInvalid = true; bHasAppliedState = false; }
	TArray<FString>& Others = CompetingEnvActors.FindOrAdd(TEXT("SkyLight"));
	Others.Reset();
	for (TActorIterator<ASkyLight> It(World); It; ++It)
	{
		ASkyLight* A = *It;
		if (A == Owner) { continue; }
		Others.Add(A->GetPathName());
		USkyLightComponent* C = A->GetLightComponent();
		if (!C) { continue; }
		if (!SuppressedSkyLights.Contains(A))
		{
			SuppressedSkyLights.Add(A, TPair<bool, bool>(C->IsVisible(), C->bRealTimeCapture));
			UE_LOG(LogTricityEnv, Display, TEXT("[TricityEnv] Suppressing competing SkyLight %s; owner %s (runtime only)"), *A->GetPathName(), *Owner->GetPathName());
		}
		if (C->IsVisible()) { C->SetVisibility(false); }
		if (C->bRealTimeCapture) { C->SetRealTimeCaptureEnabled(false); }
	}
	for (auto It = SuppressedSkyLights.CreateIterator(); It; ++It) { if (!It.Key().IsValid()) { It.RemoveCurrent(); } }
}

void UTricityEnvironmentSubsystem::DiscoverSceneActors()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	// Ownership (2026-11-28): reuse the level's actors, never spawn duplicates. Selection is deterministic:
	// an actor tagged "TricityEnvOwner" wins; otherwise the pre-v2 rule (first found; for the sun, the
	// atmosphere sun light index 0 is preferred over the first). Every other actor of the same class is
	// recorded in CompetingEnvActors for the runtime dump and logged once - the director does not modify it.
	static const FName OwnerTag(TEXT("TricityEnvOwner"));
	CompetingEnvActors.Reset();

	auto PickOwned = [&](auto& OutWeak, auto ClassTag, const TCHAR* Key, auto&& Prefer)
	{
		using ActorT = typename TRemovePointer<decltype(ClassTag)>::Type;
		TArray<ActorT*> All;
		for (TActorIterator<ActorT> It(World); It; ++It) { All.Add(*It); }
		ActorT* Chosen = nullptr;
		for (ActorT* A : All) { if (A->ActorHasTag(OwnerTag)) { Chosen = A; break; } }
		if (!Chosen) { for (ActorT* A : All) { if (Prefer(A)) { Chosen = A; break; } } }
		if (!Chosen && All.Num() > 0) { Chosen = All[0]; }
		OutWeak = Chosen;
		TArray<FString>& Others = CompetingEnvActors.FindOrAdd(Key);
		for (ActorT* A : All) { if (A != Chosen) { Others.Add(A->GetPathName()); } }
		if (Others.Num() > 0)
		{
			UE_LOG(LogTricityEnv, Warning, TEXT("[TricityEnv] %d extra %s actor(s) not owned by the director (owned: %s). See tricity.envdump."),
				Others.Num(), Key, Chosen ? *Chosen->GetName() : TEXT("none"));
		}
	};
	auto NoPref = [](AActor*) { return false; };

	PickOwned(SunLight, static_cast<ADirectionalLight*>(nullptr), TEXT("DirectionalLight"), [](ADirectionalLight* L)
	{
		const UDirectionalLightComponent* C = Cast<UDirectionalLightComponent>(L->GetLightComponent());
		return C && C->IsUsedAsAtmosphereSunLight() && C->GetAtmosphereSunLightIndex() == 0;
	});
	PickOwned(SkyLight, static_cast<ASkyLight*>(nullptr), TEXT("SkyLight"), NoPref);
	PickOwned(SkyAtmosphere, static_cast<ASkyAtmosphere*>(nullptr), TEXT("SkyAtmosphere"), NoPref);
	PickOwned(VolumetricCloud, static_cast<AVolumetricCloud*>(nullptr), TEXT("VolumetricCloud"), NoPref);
	PickOwned(HeightFog, static_cast<AExponentialHeightFog*>(nullptr), TEXT("ExponentialHeightFog"), NoPref);

	// PPV: only UNBOUND volumes are candidates (bound ones, e.g. M37_ExposureFloor, are level art and left alone).
	{
		TArray<APostProcessVolume*> Unbound;
		APostProcessVolume* Tagged = nullptr;
		for (TActorIterator<APostProcessVolume> It(World); It; ++It)
		{
			if (!It->bUnbound) { continue; }
			Unbound.Add(*It);
			if (!Tagged && It->ActorHasTag(OwnerTag)) { Tagged = *It; }
		}
		APostProcessVolume* Chosen = Tagged ? Tagged : (Unbound.Num() > 0 ? Unbound[0] : nullptr);
		PostProcessVolume = Chosen;
		TArray<FString>& Others = CompetingEnvActors.FindOrAdd(TEXT("UnboundPostProcessVolume"));
		for (APostProcessVolume* P : Unbound) { if (P != Chosen) { Others.Add(P->GetPathName()); } }
		if (Others.Num() > 0)
		{
			UE_LOG(LogTricityEnv, Warning, TEXT("[TricityEnv] %d extra unbound PostProcessVolume(s); director drives %s (priority %.1f)."),
				Others.Num(), *Chosen->GetName(), Chosen->Priority);
		}
	}
	if (!PostProcessVolume.IsValid())
	{
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (APostProcessVolume* PPV = World->SpawnActor<APostProcessVolume>(FVector::ZeroVector, FRotator::ZeroRotator, SP))
		{
			PPV->bUnbound = true;
			PPV->Priority = 10.0f;
			PPV->Tags.AddUnique(OwnerTag);   // re-discovery finds this one instead of spawning a second
			PostProcessVolume = PPV;
			bSpawnedOwnPPV = true;
		}
	}
	bSkyCaptureInvalid = true;
	bHasAppliedState = false;
}

FTricityWeatherState UTricityEnvironmentSubsystem::ResolvePresetState(ETricityWeatherPreset Preset, const UTricityWeatherPresetDataAsset** OutDA) const
{
	const UTricityWeatherPresetDataAsset* DA = PresetAssets.FindRef(Preset);
	if (OutDA) { *OutDA = DA; }
	return DA ? DA->WeatherState : MakeBuiltinPresetState(Preset);
}

void UTricityEnvironmentSubsystem::LoadAssetsAndPresets()
{
	for (uint8 i = 0; i <= static_cast<uint8>(ETricityWeatherPreset::ExpPhysicalDaylight); ++i)
	{
		const ETricityWeatherPreset Preset = static_cast<ETricityWeatherPreset>(i);
		const FString Path = PresetAssetPath(Preset);
		if (Path.IsEmpty())
		{
			continue; // ClearNight: built-in only (unchanged behaviour)
		}
		// The experimental asset is optional; LOAD_Quiet avoids a warning when it was never created.
		const uint32 Flags = (Preset == ETricityWeatherPreset::ExpPhysicalDaylight) ? (LOAD_Quiet | LOAD_NoWarn) : LOAD_None;
		if (UTricityWeatherPresetDataAsset* DA = LoadObject<UTricityWeatherPresetDataAsset>(nullptr, *Path, nullptr, Flags))
		{
			PresetAssets.Add(Preset, DA);
		}
	}

	EnvMPC = LoadObject<UMaterialParameterCollection>(nullptr, EnvMpcPath);
	RainSystemAsset = LoadObject<UNiagaraSystem>(nullptr, RainNiagaraPath);
	TyreSpraySystemAsset = LoadObject<UNiagaraSystem>(nullptr, TyreSprayNiagaraPath);

	RainLightSound = LoadObject<USoundBase>(nullptr, RainLightAudioPath);
	RainHeavySound = LoadObject<USoundBase>(nullptr, RainHeavyAudioPath);
	WindLoopSound = LoadObject<USoundBase>(nullptr, WindLoopAudioPath);
	ThunderDistantSound = LoadObject<USoundBase>(nullptr, ThunderDistAudioPath);
	ThunderCloseSound = LoadObject<USoundBase>(nullptr, ThunderCloseAudioPath);

	// Bind dynamic material instance to VolumetricCloud so CloudCoverage/Density/Albedo blend smoothly
	if (VolumetricCloud.IsValid())
	{
		if (UVolumetricCloudComponent* CloudComp = VolumetricCloud->FindComponentByClass<UVolumetricCloudComponent>())
		{
			UMaterialInterface* BaseCloudMat = LoadObject<UMaterialInterface>(nullptr, EnvCloudMatPath);
			if (!BaseCloudMat)
			{
				BaseCloudMat = CloudComp->Material;
			}
			if (!BaseCloudMat)
			{
				BaseCloudMat = LoadObject<UMaterialInterface>(nullptr, EngineCloudMatPath);
			}
			if (BaseCloudMat)
			{
				CloudMID = UMaterialInstanceDynamic::Create(BaseCloudMat, this);
				if (CloudMID)
				{
					CloudComp->SetMaterial(CloudMID);
				}
			}
		}
	}
}

// ============================================================================
// Preset Transitions
// ============================================================================
void UTricityEnvironmentSubsystem::SetPresetImmediate(ETricityWeatherPreset Preset)
{
	if (!bDirectorActive)
	{
		ActivateDirector();
	}
	const UTricityWeatherPresetDataAsset* DA = nullptr;
	const FTricityWeatherState NewState = ResolvePresetState(Preset, &DA);
	ActivePresetSource = DA ? FString::Printf(TEXT("DataAsset:%s"), *DA->GetPathName()) : FString(TEXT("Builtin"));
	if (Preset != ETricityWeatherPreset::ClearNight) { LastDayPreset = Preset; }

	FromPreset = Preset;
	TargetPreset = Preset;
	FromState = NewState;
	TargetState = NewState;
	CurrentState = NewState;
	TransitionElapsedSec = 0.0f;
	TransitionDurationSec = 0.0f;
	bInTransition = false;

	if (!bSurfaceWetnessOverride)
	{
		CurrentRoadWetness = CurrentState.TargetRoadWetness;
		CurrentPuddleIntensity = CurrentState.TargetPuddleIntensity;
		CurrentVehicleWetness = FMath::Max(CurrentState.RainIntensity * 0.9f, CurrentState.TargetRoadWetness * 0.55f);
	}

	if (bLinkTractionToWeather)
	{
		const ETricitySurfaceTractionMode Recommended = DA
			? DA->RecommendedTractionMode
			: (Preset == ETricityWeatherPreset::ActiveMonsoonRain ? ETricitySurfaceTractionMode::Wet
				: (Preset == ETricityWeatherPreset::OvercastMonsoon ? ETricitySurfaceTractionMode::Damp : ETricitySurfaceTractionMode::Dry));
		SetSurfaceTractionMode(Recommended);
	}

	if (bCaptureMode)
	{
		RearmCapturePin();   // a new preset needs its own exposure pin
	}
	ApplyLightingAndAtmosphere(CurrentState, true);
	UpdateMaterialParameterCollection(ComposeEffectiveState(CurrentState), 0.0f);
	OnWeatherPresetChanged.Broadcast(Preset, 0.0f);
	NoteWeatherChangeDuringPreview(Preset);

	UE_LOG(LogTricityEnv, Display, TEXT("[TricityEnv] Preset IMMEDIATE -> %s [%s, schema %d, %s] (ToD=%.2fh Sun=%.1f Cloud=%.2f Fog=%.4f Rain=%.2f Wet=%.2f Puddle=%.2f Dust=%.2f EV100=[%.2f..%.2f])"),
		*GetPresetName(Preset), *ActivePresetSource, CurrentState.PresetSchemaVersion,
		CurrentState.CalibrationMode == ETricityLightingCalibration::PhysicalLux ? TEXT("PhysicalLux") : TEXT("LegacyArtistic"),
		CurrentState.TimeOfDayHours, CurrentState.GetDirectionalLightValue(), CurrentState.CloudCoverage,
		CurrentState.FogDensity, CurrentState.RainIntensity, CurrentRoadWetness, CurrentPuddleIntensity, CurrentState.SurfaceDust,
		CurrentState.GetEffectiveMinEV100(), CurrentState.GetEffectiveMaxEV100());
}

void UTricityEnvironmentSubsystem::TransitionToPreset(ETricityWeatherPreset Preset, float BlendDurationSeconds)
{
	if (!bDirectorActive)
	{
		ActivateDirector();
	}
	if (BlendDurationSeconds <= 0.05f)
	{
		SetPresetImmediate(Preset);
		return;
	}

	if (bCaptureMode)
	{
		// Deterministic capture: no blends, the new preset lands immediately.
		SetPresetImmediate(Preset);
		return;
	}
	const UTricityWeatherPresetDataAsset* DA = nullptr;
	if (Preset != ETricityWeatherPreset::ClearNight) { LastDayPreset = Preset; }
	FromPreset = TargetPreset;
	TargetPreset = Preset;
	FromState = CurrentState;
	TargetState = ResolvePresetState(Preset, &DA);
	ActivePresetSource = DA ? FString::Printf(TEXT("DataAsset:%s"), *DA->GetPathName()) : FString(TEXT("Builtin"));
	TransitionElapsedSec = 0.0f;
	TransitionDurationSec = BlendDurationSeconds;
	bInTransition = true;

	if (bLinkTractionToWeather && DA)
	{
		SetSurfaceTractionMode(DA->RecommendedTractionMode);
	}

	OnWeatherPresetChanged.Broadcast(Preset, BlendDurationSeconds);
	NoteWeatherChangeDuringPreview(Preset);
	UE_LOG(LogTricityEnv, Display, TEXT("[TricityEnv] Transitioning %s -> %s over %.1fs"),
		*GetPresetName(FromPreset), *GetPresetName(TargetPreset), BlendDurationSeconds);
}

void UTricityEnvironmentSubsystem::TransitionToDataAsset(const UTricityWeatherPresetDataAsset* PresetAsset, float BlendDurationSeconds)
{
	if (!PresetAsset)
	{
		return;
	}
	if (!bDirectorActive)
	{
		ActivateDirector();
	}
	FromPreset = TargetPreset;
	TargetPreset = PresetAsset->PresetId;
	FromState = CurrentState;
	TargetState = PresetAsset->WeatherState;
	ActivePresetSource = FString::Printf(TEXT("DataAsset:%s"), *PresetAsset->GetPathName());
	TransitionElapsedSec = 0.0f;
	TransitionDurationSec = bCaptureMode ? 0.0f : FMath::Max(0.0f, BlendDurationSeconds);
	bInTransition = (TransitionDurationSec > 0.05f);
	if (!bInTransition)
	{
		CurrentState = TargetState;
		ApplyLightingAndAtmosphere(CurrentState, true);
		UpdateMaterialParameterCollection(ComposeEffectiveState(CurrentState), 0.0f);
	}
	if (bLinkTractionToWeather)
	{
		SetSurfaceTractionMode(PresetAsset->RecommendedTractionMode);
	}
	OnWeatherPresetChanged.Broadcast(TargetPreset, TransitionDurationSec);
	NoteWeatherChangeDuringPreview(TargetPreset);
}

void UTricityEnvironmentSubsystem::SetTimeOfDay(float Hours0To24)
{
	const float Clamped = FMath::Fmod(FMath::Max(0.0f, Hours0To24), 24.0f);
	CurrentState.TimeOfDayHours = Clamped;
	TargetState.TimeOfDayHours = Clamped;
	ApplyLightingAndAtmosphere(CurrentState, true);
	UpdateMaterialParameterCollection(ComposeEffectiveState(CurrentState), 0.0f);
}

void UTricityEnvironmentSubsystem::SetTimeOfDayWithDayNight(float Hours0To24)
{
	if (!bDirectorActive)
	{
		ActivateDirector();
	}
	const float Hours = FMath::Fmod(FMath::Max(0.0f, Hours0To24), 24.0f);
	const bool bWantNight = IsNightHours(Hours);
	const bool bPresetIsNight = (TargetPreset == ETricityWeatherPreset::ClearNight);
	if (bWantNight && !bPresetIsNight)
	{
		SetPresetImmediate(ETricityWeatherPreset::ClearNight);
	}
	else if (!bWantNight && bPresetIsNight)
	{
		SetPresetImmediate(LastDayPreset);
	}
	SetTimeOfDay(Hours);
}

void UTricityEnvironmentSubsystem::SetSurfaceWetnessOverride(bool bEnableOverride, float RoadWetness01, float PuddleIntensity01)
{
	bSurfaceWetnessOverride = bEnableOverride;
	OverrideRoadWetness = FMath::Clamp(RoadWetness01, 0.0f, 1.0f);
	OverridePuddleIntensity = FMath::Clamp(PuddleIntensity01, 0.0f, 1.0f);
	if (bSurfaceWetnessOverride)
	{
		CurrentRoadWetness = OverrideRoadWetness;
		CurrentPuddleIntensity = OverridePuddleIntensity;
		UpdateMaterialParameterCollection(ComposeEffectiveState(CurrentState), 0.0f);
	}
}

void UTricityEnvironmentSubsystem::TriggerThunderStrike(bool bCloseStrike)
{
	LightningFlashIntensity = bCloseStrike ? 1.8f : 0.75f;
	UWorld* World = GetWorld();
	if (World && !IsRunningDedicatedServer())
	{
		USoundBase* Snd = bCloseStrike ? ThunderCloseSound.Get() : ThunderDistantSound.Get();
		if (Snd)
		{
			UGameplayStatics::PlaySound2D(World, Snd, bCloseStrike ? 0.95f : 0.60f, WeatherRng.FRandRange(0.92f, 1.08f));
		}
	}
}

// ============================================================================
// Separated Physical Traction Controller (Phase 5)
// ============================================================================
void UTricityEnvironmentSubsystem::SetSurfaceTractionMode(ETricitySurfaceTractionMode Mode)
{
	ActiveTractionMode = Mode;
	if (TrackedVehicle.IsValid())
	{
		if (UChaosWheeledVehicleMovementComponent* Mov = Cast<UChaosWheeledVehicleMovementComponent>(TrackedVehicle->GetVehicleMovementComponent()))
		{
			ApplyTractionProfileToVehicle(Mov, Mode);
		}
	}
	OnTractionModeChanged.Broadcast(Mode);
	UE_LOG(LogTricityEnv, Display, TEXT("[TricityEnv] Physical Traction Mode -> %s (Visual RoadWetness=%.2f unchanged)"),
		*GetTractionModeName(Mode), CurrentRoadWetness);
}

void UTricityEnvironmentSubsystem::ApplyTractionProfileToVehicle(UChaosWheeledVehicleMovementComponent* Mov, ETricitySurfaceTractionMode Mode)
{
	if (!Mov)
	{
		return;
	}
	const int32 NumWheels = Mov->Wheels.Num();
	if (NumWheels <= 0)
	{
		return;
	}

	// Capture dry baseline once before applying any profile so restoration is bit-exact.
	if (VehicleWheelBaselines.Num() != NumWheels)
	{
		VehicleWheelBaselines.SetNum(NumWheels);
		for (int32 i = 0; i < NumWheels; ++i)
		{
			if (const UChaosVehicleWheel* W = Mov->Wheels[i])
			{
				VehicleWheelBaselines[i].FrictionForceMultiplier = W->FrictionForceMultiplier;
				VehicleWheelBaselines[i].MaxBrakeTorque = W->MaxBrakeTorque;
				VehicleWheelBaselines[i].MaxHandbrakeTorque = W->MaxHandBrakeTorque;
				VehicleWheelBaselines[i].bABSEnabled = W->bABSEnabled;
				VehicleWheelBaselines[i].bTractionControlEnabled = W->bTractionControlEnabled;
			}
		}
	}

	const FTricityTyreFrictionProfile Prof = GetTractionProfileConfig(Mode);
	for (int32 i = 0; i < NumWheels; ++i)
	{
		const FTricityWheelBaseline& Base = VehicleWheelBaselines[i];
		const float TargetFriction = Base.FrictionForceMultiplier * Prof.FrictionScale;
		const float TargetBrake = Base.MaxBrakeTorque * Prof.BrakeTorqueScale;
		const float TargetHandbrake = Base.MaxHandbrakeTorque * Prof.HandbrakeTorqueScale;
		const bool bTargetABS = (Mode == ETricitySurfaceTractionMode::Dry) ? Base.bABSEnabled : Prof.bEnableABS;
		const bool bTargetTC = (Mode == ETricitySurfaceTractionMode::Dry) ? Base.bTractionControlEnabled : Prof.bEnableTractionControl;

		// Update the runtime-spawned UChaosVehicleWheel instance (never mutating CDO assets) so even
		// ResetVehicleState() -> OnCreatePhysicsState() preserves the active physical traction profile!
		if (UChaosVehicleWheel* W = Mov->Wheels[i])
		{
			W->FrictionForceMultiplier = TargetFriction;
			W->MaxBrakeTorque = TargetBrake;
			W->MaxHandBrakeTorque = TargetHandbrake;
			W->bABSEnabled = bTargetABS;
			W->bTractionControlEnabled = bTargetTC;
		}
		Mov->SetWheelFrictionMultiplier(i, TargetFriction);
		Mov->SetWheelSlipGraphMultiplier(i, Prof.SlipGraphScale);
		Mov->SetWheelMaxBrakeTorque(i, TargetBrake);
		Mov->SetWheelHandbrakeTorque(i, TargetHandbrake);
		Mov->SetABSEnabled(i, bTargetABS);
		Mov->SetTractionControlEnabled(i, bTargetTC);
	}
	LastAppliedTractionMode = Mode;
	bTractionAppliedOnce = true;
	UE_LOG(LogTricityEnv, Display, TEXT("[TricityEnv] Applied Chaos traction [%s] to %d wheels: Fric0=%.2f Brake0=%.0f ABS=%d TC=%d"),
		*GetTractionModeName(Mode), NumWheels,
		VehicleWheelBaselines[0].FrictionForceMultiplier * Prof.FrictionScale,
		VehicleWheelBaselines[0].MaxBrakeTorque * Prof.BrakeTorqueScale,
		(Mode == ETricitySurfaceTractionMode::Dry ? VehicleWheelBaselines[0].bABSEnabled : Prof.bEnableABS) ? 1 : 0,
		(Mode == ETricitySurfaceTractionMode::Dry ? VehicleWheelBaselines[0].bTractionControlEnabled : Prof.bEnableTractionControl) ? 1 : 0);
}

// ============================================================================
// Platform Profiles (Phase 7)
// ============================================================================
UTricityEnvironmentSubsystem::FProfileLightingQuality UTricityEnvironmentSubsystem::GetProfileLightingQuality(ETricityEnvironmentProfile Profile)
{
	// Same numbers as the pre-v2 inline ternaries; Medium stays a genuine non-Lumen/CSM baseline.
	FProfileLightingQuality Q;
	switch (Profile)
	{
	case ETricityEnvironmentProfile::AndroidLow:
		Q.SunShadowDistanceCm = 8000.0f;
		Q.SunShadowCascades = 2;
		Q.bContactShadows = false;
		Q.bVolumetricFog = false;
		break;
	case ETricityEnvironmentProfile::WindowsHigh:
		Q.bVolumetricFog = true;
		Q.VolumetricFogDistanceCm = 8000.0f;
		break;
	case ETricityEnvironmentProfile::WindowsCinematic:
		Q.bVolumetricFog = true;
		Q.VolumetricFogDistanceCm = 12000.0f;
		break;
	case ETricityEnvironmentProfile::WindowsMedium:
	default:
		break;
	}
	return Q;
}

void UTricityEnvironmentSubsystem::ApplyEnvironmentProfile(ETricityEnvironmentProfile Profile)
{
	ActiveProfile = Profile;
	// Real-time capture may toggle below: the static cubemap must be refreshed once afterwards.
	bSkyCaptureInvalid = true;
	bHasAppliedState = false;

	UWorld* World = GetWorld();
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	UAmityGraphicsSettingsSubsystem* Gfx = GI ? GI->GetSubsystem<UAmityGraphicsSettingsSubsystem>() : nullptr;

	switch (Profile)
	{
	case ETricityEnvironmentProfile::WindowsMedium:
		if (Gfx)
		{
			FAmityGraphicsConfig Cfg = UAmityGraphicsSettingsSubsystem::MakePresetConfig(EAmityGraphicsPreset::Medium);
			Cfg.ResolutionScalePct = 100;
			Cfg.GIMode = EAmityGIMode::Off;
			Cfg.bVirtualShadowMaps = false;
			Cfg.bVolumetricFog = false;
			Cfg.AAMode = EAmityAAMode::TAA;
			Cfg.ShadowQuality = 2;
			Cfg.TextureQuality = 2;
			Cfg.EffectsQuality = 1;
			Gfx->ApplyConfig(Cfg, false);
		}
		SetCVarInt(TEXT("r.VolumetricCloud"), 1);
		SetCVarFloat(TEXT("r.VolumetricCloud.ViewRaySampleMaxCount"), 48.0f);
		SetCVarInt(TEXT("r.SkyAtmosphere.AerialPerspectiveLUT.FastApplyOnOpaque"), 1);
		SetCVarInt(TEXT("r.ContactShadows"), 1);
		if (SkyLight.IsValid() && SkyLight->GetLightComponent())
		{
			SkyLight->GetLightComponent()->SetRealTimeCaptureEnabled(false);
		}
		if (HeightFog.IsValid() && HeightFog->GetComponent())
		{
			HeightFog->GetComponent()->SetVolumetricFog(false);
		}
		if (VolumetricCloud.IsValid())
		{
			VolumetricCloud->SetActorHiddenInGame(false);
		}
		break;

	case ETricityEnvironmentProfile::WindowsHigh:
		if (Gfx)
		{
			FAmityGraphicsConfig Cfg = UAmityGraphicsSettingsSubsystem::MakePresetConfig(EAmityGraphicsPreset::High);
			Cfg.ResolutionScalePct = 90;
			Cfg.GIMode = EAmityGIMode::Lumen;
			Cfg.bVirtualShadowMaps = true;
			Cfg.bVolumetricFog = true;
			Cfg.AAMode = EAmityAAMode::TSR;
			Cfg.ShadowQuality = 2;
			Cfg.TextureQuality = 2;
			Cfg.EffectsQuality = 2;
			Gfx->ApplyConfig(Cfg, false);
		}
		SetCVarInt(TEXT("r.VolumetricCloud"), 1);
		SetCVarFloat(TEXT("r.VolumetricCloud.ViewRaySampleMaxCount"), 96.0f);
		SetCVarInt(TEXT("r.VolumetricFog.GridPixelSize"), 8);
		SetCVarInt(TEXT("r.VolumetricFog.GridSizeZ"), 128);
		SetCVarInt(TEXT("r.ContactShadows"), 1);
		if (SkyLight.IsValid() && SkyLight->GetLightComponent())
		{
			SkyLight->GetLightComponent()->SetRealTimeCaptureEnabled(true);
		}
		if (HeightFog.IsValid() && HeightFog->GetComponent())
		{
			HeightFog->GetComponent()->SetVolumetricFog(true);
		}
		if (VolumetricCloud.IsValid())
		{
			VolumetricCloud->SetActorHiddenInGame(false);
		}
		break;

	case ETricityEnvironmentProfile::WindowsCinematic:
		if (Gfx)
		{
			FAmityGraphicsConfig Cfg = UAmityGraphicsSettingsSubsystem::MakePresetConfig(EAmityGraphicsPreset::Epic);
			Cfg.ResolutionScalePct = 100;
			Cfg.GIMode = EAmityGIMode::Lumen;
			Cfg.bVirtualShadowMaps = true;
			Cfg.bVolumetricFog = true;
			Cfg.AAMode = EAmityAAMode::TSR;
			Cfg.ShadowQuality = 3;
			Cfg.TextureQuality = 3;
			Cfg.EffectsQuality = 3;
			Gfx->ApplyConfig(Cfg, false);
		}
		SetCVarInt(TEXT("r.VolumetricCloud"), 1);
		SetCVarFloat(TEXT("r.VolumetricCloud.ViewRaySampleMaxCount"), 160.0f);
		SetCVarInt(TEXT("r.VolumetricFog.GridPixelSize"), 4);
		SetCVarInt(TEXT("r.VolumetricFog.GridSizeZ"), 128);
		SetCVarInt(TEXT("r.ContactShadows"), 1);
		if (SkyLight.IsValid() && SkyLight->GetLightComponent())
		{
			SkyLight->GetLightComponent()->SetRealTimeCaptureEnabled(true);
		}
		if (HeightFog.IsValid() && HeightFog->GetComponent())
		{
			HeightFog->GetComponent()->SetVolumetricFog(true);
		}
		if (VolumetricCloud.IsValid())
		{
			VolumetricCloud->SetActorHiddenInGame(false);
		}
		break;

	case ETricityEnvironmentProfile::AndroidLow:
		// Mobile-safe: NO Lumen, NO VSM, NO Volumetric Fog, NO Volumetric Clouds, FXAA, low shadow distance, low rain particle budget
		if (Gfx)
		{
			FAmityGraphicsConfig Cfg = UAmityGraphicsSettingsSubsystem::MakePresetConfig(EAmityGraphicsPreset::Low);
			Cfg.ResolutionScalePct = 75;
			Cfg.GIMode = EAmityGIMode::Off;
			Cfg.bVirtualShadowMaps = false;
			Cfg.bVolumetricFog = false;
			Cfg.AAMode = EAmityAAMode::FXAA;
			Cfg.ShadowQuality = 0;
			Cfg.ViewDistanceQuality = 0;
			Cfg.TextureQuality = 0;
			Cfg.PostProcessQuality = 0;
			Cfg.EffectsQuality = 0;
			Gfx->ApplyConfig(Cfg, false);
		}
		SetCVarInt(TEXT("r.VolumetricCloud"), 0);
		SetCVarInt(TEXT("r.VolumetricFog"), 0);
		SetCVarInt(TEXT("r.ContactShadows"), 0);
		SetCVarInt(TEXT("r.ReflectionMethod"), 0);
		if (SkyLight.IsValid() && SkyLight->GetLightComponent())
		{
			SkyLight->GetLightComponent()->SetRealTimeCaptureEnabled(false);
		}
		if (HeightFog.IsValid() && HeightFog->GetComponent())
		{
			HeightFog->GetComponent()->SetVolumetricFog(false);
		}
		if (VolumetricCloud.IsValid())
		{
			VolumetricCloud->SetActorHiddenInGame(true);
		}
		break;
	}

	ApplyLightingAndAtmosphere(CurrentState, true);
	// Guard against UE 5.3.2 LandscapeCulling LWC tile-origin sign bug on Medium/Low/Android presets (VSM=0 & Lumen=0)
	SetCVarInt(TEXT("landscape.EnableGPUCulling"), 0);
	UE_LOG(LogTricityEnv, Display, TEXT("[TricityEnv] Applied Environment Profile -> %s"), *GetProfileName(Profile));
}

// ============================================================================
// Tick Loop
// ============================================================================
void UTricityEnvironmentSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (bDirectorActive)
	{
		SkyOwnershipPollSeconds += DeltaTime;
		if (SkyOwnershipPollSeconds >= 1.0f) { SkyOwnershipPollSeconds = 0.0f; ReconcileSkyLightOwnership(); ReconcileStreamedEnvironment(); }
	}
	if (!bDirectorActive)
	{
		return;
	}

	const float ClampedDt = FMath::Clamp(DeltaTime, 0.0f, 0.25f);

	// 1. Preset interpolation
	bool bLightingDirty = false;
	if (bInTransition && TransitionDurationSec > 0.0f)
	{
		TransitionElapsedSec += ClampedDt;
		const float RawAlpha = FMath::Clamp(TransitionElapsedSec / TransitionDurationSec, 0.0f, 1.0f);
		const float SmoothAlpha = FMath::SmoothStep(0.0f, 1.0f, RawAlpha);
		CurrentState = FTricityWeatherState::Lerp(FromState, TargetState, SmoothAlpha);
		bLightingDirty = true;
		if (RawAlpha >= 1.0f)
		{
			bInTransition = false;
			CurrentState = TargetState;   // land exactly on the target (Lerp(…,1) already does; explicit for clarity)
			bSkyCaptureInvalid = true;    // final settled sky gets one capture even if the last step was below threshold
		}
	}

	// 2. Lightning decay
	if (LightningFlashIntensity > 0.001f)
	{
		LightningFlashIntensity = FMath::Max(0.0f, LightningFlashIntensity - ClampedDt * 4.5f);
		bLightingDirty = true;
	}

	if (SkyRecaptureCooldownSec > 0.0f)
	{
		SkyRecaptureCooldownSec -= ClampedDt;
	}

	// 2026-12-03: the GI tier can change without any preset change (graphics menu). Once a second, re-apply when it did,
	// so the Lumen exposure delta and the synthetic-bounce rule follow the tier the player actually runs.
	LumenPollAccumSec += ClampedDt;
	if (LumenPollAccumSec >= 1.0f)
	{
		LumenPollAccumSec = 0.0f;
		if (bHasAppliedState && IsLumenGIEffective() != LastAppliedLumenGI)
		{
			bSkyCaptureInvalid = true;   // lower-hemisphere bounce is baked into the static capture
			ApplyLightingAndAtmosphere(CurrentState, true);
			UE_LOG(LogTricityEnv, Display, TEXT("[TricityEnv] GI tier changed (Lumen=%d): exposure bias %.2f re-applied"),
				LastAppliedLumenGI ? 1 : 0, EffectiveExposureBias(ComposeEffectiveState(CurrentState)));
		}
	}

	if (bCaptureMode && CapturePinCountdownSec > 0.0f)
	{
		// 2026-12-03: pin only once auto exposure has STOPPED moving (was: a flat 2.5 s, which could pin mid-adaptation
		// after a large preset change). Sampled every 0.25 s; stable = < 0.03 EV change between two samples, after at
		// least 1 s. CapturePinCountdownSec is the hard cap (8 s) so a capture never waits forever.
		CapturePinCountdownSec -= ClampedDt;
		CapturePinElapsedSec += ClampedDt;
		CapturePinSampleAccumSec += ClampedDt;
		bool bStable = false;
		if (CapturePinSampleAccumSec >= 0.25f)
		{
			CapturePinSampleAccumSec = 0.0f;
			const float Exposure = ReadEyeAdaptationExposure();
			if (Exposure > 0.0f)
			{
				const float Log2Exp = FMath::Log2(Exposure);
				bStable = CapturePinElapsedSec >= 1.0f && CapturePinHasLast && FMath::Abs(Log2Exp - CapturePinLastLog2) < 0.03f;
				CapturePinLastLog2 = Log2Exp;
				CapturePinHasLast = true;
			}
		}
		if (bStable || CapturePinCountdownSec <= 0.0f)
		{
			CapturePinCountdownSec = -1.0f;
			UE_LOG(LogTricityEnv, Display, TEXT("[TricityEnv] Capture mode: auto exposure %s after %.2f s"),
				bStable ? TEXT("settled") : TEXT("did NOT settle (8 s cap)"), CapturePinElapsedSec);
			PinMeasuredExposure();
		}
	}

	if (bLightingDirty || bSkyRecaptureRequested)
	{
		// 2026-11-28: recapture is no longer forced every dirty frame (a lightning decay used to call RecaptureSky()
		// every frame because !bInTransition was true). ApplyLightingAndAtmosphere now recaptures only when the sky's
		// appearance changed significantly AND the cooldown allows; flash-only changes are SkyLight intensity only.
		ApplyLightingAndAtmosphere(CurrentState, false);
	}

	// 2026-12-01: lighting consumers (MPC time of day for emissive lamps, headlights, street lamps) read the EFFECTIVE
	// state (calibration preview overlay applied); wetness / rain / audio keep reading the weather state.
	const FTricityWeatherState EffState = ComposeEffectiveState(CurrentState);

	// 3. Rainwater accumulation & drying
	UpdateSurfaceWetnessSimulation(CurrentState, ClampedDt);

	// 4. Global Material Parameter Collection
	UpdateMaterialParameterCollection(EffState, ClampedDt);

	// 5. Camera-local Niagara rain
	UpdateCameraRainFX(CurrentState, ClampedDt);

	// 6. Vehicle tyre spray, wet clearcoat, headlights/fog interaction & Chaos traction
	UpdateVehicleWeatherAndTraction(EffState, ClampedDt);

	// 7. Rain / Wind / Thunder audio
	UpdateWeatherAudio(CurrentState, ClampedDt);

	// 8. Night street lamps (directional luminaire pool, or the legacy point pool when tricity.light.lampmode 0)
	UpdateNightLampPool(EffState, ClampedDt);
}

// ============================================================================
// Night street-lamp pool (2026-11-28)
// ============================================================================
void UTricityEnvironmentSubsystem::UpdateNightLampPool(const FTricityWeatherState& S, float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const bool bNight = IsNightHours(S.TimeOfDayHours);
	const bool bAndroid = (ActiveProfile == ETricityEnvironmentProfile::AndroidLow) || PLATFORM_ANDROID;
	const int32 PoolSize = bAndroid ? 6 : 20;

	// 2026-12-01: directional luminaires (spots at the verified lens positions) replace this point pool; the two are
	// never stacked. tricity.light.lampmode 0 returns to this legacy pool for A/B (level lamp lights left as authored).
	if (UseDirectionalLuminaires())
	{
		for (auto& L : LampPool) { if (L.IsValid()) { L->SetVisibility(false); } }
		UpdateStreetLuminaires(S, DeltaTime, false);
		return;
	}
	HideLuminairePool();
	SetAdoptedLevelLightsHidden(false);

	if (!bNight)
	{
		for (auto& L : LampPool) { if (L.IsValid()) { L->SetVisibility(false); } }
		return;
	}

	if (!bLampsGathered)
	{
		bLampsGathered = true;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			TArray<UStaticMeshComponent*> Comps;
			It->GetComponents<UStaticMeshComponent>(Comps);
			for (UStaticMeshComponent* C : Comps)
			{
				const UStaticMesh* SM = C ? C->GetStaticMesh() : nullptr;
				if (!SM || !SM->GetName().Contains(TEXT("Lamp")))
				{
					continue;
				}
				const float HeadZ = SM->GetBounds().Origin.Z + SM->GetBounds().BoxExtent.Z;
				if (UInstancedStaticMeshComponent* ISM = Cast<UInstancedStaticMeshComponent>(C))
				{
					const int32 N = ISM->GetInstanceCount();
					for (int32 i = 0; i < N; ++i)
					{
						FTransform T;
						if (ISM->GetInstanceTransform(i, T, true))
						{
							LampHeadPositions.Add(T.TransformPosition(FVector(0.0, 0.0, HeadZ * 0.94)));
						}
					}
				}
				else
				{
					LampHeadPositions.Add(C->GetComponentTransform().TransformPosition(FVector(0.0, 0.0, HeadZ * 0.94)));
				}
			}
		}
		UE_LOG(LogTricityEnv, Display, TEXT("[TricityEnv] Night lamp pool: %d lamp heads found, pool %d lights"), LampHeadPositions.Num(), PoolSize);
	}

	if (!LampPoolActor.IsValid())
	{
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SP.ObjectFlags |= RF_Transient;
		AActor* A = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, SP);
		if (!A)
		{
			return;
		}
		USceneComponent* Root = NewObject<USceneComponent>(A, TEXT("LampPoolRoot"));
		A->SetRootComponent(Root);
		Root->SetMobility(EComponentMobility::Movable);
		Root->RegisterComponent();
		LampPoolActor = A;
		LampPool.Reset();
		for (int32 i = 0; i < PoolSize; ++i)
		{
			UPointLightComponent* L = NewObject<UPointLightComponent>(A);
			L->SetMobility(EComponentMobility::Movable);
			L->SetupAttachment(Root);
			L->SetIntensityUnits(ELightUnits::Candelas);
			L->SetIntensity(650.0f);
			L->SetAttenuationRadius(2600.0f);
			L->SetLightColor(FLinearColor(1.0f, 0.74f, 0.42f));
			L->SetCastShadows(false);
			L->SetSourceRadius(25.0f);
			L->SetVisibility(false);
			L->RegisterComponent();
			LampPool.Add(L);
		}
		LampPoolUpdateAccum = 1.0f;
	}

	LampPoolUpdateAccum += DeltaTime;
	if (LampPoolUpdateAccum < 0.4f || LampHeadPositions.Num() == 0)
	{
		return;
	}
	LampPoolUpdateAccum = 0.0f;

	FVector ViewLoc = FVector::ZeroVector;
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		if (PC->PlayerCameraManager)
		{
			ViewLoc = PC->PlayerCameraManager->GetCameraLocation();
		}
		else if (APawn* P = PC->GetPawn())
		{
			ViewLoc = P->GetActorLocation();
		}
	}
	// nearest lamp heads to the viewer (partial selection; a few thousand lamps at most)
	TArray<TPair<double, int32>> Near;
	Near.Reserve(LampHeadPositions.Num());
	for (int32 i = 0; i < LampHeadPositions.Num(); ++i)
	{
		const double D2 = FVector::DistSquared(LampHeadPositions[i], ViewLoc);
		if (D2 < FMath::Square(12000.0))
		{
			Near.Emplace(D2, i);
		}
	}
	Near.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
	for (int32 k = 0; k < LampPool.Num(); ++k)
	{
		UPointLightComponent* L = LampPool[k].Get();
		if (!L)
		{
			continue;
		}
		if (k < Near.Num())
		{
			L->SetWorldLocation(LampHeadPositions[Near[k].Value]);
			L->SetVisibility(true);
		}
		else
		{
			L->SetVisibility(false);
		}
	}
}

// ============================================================================
// Apply Lighting, SkyAtmosphere, VolumetricCloud, Fog, PostProcess
// ============================================================================
void UTricityEnvironmentSubsystem::ApplyLightingAndAtmosphere(const FTricityWeatherState& WeatherS, bool bForceSkyRecapture)
{
	// 2026-12-01: the calibration preview overlay (if on) replaces the lighting fields; identity otherwise.
	const FTricityWeatherState S = ComposeEffectiveState(WeatherS);
	// bForceSkyRecapture (2026-11-28 meaning): bypass the recapture COOLDOWN. A recapture still needs a significant
	// sky change (or an explicit invalidation/request); re-applying an identical state never recaptures.
	const bool bLumenGI = IsLumenGIEffective();
	LastAppliedLumenGI = bLumenGI;
	const uint32 Flags = (bExposureOverride ? 1u : 0u) | (bNativeAtmosphereOverride ? 2u : 0u) | (bCaptureMode ? 4u : 0u)
		| (IsCalibOverlayApplied() ? 8u : 0u) | (bLumenGI ? 16u : 0u);
	const uint32 OverrideHash = HashCombine(HashCombine(Flags + 1u, GetTypeHash(ExposureOverrideEV100)),
		HashCombine(GetTypeHash(CalibRevision), GetTypeHash(GetCalibSunAzimuthOffsetDeg())));
	const bool bUnchanged = bHasAppliedState
		&& LastAppliedProfile == ActiveProfile
		&& FMath::IsNearlyEqual(LastAppliedFlash, LightningFlashIntensity)
		&& LastAppliedOverrideHash == OverrideHash
		&& FTricityWeatherState::StaticStruct()->CompareScriptStruct(&LastAppliedState, &S, PPF_None);
	const bool bCapturePending = bSkyCaptureInvalid || bSkyRecaptureRequested;
	if (bUnchanged && !bCapturePending)
	{
		++LightingApplySkipped;
		return;
	}
	const bool bWrite = !bUnchanged;
	const FProfileLightingQuality Q = GetProfileLightingQuality(ActiveProfile);
	const bool bPhysical = (S.CalibrationMode == ETricityLightingCalibration::PhysicalLux);
	// At night the DirectionalLight is the moon: mirror the solar position by 12 h so it lights from above
	const float LightHours = IsNightHours(S.TimeOfDayHours) ? FMath::Fmod(S.TimeOfDayHours + 12.0f, 24.0f) : S.TimeOfDayHours;
	FRotator SunRot = ComputeTricitySunRotation(LightHours, S.SolarDeclinationDeg);
	SunRot.Yaw += GetCalibSunAzimuthOffsetDeg();   // calibration preview only (0 otherwise)
	{
		FRotator ManualRot;
		if (GetCalibManualSunRotation(ManualRot)) { SunRot = ManualRot; }   // daylight review: manual mode replaces geographic
	}

	// 1. DirectionalLight (Sun)
	if (bWrite && SunLight.IsValid())
	{
		SunLight->SetActorRotation(SunRot);
		if (UDirectionalLightComponent* DLC = Cast<UDirectionalLightComponent>(SunLight->GetLightComponent()))
		{
			// Legacy: artist value (<= 50). Physical: lux. Never rescaled between the two.
			DLC->SetIntensity(S.GetDirectionalLightValue());
			DLC->SetUseTemperature(true);
			DLC->SetTemperature(S.SunTemperatureK);
			DLC->SetLightColor(S.SunColor);
			DLC->LightSourceAngle = S.SunSourceAngleDeg;
			DLC->ContactShadowLength = Q.bContactShadows ? S.ContactShadowLength : 0.0f;
			DLC->bCastCloudShadows = false; // Avoid dark cloud-deck projection blacking out the lab road during controlled comparison
			DLC->DynamicShadowDistanceMovableLight = Q.SunShadowDistanceCm;
			DLC->DynamicShadowCascades = Q.SunShadowCascades;
			DLC->MarkRenderStateDirty();
		}
	}

	// 2. SkyAtmosphere (native UE 5.3 defaults = the component CDO, when requested by the preset or the A/B override)
	const bool bNativeAtmos = S.bUseNativeAtmosphereDefaults || bNativeAtmosphereOverride;
	if (bWrite && SkyAtmosphere.IsValid())
	{
		if (USkyAtmosphereComponent* SAC = SkyAtmosphere->FindComponentByClass<USkyAtmosphereComponent>())
		{
			const USkyAtmosphereComponent* Native = GetDefault<USkyAtmosphereComponent>();
			SAC->SetRayleighScatteringScale(bNativeAtmos ? Native->RayleighScatteringScale : S.RayleighScatteringScale);
			SAC->SetMieScatteringScale(bNativeAtmos ? Native->MieScatteringScale : S.MieScatteringScale);
			SAC->SetMieAnisotropy(bNativeAtmos ? Native->MieAnisotropy : S.MieAnisotropy);
			SAC->SetAerialPespectiveViewDistanceScale(bNativeAtmos ? Native->AerialPespectiveViewDistanceScale : S.AerialPerspectiveViewDistanceScale);
		}
	}

	// 3. SkyLight (with optional transient lightning flash boost). Intensity/tint scale the captured cubemap and need
	// no recapture; the lower hemisphere is baked into the capture and is part of the significance test below.
	if (bWrite && SkyLight.IsValid())
	{
		if (USkyLightComponent* SLC = SkyLight->GetLightComponent())
		{
			const float FlashBoost = 1.0f + LightningFlashIntensity * 1.4f;
			SLC->SetIntensity(S.SkyLightIntensity * FlashBoost);
			SLC->SetLightColor(S.SkyLightTint);
			SLC->bLowerHemisphereIsBlack = true;
			// 2026-12-03: physical + Lumen GI -> Lumen supplies the ground bounce; the synthetic albedo bounce would count it twice.
			SLC->LowerHemisphereColor = (bPhysical && bLumenGI) ? FLinearColor::Black : LowerHemisphereRadiance(S);
		}
	}

	// 4. VolumetricCloud (calibrated to UE 5.3 m_SimpleVolumetricCloud_Inst defaults: ExtinctionScale=0.05, BaseNoiseExp=15, Wind=(1,1,0))
	if (bWrite && VolumetricCloud.IsValid() && ActiveProfile != ETricityEnvironmentProfile::AndroidLow)
	{
		if (UVolumetricCloudComponent* VCC = VolumetricCloud->FindComponentByClass<UVolumetricCloudComponent>())
		{
			VCC->SetLayerBottomAltitude(S.CloudLayerBottomKm);
			VCC->SetLayerHeight(S.CloudLayerHeightKm);
			if (CloudMID)
			{
				const float Cov = FMath::Clamp(S.CloudCoverage, 0.0f, 1.0f);
				// Lower BaseNoiseExp smoothly expands natural wispy clouds to lush overcast without blocky WeatherTexture clipping
				const float BaseExp = FMath::Lerp(22.0f, 3.2f, Cov);
				const float ExtScale = FMath::Lerp(0.025f, 0.11f, FMath::Clamp(S.CloudDensity / 3.0f, 0.0f, 1.0f));
				CloudMID->SetScalarParameterValue(FName(TEXT("ErosionNewMin")), 0.0f);
				CloudMID->SetScalarParameterValue(FName(TEXT("BaseNoiseExp")), BaseExp);
				CloudMID->SetScalarParameterValue(FName(TEXT("ExtinctionScale")), ExtScale);
				CloudMID->SetVectorParameterValue(FName(TEXT("Albedo")), S.CloudAlbedoTint);
				const float WindRad = FMath::DegreesToRadians(S.WindDirectionDeg);
				// Capture mode freezes cloud drift so same-camera captures are comparable frame to frame.
				const float WindSpeed = bCaptureMode ? 0.0f : (0.6f + S.WindIntensity * 2.2f);
				CloudMID->SetVectorParameterValue(FName(TEXT("WindVector")),
					FLinearColor(FMath::Cos(WindRad) * WindSpeed, FMath::Sin(WindRad) * WindSpeed, 0.0f, 0.0f));
			}
		}
	}

	// 5. ExponentialHeightFog
	if (bWrite && HeightFog.IsValid())
	{
		// Keep fog actor anchored at ground level Z = 0 so FogDensity & HeightFalloff are physically calibrated
		const FVector FogLoc = HeightFog->GetActorLocation();
		if (FMath::Abs(FogLoc.Z) > 100.0f)
		{
			HeightFog->SetActorLocation(FVector(FogLoc.X, FogLoc.Y, 0.0f));
		}
		if (UExponentialHeightFogComponent* HFC = HeightFog->GetComponent())
		{
			HFC->SetFogDensity(S.FogDensity);
			HFC->SetFogHeightFalloff(S.FogHeightFalloff);
			HFC->SetStartDistance(S.FogStartDistance);
			HFC->SetFogMaxOpacity(S.FogMaxOpacity);
			HFC->SetFogInscatteringColor(S.FogInscatteringColor);

			FExponentialHeightFogData Second;
			Second.FogDensity = S.SecondFogDensity;
			Second.FogHeightFalloff = S.SecondFogHeightFalloff;
			Second.FogHeightOffset = 0.0f;
			HFC->SetSecondFogData(Second);

			HFC->SetVolumetricFog(Q.bVolumetricFog);
			HFC->SetVolumetricFogExtinctionScale(S.VolumetricFogExtinctionScale);
			HFC->SetVolumetricFogScatteringDistribution(0.55f);
			HFC->SetVolumetricFogDistance(Q.VolumetricFogDistanceCm);
		}
	}

	// 6. PostProcessVolume — exposure policy (bounded auto, fixed EV100, or runtime pin) + Local Exposure + Bloom.
	// The histogram method is kept in every mode; "fixed" is min == max, which ExtendDefaultLuminanceRange=True
	// (DefaultEngine.ini) makes an EV100 value. Pre-v2 presets resolve to exactly the old min/max/bias/speeds.
	if (bWrite && PostProcessVolume.IsValid())
	{
		float MinEV = S.GetEffectiveMinEV100();
		float MaxEV = S.GetEffectiveMaxEV100();
		if (bExposureOverride)
		{
			MinEV = MaxEV = ExposureOverrideEV100;
		}
		FPostProcessSettings& PP = PostProcessVolume->Settings;
		PP.bOverride_AutoExposureMethod = true;
		PP.AutoExposureMethod = EAutoExposureMethod::AEM_Histogram;
		PP.bOverride_AutoExposureMinBrightness = true;
		PP.AutoExposureMinBrightness = MinEV;
		PP.bOverride_AutoExposureMaxBrightness = true;
		PP.AutoExposureMaxBrightness = MaxEV;
		PP.bOverride_AutoExposureBias = true;
		PP.AutoExposureBias = EffectiveExposureBias(S);
		PP.bOverride_AutoExposureSpeedUp = true;
		PP.AutoExposureSpeedUp = S.AutoExposureSpeedUp;
		PP.bOverride_AutoExposureSpeedDown = true;
		PP.AutoExposureSpeedDown = S.AutoExposureSpeedDown;
		PP.bOverride_BloomIntensity = true;
		PP.BloomIntensity = S.BloomIntensity;
		PP.bOverride_LocalExposureHighlightContrastScale = true;
		PP.LocalExposureHighlightContrastScale = S.LocalExposureHighlightContrastScale;
		PP.bOverride_LocalExposureShadowContrastScale = true;
		PP.LocalExposureShadowContrastScale = S.LocalExposureShadowContrastScale;
		PP.bOverride_LocalExposureDetailStrength = true;
		PP.LocalExposureDetailStrength = S.LocalExposureDetailStrength;
		// Motion blur is only touched by v2 presets that ask for it; the level's own setting is restored afterwards.
		if (S.MotionBlurAmount >= 0.0f)
		{
			if (!bDirectorOwnsMotionBlur)
			{
				bSavedMotionBlurOverride = PP.bOverride_MotionBlurAmount;
				SavedMotionBlurAmount = PP.MotionBlurAmount;
				bDirectorOwnsMotionBlur = true;
			}
			PP.bOverride_MotionBlurAmount = true;
			PP.MotionBlurAmount = S.MotionBlurAmount;
		}
		else if (bDirectorOwnsMotionBlur)
		{
			PP.bOverride_MotionBlurAmount = bSavedMotionBlurOverride;
			PP.MotionBlurAmount = SavedMotionBlurAmount;
			bDirectorOwnsMotionBlur = false;
		}
	}

	if (bWrite)
	{
		EnforceExposureOwnership();   // 2026-12-01: preview raises the owned PPV above competing exposure volumes (restored after)
		LastAppliedState = S;
		LastAppliedProfile = ActiveProfile;
		LastAppliedFlash = LightningFlashIntensity;
		LastAppliedOverrideHash = OverrideHash;
		bHasAppliedState = true;
		++LightingApplyCount;
	}

	// 7. Controlled SkyLight recapture: static-capture sky lights only, significant change or explicit request,
	// rate-limited by SkyRecaptureCooldownSec (bypassed by bForceSkyRecapture). Never per frame.
	USkyLightComponent* SLC = SkyLight.IsValid() ? SkyLight->GetLightComponent() : nullptr;
	// The component flag alone is not enough: scalability (r.SkyLight.RealTimeReflectionCapture=0 on Medium) can leave
	// the flag set while the light is really running from a static cubemap, which then needs these recaptures.
	// tricity.env.legacyskygate 1 restores the old (flag-only) gate, for before/after review captures only.
	static const IConsoleVariable* LegacySkyGate = IConsoleManager::Get().RegisterConsoleVariable(
		TEXT("tricity.env.legacyskygate"), 0, TEXT("Review only: skip sky recapture whenever the real-time FLAG is set (pre-2026-11-29 behaviour)"));
	// registered on first lighting apply: set it from a running session (not -ExecCmds)
	if (!SLC || ((LegacySkyGate && LegacySkyGate->GetInt() != 0) ? !!SLC->bRealTimeCapture : SLC->IsRealTimeCaptureEnabled()))
	{
		bSkyCaptureInvalid = false;
		bSkyRecaptureRequested = false;
		return;
	}
	const bool bWantCapture = bSkyCaptureInvalid || bSkyRecaptureRequested || SkyCaptureIsStale(S, SunRot);
	if (!bWantCapture)
	{
		return;
	}
	if (SkyRecaptureCooldownSec > 0.0f && !bForceSkyRecapture)
	{
		bSkyRecaptureRequested = true;   // Tick retries once the cooldown expires
		++SkyRecapturesSkipped;
		return;
	}
	SLC->RecaptureSky();
	++SkyRecaptureCount;
	SkyRecaptureCooldownSec = 1.5f;
	LastCaptureState = S;
	LastCaptureSunRot = SunRot;
	bSkyCaptureInvalid = false;
	bSkyRecaptureRequested = false;
}

bool UTricityEnvironmentSubsystem::SkyCaptureIsStale(const FTricityWeatherState& S, const FRotator& SunRot) const
{
	const FTricityWeatherState& L = LastCaptureState;
	if (S.CalibrationMode != L.CalibrationMode || S.bUseNativeAtmosphereDefaults != L.bUseNativeAtmosphereDefaults)
	{
		return true;
	}
	if (FMath::RadiansToDegrees(SunRot.Quaternion().AngularDistance(LastCaptureSunRot.Quaternion())) > 0.75f) { return true; }
	if (RelChanged(S.GetDirectionalLightValue(), L.GetDirectionalLightValue(), 0.05f, 0.01f)) { return true; }
	if (FMath::Abs(S.SunTemperatureK - L.SunTemperatureK) > 50.0f || ColorChanged(S.SunColor, L.SunColor, 0.02f)) { return true; }
	if (RelChanged(S.RayleighScatteringScale, L.RayleighScatteringScale, 0.03f, 1.0e-4f)
		|| RelChanged(S.MieScatteringScale, L.MieScatteringScale, 0.03f, 1.0e-4f)
		|| FMath::Abs(S.MieAnisotropy - L.MieAnisotropy) > 0.01f
		|| FMath::Abs(S.AerialPerspectiveViewDistanceScale - L.AerialPerspectiveViewDistanceScale) > 0.05f) { return true; }
	if (FMath::Abs(S.CloudCoverage - L.CloudCoverage) > 0.03f || RelChanged(S.CloudDensity, L.CloudDensity, 0.05f, 0.01f)
		|| ColorChanged(S.CloudAlbedoTint, L.CloudAlbedoTint, 0.03f)
		|| FMath::Abs(S.CloudLayerBottomKm - L.CloudLayerBottomKm) > 0.2f || FMath::Abs(S.CloudLayerHeightKm - L.CloudLayerHeightKm) > 0.2f) { return true; }
	if (RelChanged(S.FogDensity, L.FogDensity, 0.10f, 2.0e-4f) || FMath::Abs(S.FogMaxOpacity - L.FogMaxOpacity) > 0.03f
		|| ColorChanged(S.FogInscatteringColor, L.FogInscatteringColor, 0.03f)) { return true; }
	const FLinearColor LH = LowerHemisphereRadiance(S);
	const FLinearColor LL = LowerHemisphereRadiance(L);
	if (RelChanged(LH.R, LL.R, 0.05f, 1.0e-3f) || RelChanged(LH.G, LL.G, 0.05f, 1.0e-3f) || RelChanged(LH.B, LL.B, 0.05f, 1.0e-3f)) { return true; }
	return false;
}

// ============================================================================
// Rainwater Accumulation & Drying Simulation
// ============================================================================
void UTricityEnvironmentSubsystem::UpdateSurfaceWetnessSimulation(const FTricityWeatherState& S, float DeltaTime)
{
	if (bSurfaceWetnessOverride)
	{
		CurrentRoadWetness = OverrideRoadWetness;
		CurrentPuddleIntensity = OverridePuddleIntensity;
		return;
	}

	if (S.RainIntensity > 0.02f)
	{
		// Accumulate wetness rapidly while raining; puddles fill once road film reaches saturation threshold
		const float WetTarget = FMath::Max(S.TargetRoadWetness, FMath::Clamp(S.RainIntensity * 1.15f, 0.0f, 1.0f));
		CurrentRoadWetness = FMath::FInterpConstantTo(CurrentRoadWetness, WetTarget, DeltaTime, S.WetnessAccumulationRate * (0.4f + S.RainIntensity));
		if (CurrentRoadWetness > 0.30f)
		{
			const float PuddleTarget = FMath::Max(S.TargetPuddleIntensity, FMath::Clamp((S.RainIntensity - 0.1f) * 1.1f, 0.0f, 1.0f));
			CurrentPuddleIntensity = FMath::FInterpConstantTo(CurrentPuddleIntensity, PuddleTarget, DeltaTime, S.WetnessAccumulationRate * 0.72f);
		}
		CurrentVehicleWetness = FMath::FInterpConstantTo(CurrentVehicleWetness, FMath::Clamp(S.RainIntensity * 1.1f, 0.0f, 1.0f), DeltaTime, S.WetnessAccumulationRate * 1.25f);
	}
	else
	{
		// Dry smoothly toward preset target wetness (warmer sun & stronger wind dry asphalt faster; puddles linger longer)
		const float SunHeatFactor = FMath::Clamp(S.SunIntensity / 10.0f, 0.25f, 1.6f);
		const float WindFactor = 1.0f + S.WindIntensity * 0.6f;
		const float DryRate = S.WetnessDryingRate * SunHeatFactor * WindFactor;
		CurrentRoadWetness = FMath::FInterpConstantTo(CurrentRoadWetness, S.TargetRoadWetness, DeltaTime, DryRate);
		CurrentPuddleIntensity = FMath::FInterpConstantTo(CurrentPuddleIntensity, S.TargetPuddleIntensity, DeltaTime, DryRate * 0.55f);
		CurrentVehicleWetness = FMath::FInterpConstantTo(CurrentVehicleWetness, S.TargetRoadWetness * 0.45f, DeltaTime, DryRate * 1.4f);
	}
}

// ============================================================================
// Global Material Parameter Collection Update
// ============================================================================
void UTricityEnvironmentSubsystem::UpdateMaterialParameterCollection(const FTricityWeatherState& S, float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || !EnvMPC)
	{
		return;
	}
	UMaterialParameterCollectionInstance* Inst = World->GetParameterCollectionInstance(EnvMPC);
	if (!Inst)
	{
		return;
	}

	RainRippleTime += DeltaTime * (0.5f + S.RainIntensity * 2.5f);
	const bool bAndroidLow = (ActiveProfile == ETricityEnvironmentProfile::AndroidLow);

	Inst->SetScalarParameterValue(FName(TEXT("RoadWetness")), CurrentRoadWetness);
	Inst->SetScalarParameterValue(FName(TEXT("PuddleIntensity")), bAndroidLow ? CurrentPuddleIntensity * 0.5f : CurrentPuddleIntensity);
	Inst->SetScalarParameterValue(FName(TEXT("RainIntensity")), bAndroidLow ? 0.0f : S.RainIntensity);
	Inst->SetScalarParameterValue(FName(TEXT("RainRippleTime")), RainRippleTime);
	Inst->SetScalarParameterValue(FName(TEXT("WindIntensity")), S.WindIntensity);
	Inst->SetScalarParameterValue(FName(TEXT("SurfaceDust")), S.SurfaceDust * (1.0f - FMath::Clamp(CurrentRoadWetness * 1.5f, 0.0f, 1.0f)));
	Inst->SetScalarParameterValue(FName(TEXT("CloudCoverage")), S.CloudCoverage);
	Inst->SetScalarParameterValue(FName(TEXT("CloudDensity")), S.CloudDensity);
	Inst->SetScalarParameterValue(FName(TEXT("TimeOfDayNormalized")), S.TimeOfDayHours / 24.0f);
	Inst->SetScalarParameterValue(FName(TEXT("VehicleWetness")), CurrentVehicleWetness);
	Inst->SetScalarParameterValue(FName(TEXT("FogHeadlightScatter")), S.HeadlightFogScatteringBoost);

	const float WindRad = FMath::DegreesToRadians(S.WindDirectionDeg);
	Inst->SetVectorParameterValue(FName(TEXT("WindDirection")), FLinearColor(FMath::Cos(WindRad), FMath::Sin(WindRad), 0.0f, S.WindIntensity));
	Inst->SetVectorParameterValue(FName(TEXT("SunColor")), S.SunColor);
	Inst->SetVectorParameterValue(FName(TEXT("DustTintColor")), FLinearColor(0.56f, 0.47f, 0.34f, 1.0f));
	Inst->SetVectorParameterValue(FName(TEXT("PuddleTintColor")), FLinearColor(0.05f, 0.06f, 0.07f, 1.0f));
}

// ============================================================================
// Camera-Local Niagara Rain
// ============================================================================
void UTricityEnvironmentSubsystem::UpdateCameraRainFX(const FTricityWeatherState& S, float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || IsRunningDedicatedServer())
	{
		return;
	}

	const bool bWantRain = (S.RainIntensity > 0.02f);
	if (!bWantRain)
	{
		if (RainComp.IsValid() && RainComp->IsActive())
		{
			RainComp->Deactivate();
			RainComp->SetVisibility(false);
		}
		for (auto& C : RainCurtainComps)
		{
			if (C.IsValid()) { C->SetVisibility(false); }
		}
		return;
	}

	FVector CamLoc = FVector::ZeroVector;
	FRotator CamRot = FRotator::ZeroRotator;
	FVector LeadVel = FVector::ZeroVector;
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		if (PC->PlayerCameraManager)
		{
			CamLoc = PC->PlayerCameraManager->GetCameraLocation();
			CamRot = PC->PlayerCameraManager->GetCameraRotation();
		}
		if (APawn* P = PC->GetPawn())
		{
			LeadVel = P->GetVelocity();
		}
	}

	// 1. Camera-local multi-shell translucent rain curtains (near 4m + far 9m cylinders) driven by MPC RainIntensity & Wind
	if (!RainCurtainActor.IsValid())
	{
		UMaterialInterface* CurtainMat = LoadObject<UMaterialInterface>(nullptr, RainCurtainMatPath);
		UStaticMesh* CylMesh = LoadObject<UStaticMesh>(nullptr, CylinderMeshPath);
		if (CurtainMat && CylMesh)
		{
			FActorSpawnParameters SP;
			SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (AActor* A = World->SpawnActor<AActor>(AActor::StaticClass(), CamLoc, FRotator::ZeroRotator, SP))
			{
				USceneComponent* Root = NewObject<USceneComponent>(A);
				Root->RegisterComponent();
				A->SetRootComponent(Root);
				const float Radii[2] = { 9.5f, 20.0f };
				for (int32 i = 0; i < 2; ++i)
				{
					UStaticMeshComponent* Shell = NewObject<UStaticMeshComponent>(A);
					Shell->SetupAttachment(Root);
					Shell->SetStaticMesh(CylMesh);
					Shell->SetMaterial(0, CurtainMat);
					Shell->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					Shell->SetCastShadow(false);
					Shell->SetRelativeScale3D(FVector(Radii[i], Radii[i], 14.0f));
					Shell->SetRelativeRotation(FRotator(0.0f, i * 47.0f, 0.0f));
					Shell->RegisterComponent();
					RainCurtainComps.Add(Shell);
				}
				RainCurtainActor = A;
			}
		}
	}
	if (RainCurtainActor.IsValid())
	{
		// Tilt slightly with wind so falling monsoon rain streaks slant naturally
		const float TiltDeg = 6.0f + S.WindIntensity * 10.0f;
		RainCurtainActor->SetActorLocationAndRotation(CamLoc + FVector(0.0f, 0.0f, 50.0f), FRotator(TiltDeg, CamRot.Yaw, 0.0f));
		for (int32 i = 0; i < RainCurtainComps.Num(); ++i)
		{
			if (UStaticMeshComponent* Shell = RainCurtainComps[i].Get())
			{
				const bool bShow = (ActiveProfile != ETricityEnvironmentProfile::AndroidLow || i == 0);
				Shell->SetVisibility(bShow);
			}
		}
	}

	// 2. Camera-local Niagara droplet burst positioned low around the road/car plane (not high in the sky)
	if (RainSystemAsset && ActiveProfile != ETricityEnvironmentProfile::AndroidLow)
	{
		const FVector Forward = FRotator(0.0f, CamRot.Yaw, 0.0f).Vector();
		const FVector VolumeCenter = CamLoc + Forward * 650.0f + LeadVel * 0.15f - FVector(0.0f, 0.0f, 120.0f);
		if (!RainComp.IsValid())
		{
			RainComp = UNiagaraFunctionLibrary::SpawnSystemAtLocation(World, RainSystemAsset, VolumeCenter, FRotator::ZeroRotator, FVector(2.5f, 2.5f, 1.5f), false, true);
		}
		if (RainComp.IsValid())
		{
			RainComp->SetWorldLocation(VolumeCenter);
			if (!RainComp->IsActive())
			{
				RainComp->Activate(false);
				RainComp->SetVisibility(true);
			}
			const float ProfileScale = (ActiveProfile == ETricityEnvironmentProfile::WindowsMedium ? 0.65f : 1.0f);
			const float SpawnRate = FMath::Lerp(80.0f, 2200.0f, S.RainIntensity) * ProfileScale;
			const float WindRad = FMath::DegreesToRadians(S.WindDirectionDeg);
			const FVector WindVec(FMath::Cos(WindRad) * S.WindIntensity * 450.0f, FMath::Sin(WindRad) * S.WindIntensity * 450.0f, -1350.0f - S.RainIntensity * 450.0f);
			RainComp->SetVariableFloat(FName(TEXT("User.RainRate")), SpawnRate);
			RainComp->SetVariableFloat(FName(TEXT("User.RainIntensity")), S.RainIntensity);
			RainComp->SetVariableVec3(FName(TEXT("User.WindVelocity")), WindVec);
		}
	}
}

// ============================================================================
// Vehicle Weather: Tyre Spray, Surface Wetness, Headlights + Fog, Chaos Traction
// ============================================================================
void UTricityEnvironmentSubsystem::UpdateVehicleWeatherAndTraction(const FTricityWeatherState& S, float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Track active player vehicle (or first AWheeledVehiclePawn in world)
	if (!TrackedVehicle.IsValid())
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			TrackedVehicle = Cast<AWheeledVehiclePawn>(PC->GetPawn());
		}
		if (!TrackedVehicle.IsValid())
		{
			for (TActorIterator<AWheeledVehiclePawn> It(World); It; ++It)
			{
				TrackedVehicle = *It;
				break;
			}
		}
		bVehicleSetupComplete = false;
		bTractionAppliedOnce = false;
		VehicleWheelBaselines.Reset();
	}

	AWheeledVehiclePawn* Car = TrackedVehicle.Get();
	if (!Car)
	{
		return;
	}

	UChaosWheeledVehicleMovementComponent* Mov = Cast<UChaosWheeledVehicleMovementComponent>(Car->GetVehicleMovementComponent());
	USkeletalMeshComponent* CarMesh = Car->GetMesh();

	// One-time non-destructive runtime attachment on the vehicle instance
	if (!bVehicleSetupComplete && CarMesh)
	{
		bVehicleSetupComplete = true;

		// 1. Dynamic Material Instance on body slot 0 for emissive headlights + wet clearcoat response
		if (UMaterialInterface* BodyMat = CarMesh->GetMaterial(0))
		{
			VehicleBodyMID = CarMesh->CreateDynamicMaterialInstance(0, BodyMat);
		}

		// 2. Left & Right headlight SpotLights + lightweight fog beam cones (works on BOTH VolFog and Medium/Android!)
		const FVector HeadlightOffsets[2] = { FVector(215.0f, -72.0f, 68.0f), FVector(215.0f, 72.0f, 68.0f) };
		UMaterialInterface* ConeMat = LoadObject<UMaterialInterface>(nullptr, HeadlightConeMatPath);
		UStaticMesh* ConeMesh = LoadObject<UStaticMesh>(nullptr, ConeMeshPath);

		for (int32 i = 0; i < 2; ++i)
		{
			USpotLightComponent* Spot = NewObject<USpotLightComponent>(Car);
			if (Spot)
			{
				Spot->SetupAttachment(CarMesh);
				Spot->SetRelativeLocation(HeadlightOffsets[i]);
				Spot->SetRelativeRotation(FRotator(-6.5f, 0.0f, 0.0f));
				Spot->SetIntensityUnits(ELightUnits::Candelas);
				Spot->SetIntensity(0.0f);
				Spot->SetLightColor(FLinearColor(1.0f, 0.94f, 0.84f));
				Spot->SetAttenuationRadius(6500.0f);
				Spot->SetInnerConeAngle(16.0f);
				Spot->SetOuterConeAngle(34.0f);
				Spot->SetCastShadows(false); // Keep headlight cost ultra-lean (<0.15ms)
				Spot->VolumetricScatteringIntensity = 0.0f;
				Spot->RegisterComponent();
				HeadlightSpotComps.Add(Spot);
			}

			if (ConeMesh && ConeMat)
			{
				UStaticMeshComponent* Cone = NewObject<UStaticMeshComponent>(Car);
				if (Cone)
				{
					Cone->SetupAttachment(CarMesh);
					// Engine BasicShapes/Cone points +Z with height 100cm, base radius 50cm; rotate +86 pitch so apex starts at headlight and widens forward (+X)
					Cone->SetRelativeLocation(HeadlightOffsets[i] + FVector(520.0f, 0.0f, -38.0f));
					Cone->SetRelativeRotation(FRotator(86.0f, 0.0f, 0.0f));
					Cone->SetRelativeScale3D(FVector(1.8f, 1.8f, 10.5f));
					Cone->SetStaticMesh(ConeMesh);
					Cone->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					Cone->SetCastShadow(false);
					UMaterialInstanceDynamic* ConeMID = UMaterialInstanceDynamic::Create(ConeMat, Car);
					Cone->SetMaterial(0, ConeMID);
					Cone->SetVisibility(false);
					Cone->RegisterComponent();
					HeadlightConeComps.Add(Cone);
					HeadlightConeMIDs.Add(ConeMID);
				}
			}
		}

		// 3. Rear-left & rear-right tyre spray Niagara emitters + sleek rooster-tail mist plumes behind rear wheels
		const FVector RearWheelOffsets[2] = { FVector(-195.0f, -86.0f, 28.0f), FVector(-195.0f, 86.0f, 28.0f) };
		UMaterialInterface* SprayMistMat = LoadObject<UMaterialInterface>(nullptr, TyreSprayMatPath);
		for (int32 i = 0; i < 2; ++i)
		{
			if (TyreSpraySystemAsset)
			{
				UNiagaraComponent* Spray = UNiagaraFunctionLibrary::SpawnSystemAttached(
					TyreSpraySystemAsset, CarMesh, NAME_None, RearWheelOffsets[i], FRotator(0.0f, 180.0f, 0.0f),
					EAttachLocation::KeepRelativeOffset, false, false);
				if (Spray)
				{
					Spray->SetRelativeScale3D(FVector(0.10f));
					Spray->SetVisibility(false);
					TyreSprayComps.Add(Spray);
				}
			}
			if (ConeMesh && SprayMistMat)
			{
				UStaticMeshComponent* Mist = NewObject<UStaticMeshComponent>(Car);
				if (Mist)
				{
					Mist->SetupAttachment(CarMesh);
					Mist->SetRelativeLocation(RearWheelOffsets[i] + FVector(-95.0f, 0.0f, 12.0f));
					Mist->SetRelativeRotation(FRotator(-80.0f, 0.0f, 0.0f));
					Mist->SetRelativeScale3D(FVector(0.48f, 0.36f, 1.5f));
					Mist->SetStaticMesh(ConeMesh);
					Mist->SetCollisionEnabled(ECollisionEnabled::NoCollision);
					Mist->SetCastShadow(false);
					UMaterialInstanceDynamic* MistMID = UMaterialInstanceDynamic::Create(SprayMistMat, Car);
					Mist->SetMaterial(0, MistMID);
					Mist->SetVisibility(false);
					Mist->RegisterComponent();
					TyreMistComps.Add(Mist);
					TyreMistMIDs.Add(MistMID);
				}
			}
		}
	}

	// Apply Chaos physical traction profile ONLY via explicit ActiveTractionMode
	if (Mov && (!bTractionAppliedOnce || LastAppliedTractionMode != ActiveTractionMode))
	{
		ApplyTractionProfileToVehicle(Mov, ActiveTractionMode);
	}

	const float SpeedKph = Mov ? FMath::Abs(Mov->GetForwardSpeed()) * 0.036f : 0.0f;

	// Update headlights + fog interaction (calibrated automotive beam intensity so fog scatter never clips to white)
	const bool bHeadlightsOn = (S.HeadlightIntensityMultiplier > 0.05f);
	const bool bUseVolFog = (ActiveProfile == ETricityEnvironmentProfile::WindowsHigh || ActiveProfile == ETricityEnvironmentProfile::WindowsCinematic);
	const float SpotCandelas = bHeadlightsOn ? (260.0f * S.HeadlightIntensityMultiplier) : 0.0f;

	for (auto& SpotPtr : HeadlightSpotComps)
	{
		if (USpotLightComponent* Spot = SpotPtr.Get())
		{
			Spot->SetVisibility(bHeadlightsOn);
			Spot->SetIntensity(SpotCandelas);
			Spot->SetAttenuationRadius(5200.0f);
			Spot->SetInnerConeAngle(12.0f);
			Spot->SetOuterConeAngle(26.0f);
			Spot->VolumetricScatteringIntensity = bUseVolFog ? FMath::Clamp(S.HeadlightFogScatteringBoost * 0.55f, 0.0f, 2.8f) : 0.0f;
		}
	}

	// Translucent twin headlight fog cones (clear twin beams in fog/rain/evening, crisp on Medium & Android)
	const float FogScatterFactor = FMath::Clamp(S.FogDensity * 24.0f + S.RainIntensity * 0.45f + 0.18f, 0.0f, 1.0f);
	const float ConeOpacity = bHeadlightsOn ? FMath::Clamp(FogScatterFactor * (bUseVolFog ? 0.11f : 0.22f) * S.HeadlightIntensityMultiplier * 0.55f, 0.0f, 0.24f) : 0.0f;
	for (int32 i = 0; i < HeadlightConeComps.Num(); ++i)
	{
		if (UStaticMeshComponent* Cone = HeadlightConeComps[i].Get())
		{
			const bool bShowCone = (ConeOpacity > 0.01f);
			Cone->SetVisibility(bShowCone);
			if (bShowCone && HeadlightConeMIDs.IsValidIndex(i) && HeadlightConeMIDs[i].IsValid())
			{
				HeadlightConeMIDs[i]->SetScalarParameterValue(FName(TEXT("BeamOpacity")), ConeOpacity);
				HeadlightConeMIDs[i]->SetVectorParameterValue(FName(TEXT("BeamColor")), FLinearColor(1.0f, 0.93f, 0.80f, 1.0f));
			}
		}
	}

	// Update vehicle body material: emissive headlight lenses + subtle wet metallic sheen
	if (VehicleBodyMID.IsValid())
	{
		VehicleBodyMID->SetScalarParameterValue(FName(TEXT("HeadlightPower")), bHeadlightsOn ? (8.0f * S.HeadlightIntensityMultiplier) : 0.0f);
		VehicleBodyMID->SetScalarParameterValue(FName(TEXT("MetalPaintMetallic")), FMath::Lerp(0.75f, 0.96f, CurrentVehicleWetness));
	}

	// Update vehicle tyre spray ONLY on genuinely wet roads (RoadWetness > 0.45) proportional to Speed * Wetness * Puddles
	const float WetExcess = FMath::Clamp((CurrentRoadWetness - 0.45f) / 0.55f, 0.0f, 1.0f);
	const float WetSprayStrength = FMath::Clamp((SpeedKph - 12.0f) / 42.0f, 0.0f, 1.0f)
		* WetExcess * (0.45f + 0.55f * CurrentPuddleIntensity);
	const bool bSprayActive = (WetSprayStrength > 0.05f);
	const bool bHeavyNiagaraSpray = (CurrentRoadWetness > 0.65f && WetSprayStrength > 0.12f);
	const float SprayProfileScale = (ActiveProfile == ETricityEnvironmentProfile::AndroidLow) ? 0.25f : 1.0f;

	for (auto& SprayPtr : TyreSprayComps)
	{
		if (UNiagaraComponent* Spray = SprayPtr.Get())
		{
			if (bHeavyNiagaraSpray)
			{
				if (!Spray->IsActive())
				{
					Spray->Activate(false);
					Spray->SetVisibility(true);
				}
				// Compact wheel-width Niagara spray plume behind rear tyre (never eclipses chassis)
				Spray->SetRelativeScale3D(FVector(0.08f + WetSprayStrength * 0.10f));
				Spray->SetVariableFloat(FName(TEXT("User.SprayRate")), FMath::Lerp(15.0f, 180.0f, WetSprayStrength) * SprayProfileScale);
				Spray->SetVariableFloat(FName(TEXT("User.SpraySpeed")), 180.0f + SpeedKph * 12.0f);
				Spray->SetVariableFloat(FName(TEXT("User.SprayOpacity")), FMath::Clamp(0.15f + WetSprayStrength * 0.40f, 0.0f, 0.55f));
			}
			else if (Spray->IsActive())
			{
				Spray->Deactivate();
				Spray->SetVisibility(false);
			}
		}
	}
	for (int32 i = 0; i < TyreMistComps.Num(); ++i)
	{
		if (UStaticMeshComponent* Mist = TyreMistComps[i].Get())
		{
			Mist->SetVisibility(bSprayActive);
			if (bSprayActive)
			{
				const float LScale = 1.1f + WetSprayStrength * 1.4f;
				Mist->SetRelativeScale3D(FVector(0.42f + WetSprayStrength * 0.24f, 0.34f + WetSprayStrength * 0.20f, LScale));
				if (TyreMistMIDs.IsValidIndex(i) && TyreMistMIDs[i].IsValid())
				{
					TyreMistMIDs[i]->SetScalarParameterValue(FName(TEXT("SprayOpacity")), FMath::Clamp(WetSprayStrength * 0.36f, 0.0f, 0.38f));
				}
			}
		}
	}
}

// ============================================================================
// Weather Audio (Rain, Wind, Thunder)
// ============================================================================
void UTricityEnvironmentSubsystem::UpdateWeatherAudio(const FTricityWeatherState& S, float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || IsRunningDedicatedServer() || FParse::Param(FCommandLine::Get(), TEXT("nosound")))
	{
		return;
	}

	auto UpdateLoop = [&](TWeakObjectPtr<UAudioComponent>& Comp, USoundBase* Sound, float TargetVol, float Pitch)
	{
		if (!Sound)
		{
			return;
		}
		if (TargetVol > 0.01f)
		{
			if (!Comp.IsValid())
			{
				Comp = UGameplayStatics::SpawnSound2D(World, Sound, TargetVol, Pitch, 0.0f, nullptr, false, false);
			}
			if (Comp.IsValid())
			{
				if (!Comp->IsPlaying())
				{
					Comp->Play();
				}
				Comp->SetVolumeMultiplier(TargetVol);
				Comp->SetPitchMultiplier(Pitch);
			}
		}
		else if (Comp.IsValid() && Comp->IsPlaying())
		{
			Comp->Stop();
		}
	};

	const float LightRainVol = S.RainAudioVolume * FMath::Clamp(S.RainIntensity * 2.0f, 0.0f, 1.0f) * (1.0f - FMath::Clamp((S.RainIntensity - 0.5f) * 1.4f, 0.0f, 0.7f));
	const float HeavyRainVol = S.RainAudioVolume * FMath::Clamp((S.RainIntensity - 0.35f) * 1.6f, 0.0f, 1.0f);
	const float WindVol = S.WindAudioVolume * FMath::Clamp(S.WindIntensity * 1.25f, 0.0f, 1.0f);

	UpdateLoop(RainLightAudioComp, RainLightSound.Get(), LightRainVol, 1.0f);
	UpdateLoop(RainHeavyAudioComp, RainHeavySound.Get(), HeavyRainVol, 0.95f + S.WindIntensity * 0.12f);
	UpdateLoop(WindAudioComp, WindLoopSound.Get(), WindVol, 0.85f + S.WindIntensity * 0.35f);

	if (S.ThunderEventsPerMinute > 0.05f && !bCaptureMode)   // capture mode: no random flashes
	{
		NextThunderTimerSec -= DeltaTime;
		if (NextThunderTimerSec <= 0.0f)
		{
			const bool bClose = (S.RainIntensity > 0.65f && WeatherRng.FRand() < 0.35f);
			TriggerThunderStrike(bClose);
			const float MeanInterval = 60.0f / FMath::Max(0.1f, S.ThunderEventsPerMinute);
			NextThunderTimerSec = WeatherRng.FRandRange(MeanInterval * 0.55f, MeanInterval * 1.45f);
		}
	}
}

// ============================================================================
// Multiplayer Replication Contract (Phase 7)
// ============================================================================
FTricityReplicatedEnvironmentState UTricityEnvironmentSubsystem::BuildReplicatedState() const
{
	FTricityReplicatedEnvironmentState Rep;
	Rep.FromPreset = FromPreset;
	Rep.ToPreset = TargetPreset;
	Rep.TransitionStartServerTimeSec = GetWorld() ? (GetWorld()->GetTimeSeconds() - TransitionElapsedSec) : 0.0f;
	Rep.TransitionDurationSec = bInTransition ? TransitionDurationSec : 0.0f;
	Rep.TimeOfDayEpochHours = CurrentState.TimeOfDayHours;
	Rep.TimeOfDayServerEpochSec = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	Rep.TimeOfDayRateHoursPerSec = 0.0f;
	Rep.QuantizedRoadWetness = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(CurrentRoadWetness * 255.0f), 0, 255));
	Rep.QuantizedPuddleIntensity = static_cast<uint8>(FMath::Clamp(FMath::RoundToInt(CurrentPuddleIntensity * 255.0f), 0, 255));
	Rep.AuthoritativeTractionMode = ActiveTractionMode;
	Rep.WeatherRandomSeed = 1337;
	return Rep;
}

void UTricityEnvironmentSubsystem::ApplyReplicatedState(const FTricityReplicatedEnvironmentState& RepState)
{
	if (!bDirectorActive)
	{
		ActivateDirector();
	}
	WeatherRng.Initialize(RepState.WeatherRandomSeed);
	SetSurfaceTractionMode(RepState.AuthoritativeTractionMode);
	CurrentRoadWetness = static_cast<float>(RepState.QuantizedRoadWetness) / 255.0f;
	CurrentPuddleIntensity = static_cast<float>(RepState.QuantizedPuddleIntensity) / 255.0f;

	const float ServerNow = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0f;
	const float Elapsed = FMath::Max(0.0f, ServerNow - RepState.TransitionStartServerTimeSec);
	if (RepState.TransitionDurationSec > 0.05f && Elapsed < RepState.TransitionDurationSec)
	{
		FromPreset = RepState.FromPreset;
		TargetPreset = RepState.ToPreset;
		const UTricityWeatherPresetDataAsset* FromDA = PresetAssets.FindRef(FromPreset);
		const UTricityWeatherPresetDataAsset* ToDA = PresetAssets.FindRef(TargetPreset);
		FromState = FromDA ? FromDA->WeatherState : MakeBuiltinPresetState(FromPreset);
		TargetState = ToDA ? ToDA->WeatherState : MakeBuiltinPresetState(TargetPreset);
		TransitionElapsedSec = Elapsed;
		TransitionDurationSec = RepState.TransitionDurationSec;
		bInTransition = true;
	}
	else
	{
		SetPresetImmediate(RepState.ToPreset);
	}
}

// ============================================================================
// Calibration, capture mode & runtime dump (2026-11-28)
// ============================================================================
float UTricityEnvironmentSubsystem::ReadEyeAdaptationExposure(float* OutPreExposure) const
{
	if (OutPreExposure) { *OutPreExposure = 0.0f; }
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	ULocalPlayer* LP = PC ? PC->GetLocalPlayer() : nullptr;
	if (!LP || !LP->ViewportClient || !LP->ViewportClient->Viewport)
	{
		return 0.0f;
	}
	FSceneViewInitOptions Opts;
	if (!LP->CalcSceneViewInitOptions(Opts, LP->ViewportClient->Viewport) || !Opts.SceneViewStateInterface)
	{
		return 0.0f;
	}
	// Game-thread read of a value the renderer updates from its readback (diagnostic only; may lag a frame).
	if (OutPreExposure) { *OutPreExposure = Opts.SceneViewStateInterface->GetPreExposure(); }
	return Opts.SceneViewStateInterface->GetLastEyeAdaptationExposure();
}

void UTricityEnvironmentSubsystem::SetCaptureMode(bool bEnable, float FixedEV100)
{
	if (!bDirectorActive)
	{
		ActivateDirector();
	}
	bCaptureMode = bEnable;
	if (bEnable)
	{
		if (bInTransition)
		{
			CurrentState = TargetState;
			FromState = TargetState;
			FromPreset = TargetPreset;
			bInTransition = false;
		}
		LightningFlashIntensity = 0.0f;
		bCaptureExplicitEV = (FixedEV100 >= -10.0f);
		CaptureModeEV100 = FixedEV100;
		RearmCapturePin();
		bSkyCaptureInvalid = true;
	}
	else
	{
		bExposureOverride = false;
		CapturePinCountdownSec = -1.0f;
	}
	ApplyLightingAndAtmosphere(CurrentState, true);
	UE_LOG(LogTricityEnv, Display, TEXT("[TricityEnv] Capture mode %s (exposure %s; transitions/lightning/cloud drift frozen)"),
		bEnable ? TEXT("ON") : TEXT("OFF"),
		!bEnable ? TEXT("released") : (bExposureOverride ? *FString::Printf(TEXT("pinned at EV100 %.2f"), ExposureOverrideEV100) : TEXT("pinned to measured value after 2.5 s settle")));
}

bool UTricityEnvironmentSubsystem::IsLumenGIEffective()
{
	static IConsoleVariable* GIMethod = IConsoleManager::Get().FindConsoleVariable(TEXT("r.DynamicGlobalIlluminationMethod"));
	return GIMethod && GIMethod->GetInt() == 1;
}

float UTricityEnvironmentSubsystem::EffectiveExposureBias(const FTricityWeatherState& S) const
{
	const bool bPhysical = (S.CalibrationMode == ETricityLightingCalibration::PhysicalLux);
	return S.ExposureCompensationEV + ((bPhysical && IsLumenGIEffective()) ? S.LumenExposureCompensationDeltaEV : 0.0f);
}

void UTricityEnvironmentSubsystem::RearmCapturePin()
{
	if (bCaptureExplicitEV)
	{
		bExposureOverride = true;
		ExposureOverrideEV100 = CaptureModeEV100;
		CapturePinCountdownSec = -1.0f;
	}
	else if (CurrentState.ExposureMode == ETricityExposureMode::FixedEV100)
	{
		bExposureOverride = true;
		ExposureOverrideEV100 = CurrentState.FixedExposureEV100;
		CapturePinCountdownSec = -1.0f;
	}
	else
	{
		// Auto-exposure preset: let it adapt to THIS preset first, then pin what it settled on (Tick, stability test).
		bExposureOverride = false;
		CapturePinCountdownSec = 8.0f;
		CapturePinElapsedSec = 0.0f;
		CapturePinSampleAccumSec = 0.0f;
		CapturePinHasLast = false;
	}
}

void UTricityEnvironmentSubsystem::PinMeasuredExposure()
{
	// INFERRED from PostProcessEyeAdaptation.cpp (ExtendDefaultLuminanceRange=1, default lens attenuation 0.78):
	// exposure = 2^(bias - EV100)  =>  EV100 = bias - log2(exposure).
	const float Exposure = ReadEyeAdaptationExposure();
	const float EV = (Exposure > 0.0f) ? (EffectiveExposureBias(ComposeEffectiveState(CurrentState)) - FMath::Log2(Exposure))
		: 0.5f * (CurrentState.AutoExposureMinEV100 + CurrentState.AutoExposureMaxEV100);
	bExposureOverride = true;
	ExposureOverrideEV100 = EV;
	ApplyLightingAndAtmosphere(CurrentState, false);
	UE_LOG(LogTricityEnv, Display, TEXT("[TricityEnv] Capture mode: exposure pinned at measured EV100 %.2f (exposure %.6f)"), EV, Exposure);
}

void UTricityEnvironmentSubsystem::SetExposureOverride(bool bEnable, float EV100)
{
	bExposureOverride = bEnable;
	ExposureOverrideEV100 = EV100;
	ApplyLightingAndAtmosphere(CurrentState, false);
	UE_LOG(LogTricityEnv, Display, TEXT("[TricityEnv] Exposure override %s (EV100 %.2f)"), bEnable ? TEXT("ON") : TEXT("OFF"), EV100);
}

void UTricityEnvironmentSubsystem::SetNativeAtmosphereOverride(bool bEnable)
{
	bNativeAtmosphereOverride = bEnable;
	bSkyCaptureInvalid = true;
	ApplyLightingAndAtmosphere(CurrentState, true);
	UE_LOG(LogTricityEnv, Display, TEXT("[TricityEnv] SkyAtmosphere %s"), bEnable ? TEXT("forced to UE 5.3 native defaults") : TEXT("driven by preset"));
}

void UTricityEnvironmentSubsystem::RequestSkyRecapture()
{
	bSkyRecaptureRequested = true;   // performed by the next ApplyLightingAndAtmosphere (Tick), cooldown respected
}

FString UTricityEnvironmentSubsystem::DumpRuntimeState(const FString& OutPath)
{
	UWorld* World = GetWorld();
	const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("schema"), TEXT("tricity_env_runtime_dump_v1"));
	Root->SetStringField(TEXT("note"), TEXT("Values read back from live components/CVars in this session. Not source defaults."));
	Root->SetStringField(TEXT("utc"), FDateTime::UtcNow().ToIso8601());
	Root->SetStringField(TEXT("map"), World ? World->GetMapName() : TEXT("?"));
	Root->SetStringField(TEXT("map_url"), World ? World->URL.ToString() : TEXT("?"));
	Root->SetStringField(TEXT("command_line"), FCommandLine::Get());
	Root->SetStringField(TEXT("build_config"), LexToString(FApp::GetBuildConfiguration()));
	Root->SetBoolField(TEXT("is_editor_build"), WITH_EDITOR != 0);

	// --- Director ---
	{
		const TSharedRef<FJsonObject> D = MakeShared<FJsonObject>();
		D->SetBoolField(TEXT("active"), bDirectorActive);
		D->SetStringField(TEXT("active_preset"), GetPresetName(TargetPreset));
		D->SetStringField(TEXT("from_preset"), GetPresetName(FromPreset));
		D->SetStringField(TEXT("preset_source"), ActivePresetSource);
		D->SetBoolField(TEXT("in_transition"), bInTransition);
		D->SetNumberField(TEXT("transition_elapsed_s"), TransitionElapsedSec);
		D->SetNumberField(TEXT("transition_duration_s"), TransitionDurationSec);
		D->SetStringField(TEXT("environment_profile"), GetProfileName(ActiveProfile));
		D->SetBoolField(TEXT("capture_mode"), bCaptureMode);
		D->SetBoolField(TEXT("exposure_override"), bExposureOverride);
		D->SetNumberField(TEXT("exposure_override_ev100"), ExposureOverrideEV100);
		D->SetBoolField(TEXT("native_atmosphere_override"), bNativeAtmosphereOverride);
		D->SetNumberField(TEXT("lightning_flash"), LightningFlashIntensity);
		D->SetNumberField(TEXT("road_wetness"), CurrentRoadWetness);
		D->SetNumberField(TEXT("puddle_intensity"), CurrentPuddleIntensity);
		D->SetStringField(TEXT("traction_mode"), GetTractionModeName(ActiveTractionMode));
		D->SetNumberField(TEXT("lighting_apply_count"), LightingApplyCount);
		D->SetNumberField(TEXT("lighting_apply_skipped_unchanged"), LightingApplySkipped);
		D->SetNumberField(TEXT("sky_recapture_count"), SkyRecaptureCount);
		D->SetNumberField(TEXT("sky_recapture_deferred_by_cooldown"), SkyRecapturesSkipped);
		D->SetNumberField(TEXT("sky_recapture_cooldown_s"), SkyRecaptureCooldownSec);
		D->SetBoolField(TEXT("spawned_own_ppv"), bSpawnedOwnPPV);
		TArray<TSharedPtr<FJsonValue>> Loaded;
		for (const auto& Pair : PresetAssets)
		{
			if (Pair.Value) { Loaded.Add(MakeShared<FJsonValueString>(GetPresetName(Pair.Key) + TEXT(" = ") + Pair.Value->GetPathName())); }
		}
		D->SetArrayField(TEXT("loaded_preset_dataassets"), Loaded);
		const TSharedRef<FJsonObject> StateJson = MakeShared<FJsonObject>();
		FJsonObjectConverter::UStructToJsonObject(FTricityWeatherState::StaticStruct(), &CurrentState, StateJson, 0, 0);
		D->SetObjectField(TEXT("current_weather_state"), StateJson);
		D->SetNumberField(TEXT("derived_sun_elevation_deg"), LightElevationDeg(CurrentState));
		D->SetNumberField(TEXT("derived_ground_irradiance_lux_INFERRED"), ApproxGroundIrradianceLux(CurrentState));
		D->SetObjectField(TEXT("derived_lower_hemisphere_radiance"), ColorJson(LowerHemisphereRadiance(CurrentState)));
		const UTricityWeatherPresetDataAsset* DA = PresetAssets.FindRef(TargetPreset);
		if (DA)
		{
			const TSharedRef<FJsonObject> DAJson = MakeShared<FJsonObject>();
			FJsonObjectConverter::UStructToJsonObject(FTricityWeatherState::StaticStruct(), &DA->WeatherState, DAJson, 0, 0);
			D->SetObjectField(TEXT("active_dataasset_weather_state"), DAJson);
		}
		TSharedRef<FJsonObject> Competing = MakeShared<FJsonObject>();
		for (const auto& Pair : CompetingEnvActors)
		{
			TArray<TSharedPtr<FJsonValue>> Arr;
			for (const FString& N : Pair.Value) { Arr.Add(MakeShared<FJsonValueString>(N)); }
			Competing->SetArrayField(Pair.Key, Arr);
		}
		D->SetObjectField(TEXT("competing_env_actors_not_owned"), Competing);
		Root->SetObjectField(TEXT("director"), D);
	}

	// --- Environment actors (every instance, owned flag) ---
	TArray<TSharedPtr<FJsonValue>> Lights, Skies, Atmos, Clouds, Fogs, Ppvs;
	if (World)
	{
		for (TActorIterator<ADirectionalLight> It(World); It; ++It)
		{
			const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("actor"), It->GetPathName());
			O->SetBoolField(TEXT("owned_by_director"), SunLight.Get() == *It);
			O->SetObjectField(TEXT("rotation"), RotJson(It->GetActorRotation()));
			O->SetNumberField(TEXT("elevation_deg"), -It->GetActorRotation().Pitch);
			if (const UDirectionalLightComponent* C = Cast<UDirectionalLightComponent>(It->GetLightComponent()))
			{
				O->SetStringField(TEXT("mobility"), StaticEnum<EComponentMobility::Type>()->GetNameStringByValue(C->Mobility));
				O->SetBoolField(TEXT("visible"), C->IsVisible());
				O->SetNumberField(TEXT("intensity"), C->Intensity);
				O->SetBoolField(TEXT("use_temperature"), C->bUseTemperature != 0);
				O->SetNumberField(TEXT("temperature_k"), C->Temperature);
				O->SetObjectField(TEXT("light_color_srgb8"), ColorJson(FLinearColor(C->LightColor)));
				O->SetNumberField(TEXT("source_angle_deg"), C->LightSourceAngle);
				O->SetBoolField(TEXT("cast_shadows"), C->CastShadows != 0);
				O->SetNumberField(TEXT("dynamic_shadow_distance_movable_cm"), C->DynamicShadowDistanceMovableLight);
				O->SetNumberField(TEXT("dynamic_shadow_distance_stationary_cm"), C->DynamicShadowDistanceStationaryLight);
				O->SetNumberField(TEXT("dynamic_shadow_cascades"), C->DynamicShadowCascades);
				O->SetNumberField(TEXT("contact_shadow_length"), C->ContactShadowLength);
				O->SetBoolField(TEXT("atmosphere_sun_light"), C->IsUsedAsAtmosphereSunLight());
				O->SetNumberField(TEXT("atmosphere_sun_light_index"), C->GetAtmosphereSunLightIndex());
				O->SetBoolField(TEXT("cast_cloud_shadows"), C->bCastCloudShadows != 0);
				O->SetNumberField(TEXT("indirect_lighting_intensity"), C->IndirectLightingIntensity);
				O->SetNumberField(TEXT("volumetric_scattering_intensity"), C->VolumetricScatteringIntensity);
			}
			Lights.Add(MakeShared<FJsonValueObject>(O));
		}
		for (TActorIterator<ASkyLight> It(World); It; ++It)
		{
			const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("actor"), It->GetPathName());
			O->SetBoolField(TEXT("owned_by_director"), SkyLight.Get() == *It);
			if (const USkyLightComponent* C = It->GetLightComponent())
			{
				O->SetStringField(TEXT("mobility"), StaticEnum<EComponentMobility::Type>()->GetNameStringByValue(C->Mobility));
				O->SetBoolField(TEXT("visible"), C->IsVisible());
				O->SetNumberField(TEXT("intensity"), C->Intensity);
				O->SetObjectField(TEXT("light_color_srgb8"), ColorJson(FLinearColor(C->LightColor)));
				O->SetBoolField(TEXT("real_time_capture"), C->bRealTimeCapture != 0);
				O->SetBoolField(TEXT("real_time_capture_effective"), C->IsRealTimeCaptureEnabled());
				O->SetStringField(TEXT("source_type"), C->SourceType == SLS_CapturedScene ? TEXT("CapturedScene") : TEXT("SpecifiedCubemap"));
				O->SetStringField(TEXT("cubemap"), C->Cubemap ? C->Cubemap->GetPathName() : TEXT(""));
				O->SetNumberField(TEXT("cubemap_resolution"), C->CubemapResolution);
				O->SetNumberField(TEXT("sky_distance_threshold_cm"), C->SkyDistanceThreshold);
				O->SetBoolField(TEXT("capture_emissive_only"), C->bCaptureEmissiveOnly != 0);
				O->SetBoolField(TEXT("lower_hemisphere_is_black"), C->bLowerHemisphereIsBlack != 0);
				O->SetObjectField(TEXT("lower_hemisphere_color"), ColorJson(C->LowerHemisphereColor));
				O->SetNumberField(TEXT("indirect_lighting_intensity"), C->IndirectLightingIntensity);
			}
			Skies.Add(MakeShared<FJsonValueObject>(O));
		}
		const USkyAtmosphereComponent* NativeSA = GetDefault<USkyAtmosphereComponent>();
		for (TActorIterator<ASkyAtmosphere> It(World); It; ++It)
		{
			const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("actor"), It->GetPathName());
			O->SetBoolField(TEXT("owned_by_director"), SkyAtmosphere.Get() == *It);
			if (const USkyAtmosphereComponent* C = It->FindComponentByClass<USkyAtmosphereComponent>())
			{
				auto Pair = [&](const TCHAR* Key, float Live, float Native)
				{
					const TSharedRef<FJsonObject> P = MakeShared<FJsonObject>();
					P->SetNumberField(TEXT("live"), Live);
					P->SetNumberField(TEXT("ue53_native_default"), Native);
					O->SetObjectField(Key, P);
				};
				Pair(TEXT("rayleigh_scattering_scale"), C->RayleighScatteringScale, NativeSA->RayleighScatteringScale);
				Pair(TEXT("rayleigh_exponential_distribution_km"), C->RayleighExponentialDistribution, NativeSA->RayleighExponentialDistribution);
				Pair(TEXT("mie_scattering_scale"), C->MieScatteringScale, NativeSA->MieScatteringScale);
				Pair(TEXT("mie_absorption_scale"), C->MieAbsorptionScale, NativeSA->MieAbsorptionScale);
				Pair(TEXT("mie_anisotropy"), C->MieAnisotropy, NativeSA->MieAnisotropy);
				Pair(TEXT("mie_exponential_distribution_km"), C->MieExponentialDistribution, NativeSA->MieExponentialDistribution);
				Pair(TEXT("multi_scattering_factor"), C->MultiScatteringFactor, NativeSA->MultiScatteringFactor);
				Pair(TEXT("aerial_perspective_view_distance_scale"), C->AerialPespectiveViewDistanceScale, NativeSA->AerialPespectiveViewDistanceScale);
				Pair(TEXT("height_fog_contribution"), C->HeightFogContribution, NativeSA->HeightFogContribution);
				Pair(TEXT("atmosphere_height_km"), C->AtmosphereHeight, NativeSA->AtmosphereHeight);
				Pair(TEXT("bottom_radius_km"), C->BottomRadius, NativeSA->BottomRadius);
				O->SetObjectField(TEXT("rayleigh_scattering_color"), ColorJson(C->RayleighScattering));
				O->SetObjectField(TEXT("sky_luminance_factor"), ColorJson(C->SkyLuminanceFactor));
				O->SetObjectField(TEXT("ground_albedo_srgb8"), ColorJson(FLinearColor(C->GroundAlbedo)));
			}
			Atmos.Add(MakeShared<FJsonValueObject>(O));
		}
		for (TActorIterator<AVolumetricCloud> It(World); It; ++It)
		{
			const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("actor"), It->GetPathName());
			O->SetBoolField(TEXT("owned_by_director"), VolumetricCloud.Get() == *It);
			O->SetBoolField(TEXT("hidden_in_game"), It->IsHidden());
			if (const UVolumetricCloudComponent* C = It->FindComponentByClass<UVolumetricCloudComponent>())
			{
				O->SetNumberField(TEXT("layer_bottom_km"), C->LayerBottomAltitude);
				O->SetNumberField(TEXT("layer_height_km"), C->LayerHeight);
				O->SetStringField(TEXT("material"), C->Material ? C->Material->GetPathName() : TEXT(""));
			}
			Clouds.Add(MakeShared<FJsonValueObject>(O));
		}
		for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
		{
			const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("actor"), It->GetPathName());
			O->SetBoolField(TEXT("owned_by_director"), HeightFog.Get() == *It);
			O->SetObjectField(TEXT("location"), VecJson(It->GetActorLocation()));
			if (const UExponentialHeightFogComponent* C = It->GetComponent())
			{
				O->SetNumberField(TEXT("fog_density"), C->FogDensity);
				O->SetNumberField(TEXT("fog_height_falloff"), C->FogHeightFalloff);
				O->SetNumberField(TEXT("start_distance_cm"), C->StartDistance);
				O->SetNumberField(TEXT("fog_max_opacity"), C->FogMaxOpacity);
				O->SetObjectField(TEXT("fog_inscattering_luminance"), ColorJson(C->FogInscatteringLuminance));
				O->SetObjectField(TEXT("sky_atmosphere_ambient_contribution_color_scale"), ColorJson(C->SkyAtmosphereAmbientContributionColorScale));
				O->SetBoolField(TEXT("volumetric_fog"), C->bEnableVolumetricFog != 0);
				O->SetNumberField(TEXT("volumetric_fog_extinction_scale"), C->VolumetricFogExtinctionScale);
				O->SetNumberField(TEXT("second_fog_density"), C->SecondFogData.FogDensity);
			}
			Fogs.Add(MakeShared<FJsonValueObject>(O));
		}
		for (TActorIterator<APostProcessVolume> It(World); It; ++It)
		{
			const FPostProcessSettings& P = It->Settings;
			const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
			O->SetStringField(TEXT("actor"), It->GetPathName());
			O->SetBoolField(TEXT("owned_by_director"), PostProcessVolume.Get() == *It);
			O->SetBoolField(TEXT("unbound"), It->bUnbound != 0);
			O->SetBoolField(TEXT("enabled"), It->bEnabled != 0);
			O->SetNumberField(TEXT("priority"), It->Priority);
			O->SetNumberField(TEXT("blend_weight"), It->BlendWeight);
			auto Ov = [&](const TCHAR* Key, bool bOv, double Val)
			{
				if (bOv) { O->SetNumberField(Key, Val); }
			};
			if (P.bOverride_AutoExposureMethod) { O->SetStringField(TEXT("auto_exposure_method"), StaticEnum<EAutoExposureMethod>()->GetNameStringByValue(P.AutoExposureMethod)); }
			Ov(TEXT("auto_exposure_min_ev100"), P.bOverride_AutoExposureMinBrightness, P.AutoExposureMinBrightness);
			Ov(TEXT("auto_exposure_max_ev100"), P.bOverride_AutoExposureMaxBrightness, P.AutoExposureMaxBrightness);
			Ov(TEXT("auto_exposure_bias"), P.bOverride_AutoExposureBias, P.AutoExposureBias);
			Ov(TEXT("auto_exposure_speed_up"), P.bOverride_AutoExposureSpeedUp, P.AutoExposureSpeedUp);
			Ov(TEXT("auto_exposure_speed_down"), P.bOverride_AutoExposureSpeedDown, P.AutoExposureSpeedDown);
			Ov(TEXT("auto_exposure_apply_physical_camera_exposure"), P.bOverride_AutoExposureApplyPhysicalCameraExposure, P.AutoExposureApplyPhysicalCameraExposure);
			Ov(TEXT("bloom_intensity"), P.bOverride_BloomIntensity, P.BloomIntensity);
			Ov(TEXT("local_exposure_highlight_contrast"), P.bOverride_LocalExposureHighlightContrastScale, P.LocalExposureHighlightContrastScale);
			Ov(TEXT("local_exposure_shadow_contrast"), P.bOverride_LocalExposureShadowContrastScale, P.LocalExposureShadowContrastScale);
			Ov(TEXT("local_exposure_detail_strength"), P.bOverride_LocalExposureDetailStrength, P.LocalExposureDetailStrength);
			Ov(TEXT("motion_blur_amount"), P.bOverride_MotionBlurAmount, P.MotionBlurAmount);
			Ov(TEXT("vignette_intensity"), P.bOverride_VignetteIntensity, P.VignetteIntensity);
			Ov(TEXT("indirect_lighting_intensity"), P.bOverride_IndirectLightingIntensity, P.IndirectLightingIntensity);
			Ov(TEXT("lumen_scene_lighting_quality"), P.bOverride_LumenSceneLightingQuality, P.LumenSceneLightingQuality);
			if (P.bOverride_DynamicGlobalIlluminationMethod) { O->SetStringField(TEXT("gi_method"), StaticEnum<EDynamicGlobalIlluminationMethod::Type>()->GetNameStringByValue(P.DynamicGlobalIlluminationMethod)); }
			if (P.bOverride_ReflectionMethod) { O->SetStringField(TEXT("reflection_method"), StaticEnum<EReflectionMethod::Type>()->GetNameStringByValue(P.ReflectionMethod)); }
			O->SetBoolField(TEXT("color_grading_lut_override"), P.bOverride_ColorGradingLUT != 0);
			O->SetBoolField(TEXT("any_color_grading_override"), P.bOverride_ColorSaturation || P.bOverride_ColorContrast || P.bOverride_ColorGamma || P.bOverride_ColorGain || P.bOverride_ColorOffset);
			Ppvs.Add(MakeShared<FJsonValueObject>(O));
		}
	}
	Root->SetArrayField(TEXT("directional_lights"), Lights);
	Root->SetArrayField(TEXT("sky_lights"), Skies);
	Root->SetArrayField(TEXT("sky_atmospheres"), Atmos);
	Root->SetArrayField(TEXT("volumetric_clouds"), Clouds);
	Root->SetArrayField(TEXT("height_fogs"), Fogs);
	Root->SetArrayField(TEXT("post_process_volumes"), Ppvs);

	// --- Camera, view target, measured exposure ---
	{
		const TSharedRef<FJsonObject> Cam = MakeShared<FJsonObject>();
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		if (PC && PC->PlayerCameraManager)
		{
			Cam->SetObjectField(TEXT("location"), VecJson(PC->PlayerCameraManager->GetCameraLocation()));
			Cam->SetObjectField(TEXT("rotation"), RotJson(PC->PlayerCameraManager->GetCameraRotation()));
			Cam->SetNumberField(TEXT("fov"), PC->PlayerCameraManager->GetFOVAngle());
			AActor* VT = PC->GetViewTarget();
			Cam->SetStringField(TEXT("view_target"), VT ? VT->GetPathName() : TEXT(""));
			if (const UCameraComponent* CC = VT ? VT->FindComponentByClass<UCameraComponent>() : nullptr)
			{
				const FPostProcessSettings& P = CC->PostProcessSettings;
				Cam->SetStringField(TEXT("camera_component"), CC->GetPathName());
				Cam->SetNumberField(TEXT("camera_pp_blend_weight"), CC->PostProcessBlendWeight);
				Cam->SetBoolField(TEXT("camera_pp_overrides_exposure"), P.bOverride_AutoExposureMethod || P.bOverride_AutoExposureMinBrightness
					|| P.bOverride_AutoExposureMaxBrightness || P.bOverride_AutoExposureBias);
				Cam->SetBoolField(TEXT("camera_pp_overrides_bloom"), P.bOverride_BloomIntensity != 0);
				Cam->SetBoolField(TEXT("camera_pp_overrides_motion_blur"), P.bOverride_MotionBlurAmount != 0);
				if (P.bOverride_AutoExposureBias) { Cam->SetNumberField(TEXT("camera_pp_exposure_bias"), P.AutoExposureBias); }
			}
		}
		float PreExposure = 0.0f;
		const float Exposure = ReadEyeAdaptationExposure(&PreExposure);
		Cam->SetNumberField(TEXT("eye_adaptation_exposure_linear"), Exposure);
		Cam->SetNumberField(TEXT("pre_exposure"), PreExposure);
		if (Exposure > 0.0f)
		{
			// 2026-12-01: the bias of the EFFECTIVE state (calibration overlay applied), not the weather preset's
			Cam->SetNumberField(TEXT("effective_ev100_excluding_bias_INFERRED"), EffectiveExposureBias(ComposeEffectiveState(CurrentState)) - FMath::Log2(Exposure));
			Cam->SetNumberField(TEXT("applied_exposure_bias_ev"), EffectiveExposureBias(ComposeEffectiveState(CurrentState)));
			Cam->SetBoolField(TEXT("lumen_gi_effective"), IsLumenGIEffective());
		}
		Cam->SetStringField(TEXT("ev100_formula"), TEXT("EV100 = bias - log2(exposure); assumes r.EyeAdaptation.LensAttenuation 0.78 and ExtendDefaultLuminanceRange=1"));
		Root->SetObjectField(TEXT("camera"), Cam);
	}

	// --- Rendering configuration actually in effect ---
	{
		const TSharedRef<FJsonObject> R = MakeShared<FJsonObject>();
		static const TCHAR* CVars[] = {
			TEXT("r.DynamicGlobalIlluminationMethod"), TEXT("r.ReflectionMethod"), TEXT("r.Shadow.Virtual.Enable"),
			TEXT("r.AntiAliasingMethod"), TEXT("r.ScreenPercentage"), TEXT("r.TemporalAA.Upsampling"),
			TEXT("r.Lumen.HardwareRayTracing"), TEXT("r.Lumen.DiffuseIndirect.Allow"), TEXT("r.Lumen.Reflections.Allow"),
			TEXT("r.SSR.Quality"), TEXT("r.SSGI.Enable"), TEXT("r.AmbientOcclusionLevels"), TEXT("r.DistanceFieldAO"),
			TEXT("r.Shadow.CSM.MaxCascades"), TEXT("r.Shadow.DistanceScale"), TEXT("r.Shadow.MaxResolution"), TEXT("r.ContactShadows"),
			TEXT("r.VolumetricFog"), TEXT("r.VolumetricCloud"), TEXT("r.VolumetricCloud.ViewRaySampleMaxCount"),
			TEXT("r.SkyLight.RealTimeReflectionCapture"), TEXT("r.SkyAtmosphere.AerialPerspectiveLUT.FastApplyOnOpaque"),
			TEXT("r.SupportSkyAtmosphereAffectsHeightFog"),
			TEXT("r.DefaultFeature.AutoExposure.ExtendDefaultLuminanceRange"), TEXT("r.EyeAdaptation.LensAttenuation"),
			TEXT("r.EyeAdaptationQuality"), TEXT("r.LocalExposure"), TEXT("r.MotionBlurQuality"), TEXT("r.BloomQuality"),
			TEXT("r.Tonemapper.Sharpen"), TEXT("r.Streaming.PoolSize"), TEXT("landscape.EnableGPUCulling"),
			TEXT("foliage.DensityScale"), TEXT("r.ViewDistanceScale"), TEXT("t.MaxFPS"), TEXT("r.VSync"),
			TEXT("sg.ResolutionQuality"), TEXT("sg.ViewDistanceQuality"), TEXT("sg.AntiAliasingQuality"), TEXT("sg.ShadowQuality"),
			TEXT("sg.GlobalIlluminationQuality"), TEXT("sg.ReflectionQuality"), TEXT("sg.PostProcessQuality"), TEXT("sg.TextureQuality"),
			TEXT("sg.EffectsQuality"), TEXT("sg.FoliageQuality"), TEXT("sg.ShadingQuality")
		};
		const TSharedRef<FJsonObject> CV = MakeShared<FJsonObject>();
		for (const TCHAR* Name : CVars) { CV->SetStringField(Name, CVarString(Name)); }
		R->SetObjectField(TEXT("cvars"), CV);
		if (UGameUserSettings* GUS = GEngine ? GEngine->GetGameUserSettings() : nullptr)
		{
			R->SetNumberField(TEXT("gus_frame_rate_limit"), GUS->GetFrameRateLimit());
			R->SetBoolField(TEXT("gus_vsync"), GUS->IsVSyncEnabled());
			R->SetNumberField(TEXT("gus_overall_scalability"), GUS->GetOverallScalabilityLevel());
		}
		UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
		if (const UAmityGraphicsSettingsSubsystem* Gfx = GI ? GI->GetSubsystem<UAmityGraphicsSettingsSubsystem>() : nullptr)
		{
			const TSharedRef<FJsonObject> G = MakeShared<FJsonObject>();
			FJsonObjectConverter::UStructToJsonObject(FAmityGraphicsConfig::StaticStruct(), &Gfx->GetConfig(), G, 0, 0);
			R->SetObjectField(TEXT("amity_graphics_config"), G);
		}
		R->SetStringField(TEXT("rhi"), GDynamicRHI ? GDynamicRHI->GetName() : TEXT("?"));
		R->SetStringField(TEXT("gpu_adapter"), GRHIAdapterName);
		Root->SetObjectField(TEXT("rendering"), R);
	}

	// --- Timing snapshot (single frame; use the views harness for distributions) ---
	{
		const TSharedRef<FJsonObject> T = MakeShared<FJsonObject>();
		T->SetNumberField(TEXT("frame_ms_delta"), FApp::GetDeltaTime() * 1000.0);
		T->SetNumberField(TEXT("game_thread_ms"), FPlatformTime::ToMilliseconds(GGameThreadTime));
		T->SetNumberField(TEXT("render_thread_ms"), FPlatformTime::ToMilliseconds(GRenderThreadTime));
		T->SetNumberField(TEXT("gpu_ms"), FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()));
		T->SetStringField(TEXT("note"), TEXT("frame_ms includes the t.MaxFPS / vsync wait; gpu_ms is the GPU workload. Compare both."));
		Root->SetObjectField(TEXT("timing_snapshot"), T);
	}

	// 2026-12-01: requested-vs-active rendering, resolved view post process, calibration overlay, luminaires,
	// headlight components and the nearest tree (TricityLightingCalibration.cpp).
	AppendCalibrationDump(Root);

	FString Path = OutPath;
	if (Path.IsEmpty())
	{
		Path = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Diagnostics"), TEXT("Lighting"),
			FString::Printf(TEXT("env_runtime_%s_%s.json"), World ? *World->GetMapName() : TEXT("nomap"), *FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S"))));
	}
	FString Out;
	const TSharedRef<TJsonWriter<>> W = TJsonWriterFactory<>::Create(&Out);
	FJsonSerializer::Serialize(Root, W);
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
	const bool bOk = FFileHelper::SaveStringToFile(Out, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	UE_LOG(LogTricityEnv, Display, TEXT("[TricityEnv] Runtime dump %s -> %s"), bOk ? TEXT("written") : TEXT("FAILED"), *Path);
	return bOk ? Path : FString();
}

// ============================================================================
// Console Commands
// ============================================================================
void UTricityEnvironmentSubsystem::RegisterConsoleCommands()
{
	IConsoleManager& CM = IConsoleManager::Get();

	ConsoleCommands.Add(CM.RegisterConsoleCommand(
		TEXT("tricity.weather"),
		TEXT("Switch weather preset: tricity.weather <0..6|Name|ExpPhysicalDaylight> [blendSeconds]"),
		FConsoleCommandWithArgsDelegate::CreateLambda([this](const TArray<FString>& Args)
		{
			if (Args.Num() < 1) { return; }
			ETricityWeatherPreset Preset;
			if (ParsePresetName(Args[0], Preset))
			{
				const float Blend = (Args.Num() >= 2) ? FCString::Atof(*Args[1]) : 0.0f;
				TransitionToPreset(Preset, Blend);
			}
		}), ECVF_Default));

	ConsoleCommands.Add(CM.RegisterConsoleCommand(
		TEXT("tricity.time"),
		TEXT("Set time of day (hours 0..24): tricity.time 17.4"),
		FConsoleCommandWithArgsDelegate::CreateLambda([this](const TArray<FString>& Args)
		{
			if (Args.Num() >= 1) { SetTimeOfDay(FCString::Atof(*Args[0])); }
		}), ECVF_Default));

	ConsoleCommands.Add(CM.RegisterConsoleCommand(
		TEXT("tricity.wetness"),
		TEXT("Override visual road wetness & puddles (decoupled from physics): tricity.wetness <wet01> [puddle01]"),
		FConsoleCommandWithArgsDelegate::CreateLambda([this](const TArray<FString>& Args)
		{
			if (Args.Num() >= 1)
			{
				const float W = FCString::Atof(*Args[0]);
				const float P = (Args.Num() >= 2) ? FCString::Atof(*Args[1]) : W * 0.8f;
				SetSurfaceWetnessOverride(true, W, P);
			}
		}), ECVF_Default));

	ConsoleCommands.Add(CM.RegisterConsoleCommand(
		TEXT("tricity.traction"),
		TEXT("Set physical Chaos tyre traction mode (Dry|Damp|Wet|StandingWater)"),
		FConsoleCommandWithArgsDelegate::CreateLambda([this](const TArray<FString>& Args)
		{
			if (Args.Num() >= 1)
			{
				ETricitySurfaceTractionMode M;
				if (ParseTractionModeName(Args[0], M)) { SetSurfaceTractionMode(M); }
			}
		}), ECVF_Default));

	ConsoleCommands.Add(CM.RegisterConsoleCommand(
		TEXT("tricity.envprofile"),
		TEXT("Set platform environment profile (WindowsMedium|WindowsHigh|WindowsCinematic|AndroidLow)"),
		FConsoleCommandWithArgsDelegate::CreateLambda([this](const TArray<FString>& Args)
		{
			if (Args.Num() >= 1)
			{
				ETricityEnvironmentProfile Prof;
				if (ParseProfileName(Args[0], Prof)) { ApplyEnvironmentProfile(Prof); }
			}
		}), ECVF_Default));

	ConsoleCommands.Add(CM.RegisterConsoleCommand(
		TEXT("tricity.thunder"),
		TEXT("Trigger a thunder strike: tricity.thunder [close=0|1]"),
		FConsoleCommandWithArgsDelegate::CreateLambda([this](const TArray<FString>& Args)
		{
			TriggerThunderStrike(Args.Num() >= 1 && FCString::Atoi(*Args[0]) != 0);
		}), ECVF_Default));

	// --- 2026-11-28 calibration / diagnostics ---
	ConsoleCommands.Add(CM.RegisterConsoleCommand(
		TEXT("tricity.envdump"),
		TEXT("Write the actual runtime lighting state as JSON: tricity.envdump [path] (default Saved/Diagnostics/Lighting/)"),
		FConsoleCommandWithArgsDelegate::CreateLambda([this](const TArray<FString>& Args)
		{
			DumpRuntimeState(Args.Num() >= 1 ? FString::Join(Args, TEXT(" ")) : FString());
		}), ECVF_Default));

	ConsoleCommands.Add(CM.RegisterConsoleCommand(
		TEXT("tricity.capturemode"),
		TEXT("Deterministic capture mode: tricity.capturemode <0|1> [fixedEV100] (1 without EV pins the currently measured exposure)"),
		FConsoleCommandWithArgsDelegate::CreateLambda([this](const TArray<FString>& Args)
		{
			if (Args.Num() < 1) { return; }
			const bool bOn = FCString::Atoi(*Args[0]) != 0;
			SetCaptureMode(bOn, Args.Num() >= 2 ? FCString::Atof(*Args[1]) : -100.0f);
		}), ECVF_Default));

	ConsoleCommands.Add(CM.RegisterConsoleCommand(
		TEXT("tricity.exposure"),
		TEXT("Exposure A/B: tricity.exposure <EV100> (pin) | auto (preset policy) | range <minEV100> <maxEV100> (runtime-only bounded auto range, not saved)"),
		FConsoleCommandWithArgsDelegate::CreateLambda([this](const TArray<FString>& Args)
		{
			if (Args.Num() < 1) { return; }
			if (Args[0].Equals(TEXT("auto"), ESearchCase::IgnoreCase)) { SetExposureOverride(false); }
			else if (Args[0].Equals(TEXT("range"), ESearchCase::IgnoreCase) && Args.Num() >= 3)
			{
				// Gameplay-adaptation tuning: switch the LIVE state (not the preset/DataAsset) to bounded auto exposure.
				const float MinEV = FCString::Atof(*Args[1]);
				const float MaxEV = FMath::Max(MinEV + 0.01f, FCString::Atof(*Args[2]));
				for (FTricityWeatherState* St : { &CurrentState, &TargetState })
				{
					St->ExposureMode = ETricityExposureMode::AutoBounded;
					St->AutoExposureMinEV100 = MinEV;
					St->AutoExposureMaxEV100 = MaxEV;
				}
				CapturePinCountdownSec = -1.0f;
				SetExposureOverride(false);
				UE_LOG(LogTricityEnv, Display, TEXT("[TricityEnv] Live exposure policy -> AutoBounded EV100 [%.2f..%.2f] (runtime only)"), MinEV, MaxEV);
			}
			else { SetExposureOverride(true, FCString::Atof(*Args[0])); }
		}), ECVF_Default));

	ConsoleCommands.Add(CM.RegisterConsoleCommand(
		TEXT("tricity.atmos"),
		TEXT("SkyAtmosphere source for A/B: tricity.atmos native | preset"),
		FConsoleCommandWithArgsDelegate::CreateLambda([this](const TArray<FString>& Args)
		{
			if (Args.Num() >= 1) { SetNativeAtmosphereOverride(Args[0].Equals(TEXT("native"), ESearchCase::IgnoreCase)); }
		}), ECVF_Default));

	ConsoleCommands.Add(CM.RegisterConsoleCommand(
		TEXT("tricity.skyrecapture"),
		TEXT("Request one controlled SkyLight recapture (cooldown respected, ignored for real-time capture)"),
		FConsoleCommandWithArgsDelegate::CreateLambda([this](const TArray<FString>&)
		{
			RequestSkyRecapture();
		}), ECVF_Default));

	RegisterCalibrationConsoleCommands();   // tricity.light.* (2026-12-01)
}

void UTricityEnvironmentSubsystem::UnregisterConsoleCommands()
{
	IConsoleManager& CM = IConsoleManager::Get();
	for (IConsoleObject* Obj : ConsoleCommands)
	{
		if (Obj) { CM.UnregisterConsoleObject(Obj); }
	}
	ConsoleCommands.Reset();
}
