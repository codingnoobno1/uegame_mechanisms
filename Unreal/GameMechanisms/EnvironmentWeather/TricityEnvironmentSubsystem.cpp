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

DEFINE_LOG_CATEGORY_STATIC(LogTricityEnv, Log, All);

namespace
{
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
		default:                                       return TEXT("/Game/Tricity_UT/Environment/Presets/DA_Weather_ClearSummerDay.DA_Weather_ClearSummerDay");
		}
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

	const FString MapName = InWorld.GetMapName();
	bool bShouldAutoActivate = MapName.Contains(TEXT("Tricity_EnvironmentLab"), ESearchCase::IgnoreCase)
		|| MapName.Contains(TEXT("Tricity_SukhnaLake_Realism"), ESearchCase::IgnoreCase)
		|| FParse::Param(FCommandLine::Get(), TEXT("TricityEnvDirector"));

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

		FString CliPreset;
		if (FParse::Value(FCommandLine::Get(), TEXT("TricityWeather="), CliPreset))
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
	LoadAssetsAndPresets();
	SetPresetImmediate(ETricityWeatherPreset::ClearSummerDay);

	UE_LOG(LogTricityEnv, Display, TEXT("[TricityEnv] Director activated on %s (Sun=%d Sky=%d Atmos=%d Cloud=%d Fog=%d PPV=%d MPC=%d RainFX=%d SprayFX=%d)"),
		GetWorld() ? *GetWorld()->GetMapName() : TEXT("?"),
		SunLight.IsValid(), SkyLight.IsValid(), SkyAtmosphere.IsValid(), VolumetricCloud.IsValid(),
		HeightFog.IsValid(), PostProcessVolume.IsValid(), EnvMPC != nullptr,
		RainSystemAsset != nullptr, TyreSpraySystemAsset != nullptr);
}

void UTricityEnvironmentSubsystem::DiscoverSceneActors()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	for (TActorIterator<ADirectionalLight> It(World); It; ++It) { SunLight = *It; break; }
	for (TActorIterator<ASkyLight> It(World); It; ++It) { SkyLight = *It; break; }
	for (TActorIterator<ASkyAtmosphere> It(World); It; ++It) { SkyAtmosphere = *It; break; }
	for (TActorIterator<AVolumetricCloud> It(World); It; ++It) { VolumetricCloud = *It; break; }
	for (TActorIterator<AExponentialHeightFog> It(World); It; ++It) { HeightFog = *It; break; }
	for (TActorIterator<APostProcessVolume> It(World); It; ++It)
	{
		if (It->bUnbound)
		{
			PostProcessVolume = *It;
			break;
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
			PostProcessVolume = PPV;
		}
	}
}

void UTricityEnvironmentSubsystem::LoadAssetsAndPresets()
{
	for (uint8 i = 0; i <= static_cast<uint8>(ETricityWeatherPreset::GoldenHourEvening); ++i)
	{
		const ETricityWeatherPreset Preset = static_cast<ETricityWeatherPreset>(i);
		if (UTricityWeatherPresetDataAsset* DA = LoadObject<UTricityWeatherPresetDataAsset>(nullptr, *PresetAssetPath(Preset)))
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
	const UTricityWeatherPresetDataAsset* DA = PresetAssets.FindRef(Preset);
	const FTricityWeatherState NewState = DA ? DA->WeatherState : MakeBuiltinPresetState(Preset);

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

	ApplyLightingAndAtmosphere(CurrentState, true);
	UpdateMaterialParameterCollection(CurrentState, 0.0f);
	OnWeatherPresetChanged.Broadcast(Preset, 0.0f);

	UE_LOG(LogTricityEnv, Display, TEXT("[TricityEnv] Preset IMMEDIATE -> %s (ToD=%.2fh Sun=%.1f Cloud=%.2f Fog=%.4f Rain=%.2f Wet=%.2f Puddle=%.2f Dust=%.2f)"),
		*GetPresetName(Preset), CurrentState.TimeOfDayHours, CurrentState.SunIntensity, CurrentState.CloudCoverage,
		CurrentState.FogDensity, CurrentState.RainIntensity, CurrentRoadWetness, CurrentPuddleIntensity, CurrentState.SurfaceDust);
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

	const UTricityWeatherPresetDataAsset* DA = PresetAssets.FindRef(Preset);
	FromPreset = TargetPreset;
	TargetPreset = Preset;
	FromState = CurrentState;
	TargetState = DA ? DA->WeatherState : MakeBuiltinPresetState(Preset);
	TransitionElapsedSec = 0.0f;
	TransitionDurationSec = BlendDurationSeconds;
	bInTransition = true;

	if (bLinkTractionToWeather && DA)
	{
		SetSurfaceTractionMode(DA->RecommendedTractionMode);
	}

	OnWeatherPresetChanged.Broadcast(Preset, BlendDurationSeconds);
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
	TransitionElapsedSec = 0.0f;
	TransitionDurationSec = FMath::Max(0.0f, BlendDurationSeconds);
	bInTransition = (TransitionDurationSec > 0.05f);
	if (!bInTransition)
	{
		CurrentState = TargetState;
		ApplyLightingAndAtmosphere(CurrentState, true);
		UpdateMaterialParameterCollection(CurrentState, 0.0f);
	}
	if (bLinkTractionToWeather)
	{
		SetSurfaceTractionMode(PresetAsset->RecommendedTractionMode);
	}
	OnWeatherPresetChanged.Broadcast(TargetPreset, TransitionDurationSec);
}

void UTricityEnvironmentSubsystem::SetTimeOfDay(float Hours0To24)
{
	const float Clamped = FMath::Fmod(FMath::Max(0.0f, Hours0To24), 24.0f);
	CurrentState.TimeOfDayHours = Clamped;
	TargetState.TimeOfDayHours = Clamped;
	ApplyLightingAndAtmosphere(CurrentState, true);
	UpdateMaterialParameterCollection(CurrentState, 0.0f);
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
		UpdateMaterialParameterCollection(CurrentState, 0.0f);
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
void UTricityEnvironmentSubsystem::ApplyEnvironmentProfile(ETricityEnvironmentProfile Profile)
{
	ActiveProfile = Profile;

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

	if (bLightingDirty)
	{
		const bool bRecaptureNow = (!bInTransition || SkyRecaptureCooldownSec <= 0.0f);
		ApplyLightingAndAtmosphere(CurrentState, bRecaptureNow);
		if (bRecaptureNow)
		{
			SkyRecaptureCooldownSec = 1.5f;
		}
	}

	// 3. Rainwater accumulation & drying
	UpdateSurfaceWetnessSimulation(CurrentState, ClampedDt);

	// 4. Global Material Parameter Collection
	UpdateMaterialParameterCollection(CurrentState, ClampedDt);

	// 5. Camera-local Niagara rain
	UpdateCameraRainFX(CurrentState, ClampedDt);

	// 6. Vehicle tyre spray, wet clearcoat, headlights/fog interaction & Chaos traction
	UpdateVehicleWeatherAndTraction(CurrentState, ClampedDt);

	// 7. Rain / Wind / Thunder audio
	UpdateWeatherAudio(CurrentState, ClampedDt);
}

// ============================================================================
// Apply Lighting, SkyAtmosphere, VolumetricCloud, Fog, PostProcess
// ============================================================================
void UTricityEnvironmentSubsystem::ApplyLightingAndAtmosphere(const FTricityWeatherState& S, bool bForceSkyRecapture)
{
	// 1. DirectionalLight (Sun)
	if (SunLight.IsValid())
	{
		const FRotator SunRot = ComputeTricitySunRotation(S.TimeOfDayHours, S.SolarDeclinationDeg);
		SunLight->SetActorRotation(SunRot);
		if (UDirectionalLightComponent* DLC = Cast<UDirectionalLightComponent>(SunLight->GetLightComponent()))
		{
			DLC->SetIntensity(S.SunIntensity);
			DLC->SetUseTemperature(true);
			DLC->SetTemperature(S.SunTemperatureK);
			DLC->SetLightColor(S.SunColor);
			DLC->LightSourceAngle = S.SunSourceAngleDeg;
			DLC->ContactShadowLength = (ActiveProfile == ETricityEnvironmentProfile::AndroidLow) ? 0.0f : S.ContactShadowLength;
			DLC->bCastCloudShadows = false; // Avoid dark cloud-deck projection blacking out the lab road during controlled comparison
			DLC->DynamicShadowDistanceMovableLight = (ActiveProfile == ETricityEnvironmentProfile::AndroidLow) ? 8000.0f : 22000.0f;
			DLC->DynamicShadowCascades = (ActiveProfile == ETricityEnvironmentProfile::AndroidLow) ? 2 : 4;
			DLC->MarkRenderStateDirty();
		}
	}

	// 2. SkyAtmosphere
	if (SkyAtmosphere.IsValid())
	{
		if (USkyAtmosphereComponent* SAC = SkyAtmosphere->FindComponentByClass<USkyAtmosphereComponent>())
		{
			SAC->SetRayleighScatteringScale(S.RayleighScatteringScale);
			SAC->SetMieScatteringScale(S.MieScatteringScale);
			SAC->SetMieAnisotropy(S.MieAnisotropy);
			SAC->SetAerialPespectiveViewDistanceScale(S.AerialPerspectiveViewDistanceScale);
		}
	}

	// 3. SkyLight (with optional transient lightning flash boost)
	if (SkyLight.IsValid())
	{
		if (USkyLightComponent* SLC = SkyLight->GetLightComponent())
		{
			const float FlashBoost = 1.0f + LightningFlashIntensity * 1.4f;
			SLC->SetIntensity(S.SkyLightIntensity * FlashBoost);
			SLC->SetLightColor(S.SkyLightTint);
			SLC->bLowerHemisphereIsBlack = true;
			SLC->LowerHemisphereColor = S.LowerHemisphereBounceColor;
			if (bForceSkyRecapture && !SLC->bRealTimeCapture)
			{
				SLC->RecaptureSky();
			}
		}
	}

	// 4. VolumetricCloud (calibrated to UE 5.3 m_SimpleVolumetricCloud_Inst defaults: ExtinctionScale=0.05, BaseNoiseExp=15, Wind=(1,1,0))
	if (VolumetricCloud.IsValid() && ActiveProfile != ETricityEnvironmentProfile::AndroidLow)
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
				const float WindSpeed = 0.6f + S.WindIntensity * 2.2f;
				CloudMID->SetVectorParameterValue(FName(TEXT("WindVector")),
					FLinearColor(FMath::Cos(WindRad) * WindSpeed, FMath::Sin(WindRad) * WindSpeed, 0.0f, 0.0f));
			}
		}
	}

	// 5. ExponentialHeightFog
	if (HeightFog.IsValid())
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

			const bool bAllowVolFog = (ActiveProfile == ETricityEnvironmentProfile::WindowsHigh
				|| ActiveProfile == ETricityEnvironmentProfile::WindowsCinematic);
			HFC->SetVolumetricFog(bAllowVolFog);
			HFC->SetVolumetricFogExtinctionScale(S.VolumetricFogExtinctionScale);
			HFC->SetVolumetricFogScatteringDistribution(0.55f);
			HFC->SetVolumetricFogDistance(ActiveProfile == ETricityEnvironmentProfile::WindowsCinematic ? 12000.0f : 8000.0f);
		}
	}

	// 6. PostProcessVolume — Bounded Automatic Exposure (EV100) + Local Exposure + Bloom
	if (PostProcessVolume.IsValid())
	{
		FPostProcessSettings& PP = PostProcessVolume->Settings;
		PP.bOverride_AutoExposureMethod = true;
		PP.AutoExposureMethod = EAutoExposureMethod::AEM_Histogram;
		PP.bOverride_AutoExposureMinBrightness = true;
		PP.AutoExposureMinBrightness = S.AutoExposureMinEV100;
		PP.bOverride_AutoExposureMaxBrightness = true;
		PP.AutoExposureMaxBrightness = S.AutoExposureMaxEV100;
		PP.bOverride_AutoExposureBias = true;
		PP.AutoExposureBias = S.ExposureCompensationEV;
		PP.bOverride_AutoExposureSpeedUp = true;
		PP.AutoExposureSpeedUp = 2.5f;
		PP.bOverride_AutoExposureSpeedDown = true;
		PP.AutoExposureSpeedDown = 1.5f;
		PP.bOverride_BloomIntensity = true;
		PP.BloomIntensity = S.BloomIntensity;
		PP.bOverride_LocalExposureHighlightContrastScale = true;
		PP.LocalExposureHighlightContrastScale = 0.82f;
		PP.bOverride_LocalExposureShadowContrastScale = true;
		PP.LocalExposureShadowContrastScale = 0.85f;
	}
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

	if (S.ThunderEventsPerMinute > 0.05f)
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
// Console Commands
// ============================================================================
void UTricityEnvironmentSubsystem::RegisterConsoleCommands()
{
	IConsoleManager& CM = IConsoleManager::Get();

	ConsoleCommands.Add(CM.RegisterConsoleCommand(
		TEXT("tricity.weather"),
		TEXT("Switch weather preset: tricity.weather <0..5|Name> [blendSeconds]"),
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
