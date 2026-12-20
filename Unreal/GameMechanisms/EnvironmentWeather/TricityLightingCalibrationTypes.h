// Copyright Epic Games, Inc. All Rights Reserved.
// Tricity corridor day/night lighting calibration (2026-12-01): runtime preview overlay types.
//
// The overlay sits ON TOP of the weather state inside UTricityEnvironmentSubsystem (the sole light writer). While it is
// enabled it owns the lighting fields (time of day, sun/moon, sky fill, exposure, street lamps, headlights); the weather
// preset keeps clouds / rain / wetness / wind. Each profile keeps its own values, so a physical daylight EV is never
// applied to the legacy sun scale and a day EV is never reused at night. Nothing here is saved unless Save is pressed.

#pragma once

#include "CoreMinimal.h"
#include "TricityLightingCalibrationTypes.generated.h"

UENUM(BlueprintType)
enum class ETricityLightProfile : uint8
{
	/** Moon (DirectionalLight, lux) + sky fill + street lamps; exposure locked at a NIGHT EV100. */
	Night       UMETA(DisplayName = "Night"),
	/** The effective legacy day preset as recorded when the preview started (SunIntensity <= 50, low EV100). */
	DayLegacy   UMETA(DisplayName = "Day (legacy preset)"),
	/** Physical daylight: sun illuminance in lux calibrated together with a daylight EV100. Daylight tab "Preview A". */
	DayPhysical UMETA(DisplayName = "Day (physical) - Preview A"),
	/** Second physical daylight slot for A/B in the Daylight tab ("Preview B"). Same bounds as Preview A. */
	DayPhysicalB UMETA(DisplayName = "Day (physical) - Preview B"),
	DayPhysicalC UMETA(DisplayName = "Day (physical) - Preview C"),
	DayPhysicalD UMETA(DisplayName = "Day (physical) - Preview D"),
	/** 2026-12-20 Game Lighting Repair v1 (L1+L2): bounded auto exposure, brighter than D, slower adaptation. */
	DayPhysicalE UMETA(DisplayName = "Day (physical) - Preview E")
};

UENUM(BlueprintType)
enum class ETricityCalibHeadlightMode : uint8
{
	Auto UMETA(DisplayName = "Auto (weather preset)"),
	On   UMETA(DisplayName = "On"),
	Off  UMETA(DisplayName = "Off")
};

/** Per-profile light + exposure values. Units depend on the profile (see Sanitize / the panel). */
USTRUCT(BlueprintType)
struct AMITYHORROR_API FTricityLightProfileValues
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light") float TimeOfDayHours = 12.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light") float SolarDeclinationDeg = 18.0f;
	/** Extra rotation of the sun/moon around world Z, to bring branch / paving relief out without changing elevation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light") float SunAzimuthOffsetDeg = 0.0f;
	/** DirectionalLight intensity sent to the component (lux in every case; legacy profiles use the legacy small scale). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light") float SunOrMoonLux = 11.5f;
	/** SkyLight intensity (scales the captured sky). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Light") float SkyFill = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Exposure") bool bExposureLocked = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Exposure") float LockedEV100 = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Exposure") float AutoMinEV100 = 0.2f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Exposure") float AutoMaxEV100 = 3.2f;

	// --- Physical daylight only (2026-12-01 Chandigarh Daylight v1). Ignored by Night / DayLegacy. ---
	/** true: SunElevationDeg + SunHeadingDeg drive the sun (manual review mode); false: TimeOfDayHours + declination
	 *  (geographic mode, + SunAzimuthOffsetDeg). Exactly one of the two drives the rotation. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daylight") bool bManualSun = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daylight") float SunElevationDeg = 40.0f;
	/** Compass bearing TO the sun (0 = N, 90 = E, 180 = S, 270 = W). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daylight") float SunHeadingDeg = 270.0f;
	/** <= 0 keeps the base preset value. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daylight") float SunTemperatureK = 0.0f;
	/** Angular diameter of the sun disc (DirectionalLight LightSourceAngle). <= 0 keeps the base. Not a haze control. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daylight") float SunSourceAngleDeg = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daylight") float ExposureCompensationEV = 0.0f;
	/** Local Exposure controls for the private daylight review. Keep highlights/detail at 1 while testing shadow contrast. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daylight|Local Exposure", meta = (ClampMin = "0.0", ClampMax = "1.0")) float LocalExposureHighlightContrastScale = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daylight|Local Exposure", meta = (ClampMin = "0.0", ClampMax = "1.0")) float LocalExposureShadowContrastScale = 1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daylight|Local Exposure", meta = (ClampMin = "0.0", ClampMax = "4.0")) float LocalExposureDetailStrength = 1.0f;
	/** Multiplier on the UE 5.3 native Mie scattering (1 = native clear atmosphere). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daylight") float HazeMieScale = 1.0f;
	/** Multiplier on the native aerial-perspective distance scale (distant contrast loss). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daylight") float AerialPerspectiveScale = 1.0f;
	/** < 0 keeps the base. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daylight") float BloomIntensity = -1.0f;
	/** Albedo-derived lower-hemisphere sky bounce. Off by default: Lumen provides the real ground bounce. A/B only. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Daylight") bool bLowerHemisphereBounce = false;
	/** Eye-adaptation speeds (stops/s) for this profile. < 0 keeps the base preset value (2026-12-20, lighting repair L1). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Exposure") float AutoExposureSpeedUp = -1.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Exposure") float AutoExposureSpeedDown = -1.0f;
};

/** Street luminaires driven by the director (night only). */
USTRUCT(BlueprintType)
struct AMITYHORROR_API FTricityStreetLampValues
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lamps") bool bEnabled = true;
	/** Peak intensity per luminaire (spot, candela). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lamps") float IntensityCd = 2500.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lamps") float InnerConeDeg = 34.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lamps") float OuterConeDeg = 62.0f;
	/** Attenuation radius (cm). Limits how far an unshadowed lamp can reach through walls. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lamps") float ReachCm = 3200.0f;
	/** Tilt of the beam from straight down, outward along the arm (over the carriageway). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lamps") float OutwardTiltDeg = 15.0f;
	/** Luminaires (not poles) allowed to cast dynamic shadows, nearest/most relevant first. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lamps") int32 ShadowBudget = 2;
	/** A shadowed luminaire is only replaced when a challenger is closer by more than this (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lamps") float ShadowHysteresisCm = 1500.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Lamps") FLinearColor Color = FLinearColor(1.0f, 0.84f, 0.62f, 1.0f);
};

/** Complete preview / saved calibration. */
USTRUCT(BlueprintType)
struct AMITYHORROR_API FTricityLightCalibration
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Calibration") int32 Version = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Calibration") ETricityLightProfile Profile = ETricityLightProfile::Night;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Calibration") FTricityLightProfileValues Night;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Calibration") FTricityLightProfileValues DayLegacy;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Calibration") FTricityLightProfileValues DayPhysical;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Calibration") FTricityLightProfileValues DayPhysicalB;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Calibration") FTricityLightProfileValues DayPhysicalC;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Calibration") FTricityLightProfileValues DayPhysicalD;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Calibration") FTricityLightProfileValues DayPhysicalE;
	/** Daylight review helpers in the review map (tags DaylightCalibCard / DaylightReviewTreeGroup); never beauty shots. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Calibration") bool bShowCalibrationCards = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Calibration") bool bShowReviewTreeGroup = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Calibration") FTricityStreetLampValues Lamps;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Calibration") ETricityCalibHeadlightMode Headlights = ETricityCalibHeadlightMode::Auto;
	/** Per-headlight peak intensity when Headlights == On (candela). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Calibration") float HeadlightCd = 1040.0f;
	/** Foliage A/B: false = source leaf material instances, true = private test instances (see LightingCalib folder). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Calibration") bool bFoliageTestMaterial = false;
	/** Set by Save when the preview was ON: the next session starts with this calibration applied. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Calibration") bool bApplyOnStart = false;

	FTricityLightProfileValues& Values(ETricityLightProfile P) { switch (P) { case ETricityLightProfile::Night: return Night; case ETricityLightProfile::DayLegacy: return DayLegacy; case ETricityLightProfile::DayPhysicalB: return DayPhysicalB; case ETricityLightProfile::DayPhysicalC: return DayPhysicalC; case ETricityLightProfile::DayPhysicalD: return DayPhysicalD; case ETricityLightProfile::DayPhysicalE: return DayPhysicalE; default: return DayPhysical; } }
	const FTricityLightProfileValues& Values(ETricityLightProfile P) const { switch (P) { case ETricityLightProfile::Night: return Night; case ETricityLightProfile::DayLegacy: return DayLegacy; case ETricityLightProfile::DayPhysicalB: return DayPhysicalB; case ETricityLightProfile::DayPhysicalC: return DayPhysicalC; case ETricityLightProfile::DayPhysicalD: return DayPhysicalD; case ETricityLightProfile::DayPhysicalE: return DayPhysicalE; default: return DayPhysical; } }
	static bool IsPhysical(ETricityLightProfile P) { return P == ETricityLightProfile::DayPhysical || P == ETricityLightProfile::DayPhysicalB || P == ETricityLightProfile::DayPhysicalC || P == ETricityLightProfile::DayPhysicalD || P == ETricityLightProfile::DayPhysicalE; }
	FTricityLightProfileValues& Active() { return Values(Profile); }
	const FTricityLightProfileValues& Active() const { return Values(Profile); }
};

/** Per-profile bounds (single source for clamping, the panel and the self-test). */
struct AMITYHORROR_API FTricityLightProfileBounds
{
	float MinHours, MaxHours;        // MaxHours may exceed 24 for night (wraps)
	float MinSun, MaxSun;            // lux
	float MinSky, MaxSky;
	float MinEV, MaxEV;              // EV100, applies to locked and auto range
	static FTricityLightProfileBounds Get(ETricityLightProfile P)
	{
		switch (P)
		{
		case ETricityLightProfile::Night:       return { 19.0f, 29.0f, 0.0f, 2.0f, 0.0f, 2.0f, -4.0f, 6.0f };
		case ETricityLightProfile::DayLegacy:   return { 5.5f, 18.75f, 0.0f, 50.0f, 0.0f, 5.0f, -2.0f, 6.0f };
		case ETricityLightProfile::DayPhysical: case ETricityLightProfile::DayPhysicalB:
		case ETricityLightProfile::DayPhysicalC: case ETricityLightProfile::DayPhysicalD: default:
			return { 5.5f, 18.75f, 1000.0f, 150000.0f, 0.0f, 3.0f, 8.0f, 17.0f };
		}
	}
};
