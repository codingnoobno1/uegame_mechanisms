// Copyright Epic Games, Inc. All Rights Reserved.
// Tricity V0.3 — Environment Director types, weather presets, traction profiles, and multiplayer contract.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TricityWeatherTypes.generated.h"

/** Six core Chandigarh / Mohali / Panchkula climate presets. */
UENUM(BlueprintType)
enum class ETricityWeatherPreset : uint8
{
	ClearSummerDay     UMETA(DisplayName = "1. Clear Summer Day"),
	DrySummerHaze      UMETA(DisplayName = "2. Dry Summer Haze"),
	OvercastMonsoon    UMETA(DisplayName = "3. Overcast Monsoon"),
	ActiveMonsoonRain  UMETA(DisplayName = "4. Active Monsoon Rain"),
	WinterFog          UMETA(DisplayName = "5. Winter Fog"),
	GoldenHourEvening  UMETA(DisplayName = "6. Golden Hour & Evening"),
	ClearNight         UMETA(DisplayName = "7. Clear Night"),  // 2026-11-28: moonlight + lamp pools + headlights
	/** 2026-11-28 daylight calibration: isolated PHYSICAL (lux + EV100) preset. Experimental, not in any menu,
	 *  never auto-selected; reached only by name (tricity.weather ExpPhysicalDaylight / -TricityWeather=). */
	ExpPhysicalDaylight UMETA(DisplayName = "EXP. Physical Daylight v1 (calibration only)")
};

/**
 * How a weather state's light values are to be read (preset schema v2, 2026-11-28).
 * LegacyArtistic: SunIntensity is a small artist value (0..50, "11.5" for a clear day) tuned against a
 *   bounded auto-exposure of roughly EV100 -1..3. Every preset authored before schema v2 is legacy.
 * PhysicalLux: SunIlluminanceLux is a real illuminance (clear-sky direct sun ~60 000..110 000 lux) paired
 *   with a matching EV100 exposure (sunny-16 is ~EV100 15). LowerHemisphereBounceColor is read as a ground
 *   ALBEDO and turned into radiance from the sun, because a fixed 0.09 radiance vanishes at EV100 14.
 * The two are never mixed field-by-field; blending between them happens in log-luminance/EV space.
 */
UENUM(BlueprintType)
enum class ETricityLightingCalibration : uint8
{
	LegacyArtistic UMETA(DisplayName = "Legacy artistic (SunIntensity <= 50, low EV100)"),
	PhysicalLux    UMETA(DisplayName = "Physical (sun lux + EV100 exposure)")
};

/** Exposure policy for a weather state. */
UENUM(BlueprintType)
enum class ETricityExposureMode : uint8
{
	/** Histogram auto exposure clamped to [AutoExposureMinEV100, AutoExposureMaxEV100] (pre-v2 behaviour). */
	AutoBounded UMETA(DisplayName = "Auto (bounded EV100 range)"),
	/** Histogram with min == max == FixedExposureEV100: deterministic exposure for calibration and captures. */
	FixedEV100  UMETA(DisplayName = "Fixed EV100 (calibration)")
};

/** Platform & scalability environment profiles (Phase 7). */
UENUM(BlueprintType)
enum class ETricityEnvironmentProfile : uint8
{
	WindowsMedium    UMETA(DisplayName = "Windows Medium (CSM, No Lumen)"),
	WindowsHigh      UMETA(DisplayName = "Windows High (Lumen + VSM + VolFog)"),
	WindowsCinematic UMETA(DisplayName = "Windows Cinematic (Full Res Lumen + VSM)"),
	AndroidLow       UMETA(DisplayName = "Android Low (Mobile Safe, No Lumen/Volumetrics)")
};

/**
 * Physical tyre-road traction state, intentionally decoupled from visual road wetness.
 * Visual wetness/puddles are driven by MPC_TricityEnvironment; Chaos wheel friction is
 * driven ONLY by this explicit physical profile.
 */
UENUM(BlueprintType)
enum class ETricitySurfaceTractionMode : uint8
{
	Dry           UMETA(DisplayName = "Dry Asphalt"),
	Damp          UMETA(DisplayName = "Damp Asphalt"),
	Wet           UMETA(DisplayName = "Wet Asphalt"),
	StandingWater UMETA(DisplayName = "Standing Water / Heavy Monsoon")
};

/** Complete continuous state for lighting, atmosphere, clouds, fog, weather, and exposure. */
USTRUCT(BlueprintType)
struct AMITYHORROR_API FTricityWeatherState
{
	GENERATED_BODY()

	// --- Time & Sun (Mohali / Chandigarh: 30.7046 N, 76.7179 E) ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sun", meta = (ClampMin = "0.0", ClampMax = "24.0"))
	float TimeOfDayHours = 11.0f;

	/** Seasonal solar declination in degrees (+22 summer, +12 monsoon, -20 winter). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sun", meta = (ClampMin = "-23.5", ClampMax = "23.5"))
	float SolarDeclinationDeg = 18.0f;

	/** Sun intensity calibrated for UE 5.3 SkyAtmosphere + bounded EV100 exposure (default OpenWorld scale). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sun", meta = (ClampMin = "0.0", ClampMax = "50.0"))
	float SunIntensity = 11.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sun", meta = (ClampMin = "1800.0", ClampMax = "12000.0"))
	float SunTemperatureK = 5900.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sun")
	FLinearColor SunColor = FLinearColor(1.0f, 0.98f, 0.94f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sun", meta = (ClampMin = "0.1", ClampMax = "5.0"))
	float SunSourceAngleDeg = 0.54f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sun", meta = (ClampMin = "0.0", ClampMax = "0.25"))
	float ContactShadowLength = 0.08f;

	// --- SkyLight & SkyAtmosphere ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky", meta = (ClampMin = "0.0", ClampMax = "5.0"))
	float SkyLightIntensity = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky")
	FLinearColor SkyLightTint = FLinearColor(0.95f, 0.97f, 1.0f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sky")
	FLinearColor LowerHemisphereBounceColor = FLinearColor(0.08f, 0.075f, 0.065f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere", meta = (ClampMin = "0.005", ClampMax = "0.15"))
	float RayleighScatteringScale = 0.0331f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere", meta = (ClampMin = "0.0005", ClampMax = "0.10"))
	float MieScatteringScale = 0.0045f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere", meta = (ClampMin = "0.0", ClampMax = "0.95"))
	float MieAnisotropy = 0.78f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Atmosphere", meta = (ClampMin = "0.1", ClampMax = "4.0"))
	float AerialPerspectiveViewDistanceScale = 1.0f;

	// --- Volumetric Clouds ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clouds", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float CloudCoverage = 0.22f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clouds", meta = (ClampMin = "0.05", ClampMax = "4.0"))
	float CloudDensity = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clouds", meta = (ClampMin = "1.0", ClampMax = "12.0"))
	float CloudLayerBottomKm = 4.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clouds", meta = (ClampMin = "2.0", ClampMax = "16.0"))
	float CloudLayerHeightKm = 8.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Clouds")
	FLinearColor CloudAlbedoTint = FLinearColor(0.95f, 0.95f, 0.96f, 1.0f);

	// --- Exponential & Volumetric Fog ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog", meta = (ClampMin = "0.0", ClampMax = "0.25"))
	float FogDensity = 0.0025f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog", meta = (ClampMin = "0.001", ClampMax = "2.0"))
	float FogHeightFalloff = 0.22f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog", meta = (ClampMin = "0.0", ClampMax = "20000.0"))
	float FogStartDistance = 2500.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float FogMaxOpacity = 0.85f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog")
	FLinearColor FogInscatteringColor = FLinearColor(0.60f, 0.72f, 0.88f, 1.0f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog", meta = (ClampMin = "0.0", ClampMax = "8.0"))
	float VolumetricFogExtinctionScale = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog", meta = (ClampMin = "0.0", ClampMax = "0.25"))
	float SecondFogDensity = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Fog", meta = (ClampMin = "0.001", ClampMax = "2.0"))
	float SecondFogHeightFalloff = 0.65f;

	// --- Precipitation, Wind, Surface Weathering ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float RainIntensity = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float WindIntensity = 0.15f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Weather", meta = (ClampMin = "0.0", ClampMax = "360.0"))
	float WindDirectionDeg = 225.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float TargetRoadWetness = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float TargetPuddleIntensity = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float SurfaceDust = 0.18f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface", meta = (ClampMin = "0.001", ClampMax = "1.0"))
	float WetnessAccumulationRate = 0.06f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Surface", meta = (ClampMin = "0.001", ClampMax = "1.0"))
	float WetnessDryingRate = 0.018f;

	// --- Bounded Exposure & Post-Process ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PostProcess")
	float AutoExposureMinEV100 = 0.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PostProcess")
	float AutoExposureMaxEV100 = 3.2f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PostProcess")
	float ExposureCompensationEV = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PostProcess", meta = (ClampMin = "0.0", ClampMax = "4.0"))
	float BloomIntensity = 0.45f;

	// --- Vehicle Headlights & Fog Scatter ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Headlights", meta = (ClampMin = "0.0", ClampMax = "4.0"))
	float HeadlightIntensityMultiplier = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Headlights", meta = (ClampMin = "0.0", ClampMax = "10.0"))
	float HeadlightFogScatteringBoost = 0.0f;

	// --- Audio ---
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio", meta = (ClampMin = "0.0", ClampMax = "1.5"))
	float RainAudioVolume = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio", meta = (ClampMin = "0.0", ClampMax = "1.5"))
	float WindAudioVolume = 0.12f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Audio", meta = (ClampMin = "0.0", ClampMax = "12.0"))
	float ThunderEventsPerMinute = 0.0f;

	// --- Calibration / preset schema v2 (2026-11-28) ---
	// Every default below reproduces the pre-v2 behaviour exactly, so DataAssets saved before v2 (which carry no
	// tags for these fields) load as schema 1 / LegacyArtistic and render as before. Nothing is rescaled.

	/** 1 = pre-calibration preset (legacy), 2 = carries explicit calibration fields. Informational + dump only. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Calibration", meta = (ClampMin = "1", ClampMax = "2"))
	int32 PresetSchemaVersion = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Calibration")
	ETricityLightingCalibration CalibrationMode = ETricityLightingCalibration::LegacyArtistic;

	/** Direct sun illuminance in lux. Used ONLY when CalibrationMode == PhysicalLux (SunIntensity stays legacy). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Calibration", meta = (ClampMin = "0.0", ClampMax = "150000.0", EditCondition = "CalibrationMode == ETricityLightingCalibration::PhysicalLux"))
	float SunIlluminanceLux = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Calibration")
	ETricityExposureMode ExposureMode = ETricityExposureMode::AutoBounded;

	/** Exposure used when ExposureMode == FixedEV100 (min = max = this). Sunny-16 daylight is ~EV100 15. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Calibration", meta = (ClampMin = "-4.0", ClampMax = "20.0"))
	float FixedExposureEV100 = 14.0f;

	/** true: drive SkyAtmosphere with the UE 5.3 USkyAtmosphereComponent CDO values instead of the four scale fields above. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Calibration")
	bool bUseNativeAtmosphereDefaults = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PostProcess", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LocalExposureHighlightContrastScale = 0.82f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PostProcess", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float LocalExposureShadowContrastScale = 0.85f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PostProcess", meta = (ClampMin = "0.0", ClampMax = "4.0"))
	float LocalExposureDetailStrength = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PostProcess", meta = (ClampMin = "0.02", ClampMax = "20.0"))
	float AutoExposureSpeedUp = 2.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PostProcess", meta = (ClampMin = "0.02", ClampMax = "20.0"))
	float AutoExposureSpeedDown = 1.5f;

	/** Added to ExposureCompensationEV only for PhysicalLux states while Lumen GI is the EFFECTIVE GI method
	 *  (r.DynamicGlobalIlluminationMethod == 1, whatever set it: profile or the player's menu). Lumen adds real bounce light,
	 *  so the same physical scene needs less compensation than on non-GI tiers. 0 = no tier difference (pre-2026-12-03). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Calibration", meta = (ClampMin = "-4.0", ClampMax = "4.0"))
	float LumenExposureCompensationDeltaEV = 0.0f;

	/** < 0 leaves motion blur to the graphics profile (pre-v2 behaviour); >= 0 overrides MotionBlurAmount (0 for review captures). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "PostProcess", meta = (ClampMin = "-1.0", ClampMax = "1.0"))
	float MotionBlurAmount = -1.0f;

	/** Sun value actually sent to the DirectionalLight (lux in PhysicalLux, legacy units otherwise). */
	float GetDirectionalLightValue() const { return CalibrationMode == ETricityLightingCalibration::PhysicalLux ? SunIlluminanceLux : SunIntensity; }
	/** Effective histogram clamp after ExposureMode is applied. */
	float GetEffectiveMinEV100() const { return ExposureMode == ETricityExposureMode::FixedEV100 ? FixedExposureEV100 : AutoExposureMinEV100; }
	float GetEffectiveMaxEV100() const { return ExposureMode == ETricityExposureMode::FixedEV100 ? FixedExposureEV100 : AutoExposureMaxEV100; }

	/**
	 * Legacy <-> legacy: per-field linear blend (unchanged pre-v2 behaviour).
	 * Any blend touching a PhysicalLux state: the sun value is blended in log2 space and the exposure clamp in EV,
	 * so the EXPOSED brightness moves monotonically instead of flashing; the result is PhysicalLux/AutoBounded.
	 */
	static FTricityWeatherState Lerp(const FTricityWeatherState& A, const FTricityWeatherState& B, float Alpha);
};

/** Controlled Chaos Vehicle tyre-friction profile (scaled relative to each wheel's dry baseline). */
USTRUCT(BlueprintType)
struct AMITYHORROR_API FTricityTyreFrictionProfile
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traction")
	ETricitySurfaceTractionMode Mode = ETricitySurfaceTractionMode::Dry;

	/** Scales each wheel's baseline Chaos FrictionForceMultiplier. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traction", meta = (ClampMin = "0.2", ClampMax = "1.5"))
	float FrictionScale = 1.0f;

	/** Scales lateral slip graph multiplier (lower = earlier controlled drift/understeer on wet asphalt). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traction", meta = (ClampMin = "0.2", ClampMax = "1.5"))
	float SlipGraphScale = 1.0f;

	/** Scales max brake torque to model wet brake-grip envelope cleanly with Chaos wheel solver. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traction", meta = (ClampMin = "0.2", ClampMax = "1.2"))
	float BrakeTorqueScale = 1.0f;

	/** Scales handbrake torque. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traction", meta = (ClampMin = "0.2", ClampMax = "1.2"))
	float HandbrakeTorqueScale = 1.0f;

	/** Enable Chaos wheel ABS to prevent total wheel lockup on wet road while preserving longer stopping distance. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traction")
	bool bEnableABS = false;

	/** Enable Chaos traction control on driven wheels. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traction")
	bool bEnableTractionControl = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Traction")
	FString Description;
};

/** Configurable weather preset DataAsset stored under /Game/Tricity_UT/Environment/Presets/. */
UCLASS(BlueprintType)
class AMITYHORROR_API UTricityWeatherPresetDataAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather")
	ETricityWeatherPreset PresetId = ETricityWeatherPreset::ClearSummerDay;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather")
	FString ClimateNotes;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weather")
	FTricityWeatherState WeatherState;

	/** Advisory physical traction mode when Weather->Traction linking is explicitly opted-in. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Traction")
	ETricitySurfaceTractionMode RecommendedTractionMode = ETricitySurfaceTractionMode::Dry;
};

/**
 * Multiplayer-friendly weather replication contract (Phase 7).
 * Designed to live on AGameStateBase in TricityNetworking (zero per-frame RPCs, <32 bytes).
 * Clients interpolate lighting, MPC wetness, camera-local Niagara rain, and audio locally.
 * Server remains strictly authoritative over preset schedule, world clock epoch, and traction mode.
 */
USTRUCT(BlueprintType)
struct AMITYHORROR_API FTricityReplicatedEnvironmentState
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Replication")
	ETricityWeatherPreset FromPreset = ETricityWeatherPreset::ClearSummerDay;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Replication")
	ETricityWeatherPreset ToPreset = ETricityWeatherPreset::ClearSummerDay;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Replication")
	float TransitionStartServerTimeSec = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Replication")
	float TransitionDurationSec = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Replication")
	float TimeOfDayEpochHours = 11.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Replication")
	float TimeOfDayServerEpochSec = 0.0f;

	/** Game hours per real second (0 = frozen clock for testing). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Replication")
	float TimeOfDayRateHoursPerSec = 0.0f;

	/** Quantized 0..255 road wetness synced only on coarse changes (>= 5%) for late joiners. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Replication")
	uint8 QuantizedRoadWetness = 0;

	/** Quantized 0..255 puddle fill synced only on coarse changes for late joiners. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Replication")
	uint8 QuantizedPuddleIntensity = 0;

	/** Server-authoritative physical tyre traction profile (separate from visual wetness). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Replication")
	ETricitySurfaceTractionMode AuthoritativeTractionMode = ETricitySurfaceTractionMode::Dry;

	/** Deterministic seed for synchronized thunder flash timings across clients. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Replication")
	int32 WeatherRandomSeed = 1337;
};
