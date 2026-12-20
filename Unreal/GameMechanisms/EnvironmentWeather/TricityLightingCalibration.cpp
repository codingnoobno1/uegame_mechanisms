// Copyright Epic Games, Inc. All Rights Reserved.
// Tricity corridor day/night lighting calibration (2026-12-01).
//
// Part of UTricityEnvironmentSubsystem (the sole light writer). This file adds:
//  - a runtime preview overlay (Night / Day legacy / Day physical profiles, exposure lock, sun/moon, sky fill,
//    street lamps, headlights, foliage A/B) with baseline capture, A/B, Reset and explicit Save;
//  - directional street luminaires: spot lights at the VERIFIED lens positions of SM_Realism_TwinArmLamp, a small
//    pool around the viewer, a dynamic-shadow budget with distance hysteresis, and adoption (hiding) of level lamp
//    lights so new lights are never stacked on old ones;
//  - tricity.envdump extensions (requested vs active rendering, resolved view post process, headlight components,
//    luminaires, nearest tree materials/LOD/lights);
//  - tricity.light.* console commands and a headless self-test.

#include "TricityEnvironmentSubsystem.h"
#include "TricityMapLighting.h"

#include "AmityGraphicsSettings.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/LightComponent.h"
#include "Components/LocalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Engine/ExponentialHeightFog.h"
#include "Camera/CameraComponent.h"
#include "Containers/Ticker.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "DynamicResolutionState.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "JsonObjectConverter.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/FileHelper.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "RHI.h"
#include "RenderUtils.h"
#include "SceneView.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "StaticMeshResources.h"
#include "UObject/Package.h"
#include "UObject/UObjectIterator.h"
#include "UnrealClient.h"
#include "WheeledVehiclePawn.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"
#include "Camera/CameraActor.h"
#include "RenderTimer.h"

DEFINE_LOG_CATEGORY_STATIC(LogTricityLightCalib, Log, All);

namespace TricityLightCalib
{
	const TCHAR* GreyMaterialPath = TEXT("/Game/Tricity_UT/Experiments/M37/LightingCalib/M_LC_Grey18.M_LC_Grey18");
	const TCHAR* BasicShapeMaterialPath = TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial");
	const TCHAR* CubeMeshPath = TEXT("/Engine/BasicShapes/Cube.Cube");
	const TCHAR* SphereMeshPath = TEXT("/Engine/BasicShapes/Sphere.Sphere");

	/** Source leaf MI (shared STF asset, never modified) -> private test MI (Normal Strength 1 instead of 10). */
	struct FFoliageSwap { const TCHAR* Source; const TCHAR* Test; };
	const FFoliageSwap FoliageSwaps[] =
	{
		{ TEXT("/Game/STF/Pack03-LandscapePro/Environment/Foliage/GreenTrees/tree01/MI_dead-tree-leafs_master_Inst_Inst.MI_dead-tree-leafs_master_Inst_Inst"),
		  TEXT("/Game/Tricity_UT/Experiments/SukhnaDaylight_v2/Materials/MI_TreeLeaves_8af7b087.MI_TreeLeaves_8af7b087") },
		{ TEXT("/Game/STF/Pack03-LandscapePro/Environment/Foliage/GreenTrees/tree02/MI_dead-tree-leafs_master_Inst_Inst.MI_dead-tree-leafs_master_Inst_Inst"),
		  TEXT("/Game/Tricity_UT/Experiments/SukhnaDaylight_v2/Materials/MI_TreeLeaves_b4c02336.MI_TreeLeaves_b4c02336") },
	};

	TAutoConsoleVariable<int32> CVarLampMode(TEXT("tricity.light.lampmode"), 1,
		TEXT("Street lamps: 1 = directional luminaires while the lighting calibration is applied, legacy point pool otherwise (default); ")
		TEXT("2 = directional always; 0 = legacy point pool always (A/B)."));
	TAutoConsoleVariable<int32> CVarPoolSize(TEXT("tricity.light.poolsize"), 16, TEXT("Luminaire spot pool size on desktop (Android: min(6, this))."));
	TAutoConsoleVariable<float> CVarPoolRadius(TEXT("tricity.light.poolradius"), 9000.0f, TEXT("cm: luminaires farther than this from the camera are never lit."));
	TAutoConsoleVariable<float> CVarShadowFocus(TEXT("tricity.light.shadowfocus"), 1200.0f, TEXT("cm ahead of the camera used to rank shadow-casting luminaires."));
	TAutoConsoleVariable<float> CVarShadowHold(TEXT("tricity.light.shadowhold"), 0.5f, TEXT("s: minimum time between shadow-caster swaps."));
	TAutoConsoleVariable<float> CVarAdoptRadius(TEXT("tricity.light.adoptradius"), 450.0f, TEXT("cm: level point/spot lights this close to a luminaire are hidden while the director drives the lamps."));

	FString ProfileName(ETricityLightProfile P)
	{
		switch (P)
		{
		case ETricityLightProfile::Night: return TEXT("Night");
		case ETricityLightProfile::DayLegacy: return TEXT("DayLegacy");
		case ETricityLightProfile::DayPhysicalB: return TEXT("DayPhysicalB");
		case ETricityLightProfile::DayPhysicalC: return TEXT("DayPhysicalC");
		case ETricityLightProfile::DayPhysicalD: return TEXT("DayPhysicalD");
		case ETricityLightProfile::DayPhysicalE: return TEXT("DayPhysicalE");
		default: return TEXT("DayPhysical");
		}
	}

	bool ParseProfile(const FString& S, ETricityLightProfile& Out)
	{
		if (S.Equals(TEXT("night"), ESearchCase::IgnoreCase)) { Out = ETricityLightProfile::Night; return true; }
		if (S.Equals(TEXT("daylegacy"), ESearchCase::IgnoreCase) || S.Equals(TEXT("legacy"), ESearchCase::IgnoreCase)) { Out = ETricityLightProfile::DayLegacy; return true; }
		if (S.Equals(TEXT("dayphysical"), ESearchCase::IgnoreCase) || S.Equals(TEXT("physical"), ESearchCase::IgnoreCase) || S.Equals(TEXT("a"), ESearchCase::IgnoreCase)) { Out = ETricityLightProfile::DayPhysical; return true; }
		if (S.Equals(TEXT("dayphysicalb"), ESearchCase::IgnoreCase) || S.Equals(TEXT("b"), ESearchCase::IgnoreCase)) { Out = ETricityLightProfile::DayPhysicalB; return true; }
		if (S.Equals(TEXT("dayphysicalc"), ESearchCase::IgnoreCase) || S.Equals(TEXT("c"), ESearchCase::IgnoreCase)) { Out = ETricityLightProfile::DayPhysicalC; return true; }
		if (S.Equals(TEXT("dayphysicald"), ESearchCase::IgnoreCase) || S.Equals(TEXT("d"), ESearchCase::IgnoreCase)) { Out = ETricityLightProfile::DayPhysicalD; return true; }
		if (S.Equals(TEXT("dayphysicale"), ESearchCase::IgnoreCase) || S.Equals(TEXT("e"), ESearchCase::IgnoreCase)) { Out = ETricityLightProfile::DayPhysicalE; return true; }
		return false;
	}

	TSharedRef<FJsonObject> Vec(const FVector& V)
	{
		TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetNumberField(TEXT("x"), V.X); O->SetNumberField(TEXT("y"), V.Y); O->SetNumberField(TEXT("z"), V.Z);
		return O;
	}

	FString CVarStr(const TCHAR* Name)
	{
		IConsoleVariable* V = IConsoleManager::Get().FindConsoleVariable(Name);
		return V ? V->GetString() : FString(TEXT("<missing>"));
	}

	bool ChannelsOverlap(const FLightingChannels& A, const FLightingChannels& B)
	{
		return (A.bChannel0 && B.bChannel0) || (A.bChannel1 && B.bChannel1) || (A.bChannel2 && B.bChannel2);
	}

	bool IsTreeMesh(const UStaticMesh* SM)
	{
		return SM && SM->GetName().Contains(TEXT("tree"), ESearchCase::IgnoreCase);
	}

	bool IsLampMesh(const UStaticMesh* SM)
	{
		return SM && SM->GetName().Contains(TEXT("Lamp"));
	}

	/** Nearest tree instance (static mesh name contains "tree") to Loc. */
	bool FindNearestTree(UWorld* World, const FVector& Loc, UStaticMeshComponent*& OutComp, int32& OutInstance, FTransform& OutXf, double& OutDist)
	{
		OutComp = nullptr; OutInstance = INDEX_NONE; OutDist = TNumericLimits<double>::Max();
		if (!World) { return false; }
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			TArray<UStaticMeshComponent*> Comps;
			It->GetComponents<UStaticMeshComponent>(Comps);
			for (UStaticMeshComponent* C : Comps)
			{
				if (!C || !IsTreeMesh(C->GetStaticMesh())) { continue; }
				if (UInstancedStaticMeshComponent* ISM = Cast<UInstancedStaticMeshComponent>(C))
				{
					const int32 N = ISM->GetInstanceCount();
					for (int32 i = 0; i < N; ++i)
					{
						FTransform T;
						if (ISM->GetInstanceTransform(i, T, true))
						{
							const double D = FVector::Dist(T.GetLocation(), Loc);
							if (D < OutDist) { OutDist = D; OutComp = C; OutInstance = i; OutXf = T; }
						}
					}
				}
				else
				{
					const double D = FVector::Dist(C->GetComponentLocation(), Loc);
					if (D < OutDist) { OutDist = D; OutComp = C; OutInstance = INDEX_NONE; OutXf = C->GetComponentTransform(); }
				}
			}
		}
		return OutComp != nullptr;
	}
}

using namespace TricityLightCalib;

// ============================================================================
// Defaults, bounds, persistence
// ============================================================================
FTricityLightCalibration UTricityEnvironmentSubsystem::MakeDefaultCalibration()
{
	FTricityLightCalibration C;
	// Night: ClearNight sky/moon values; exposure LOCKED at a night EV chosen for real street lighting (~10-25 lx on the
	// road) instead of the preset's -1.6..-0.6 auto range (on M3.7 the ExposureFloor volume turned that into EV100 -0.6).
	// Starting point only (INFERRED): calibrate lamps alone first, then moon/sky, then headlights.
	C.Night.TimeOfDayHours = 22.5f;
	C.Night.SolarDeclinationDeg = 12.0f;
	C.Night.SunOrMoonLux = 0.14f;
	C.Night.SkyFill = 0.16f;
	C.Night.bExposureLocked = true;
	C.Night.LockedEV100 = 1.0f;
	C.Night.AutoMinEV100 = 0.0f;
	C.Night.AutoMaxEV100 = 2.0f;
	// Day legacy: overwritten with the effective legacy preset the first time the preview starts.
	C.DayLegacy.TimeOfDayHours = 11.0f;
	C.DayLegacy.SolarDeclinationDeg = 18.0f;
	C.DayLegacy.SunOrMoonLux = 11.5f;
	C.DayLegacy.SkyFill = 1.0f;
	C.DayLegacy.bExposureLocked = false;
	C.DayLegacy.LockedEV100 = 1.7f;
	C.DayLegacy.AutoMinEV100 = 0.2f;
	C.DayLegacy.AutoMaxEV100 = 3.2f;
	// Day physical, Preview A (2026-12-01 Chandigarh Daylight v1): the EXISTING physical review values
	// (TricityDaylightReview::MakeReviewState): 60 000 lx, 5800 K, 0.545 deg, sky 1.0, fixed EV100 13.5, effective weather/Lumen bias -1, bloom 0.05,
	// no fake lower-hemisphere bounce. Sun in MANUAL mode at the elevation/heading that review's ToD 15.64 h / declination
	// 20 deg produces in ComputeTricitySunRotation (40.0 deg, bearing 271 deg): a code value, NOT a surveyed October sun.
	FTricityLightProfileValues& A = C.DayPhysical;
	A.TimeOfDayHours = 15.64f;          // geographic mode only; keeps day/night logic and the MPC time of day in daytime
	A.SolarDeclinationDeg = 20.0f;
	A.SunOrMoonLux = 60000.0f;
	A.SkyFill = 1.0f;
	A.bExposureLocked = true;
	A.LockedEV100 = 13.5f;
	A.AutoMinEV100 = 11.0f;
	A.AutoMaxEV100 = 15.0f;
	A.bManualSun = true;
	A.SunElevationDeg = 40.0f;
	A.SunHeadingDeg = 271.0f;
	A.SunTemperatureK = 5800.0f;
	A.SunSourceAngleDeg = 0.545f;
	A.ExposureCompensationEV = -1.0f; // preserve the captured gameplay baseline post-process bias
	A.LocalExposureHighlightContrastScale = 1.0f;
	A.LocalExposureShadowContrastScale = 1.0f;
	A.LocalExposureDetailStrength = 1.0f;
	A.HazeMieScale = 1.0f;
	A.AerialPerspectiveScale = 1.0f;
	A.BloomIntensity = 0.05f;
	A.bLowerHemisphereBounce = false;
	// Four controlled profiles: A=13.5/1x, B=12.5/1x, C=13.5/1.5x, D=12.5/1.5x.
	C.DayPhysicalB = A;
	C.DayPhysicalB.LockedEV100 = 12.5f;
	// C and D are controlled Sky Light tests at 1.5x the captured current multiplier. All other values match A/B.
	C.DayPhysicalC = A;
	C.DayPhysicalC.SkyFill = A.SkyFill * 1.5f;
	C.DayPhysicalD = C.DayPhysicalB;
	C.DayPhysicalD.SkyFill = A.SkyFill * 1.5f;
	// Private daylight candidate retained for the next review pass: 60 klux, EV12, sky x1.5, -1 compensation.
	C.DayPhysicalD.LockedEV100 = 12.0f;
	// E (2026-12-20 Game Lighting Repair v1, L1+L2): D with bounded auto EV100 [10.8, 12.0] and no -1 compensation (about 1-2 stops
	// brighter than D, per the 2026-12-01 ladder: EV 13.5 was ~2 stops too dark at 60 klx), sky x1.2 (less blue shade than x1.5),
	// slower eye adaptation (2 stops/s up, 1 down) so leaving/entering buildings does not snap.
	C.DayPhysicalE = C.DayPhysicalD;
	C.DayPhysicalE.bExposureLocked = false;
	C.DayPhysicalE.AutoMinEV100 = 10.8f;
	C.DayPhysicalE.AutoMaxEV100 = 12.0f;
	C.DayPhysicalE.ExposureCompensationEV = 0.0f;
	C.DayPhysicalE.SkyFill = A.SkyFill * 1.2f;
	C.DayPhysicalE.AutoExposureSpeedUp = 2.0f;
	C.DayPhysicalE.AutoExposureSpeedDown = 1.0f;
	return C;
}

int32 UTricityEnvironmentSubsystem::SanitizeCalibration(FTricityLightCalibration& C)
{
	int32 Changed = 0;
	auto Clamp = [&Changed](float& V, float Lo, float Hi)
	{
		const float N = FMath::IsFinite(V) ? FMath::Clamp(V, Lo, Hi) : Lo;
		if (N != V) { ++Changed; V = N; }
	};
	for (ETricityLightProfile P : { ETricityLightProfile::Night, ETricityLightProfile::DayLegacy, ETricityLightProfile::DayPhysical, ETricityLightProfile::DayPhysicalB, ETricityLightProfile::DayPhysicalC, ETricityLightProfile::DayPhysicalD, ETricityLightProfile::DayPhysicalE })
	{
		FTricityLightProfileValues& V = C.Values(P);
		if (V.AutoExposureSpeedUp > 0.0f) { Clamp(V.AutoExposureSpeedUp, 0.1f, 20.0f); }
		if (V.AutoExposureSpeedDown > 0.0f) { Clamp(V.AutoExposureSpeedDown, 0.1f, 20.0f); }
		if (FTricityLightCalibration::IsPhysical(P))
		{
			Clamp(V.SunElevationDeg, 2.0f, 85.0f);
			if (!FMath::IsFinite(V.SunHeadingDeg)) { V.SunHeadingDeg = 270.0f; ++Changed; }
			const float H = FMath::Fmod(FMath::Fmod(V.SunHeadingDeg, 360.0f) + 360.0f, 360.0f);
			if (H != V.SunHeadingDeg) { V.SunHeadingDeg = H; }
			if (V.SunTemperatureK > 0.0f) { Clamp(V.SunTemperatureK, 4000.0f, 7500.0f); }
			// angular diameter: real sun ~0.53 deg; capped at 1.0 deg - an enlarged sun is not a haze control
			if (V.SunSourceAngleDeg > 0.0f) { Clamp(V.SunSourceAngleDeg, 0.3f, 1.0f); }
			Clamp(V.ExposureCompensationEV, -3.0f, 3.0f);
			Clamp(V.LocalExposureHighlightContrastScale, 0.0f, 1.0f);
			Clamp(V.LocalExposureShadowContrastScale, 0.0f, 1.0f);
			Clamp(V.LocalExposureDetailStrength, 0.0f, 4.0f);
			Clamp(V.HazeMieScale, 0.25f, 4.0f);
			Clamp(V.AerialPerspectiveScale, 0.5f, 3.0f);
			if (V.BloomIntensity >= 0.0f) { Clamp(V.BloomIntensity, 0.0f, 1.0f); }
		}
		const FTricityLightProfileBounds B = FTricityLightProfileBounds::Get(P);
		if (P == ETricityLightProfile::Night)
		{
			// night hours are 19..29 (i.e. 19:00..05:00); a day hour is moved into the night window, never accepted
			float H = FMath::IsFinite(V.TimeOfDayHours) ? V.TimeOfDayHours : 22.5f;
			if (H < 5.0f) { H += 24.0f; }
			Clamp(H, B.MinHours, B.MaxHours - 0.01f);
			if (H != V.TimeOfDayHours) { V.TimeOfDayHours = H; }
		}
		else
		{
			Clamp(V.TimeOfDayHours, B.MinHours, B.MaxHours);
		}
		Clamp(V.SolarDeclinationDeg, -23.5f, 23.5f);
		Clamp(V.SunAzimuthOffsetDeg, -180.0f, 180.0f);
		Clamp(V.SunOrMoonLux, B.MinSun, B.MaxSun);
		Clamp(V.SkyFill, B.MinSky, B.MaxSky);
		Clamp(V.LockedEV100, B.MinEV, B.MaxEV);
		Clamp(V.AutoMinEV100, B.MinEV, B.MaxEV - 0.25f);
		Clamp(V.AutoMaxEV100, V.AutoMinEV100 + 0.25f, B.MaxEV);
	}
	FTricityStreetLampValues& L = C.Lamps;
	Clamp(L.IntensityCd, 0.0f, 20000.0f);
	Clamp(L.OuterConeDeg, 10.0f, 80.0f);
	Clamp(L.InnerConeDeg, 0.0f, L.OuterConeDeg - 1.0f);
	Clamp(L.ReachCm, 500.0f, 6000.0f);
	Clamp(L.OutwardTiltDeg, 0.0f, 60.0f);
	Clamp(L.ShadowHysteresisCm, 0.0f, 5000.0f);
	const int32 Budget = FMath::Clamp(L.ShadowBudget, 0, 6);
	if (Budget != L.ShadowBudget) { L.ShadowBudget = Budget; ++Changed; }
	Clamp(C.HeadlightCd, 0.0f, 20000.0f);
	C.Version = 1;
	return Changed;
}

FString UTricityEnvironmentSubsystem::GetSavedCalibrationPath()
{
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Config"), TEXT("TricityLighting"), TEXT("CorridorLightingCalibration.json"));
}

static FString ShortMapName(const UWorld* World)
{
	return World ? FPackageName::GetShortName(UWorld::RemovePIEPrefix(World->GetOutermost()->GetName())) : FString();
}

FString UTricityEnvironmentSubsystem::GetMapLookPath() const
{
	// 2026-12-16 map lighting interface: a rig in the persistent level with an Exterior/Lab profile names the look first;
	// DefaultGame.ini [TricityMapLook] stays the fallback, so maps without a rig behave as before.
	FString File = UTricityMapLightingSubsystem::FindPersistentLookPath(GetWorld());
	if (!File.IsEmpty())
	{
		return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), File));
	}
	const FString Map = ShortMapName(GetWorld());
	if (Map.IsEmpty() || !GConfig->GetString(TEXT("TricityMapLook"), *Map, File, GGameIni) || File.IsEmpty())
	{
		return FString();
	}
	return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), File));
}

FString UTricityEnvironmentSubsystem::GetMapCalibrationPath() const
{
	return GetMapLookPath().IsEmpty() ? GetSavedCalibrationPath()
		: FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Config"), TEXT("TricityLighting"), ShortMapName(GetWorld()) + TEXT("_Calibration.json"));
}

static bool WriteCalibrationFile(const FTricityLightCalibration& C, const FString& Path)
{
	FString Json;
	if (!FJsonObjectConverter::UStructToJsonObjectString(C, Json))
	{
		return false;
	}
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
	return FFileHelper::SaveStringToFile(Json, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}

static bool ReadCalibrationFile(const FString& Path, FTricityLightCalibration& Out)
{
	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *Path))
	{
		return false;
	}
	FTricityLightCalibration C = UTricityEnvironmentSubsystem::MakeDefaultCalibration();
	if (!FJsonObjectConverter::JsonObjectStringToUStruct(Json, &C, 0, 0))
	{
		return false;
	}
	UTricityEnvironmentSubsystem::SanitizeCalibration(C);
	Out = C;
	return true;
}

bool UTricityEnvironmentSubsystem::SaveCalibration(FString* OutPath)
{
	FTricityLightCalibration ToSave = Calib;
	ToSave.bApplyOnStart = bCalibActive;
	const FString Path = GetMapCalibrationPath();
	const bool bOk = WriteCalibrationFile(ToSave, Path);
	if (OutPath) { *OutPath = Path; }
	UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityLight] Calibration %s -> %s (apply on start: %d)"), bOk ? TEXT("SAVED") : TEXT("SAVE FAILED"), *Path, ToSave.bApplyOnStart ? 1 : 0);
	return bOk;
}

bool UTricityEnvironmentSubsystem::ClearSavedCalibration()
{
	const FString Path = GetMapCalibrationPath();
	const bool bOk = !IFileManager::Get().FileExists(*Path) || IFileManager::Get().Delete(*Path);
	UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityLight] Saved calibration %s (%s)"), bOk ? TEXT("cleared") : TEXT("could not be deleted"), *Path);
	return bOk;
}

void UTricityEnvironmentSubsystem::LoadSavedCalibrationOnActivate()
{
	FTricityLightCalibration Loaded;
	if (!ReadCalibrationFile(GetMapCalibrationPath(), Loaded))
	{
		const FString Look = GetMapLookPath();
		if (Look.IsEmpty())
		{
			return;
		}
		if (!ReadCalibrationFile(Look, Loaded))
		{
			UE_LOG(LogTricityLightCalib, Warning, TEXT("[TricityLight] Map look %s cannot be read; the map keeps its default light"), *Look);
			return;
		}
		UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityLight] Map look %s"), *Look);
	}
	Calib = Loaded;
	bCalibValuesInitialised = true;
	bCalibDayLegacyRecorded = true;   // the saved DayLegacy values are the user's, never re-recorded over
	UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityLight] Saved calibration loaded (%s, apply on start %d)"), *ProfileName(Calib.Profile), Calib.bApplyOnStart ? 1 : 0);
	if (Calib.bApplyOnStart)
	{
		SetCalibrationPreview(true);
	}
}

// ============================================================================
// Overlay
// ============================================================================
FTricityWeatherState UTricityEnvironmentSubsystem::ComposeEffectiveState(const FTricityWeatherState& W) const
{
	if (!IsCalibOverlayApplied())
	{
		return W;
	}
	const FTricityLightProfileValues& V = Calib.Active();
	FTricityWeatherState S;
	switch (Calib.Profile)
	{
	case ETricityLightProfile::Night:     S = ResolvePresetState(ETricityWeatherPreset::ClearNight); break;
	case ETricityLightProfile::DayLegacy: S = ResolvePresetState(CalibBaseline.RecordedDayPreset); break;
	default:                              S = ResolvePresetState(ETricityWeatherPreset::ExpPhysicalDaylight); break;
	}
	// Weather keeps what weather owns.
	S.CloudCoverage = W.CloudCoverage;
	S.CloudDensity = W.CloudDensity;
	S.CloudLayerBottomKm = W.CloudLayerBottomKm;
	S.CloudLayerHeightKm = W.CloudLayerHeightKm;
	S.RainIntensity = W.RainIntensity;
	S.WindIntensity = W.WindIntensity;
	S.WindDirectionDeg = W.WindDirectionDeg;
	S.TargetRoadWetness = W.TargetRoadWetness;
	S.TargetPuddleIntensity = W.TargetPuddleIntensity;
	S.SurfaceDust = W.SurfaceDust;
	S.WetnessAccumulationRate = W.WetnessAccumulationRate;
	S.WetnessDryingRate = W.WetnessDryingRate;
	S.RainAudioVolume = W.RainAudioVolume;
	S.WindAudioVolume = W.WindAudioVolume;
	S.ThunderEventsPerMinute = W.ThunderEventsPerMinute;
	// Profile owns light + exposure. Physical and legacy values are never mixed: each profile has its own numbers.
	S.TimeOfDayHours = FMath::Fmod(V.TimeOfDayHours, 24.0f);
	S.SolarDeclinationDeg = V.SolarDeclinationDeg;
	if (FTricityLightCalibration::IsPhysical(Calib.Profile))
	{
		S.CalibrationMode = ETricityLightingCalibration::PhysicalLux;
		S.SunIlluminanceLux = V.SunOrMoonLux;
		S.ExposureCompensationEV = V.ExposureCompensationEV;
		S.LumenExposureCompensationDeltaEV = 0.0f;   // 2026-12-03: the preview profile owns exposure; no tier delta from the base preset
		if (V.SunTemperatureK > 0.0f) { S.SunTemperatureK = V.SunTemperatureK; }
		S.SunColor = FLinearColor::White;          // white balance fixed: temperature is the only sun colour control
		S.SkyLightTint = FLinearColor::White;
		if (V.SunSourceAngleDeg > 0.0f) { S.SunSourceAngleDeg = V.SunSourceAngleDeg; }
		if (V.BloomIntensity >= 0.0f) { S.BloomIntensity = V.BloomIntensity; }
		// Atmosphere: UE 5.3 native component values, with Mie (haze) and aerial perspective as explicit multipliers.
		const USkyAtmosphereComponent* Native = GetDefault<USkyAtmosphereComponent>();
		S.bUseNativeAtmosphereDefaults = false;
		S.RayleighScatteringScale = Native->RayleighScatteringScale;
		S.MieScatteringScale = Native->MieScatteringScale * V.HazeMieScale;
		S.MieAnisotropy = Native->MieAnisotropy;
		S.AerialPerspectiveViewDistanceScale = Native->AerialPespectiveViewDistanceScale * V.AerialPerspectiveScale;
		// Height fog from the physical review (thin, starts 100 m out: never a uniform veil in front of the first tree)
		S.FogDensity = 0.0006f * V.HazeMieScale;
		S.FogStartDistance = 10000.0f;
		S.FogMaxOpacity = 0.25f;
		S.SecondFogDensity = 0.0f;
		S.LocalExposureHighlightContrastScale = V.LocalExposureHighlightContrastScale;
		S.LocalExposureShadowContrastScale = V.LocalExposureShadowContrastScale;
		S.LocalExposureDetailStrength = V.LocalExposureDetailStrength;
		if (!V.bLowerHemisphereBounce)
		{
			S.LowerHemisphereBounceColor = FLinearColor::Black;   // Lumen supplies ground bounce; no second synthetic one
		}
	}
	else
	{
		S.CalibrationMode = ETricityLightingCalibration::LegacyArtistic;
		S.SunIntensity = V.SunOrMoonLux;
	}
	S.SkyLightIntensity = V.SkyFill;
	if (V.bExposureLocked)
	{
		S.ExposureMode = ETricityExposureMode::FixedEV100;
		S.FixedExposureEV100 = V.LockedEV100;
	}
	else
	{
		S.ExposureMode = ETricityExposureMode::AutoBounded;
		S.AutoExposureMinEV100 = V.AutoMinEV100;
		S.AutoExposureMaxEV100 = V.AutoMaxEV100;
	}
	if (V.AutoExposureSpeedUp > 0.0f) { S.AutoExposureSpeedUp = V.AutoExposureSpeedUp; }       // 2026-12-20 repair L1
	if (V.AutoExposureSpeedDown > 0.0f) { S.AutoExposureSpeedDown = V.AutoExposureSpeedDown; }
	if (Calib.Headlights == ETricityCalibHeadlightMode::On)
	{
		S.HeadlightIntensityMultiplier = Calib.HeadlightCd / 260.0f;   // UpdateVehicleWeatherAndTraction: cd = 260 * multiplier
	}
	else if (Calib.Headlights == ETricityCalibHeadlightMode::Off)
	{
		S.HeadlightIntensityMultiplier = 0.0f;
	}
	return S;
}

void UTricityEnvironmentSubsystem::CaptureCalibrationBaseline()
{
	CalibBaseline.bValid = true;
	CalibBaseline.FromPreset = FromPreset;
	CalibBaseline.TargetPreset = TargetPreset;
	CalibBaseline.FromState = FromState;
	CalibBaseline.TargetState = TargetState;
	CalibBaseline.CurrentState = CurrentState;
	CalibBaseline.bInTransition = bInTransition;
	CalibBaseline.TransitionElapsedSec = TransitionElapsedSec;
	CalibBaseline.TransitionDurationSec = TransitionDurationSec;
	CalibBaseline.bExposureOverride = bExposureOverride;
	CalibBaseline.ExposureOverrideEV100 = ExposureOverrideEV100;
	CalibBaseline.PresetSource = ActivePresetSource;
	CalibBaseline.RecordedDayPreset = (TargetPreset == ETricityWeatherPreset::ClearNight || TargetPreset == ETricityWeatherPreset::ExpPhysicalDaylight)
		? LastDayPreset : TargetPreset;

	if (!bCalibValuesInitialised)
	{
		Calib = MakeDefaultCalibration();
		bCalibValuesInitialised = true;
	}
	if (!bCalibDayLegacyRecorded)
	{
		// Record the EFFECTIVE legacy preset: its values, plus the exposure range the view actually resolves to (a bound
		// volume such as M37_ExposureFloor can raise the minimum).
		const FTricityWeatherState L = ResolvePresetState(CalibBaseline.RecordedDayPreset);
		FTricityLightProfileValues& D = Calib.DayLegacy;
		D.TimeOfDayHours = (TargetPreset == CalibBaseline.RecordedDayPreset) ? CurrentState.TimeOfDayHours : L.TimeOfDayHours;
		D.SolarDeclinationDeg = L.SolarDeclinationDeg;
		D.SunOrMoonLux = L.SunIntensity;
		D.SkyFill = L.SkyLightIntensity;
		D.bExposureLocked = false;
		D.AutoMinEV100 = L.AutoExposureMinEV100;
		D.AutoMaxEV100 = L.AutoExposureMaxEV100;
		if (UWorld* World = GetWorld())
		{
			// Bound exposure volumes that contain the camera
			const FVector View = GetViewLocation();
			for (TActorIterator<APostProcessVolume> It(World); It; ++It)
			{
				if (*It == PostProcessVolume.Get() || !It->bEnabled || It->bUnbound) { continue; }
				const FPostProcessSettings& P = It->Settings;
				if (P.bOverride_AutoExposureMinBrightness && It->EncompassesPoint(View, 0.0f, nullptr) && It->Priority >= (PostProcessVolume.IsValid() ? PostProcessVolume->Priority : 0.0f))
				{
					D.AutoMinEV100 = FMath::Max(D.AutoMinEV100, P.AutoExposureMinBrightness);
				}
			}
		}
		D.AutoMinEV100 = FMath::Min(D.AutoMinEV100, D.AutoMaxEV100);
		D.LockedEV100 = 0.5f * (D.AutoMinEV100 + D.AutoMaxEV100);
		bCalibDayLegacyRecorded = true;
		UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityLight] Recorded effective legacy day preset %s: ToD %.2f h, sun %.2f (legacy lux), sky %.2f, auto EV100 [%.2f..%.2f] (preset range [%.2f..%.2f])"),
			*GetPresetName(CalibBaseline.RecordedDayPreset), D.TimeOfDayHours, D.SunOrMoonLux, D.SkyFill, D.AutoMinEV100, D.AutoMaxEV100,
			L.AutoExposureMinEV100, L.AutoExposureMaxEV100);
	}
}

void UTricityEnvironmentSubsystem::SetCalibrationPreview(bool bEnable)
{
	if (!bEnable)
	{
		ResetCalibration();
		return;
	}
	if (!bDirectorActive)
	{
		ActivateDirector();
	}
	if (bCalibActive)
	{
		return;
	}
	CaptureCalibrationBaseline();
	if (!Calib.bApplyOnStart)
	{
		// start on the profile that matches what is on screen
		const bool bNightNow = IsNightHours(CurrentState.TimeOfDayHours);
		if (bNightNow) { Calib.Profile = ETricityLightProfile::Night; }
		else if (Calib.Profile == ETricityLightProfile::Night) { Calib.Profile = ETricityLightProfile::DayLegacy; }   // never night light by day
	}
	SanitizeCalibration(Calib);
	bCalibActive = true;
	bCalibShowBaseline = false;
	CalibHeldWeatherNote.Reset();
	RefreshCalibrationNow();
	UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityLight] Preview ON (profile %s). Baseline: preset %s, ToD %.2f h. Lighting is now held by the preview."),
		*ProfileName(Calib.Profile), *GetPresetName(CalibBaseline.TargetPreset), CalibBaseline.CurrentState.TimeOfDayHours);
}

void UTricityEnvironmentSubsystem::SetCalibration(const FTricityLightCalibration& NewCalib)
{
	if (!bCalibActive)
	{
		SetCalibrationPreview(true);
	}
	Calib = NewCalib;
	SanitizeCalibration(Calib);
	bCalibValuesInitialised = true;
	RefreshCalibrationNow();
}

void UTricityEnvironmentSubsystem::SetCalibrationShowBaseline(bool bShowBaseline)
{
	if (!bCalibActive || bCalibShowBaseline == bShowBaseline)
	{
		return;
	}
	bCalibShowBaseline = bShowBaseline;
	RefreshCalibrationNow();
	UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityLight] A/B -> %s"), bShowBaseline ? TEXT("BASELINE (overlay bypassed)") : TEXT("PREVIEW"));
}

void UTricityEnvironmentSubsystem::ResetCalibration()
{
	const bool bWasActive = bCalibActive;
	bCalibActive = false;
	bCalibShowBaseline = false;
	if (CalibBaseline.bValid)
	{
		FromPreset = CalibBaseline.FromPreset;
		TargetPreset = CalibBaseline.TargetPreset;
		FromState = CalibBaseline.FromState;
		TargetState = CalibBaseline.TargetState;
		CurrentState = CalibBaseline.CurrentState;
		bInTransition = CalibBaseline.bInTransition;
		TransitionElapsedSec = CalibBaseline.TransitionElapsedSec;
		TransitionDurationSec = CalibBaseline.TransitionDurationSec;
		bExposureOverride = CalibBaseline.bExposureOverride;
		ExposureOverrideEV100 = CalibBaseline.ExposureOverrideEV100;
		ActivePresetSource = CalibBaseline.PresetSource;
		CalibBaseline.bValid = false;
	}
	CalibHeldWeatherNote.Reset();
	ApplyFoliageTestMaterials(false);
	DestroyGreyCards();
	if (bDirectorActive)
	{
		bSkyCaptureInvalid = true;
		RefreshCalibrationNow();   // overlay off: legacy lamps, level lights restored, PPV priority restored
	}
	if (bWasActive)
	{
		UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityLight] Preview OFF: baseline restored (preset %s, ToD %.2f h)."), *GetPresetName(TargetPreset), CurrentState.TimeOfDayHours);
	}
}

void UTricityEnvironmentSubsystem::NoteWeatherChangeDuringPreview(ETricityWeatherPreset NewPreset)
{
	if (!IsCalibOverlayApplied())
	{
		return;
	}
	CalibHeldWeatherNote = FString::Printf(TEXT("Weather changed to %s during the preview: clouds/rain/wetness follow it, lighting stays on the %s profile."),
		*GetPresetName(NewPreset), *ProfileName(Calib.Profile));
	UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityLight] %s"), *CalibHeldWeatherNote);
}

void UTricityEnvironmentSubsystem::RefreshCalibrationNow()
{
	++CalibRevision;
	if (bCalibActive)
	{
		SanitizeCalibration(Calib);
	}
	ApplyFoliageTestMaterials(IsCalibOverlayApplied() && Calib.bFoliageTestMaterial);
	ApplyReviewHelperVisibility();
	if (!bDirectorActive)
	{
		return;
	}
	// Works while the menu pauses the world: components update their render state without a world tick. A LOCKED
	// exposure (min == max) is applied on the next frame (PostProcessEyeAdaptation forces the target when the range is
	// empty, VERIFIED in engine source); AUTO exposure adapts with world time, so it only settles while unpaused.
	ApplyLightingAndAtmosphere(CurrentState, true);
	const FTricityWeatherState Eff = ComposeEffectiveState(CurrentState);
	UpdateMaterialParameterCollection(Eff, 0.0f);
	UpdateVehicleWeatherAndTraction(Eff, 0.0f);
	if (UseDirectionalLuminaires())
	{
		for (auto& L : LampPool) { if (L.IsValid()) { L->SetVisibility(false); } }
		UpdateStreetLuminaires(Eff, 0.0f, true);
	}
	else
	{
		LampPoolUpdateAccum = 1.0f;
		UpdateNightLampPool(Eff, 0.0f);
	}
}

void UTricityEnvironmentSubsystem::EnforceExposureOwnership()
{
	APostProcessVolume* Owned = PostProcessVolume.Get();
	UWorld* World = GetWorld();
	if (!Owned || !World)
	{
		return;
	}
	auto Resort = [World, Owned]()
	{
		// UWorld keeps PostProcessVolumes sorted by priority on insertion; re-insert after a priority change.
		World->RemovePostProcessVolume(Owned);
		World->InsertPostProcessVolume(Owned);
	};
	if (IsCalibOverlayApplied())
	{
		float MaxCompeting = -TNumericLimits<float>::Max();
		CompetingExposureVolumes.Reset();
		for (TActorIterator<APostProcessVolume> It(World); It; ++It)
		{
			// A bounded indoor volume is meant to win while the camera is inside it; daylight still rules everywhere else.
			if (*It == Owned || !It->bEnabled || (!It->bUnbound && It->ActorHasTag(TEXT("TricityIndoorExposure")))) { continue; }
			const FPostProcessSettings& P = It->Settings;
			if (P.bOverride_AutoExposureMinBrightness || P.bOverride_AutoExposureMaxBrightness || P.bOverride_AutoExposureMethod || P.bOverride_AutoExposureBias)
			{
				CompetingExposureVolumes.Add(FString::Printf(TEXT("%s (priority %.1f, %s)"), *It->GetName(), It->Priority, It->bUnbound ? TEXT("unbound") : TEXT("bound")));
				MaxCompeting = FMath::Max(MaxCompeting, It->Priority);
			}
		}
		if (!bOwnedPPVPriorityRaised)
		{
			SavedOwnedPPVPriority = Owned->Priority;
		}
		if (CompetingExposureVolumes.Num() > 0 && Owned->Priority <= MaxCompeting)
		{
			Owned->Priority = MaxCompeting + 1.0f;
			bOwnedPPVPriorityRaised = true;
			Resort();
		}
	}
	else if (bOwnedPPVPriorityRaised)
	{
		Owned->Priority = SavedOwnedPPVPriority;
		bOwnedPPVPriorityRaised = false;
		Resort();
	}
}

void UTricityEnvironmentSubsystem::ApplyFoliageTestMaterials(bool bTest)
{
	if (bTest == bFoliageTestApplied)
	{
		return;
	}
	if (!bTest)
	{
		for (int32 i = 0; i < FoliageSwappedComps.Num(); ++i)
		{
			if (UStaticMeshComponent* C = FoliageSwappedComps[i].Get())
			{
				const TArray<TObjectPtr<UMaterialInterface>>& Orig = FoliageSwappedOriginal[i];
				const int32 N = C->GetNumMaterials();
				for (int32 s = 0; s < N; ++s)
				{
					C->SetMaterial(s, Orig.IsValidIndex(s) ? Orig[s].Get() : nullptr);
				}
				C->OverrideMaterials = Orig;
				C->MarkRenderStateDirty();
			}
		}
		FoliageSwappedComps.Reset();
		FoliageSwappedOriginal.Reset();
		bFoliageTestApplied = false;
		return;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	TMap<FString, UMaterialInterface*> Map;
	FoliageTestMaterials.Reset();
	for (const FFoliageSwap& Sw : FoliageSwaps)
	{
		if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, Sw.Test, nullptr, LOAD_Quiet | LOAD_NoWarn))
		{
			Map.Add(Sw.Source, M);
			FoliageTestMaterials.Add(M);
		}
	}
	if (Map.Num() == 0)
	{
		UE_LOG(LogTricityLightCalib, Warning, TEXT("[TricityLight] Private SukhnaDaylight_v2 foliage test materials were not found; source foliage materials remain active."));
		return;
	}
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		TArray<UStaticMeshComponent*> Comps;
		It->GetComponents<UStaticMeshComponent>(Comps);
		for (UStaticMeshComponent* C : Comps)
		{
			UStaticMesh* SM = C ? C->GetStaticMesh() : nullptr;
			if (!IsTreeMesh(SM)) { continue; }
			const TArray<FStaticMaterial>& Slots = SM->GetStaticMaterials();
			bool bRecorded = false;
			for (int32 s = 0; s < Slots.Num(); ++s)
			{
				const UMaterialInterface* Src = Slots[s].MaterialInterface;
				UMaterialInterface* const* Test = Src ? Map.Find(Src->GetPathName()) : nullptr;
				if (!Test) { continue; }
				if (!bRecorded)
				{
					FoliageSwappedComps.Add(C);
					FoliageSwappedOriginal.Add(C->OverrideMaterials);
					bRecorded = true;
				}
				C->SetMaterial(s, *Test);
			}
		}
	}
	bFoliageTestApplied = true;
	UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityLight] Foliage A/B: private test leaf materials on %d tree components (component overrides only)."), FoliageSwappedComps.Num());
}

// ============================================================================
// Street luminaires
// ============================================================================
bool UTricityEnvironmentSubsystem::UseDirectionalLuminaires() const
{
	const int32 Mode = CVarLampMode.GetValueOnGameThread();
	if (Mode <= 0) { return false; }
	if (Mode >= 2) { return true; }
	return IsCalibOverlayApplied();
}

bool UTricityEnvironmentSubsystem::GetLuminaireLayout(const UStaticMesh* Mesh, TArray<FVector>& OutLocalPos, TArray<FVector>& OutLocalArm, bool& bOutVerified)
{
	OutLocalPos.Reset(); OutLocalArm.Reset(); bOutVerified = false;
	if (!Mesh)
	{
		return false;
	}
	if (Mesh->GetName() == TEXT("SM_Realism_TwinArmLamp"))
	{
		// VERIFIED 2026-12-01 from LOD0 triangles (WorldCompiler/design/Lighting/CorridorDayNight_v1/data/probe_assets.json):
		// lens box x[-9,9] y[+-205..+-251] z[1016,1021] cm (downward face at z=1016, normal -Z) under a housing
		// x[-12,12] y[+-199..+-257] z[1020,1034]; one luminaire at the end of each arm (+Y and -Y). The spot sits 1 cm
		// under the lens face so it is outside the housing. (M3.7 head cards/spots were estimated 218 cm out and ~29 cm low.)
		OutLocalPos = { FVector(0.0, 228.0, 1015.0), FVector(0.0, -228.0, 1015.0) };
		OutLocalArm = { FVector(0.0, 1.0, 0.0), FVector(0.0, -1.0, 0.0) };
		bOutVerified = true;
		return true;
	}
	// ESTIMATED fallback for unknown lamp meshes (same rule as the M3.7 builder): heads at 85% of the longer horizontal
	// half-extent, at the top of the bounds; a single head at the top centre if the mesh is not wide.
	const FBox B = Mesh->GetBoundingBox();
	const FVector C = B.GetCenter();
	const FVector E = B.GetExtent();
	const bool bAlongX = E.X >= E.Y;
	const double Arm = FMath::Max(E.X, E.Y);
	if (Arm < 60.0)
	{
		OutLocalPos = { FVector(C.X, C.Y, B.Max.Z - 10.0) };
		OutLocalArm = { FVector(1.0, 0.0, 0.0) };
		return true;
	}
	for (int32 Sgn : { 1, -1 })
	{
		const FVector Dir = bAlongX ? FVector(Sgn, 0.0, 0.0) : FVector(0.0, Sgn, 0.0);
		OutLocalPos.Add(FVector(C.X, C.Y, B.Max.Z - 15.0) + Dir * Arm * 0.85);
		OutLocalArm.Add(Dir);
	}
	return true;
}

void UTricityEnvironmentSubsystem::GatherLuminaires()
{
	bLuminairesGathered = true;
	Luminaires.Reset();
	LuminaireFixtureCount = 0;
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		TArray<UStaticMeshComponent*> Comps;
		It->GetComponents<UStaticMeshComponent>(Comps);
		for (UStaticMeshComponent* C : Comps)
		{
			const UStaticMesh* SM = C ? C->GetStaticMesh() : nullptr;
			if (!IsLampMesh(SM)) { continue; }
			TArray<FVector> LocalPos, LocalArm;
			bool bVerified = false;
			if (!GetLuminaireLayout(SM, LocalPos, LocalArm, bVerified)) { continue; }
			auto AddFixture = [&](const FTransform& T)
			{
				const int32 Fixture = LuminaireFixtureCount++;
				for (int32 k = 0; k < LocalPos.Num(); ++k)
				{
					FTricityLuminaire L;
					L.Pos = T.TransformPosition(LocalPos[k]);
					FVector Arm = T.TransformVectorNoScale(LocalArm[k]);
					Arm.Z = 0.0;
					L.ArmDir = Arm.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
					L.Fixture = Fixture;
					L.bVerifiedLayout = bVerified;
					Luminaires.Add(L);
				}
			};
			if (UInstancedStaticMeshComponent* ISM = Cast<UInstancedStaticMeshComponent>(C))
			{
				const int32 N = ISM->GetInstanceCount();
				for (int32 i = 0; i < N; ++i)
				{
					FTransform T;
					if (ISM->GetInstanceTransform(i, T, true)) { AddFixture(T); }
				}
			}
			else
			{
				AddFixture(C->GetComponentTransform());
			}
		}
	}

	// Level lamp lights that sit on a luminaire are adopted: hidden while the director drives the lamps, never stacked.
	AdoptedLevelLights.Reset();
	AdoptedPrevVisible.Reset();
	bAdoptedHidden = false;
	const double AdoptR = CVarAdoptRadius.GetValueOnGameThread();
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (It->ActorHasTag(TEXT("TricityLocalInteriorLight")) || *It == LuminairePoolActor.Get() || *It == LampPoolActor.Get() || It->IsA<APawn>() || (It->GetAttachParentActor() && It->GetAttachParentActor()->IsA<APawn>()))
		{
			continue;
		}
		TArray<ULocalLightComponent*> Lights;
		It->GetComponents<ULocalLightComponent>(Lights);
		for (ULocalLightComponent* LC : Lights)
		{
			const FVector P = LC->GetComponentLocation();
			for (const FTricityLuminaire& L : Luminaires)
			{
				if (FVector::DistSquared(P, L.Pos) < AdoptR * AdoptR)
				{
					AdoptedLevelLights.Add(LC);
					AdoptedPrevVisible.Add(LC->IsVisible());
					break;
				}
			}
		}
	}
	int32 Verified = 0;
	for (const FTricityLuminaire& L : Luminaires) { Verified += L.bVerifiedLayout ? 1 : 0; }
	UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityLight] Luminaires: %d on %d fixtures (%d at verified lens positions, %d estimated); %d level lamp lights adopted"),
		Luminaires.Num(), LuminaireFixtureCount, Verified, Luminaires.Num() - Verified, AdoptedLevelLights.Num());
}

void UTricityEnvironmentSubsystem::SetAdoptedLevelLightsHidden(bool bHide)
{
	if (bHide == bAdoptedHidden)
	{
		return;
	}
	for (int32 i = 0; i < AdoptedLevelLights.Num(); ++i)
	{
		if (ULocalLightComponent* LC = AdoptedLevelLights[i].Get())
		{
			if (bHide) { AdoptedPrevVisible[i] = LC->IsVisible(); LC->SetVisibility(false); }
			else { LC->SetVisibility(AdoptedPrevVisible[i]); }
		}
	}
	bAdoptedHidden = bHide;
}

void UTricityEnvironmentSubsystem::HideLuminairePool()
{
	for (int32 k = 0; k < LuminairePool.Num(); ++k)
	{
		if (USpotLightComponent* Spot = LuminairePool[k].Get())
		{
			if (Spot->IsVisible()) { Spot->SetVisibility(false); }
			if (Spot->CastShadows) { Spot->SetCastShadows(false); }
		}
		if (LuminaireSlot.IsValidIndex(k)) { LuminaireSlot[k] = INDEX_NONE; }
	}
	ShadowedLuminaires.Reset();
}

int32 UTricityEnvironmentSubsystem::UpdateShadowSetWithHysteresis(TArray<int32>& InOut, const TArray<TPair<float, int32>>& Sorted, int32 Budget, float HysteresisCm, bool bAllowChallenge)
{
	int32 Changes = 0;
	TMap<int32, float> Score;
	for (const TPair<float, int32>& P : Sorted) { Score.Add(P.Value, P.Key); }
	// members that left the candidate list lose their shadow
	for (int32 i = InOut.Num() - 1; i >= 0; --i)
	{
		if (!Score.Contains(InOut[i])) { InOut.RemoveAt(i); ++Changes; }
	}
	Budget = FMath::Max(0, Budget);
	auto WorstIndex = [&]() { int32 W = 0; for (int32 i = 1; i < InOut.Num(); ++i) { if (Score[InOut[i]] > Score[InOut[W]]) { W = i; } } return W; };
	while (InOut.Num() > Budget) { InOut.RemoveAt(WorstIndex()); ++Changes; }
	// fill free budget with the best candidates
	for (const TPair<float, int32>& P : Sorted)
	{
		if (InOut.Num() >= Budget) { break; }
		if (!InOut.Contains(P.Value)) { InOut.Add(P.Value); ++Changes; }
	}
	if (!bAllowChallenge || InOut.Num() == 0)
	{
		return Changes;
	}
	// a challenger replaces the worst member only when it is better by more than the hysteresis margin
	for (const TPair<float, int32>& P : Sorted)
	{
		if (InOut.Contains(P.Value)) { continue; }
		const int32 W = WorstIndex();
		if (Score[InOut[W]] > P.Key + HysteresisCm) { InOut[W] = P.Value; ++Changes; }
		else { break; }   // sorted ascending: no later challenger can do better
	}
	return Changes;
}

void UTricityEnvironmentSubsystem::UpdateStreetLuminaires(const FTricityWeatherState& S, float DeltaTime, bool bForce)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	if (!bLuminairesGathered)
	{
		GatherLuminaires();
	}
	// The director owns lamp light whenever it drives the luminaires: authored level lamp lights stay off day and night.
	SetAdoptedLevelLightsHidden(true);

	const FTricityStreetLampValues& L = Calib.Lamps;
	if (!IsNightHours(S.TimeOfDayHours) || !L.bEnabled || Luminaires.Num() == 0)
	{
		HideLuminairePool();
		return;
	}
	const bool bAndroid = (ActiveProfile == ETricityEnvironmentProfile::AndroidLow) || PLATFORM_ANDROID;
	const int32 PoolSize = FMath::Clamp(CVarPoolSize.GetValueOnGameThread(), 1, 48);
	const int32 N = bAndroid ? FMath::Min(6, PoolSize) : PoolSize;
	if (!LuminairePoolActor.IsValid() || LuminairePool.Num() != N)
	{
		if (LuminairePoolActor.IsValid()) { LuminairePoolActor->Destroy(); }
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SP.ObjectFlags |= RF_Transient;
		AActor* A = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, SP);
		if (!A)
		{
			return;
		}
		USceneComponent* Root = NewObject<USceneComponent>(A, TEXT("LuminairePoolRoot"));
		A->SetRootComponent(Root);
		Root->SetMobility(EComponentMobility::Movable);
		Root->RegisterComponent();
		LuminairePoolActor = A;
		LuminairePool.Reset();
		for (int32 i = 0; i < N; ++i)
		{
			USpotLightComponent* Spot = NewObject<USpotLightComponent>(A);
			Spot->SetMobility(EComponentMobility::Movable);
			Spot->SetupAttachment(Root);
			Spot->SetIntensityUnits(ELightUnits::Candelas);
			Spot->SetCastShadows(false);
			Spot->bAffectTranslucentLighting = false;   // distant lamps stay cheap
			Spot->VolumetricScatteringIntensity = 0.0f;
			Spot->SetSourceRadius(9.0f);                // lens half-width (18 cm)
			Spot->SetSourceLength(46.0f);               // lens length along the arm
			Spot->SetVisibility(false);
			Spot->RegisterComponent();
			LuminairePool.Add(Spot);
		}
		LuminaireSlot.Init(INDEX_NONE, N);
		ShadowedLuminaires.Reset();
		bForce = true;
	}

	LuminaireUpdateAccum += DeltaTime;
	if (!bForce && LuminaireUpdateAccum < 0.2f)
	{
		return;
	}
	LuminaireUpdateAccum = 0.0f;

	FRotator ViewRot;
	const FVector View = GetViewLocation(&ViewRot);
	const double Radius = CVarPoolRadius.GetValueOnGameThread();
	TArray<TPair<double, int32>> ByDist;
	for (int32 i = 0; i < Luminaires.Num(); ++i)
	{
		const double D = FVector::Dist(Luminaires[i].Pos, View);
		if (D < Radius) { ByDist.Emplace(D, i); }
	}
	ByDist.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
	TSet<int32> Wanted;
	for (int32 i = 0; i < ByDist.Num() && i < N; ++i) { Wanted.Add(ByDist[i].Value); }

	// keep stable slot assignments (no flicker as the viewer moves), then fill free slots
	TSet<int32> Assigned;
	for (int32 k = 0; k < N; ++k)
	{
		if (LuminaireSlot[k] != INDEX_NONE && !Wanted.Contains(LuminaireSlot[k])) { LuminaireSlot[k] = INDEX_NONE; }
		if (LuminaireSlot[k] != INDEX_NONE) { Assigned.Add(LuminaireSlot[k]); }
	}
	for (const int32 Lum : Wanted)
	{
		if (Assigned.Contains(Lum)) { continue; }
		for (int32 k = 0; k < N; ++k)
		{
			if (LuminaireSlot[k] == INDEX_NONE) { LuminaireSlot[k] = Lum; Assigned.Add(Lum); break; }
		}
	}

	// shadow budget: rank pooled luminaires by distance to a focus point ahead of the camera (where the driver looks)
	FVector Fwd = ViewRot.Vector();
	Fwd.Z = 0.0;
	Fwd = Fwd.GetSafeNormal();
	const FVector Focus = View + Fwd * CVarShadowFocus.GetValueOnGameThread();
	TArray<TPair<float, int32>> Ranked;
	for (const int32 Lum : Assigned) { Ranked.Emplace((float)FVector::Dist(Luminaires[Lum].Pos, Focus), Lum); }
	Ranked.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key; });
	const double Now = World->GetRealTimeSeconds();
	const bool bAllowChallenge = (Now - LastShadowSwapTime) >= CVarShadowHold.GetValueOnGameThread();
	const TArray<int32> Before = ShadowedLuminaires;
	UpdateShadowSetWithHysteresis(ShadowedLuminaires, Ranked, L.ShadowBudget, L.ShadowHysteresisCm, bAllowChallenge);
	if (Before.Num() != ShadowedLuminaires.Num() || Before != ShadowedLuminaires)
	{
		if (Before.Num() > 0) { ++ShadowSwapCount; }
		LastShadowSwapTime = Now;
	}

	const float Tilt = FMath::DegreesToRadians(L.OutwardTiltDeg);
	for (int32 k = 0; k < N; ++k)
	{
		USpotLightComponent* Spot = LuminairePool[k].Get();
		if (!Spot) { continue; }
		const int32 Lum = LuminaireSlot[k];
		if (Lum == INDEX_NONE)
		{
			if (Spot->IsVisible()) { Spot->SetVisibility(false); }
			if (Spot->CastShadows) { Spot->SetCastShadows(false); }
			continue;
		}
		const FTricityLuminaire& Lu = Luminaires[Lum];
		const FVector Dir = (FVector(0.0, 0.0, -1.0) * FMath::Cos(Tilt) + Lu.ArmDir * FMath::Sin(Tilt)).GetSafeNormal();
		Spot->SetWorldLocationAndRotation(Lu.Pos, Dir.Rotation());
		Spot->SetIntensity(L.IntensityCd);
		Spot->SetOuterConeAngle(L.OuterConeDeg);
		Spot->SetInnerConeAngle(FMath::Min(L.InnerConeDeg, L.OuterConeDeg - 1.0f));
		Spot->SetAttenuationRadius(L.ReachCm);
		Spot->SetLightColor(L.Color);
		if (Spot->MaxDrawDistance != (float)Radius)
		{
			Spot->MaxDrawDistance = (float)Radius;           // fade before the pool evicts it, so lights do not pop
			Spot->MaxDistanceFadeRange = 2500.0f;
			Spot->MarkRenderStateDirty();
		}
		const bool bShadow = ShadowedLuminaires.Contains(Lum);
		if ((Spot->CastShadows != 0) != bShadow) { Spot->SetCastShadows(bShadow); }
		if (!Spot->IsVisible()) { Spot->SetVisibility(true); }
	}
}

FVector UTricityEnvironmentSubsystem::GetViewLocation(FRotator* OutRot) const
{
	if (bViewOverride)
	{
		if (OutRot) { *OutRot = ViewOverrideRot; }
		return ViewOverrideLoc;
	}
	UWorld* World = GetWorld();
	if (APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr)
	{
		if (PC->PlayerCameraManager)
		{
			if (OutRot) { *OutRot = PC->PlayerCameraManager->GetCameraRotation(); }
			return PC->PlayerCameraManager->GetCameraLocation();
		}
		if (APawn* P = PC->GetPawn())
		{
			if (OutRot) { *OutRot = P->GetActorRotation(); }
			return P->GetActorLocation();
		}
	}
	if (OutRot) { *OutRot = FRotator::ZeroRotator; }
	return FVector::ZeroVector;
}

// ============================================================================
// Grey card
// ============================================================================
void UTricityEnvironmentSubsystem::DestroyGreyCards()
{
	for (TWeakObjectPtr<AActor>& A : GreyCards) { if (A.IsValid()) { A->Destroy(); } }
	GreyCards.Reset();
}

FString UTricityEnvironmentSubsystem::SpawnGreyCardAtNearestTree()
{
	UWorld* World = GetWorld();
	FRotator ViewRot;
	const FVector View = GetViewLocation(&ViewRot);
	UStaticMeshComponent* Tree = nullptr; int32 Inst = INDEX_NONE; FTransform TreeXf; double Dist = 0.0;
	if (!FindNearestTree(World, View, Tree, Inst, TreeXf, Dist))
	{
		return TEXT("No tree found in this world.");
	}
	DestroyGreyCards();
	FVector Away = View - TreeXf.GetLocation();
	Away.Z = 0.0;
	Away = Away.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	const FVector Side = FVector::CrossProduct(FVector::UpVector, Away);
	auto Ground = [World](const FVector& P) -> FVector
	{
		FHitResult Hit;
		FCollisionQueryParams Q(SCENE_QUERY_STAT(TricityGreyCard), false);
		if (World->LineTraceSingleByChannel(Hit, P + FVector(0, 0, 600), P - FVector(0, 0, 3000), ECC_Visibility, Q))
		{
			return Hit.ImpactPoint;
		}
		return P;
	};
	const FVector Base = Ground(TreeXf.GetLocation() + Away * 200.0);
	UMaterialInterface* Grey = LoadObject<UMaterialInterface>(nullptr, GreyMaterialPath, nullptr, LOAD_Quiet | LOAD_NoWarn);
	FString MatNote = TEXT("M_LC_Grey18 (base colour 0.18 linear, roughness 0.9)");
	if (!Grey)
	{
		if (UMaterialInterface* Basic = LoadObject<UMaterialInterface>(nullptr, BasicShapeMaterialPath))
		{
			UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Basic, this);
			MID->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.18f, 0.18f, 0.18f, 1.0f));
			Grey = MID;
			MatNote = TEXT("BasicShapeMaterial MID Color 0.18 (fallback; roughness not controlled)");
		}
	}
	auto SpawnShape = [&](const TCHAR* MeshPath, const FVector& Loc, const FRotator& Rot, float Scale)
	{
		UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, MeshPath);
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SP.ObjectFlags |= RF_Transient;
		AStaticMeshActor* A = World->SpawnActor<AStaticMeshActor>(Loc, Rot, SP);
		if (!A || !Mesh) { return; }
		A->SetMobility(EComponentMobility::Movable);
		A->GetStaticMeshComponent()->SetStaticMesh(Mesh);
		A->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		A->SetActorScale3D(FVector(Scale));
		if (Grey) { A->GetStaticMeshComponent()->SetMaterial(0, Grey); }
		GreyCards.Add(A);
	};
	// 40 cm cube at 1 m, turned 45 deg so a sunlit and a shaded face are both visible; 30 cm sphere beside it.
	SpawnShape(CubeMeshPath, Base + FVector(0, 0, 100), FRotator(0.0, Away.Rotation().Yaw + 45.0, 0.0), 0.4f);
	SpawnShape(SphereMeshPath, Base + Side * 60.0 + FVector(0, 0, 100), FRotator::ZeroRotator, 0.3f);
	return FString::Printf(TEXT("Grey card (%s) placed 2 m from %s instance %d (%.1f m from the camera)."),
		*MatNote, Tree->GetStaticMesh() ? *Tree->GetStaticMesh()->GetName() : TEXT("?"), Inst, Dist / 100.0);
}

// ============================================================================
// Readout (panel)
// ============================================================================
FString UTricityEnvironmentSubsystem::GetCalibrationReadout() const
{
	TArray<FString> Lines;
	const UDirectionalLightComponent* DLC = SunLight.IsValid() ? Cast<UDirectionalLightComponent>(SunLight->GetLightComponent()) : nullptr;
	const USkyLightComponent* SLC = SkyLight.IsValid() ? SkyLight->GetLightComponent() : nullptr;
	const FTricityWeatherState Eff = ComposeEffectiveState(CurrentState);
	if (!bCalibActive)
	{
		Lines.Add(FString::Printf(TEXT("Preview OFF - weather preset %s at %.2f h (lighting from the preset)."), *GetPresetName(TargetPreset), CurrentState.TimeOfDayHours));
	}
	else
	{
		Lines.Add(FString::Printf(TEXT("Preview ON - profile %s - showing %s"), *ProfileName(Calib.Profile), bCalibShowBaseline ? TEXT("BASELINE (A)") : TEXT("PREVIEW (B)")));
	}
	if (DLC && SunLight.IsValid())
	{
		const bool bMoon = IsNightHours(Eff.TimeOfDayHours);
		Lines.Add(FString::Printf(TEXT("%s: %.3g lx (read back, %s scale) - elevation %.1f deg - azimuth %.1f deg"),
			bMoon ? TEXT("Moon") : TEXT("Sun"), DLC->Intensity,
			Eff.CalibrationMode == ETricityLightingCalibration::PhysicalLux ? TEXT("physical") : TEXT("legacy"),
			-SunLight->GetActorRotation().Pitch, FRotator::NormalizeAxis(SunLight->GetActorRotation().Yaw)));
	}
	if (SLC)
	{
		Lines.Add(FString::Printf(TEXT("Sky light: intensity %.3g (read back) - real-time capture %s - recaptures %d"),
			SLC->Intensity, SLC->IsRealTimeCaptureEnabled() ? TEXT("on") : TEXT("off"), SkyRecaptureCount));
	}
	if (PostProcessVolume.IsValid())
	{
		const FPostProcessSettings& P = PostProcessVolume->Settings;
		const float Measured = ReadEyeAdaptationExposure();
		const FString MeasuredStr = Measured > 0.0f ? FString::Printf(TEXT("%.2f"), EffectiveExposureBias(Eff) - FMath::Log2(Measured)) : FString(TEXT("n/a"));
		if (FMath::IsNearlyEqual(P.AutoExposureMinBrightness, P.AutoExposureMaxBrightness))
		{
			Lines.Add(FString::Printf(TEXT("Exposure: LOCKED EV100 %.2f (bias %.2f) - measured EV100 %s"), P.AutoExposureMinBrightness, P.AutoExposureBias, *MeasuredStr));
		}
		else
		{
			Lines.Add(FString::Printf(TEXT("Exposure: AUTO EV100 [%.2f .. %.2f] (bias %.2f) - measured EV100 %s"), P.AutoExposureMinBrightness, P.AutoExposureMaxBrightness, P.AutoExposureBias, *MeasuredStr));
		}
		Lines.Add(FString::Printf(TEXT("Exposure owner: director PPV priority %.1f%s; competing exposure volumes: %d"),
			PostProcessVolume->Priority, bOwnedPPVPriorityRaised ? TEXT(" (raised for the preview)") : TEXT(""), CompetingExposureVolumes.Num()));
	}
	{
		int32 Lit = 0, Shadowed = 0, Verified = 0;
		for (const TWeakObjectPtr<USpotLightComponent>& S : LuminairePool) { if (S.IsValid() && S->IsVisible()) { ++Lit; Shadowed += S->CastShadows ? 1 : 0; } }
		for (const FTricityLuminaire& L : Luminaires) { Verified += L.bVerifiedLayout ? 1 : 0; }
		int32 AdoptedHiddenNow = 0;
		for (const TWeakObjectPtr<ULocalLightComponent>& A : AdoptedLevelLights) { if (A.IsValid() && !A->IsVisible()) { ++AdoptedHiddenNow; } }
		if (UseDirectionalLuminaires())
		{
			Lines.Add(FString::Printf(TEXT("Street lamps: %d luminaires on %d poles (%d verified lens positions) - %d lit - %d casting shadows (%d swaps) - %d level lamp lights hidden"),
				Luminaires.Num(), LuminaireFixtureCount, Verified, Lit, Shadowed, ShadowSwapCount, AdoptedHiddenNow));
			const FTricityStreetLampValues& L = Calib.Lamps;
			Lines.Add(FString::Printf(TEXT("Lamp: %s %.0f cd - cone %.0f/%.0f deg - reach %.1f m - outward tilt %.0f deg - shadow budget %d (hysteresis %.0f m)"),
				L.bEnabled ? TEXT("ON") : TEXT("OFF"), L.IntensityCd, L.InnerConeDeg, L.OuterConeDeg, L.ReachCm / 100.0f, L.OutwardTiltDeg, L.ShadowBudget, L.ShadowHysteresisCm / 100.0f));
		}
		else
		{
			int32 LegacyLit = 0;
			for (const auto& P : LampPool) { if (P.IsValid() && P->IsVisible()) { ++LegacyLit; } }
			Lines.Add(FString::Printf(TEXT("Street lamps: LEGACY point pool (%d lit, 650 cd, unshadowed, at pole-top estimates) + level lamp lights as authored"), LegacyLit));
		}
	}
	{
		int32 Emitting = 0;
		float MaxCd = 0.0f;
		if (const AWheeledVehiclePawn* Car = TrackedVehicle.Get())
		{
			TArray<ULightComponent*> Lights;
			Car->GetComponents<ULightComponent>(Lights);
			for (const ULightComponent* LC : Lights)
			{
				if (LC->IsVisible() && LC->bAffectsWorld && LC->Intensity > 0.0f) { ++Emitting; MaxCd = FMath::Max(MaxCd, LC->Intensity); }
			}
		}
		const TCHAR* Mode = Calib.Headlights == ETricityCalibHeadlightMode::On ? TEXT("ON") : (Calib.Headlights == ETricityCalibHeadlightMode::Off ? TEXT("OFF") : TEXT("AUTO"));
		Lines.Add(FString::Printf(TEXT("Headlights: %s - %d emitting light components on the vehicle (max %.0f)%s"),
			bCalibActive ? Mode : TEXT("weather preset"), Emitting, MaxCd, TrackedVehicle.IsValid() ? TEXT("") : TEXT(" - no vehicle tracked")));
	}
	Lines.Add(FString::Printf(TEXT("Foliage: %s"), bFoliageTestApplied ? *FString::Printf(TEXT("TEST leaf materials (Normal Strength 1) on %d components"), FoliageSwappedComps.Num()) : TEXT("source materials")));
	if (!CalibHeldWeatherNote.IsEmpty())
	{
		Lines.Add(CalibHeldWeatherNote);
	}
	return FString::Join(Lines, TEXT("\n"));
}

// ============================================================================
// Runtime dump extension
// ============================================================================
void UTricityEnvironmentSubsystem::AppendCalibrationDump(const TSharedRef<FJsonObject>& Root)
{
	UWorld* World = GetWorld();

	// --- Calibration overlay ---
	{
		const TSharedRef<FJsonObject> O = MakeShared<FJsonObject>();
		O->SetBoolField(TEXT("preview_active"), bCalibActive);
		O->SetBoolField(TEXT("showing_baseline_ab"), bCalibShowBaseline);
		O->SetBoolField(TEXT("overlay_applied"), IsCalibOverlayApplied());
		O->SetNumberField(TEXT("revision"), CalibRevision);
		const TSharedRef<FJsonObject> CJ = MakeShared<FJsonObject>();
		FJsonObjectConverter::UStructToJsonObject(FTricityLightCalibration::StaticStruct(), &Calib, CJ, 0, 0);
		O->SetObjectField(TEXT("settings"), CJ);
		O->SetBoolField(TEXT("baseline_valid"), CalibBaseline.bValid);
		O->SetStringField(TEXT("baseline_preset"), GetPresetName(CalibBaseline.TargetPreset));
		O->SetStringField(TEXT("recorded_legacy_day_preset"), GetPresetName(CalibBaseline.RecordedDayPreset));
		O->SetStringField(TEXT("held_weather_note"), CalibHeldWeatherNote);
		O->SetStringField(TEXT("saved_file"), GetSavedCalibrationPath());
		O->SetBoolField(TEXT("saved_file_exists"), IFileManager::Get().FileExists(*GetSavedCalibrationPath()));
		const FTricityWeatherState Eff = ComposeEffectiveState(CurrentState);
		const TSharedRef<FJsonObject> EJ = MakeShared<FJsonObject>();
		FJsonObjectConverter::UStructToJsonObject(FTricityWeatherState::StaticStruct(), &Eff, EJ, 0, 0);
		O->SetObjectField(TEXT("effective_weather_state_requested"), EJ);
		TArray<TSharedPtr<FJsonValue>> Comp;
		for (const FString& C : CompetingExposureVolumes) { Comp.Add(MakeShared<FJsonValueString>(C)); }
		O->SetArrayField(TEXT("competing_exposure_volumes"), Comp);
		O->SetNumberField(TEXT("owned_ppv_priority"), PostProcessVolume.IsValid() ? PostProcessVolume->Priority : -1.0f);
		O->SetBoolField(TEXT("owned_ppv_priority_raised"), bOwnedPPVPriorityRaised);
		O->SetNumberField(TEXT("owned_ppv_priority_saved"), SavedOwnedPPVPriority);
		O->SetStringField(TEXT("readout"), GetCalibrationReadout());
		Root->SetObjectField(TEXT("calibration_overlay"), O);
	}

	// --- Daylight health (2026-12-01): duplicate lights, stale pins, camera PP overrides, night lights in daytime ---
	{
		const TSharedRef<FJsonObject> H = MakeShared<FJsonObject>();
		TArray<TSharedPtr<FJsonValue>> Warn;
		for (const FString& Sw : CollectDaylightHealthWarnings()) { Warn.Add(MakeShared<FJsonValueString>(Sw)); }
		H->SetArrayField(TEXT("warnings"), Warn);
		H->SetStringField(TEXT("daylight_readout"), GetDaylightReadout());
		FRotator Manual;
		H->SetBoolField(TEXT("manual_sun_active"), GetCalibManualSunRotation(Manual));
		if (SunLight.IsValid())
		{
			const FRotator R = SunLight->GetActorRotation();
			H->SetNumberField(TEXT("sun_elevation_deg_effective"), -R.Pitch);
			H->SetNumberField(TEXT("sun_bearing_deg_effective_0N"), FMath::Fmod(R.Yaw + 90.0f - 180.0f + 720.0f, 360.0f));
		}
		Root->SetObjectField(TEXT("daylight_health"), H);
	}

	// --- Requested vs active rendering ---
	{
		const TSharedRef<FJsonObject> R = MakeShared<FJsonObject>();
		R->SetStringField(TEXT("note"), TEXT("requested = director/graphics settings and CVars; active = what the view resolves to (CalcSceneView on the game thread) and RHI capability. The HUD 'RT ms' line is NOT evidence of hardware ray tracing."));
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		ULocalPlayer* LP = PC ? PC->GetLocalPlayer() : nullptr;
		FViewport* VP = (LP && LP->ViewportClient) ? LP->ViewportClient->Viewport : nullptr;
		if (VP && World->Scene)
		{
			const FIntPoint Size = VP->GetSizeXY();
			R->SetNumberField(TEXT("viewport_width"), Size.X);
			R->SetNumberField(TEXT("viewport_height"), Size.Y);
			FSceneViewFamilyContext Family(FSceneViewFamily::ConstructionValues(VP, World->Scene, LP->ViewportClient->EngineShowFlags).SetRealtimeUpdate(true));
			FVector ViewLoc; FRotator ViewRot;
			if (FSceneView* View = LP->CalcSceneView(&Family, ViewLoc, ViewRot, VP))
			{
				const FFinalPostProcessSettings& P = View->FinalPostProcessSettings;
				const TSharedRef<FJsonObject> PJ = MakeShared<FJsonObject>();
				PJ->SetStringField(TEXT("auto_exposure_method"), StaticEnum<EAutoExposureMethod>()->GetNameStringByValue(P.AutoExposureMethod));
				PJ->SetNumberField(TEXT("auto_exposure_min_ev100"), P.AutoExposureMinBrightness);
				PJ->SetNumberField(TEXT("auto_exposure_max_ev100"), P.AutoExposureMaxBrightness);
				PJ->SetBoolField(TEXT("exposure_effectively_locked"), !(P.AutoExposureMinBrightness < P.AutoExposureMaxBrightness));
				PJ->SetNumberField(TEXT("effective_lock_ev100_if_locked"), FMath::Min(P.AutoExposureMinBrightness, P.AutoExposureMaxBrightness) == P.AutoExposureMaxBrightness ? P.AutoExposureMaxBrightness : P.AutoExposureMinBrightness);
				PJ->SetNumberField(TEXT("auto_exposure_bias"), P.AutoExposureBias);
				PJ->SetNumberField(TEXT("auto_exposure_speed_up"), P.AutoExposureSpeedUp);
				PJ->SetNumberField(TEXT("auto_exposure_speed_down"), P.AutoExposureSpeedDown);
				PJ->SetBoolField(TEXT("apply_physical_camera_exposure"), P.AutoExposureApplyPhysicalCameraExposure != 0);
				PJ->SetStringField(TEXT("gi_method"), StaticEnum<EDynamicGlobalIlluminationMethod::Type>()->GetNameStringByValue(P.DynamicGlobalIlluminationMethod));
				PJ->SetStringField(TEXT("reflection_method"), StaticEnum<EReflectionMethod::Type>()->GetNameStringByValue(P.ReflectionMethod));
				PJ->SetNumberField(TEXT("bloom_intensity"), P.BloomIntensity);
				PJ->SetNumberField(TEXT("local_exposure_highlight_contrast"), P.LocalExposureHighlightContrastScale);
				PJ->SetNumberField(TEXT("local_exposure_shadow_contrast"), P.LocalExposureShadowContrastScale);
				PJ->SetNumberField(TEXT("local_exposure_detail_strength"), P.LocalExposureDetailStrength);
				PJ->SetNumberField(TEXT("motion_blur_amount"), P.MotionBlurAmount);
				PJ->SetNumberField(TEXT("indirect_lighting_intensity"), P.IndirectLightingIntensity);
				PJ->SetNumberField(TEXT("view_fov_deg"), View->FOV);
				R->SetObjectField(TEXT("active_view_post_process"), PJ);
			}
		}
		else
		{
			R->SetStringField(TEXT("active_view_post_process"), TEXT("unavailable (no local player viewport, e.g. Simulate or -nullrhi)"));
		}
		// internal render resolution
		{
			const TSharedRef<FJsonObject> RJ = MakeShared<FJsonObject>();
			for (const TCHAR* N : { TEXT("r.ScreenPercentage"), TEXT("r.ScreenPercentage.Default"), TEXT("r.ScreenPercentage.Default.Desktop.Mode"),
				TEXT("r.DynamicRes.OperationMode"), TEXT("r.AntiAliasingMethod"), TEXT("r.TemporalAA.Upscaler"), TEXT("r.TSR.History.ScreenPercentage") })
			{
				RJ->SetStringField(N, CVarStr(N));
			}
			FDynamicResolutionStateInfos Infos;
			if (GEngine)
			{
				GEngine->GetDynamicResolutionCurrentStateInfos(Infos);
				RJ->SetNumberField(TEXT("dynamic_res_status"), (int32)Infos.Status);
				RJ->SetNumberField(TEXT("dynamic_res_primary_fraction_approx"), Infos.ResolutionFractionApproximations[GDynamicPrimaryResolutionFraction]);
			}
			if (const IConsoleVariable* SP = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage")))
			{
				if (VP && SP->GetFloat() > 0.0f)
				{
					const FIntPoint Size = VP->GetSizeXY();
					const float F = SP->GetFloat() / 100.0f;
					RJ->SetStringField(TEXT("internal_resolution_INFERRED"), FString::Printf(TEXT("%dx%d (viewport x r.ScreenPercentage %.0f%%; dynamic res status above)"),
						FMath::RoundToInt(Size.X * F), FMath::RoundToInt(Size.Y * F), SP->GetFloat()));
				}
			}
			R->SetObjectField(TEXT("render_resolution"), RJ);
		}
		// methods
		{
			const TSharedRef<FJsonObject> MJ = MakeShared<FJsonObject>();
			for (const TCHAR* N : { TEXT("r.DynamicGlobalIlluminationMethod"), TEXT("r.ReflectionMethod"), TEXT("r.Shadow.Virtual.Enable"),
				TEXT("r.Lumen.HardwareRayTracing"), TEXT("r.RayTracing"), TEXT("r.RayTracing.Enable"), TEXT("r.Lumen.DiffuseIndirect.Allow"),
				TEXT("r.Lumen.Reflections.Allow"), TEXT("r.Shadow.CSM.MaxCascades"), TEXT("r.Shadow.MaxResolution"), TEXT("r.Shadow.DistanceScale"),
				TEXT("r.SkyLight.RealTimeReflectionCapture"), TEXT("r.Tricity.MaxQuality") })
			{
				MJ->SetStringField(N, CVarStr(N));
			}
			MJ->SetBoolField(TEXT("rhi_supports_ray_tracing"), GRHISupportsRayTracing != 0);
			MJ->SetBoolField(TEXT("ray_tracing_enabled_IsRayTracingEnabled"), IsRayTracingEnabled());
			{
				FString FL;
				GetFeatureLevelName(GMaxRHIFeatureLevel, FL);
				MJ->SetStringField(TEXT("feature_level"), FL);
			}
			const bool bLumenReq = CVarStr(TEXT("r.DynamicGlobalIlluminationMethod")) == TEXT("1");
			const bool bHwrtReq = CVarStr(TEXT("r.Lumen.HardwareRayTracing")) == TEXT("1");
			MJ->SetStringField(TEXT("lumen_hwrt_INFERRED"), (bLumenReq && bHwrtReq && IsRayTracingEnabled())
				? TEXT("requested and RHI ray tracing enabled: Lumen HWRT likely active (not verified per pass)")
				: TEXT("not active: software / non-RT path (one of Lumen GI, r.Lumen.HardwareRayTracing or RHI ray tracing is off)"));
			MJ->SetStringField(TEXT("shadow_method_requested"), CVarStr(TEXT("r.Shadow.Virtual.Enable")) == TEXT("1") ? TEXT("Virtual shadow maps") : TEXT("Shadow maps (CSM for the sun)"));
			R->SetObjectField(TEXT("methods"), MJ);
		}
		Root->SetObjectField(TEXT("requested_vs_active"), R);
	}

	// --- Headlights: every light component on the tracked vehicle ---
	{
		const TSharedRef<FJsonObject> H = MakeShared<FJsonObject>();
		AWheeledVehiclePawn* Car = TrackedVehicle.Get();
		H->SetStringField(TEXT("vehicle"), Car ? Car->GetPathName() : TEXT("none tracked"));
		H->SetStringField(TEXT("mode"), !bCalibActive ? TEXT("weather preset") : (Calib.Headlights == ETricityCalibHeadlightMode::On ? TEXT("On") : (Calib.Headlights == ETricityCalibHeadlightMode::Off ? TEXT("Off") : TEXT("Auto"))));
		H->SetNumberField(TEXT("requested_multiplier"), ComposeEffectiveState(CurrentState).HeadlightIntensityMultiplier);
		TArray<TSharedPtr<FJsonValue>> Arr;
		int32 Emitting = 0;
		if (Car)
		{
			TArray<ULightComponent*> Lights;
			Car->GetComponents<ULightComponent>(Lights);
			for (ULightComponent* LC : Lights)
			{
				const TSharedRef<FJsonObject> L = MakeShared<FJsonObject>();
				L->SetStringField(TEXT("component"), LC->GetName());
				L->SetStringField(TEXT("class"), LC->GetClass()->GetName());
				bool bDirector = false;
				for (const auto& S : HeadlightSpotComps) { bDirector |= (S.Get() == LC); }
				L->SetBoolField(TEXT("created_by_director"), bDirector);
				L->SetBoolField(TEXT("visible"), LC->IsVisible());
				L->SetBoolField(TEXT("affects_world"), LC->bAffectsWorld != 0);
				L->SetNumberField(TEXT("intensity"), LC->Intensity);
				if (const ULocalLightComponent* LL = Cast<ULocalLightComponent>(LC))
				{
					L->SetStringField(TEXT("units"), StaticEnum<ELightUnits>()->GetNameStringByValue((int64)LL->IntensityUnits));
					L->SetNumberField(TEXT("attenuation_radius"), LL->AttenuationRadius);
				}
				L->SetBoolField(TEXT("cast_shadows"), LC->CastShadows != 0);
				const bool bEmit = LC->IsVisible() && LC->bAffectsWorld && LC->Intensity > 0.0f;
				Emitting += bEmit ? 1 : 0;
				L->SetBoolField(TEXT("emitting"), bEmit);
				Arr.Add(MakeShared<FJsonValueObject>(L));
			}
		}
		H->SetArrayField(TEXT("light_components"), Arr);
		int32 ConesVisible = 0;
		for (const auto& C : HeadlightConeComps) { ConesVisible += (C.IsValid() && C->IsVisible()) ? 1 : 0; }
		H->SetNumberField(TEXT("beam_cones_visible"), ConesVisible);
		H->SetNumberField(TEXT("emitting_light_components"), Emitting);
		H->SetBoolField(TEXT("beam_present"), Emitting > 0 || ConesVisible > 0);
		if (VehicleBodyMID.IsValid())
		{
			H->SetNumberField(TEXT("body_mid_HeadlightPower"), VehicleBodyMID->K2_GetScalarParameterValue(TEXT("HeadlightPower")));
		}
		Root->SetObjectField(TEXT("headlights"), H);
	}

	// --- Luminaires ---
	{
		const TSharedRef<FJsonObject> L = MakeShared<FJsonObject>();
		L->SetNumberField(TEXT("lamp_mode_cvar"), CVarLampMode.GetValueOnGameThread());
		L->SetBoolField(TEXT("directional_active"), UseDirectionalLuminaires());
		L->SetNumberField(TEXT("luminaires"), Luminaires.Num());
		L->SetNumberField(TEXT("fixtures"), LuminaireFixtureCount);
		int32 Verified = 0;
		for (const FTricityLuminaire& Lu : Luminaires) { Verified += Lu.bVerifiedLayout ? 1 : 0; }
		L->SetNumberField(TEXT("verified_layout"), Verified);
		TArray<TSharedPtr<FJsonValue>> Pool;
		for (int32 k = 0; k < LuminairePool.Num(); ++k)
		{
			const USpotLightComponent* S = LuminairePool[k].Get();
			if (!S || !S->IsVisible()) { continue; }
			const TSharedRef<FJsonObject> P = MakeShared<FJsonObject>();
			P->SetNumberField(TEXT("luminaire"), LuminaireSlot.IsValidIndex(k) ? LuminaireSlot[k] : -1);
			P->SetObjectField(TEXT("location"), Vec(S->GetComponentLocation()));
			P->SetObjectField(TEXT("direction"), Vec(S->GetForwardVector()));
			P->SetNumberField(TEXT("intensity_cd"), S->Intensity);
			P->SetNumberField(TEXT("inner_deg"), S->InnerConeAngle);
			P->SetNumberField(TEXT("outer_deg"), S->OuterConeAngle);
			P->SetNumberField(TEXT("reach_cm"), S->AttenuationRadius);
			P->SetBoolField(TEXT("cast_shadows"), S->CastShadows != 0);
			Pool.Add(MakeShared<FJsonValueObject>(P));
		}
		L->SetArrayField(TEXT("lit_pool"), Pool);
		L->SetNumberField(TEXT("shadow_swaps"), ShadowSwapCount);
		TArray<TSharedPtr<FJsonValue>> Adopted;
		for (int32 i = 0; i < AdoptedLevelLights.Num(); ++i)
		{
			if (const ULocalLightComponent* A = AdoptedLevelLights[i].Get())
			{
				const TSharedRef<FJsonObject> P = MakeShared<FJsonObject>();
				P->SetStringField(TEXT("light"), A->GetOwner() ? A->GetOwner()->GetName() : A->GetName());
				P->SetBoolField(TEXT("authored_visible"), AdoptedPrevVisible[i]);
				P->SetBoolField(TEXT("visible_now"), A->IsVisible());
				Adopted.Add(MakeShared<FJsonValueObject>(P));
			}
		}
		L->SetArrayField(TEXT("adopted_level_lights"), Adopted);
		int32 LegacyVisible = 0;
		for (const auto& P : LampPool) { LegacyVisible += (P.IsValid() && P->IsVisible()) ? 1 : 0; }
		L->SetNumberField(TEXT("legacy_point_pool_visible"), LegacyVisible);
		Root->SetObjectField(TEXT("street_luminaires"), L);
	}

	// --- Nearest tree: mesh, LOD, materials, textures, lights affecting it ---
	{
		const TSharedRef<FJsonObject> T = MakeShared<FJsonObject>();
		FRotator ViewRot;
		const FVector View = GetViewLocation(&ViewRot);
		UStaticMeshComponent* Tree = nullptr; int32 Inst = INDEX_NONE; FTransform Xf; double Dist = 0.0;
		if (FindNearestTree(World, View, Tree, Inst, Xf, Dist))
		{
			UStaticMesh* SM = Tree->GetStaticMesh();
			T->SetStringField(TEXT("actor"), Tree->GetOwner() ? Tree->GetOwner()->GetName() : TEXT("?"));
			T->SetStringField(TEXT("component"), Tree->GetName());
			T->SetStringField(TEXT("mesh"), SM->GetPathName());
			T->SetNumberField(TEXT("instance"), Inst);
			T->SetObjectField(TEXT("location"), Vec(Xf.GetLocation()));
			T->SetNumberField(TEXT("distance_m"), Dist / 100.0);
			T->SetBoolField(TEXT("nanite"), SM->HasValidNaniteData());
			T->SetNumberField(TEXT("forced_lod"), Tree->ForcedLodModel);
			T->SetNumberField(TEXT("min_lod"), Tree->MinLOD);
			T->SetNumberField(TEXT("wpo_disable_distance"), Tree->WorldPositionOffsetDisableDistance);
			T->SetBoolField(TEXT("evaluate_wpo"), Tree->bEvaluateWorldPositionOffset != 0);
			T->SetBoolField(TEXT("cast_shadow"), Tree->CastShadow != 0);
			const FStaticMeshRenderData* RD = SM->GetRenderData();
			const FBoxSphereBounds B = SM->GetBounds().TransformBy(Xf);
			if (RD)
			{
				TArray<TSharedPtr<FJsonValue>> Sizes;
				for (int32 l = 0; l < RD->LODResources.Num(); ++l) { Sizes.Add(MakeShared<FJsonValueNumber>(RD->ScreenSize[l].Default)); }
				T->SetArrayField(TEXT("lod_screen_sizes"), Sizes);
				// INFERRED LOD: UE screen size ~ 2 * 0.5 * max(1, aspect) / tan(hfov/2) * R / D (projection-matrix form of ComputeBoundsScreenSize),
				// before foliage.LODDistanceScale / r.StaticMeshLODDistanceScale which are reported next to it.
				const float HFov = 90.0f;
				const double D = FMath::Max(1.0, FVector::Dist(B.Origin, View));
				const double Screen = (16.0 / 9.0) / FMath::Tan(FMath::DegreesToRadians(HFov * 0.5)) * B.SphereRadius / D;
				int32 Lod = 0;
				for (int32 l = RD->LODResources.Num() - 1; l >= 0; --l) { if (Screen < RD->ScreenSize[l].Default) { Lod = l; break; } }
				T->SetNumberField(TEXT("screen_size_INFERRED"), Screen);
				T->SetNumberField(TEXT("expected_lod_INFERRED"), Lod);
				T->SetStringField(TEXT("foliage.LODDistanceScale"), CVarStr(TEXT("foliage.LODDistanceScale")));
				T->SetStringField(TEXT("r.StaticMeshLODDistanceScale"), CVarStr(TEXT("r.StaticMeshLODDistanceScale")));
				TArray<TSharedPtr<FJsonValue>> Lods;
				for (int32 l = 0; l < RD->LODResources.Num(); ++l)
				{
					TArray<TSharedPtr<FJsonValue>> Secs;
					for (const FStaticMeshSection& Sec : RD->LODResources[l].Sections)
					{
						UMaterialInterface* M = Tree->GetMaterial(Sec.MaterialIndex);
						const TSharedRef<FJsonObject> SJ = MakeShared<FJsonObject>();
						SJ->SetNumberField(TEXT("material_slot"), Sec.MaterialIndex);
						SJ->SetNumberField(TEXT("triangles"), Sec.NumTriangles);
						SJ->SetStringField(TEXT("material"), M ? M->GetPathName() : TEXT("none"));
						if (M)
						{
							SJ->SetStringField(TEXT("blend"), StaticEnum<EBlendMode>()->GetNameStringByValue(M->GetBlendMode()));
							SJ->SetStringField(TEXT("shading_model"), StaticEnum<EMaterialShadingModel>()->GetNameStringByValue(M->GetShadingModels().GetFirstShadingModel()));
							SJ->SetBoolField(TEXT("two_sided"), M->IsTwoSided());
							SJ->SetNumberField(TEXT("opacity_mask_clip"), M->GetOpacityMaskClipValue());
							SJ->SetBoolField(TEXT("component_override"), Tree->OverrideMaterials.IsValidIndex(Sec.MaterialIndex) && Tree->OverrideMaterials[Sec.MaterialIndex] != nullptr);
							if (l == 0)
							{
								TArray<UTexture*> Tex;
								M->GetUsedTextures(Tex, EMaterialQualityLevel::Num, true, GMaxRHIFeatureLevel, true);
								TArray<TSharedPtr<FJsonValue>> TJ;
								for (UTexture* Tx : Tex)
								{
									if (const UTexture2D* T2 = Cast<UTexture2D>(Tx))
									{
										TJ.Add(MakeShared<FJsonValueString>(FString::Printf(TEXT("%s %dx%d resident mips %d/%d"),
											*T2->GetName(), T2->GetSizeX(), T2->GetSizeY(), T2->GetNumResidentMips(), T2->GetNumMips())));
									}
								}
								SJ->SetArrayField(TEXT("textures_resident"), TJ);
							}
						}
						Secs.Add(MakeShared<FJsonValueObject>(SJ));
					}
					Lods.Add(MakeShared<FJsonValueArray>(Secs));
				}
				T->SetArrayField(TEXT("lod_sections"), Lods);
			}
			// lights that reach the tree's bounds (visibility, intensity, channels, cone/radius test)
			TArray<TSharedPtr<FJsonValue>> Affect;
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				TArray<ULightComponentBase*> Lights;
				It->GetComponents<ULightComponentBase>(Lights);
				for (ULightComponentBase* LB : Lights)
				{
					if (!LB->IsRegistered() || !LB->IsVisible() || !LB->bAffectsWorld || LB->Intensity <= 0.0f) { continue; }
					const TSharedRef<FJsonObject> LJ = MakeShared<FJsonObject>();
					LJ->SetStringField(TEXT("owner"), It->GetName());
					LJ->SetStringField(TEXT("class"), LB->GetClass()->GetName());
					LJ->SetNumberField(TEXT("intensity"), LB->Intensity);
					LJ->SetBoolField(TEXT("cast_shadows"), LB->CastShadows != 0);
					if (const ULightComponent* LC = Cast<ULightComponent>(LB))
					{
						if (!ChannelsOverlap(LC->LightingChannels, Tree->LightingChannels)) { continue; }
						if (!LC->AffectsBounds(B)) { continue; }
						if (const ULocalLightComponent* LL = Cast<ULocalLightComponent>(LC))
						{
							LJ->SetNumberField(TEXT("distance_m"), FVector::Dist(LL->GetComponentLocation(), B.Origin) / 100.0);
						}
					}
					Affect.Add(MakeShared<FJsonValueObject>(LJ));
				}
			}
			T->SetArrayField(TEXT("lights_affecting"), Affect);
		}
		else
		{
			T->SetStringField(TEXT("status"), TEXT("no tree mesh found"));
		}
		Root->SetObjectField(TEXT("nearest_tree"), T);
	}
}

// ============================================================================
// Console commands
// ============================================================================
void UTricityEnvironmentSubsystem::RegisterCalibrationConsoleCommands()
{
	IConsoleManager& CM = IConsoleManager::Get();
	auto Add = [this, &CM](const TCHAR* Name, const TCHAR* Help, TFunction<void(const TArray<FString>&)> Fn)
	{
		ConsoleCommands.Add(CM.RegisterConsoleCommand(Name, Help, FConsoleCommandWithArgsDelegate::CreateLambda([Fn](const TArray<FString>& Args) { Fn(Args); }), ECVF_Default));
	};

	Add(TEXT("tricity.light.preview"), TEXT("Lighting calibration preview: tricity.light.preview <0|1> (0 = Reset to the recorded baseline)"),
		[this](const TArray<FString>& A) { SetCalibrationPreview(A.Num() == 0 || FCString::Atoi(*A[0]) != 0); });

	Add(TEXT("tricity.light.profile"), TEXT("tricity.light.profile <night|daylegacy|dayphysical>"),
		[this](const TArray<FString>& A)
		{
			ETricityLightProfile P;
			if (A.Num() >= 1 && ParseProfile(A[0], P)) { FTricityLightCalibration C = Calib; C.Profile = P; SetCalibration(C); }
		});

	Add(TEXT("tricity.light.preset"), TEXT("Starting points: tricity.light.preset <noon|lateafternoon|night> (physical day: 12:30 95 klx EV100 15 / 16:45 60 klx EV100 14.3)"),
		[this](const TArray<FString>& A)
		{
			if (A.Num() < 1) { return; }
			FTricityLightCalibration C = Calib;
			if (A[0].Equals(TEXT("noon"), ESearchCase::IgnoreCase))
			{
				C.Profile = ETricityLightProfile::DayPhysical;
				C.DayPhysical.TimeOfDayHours = 12.5f; C.DayPhysical.SunOrMoonLux = 95000.0f; C.DayPhysical.LockedEV100 = 15.0f;
			}
			else if (A[0].Equals(TEXT("lateafternoon"), ESearchCase::IgnoreCase))
			{
				C.Profile = ETricityLightProfile::DayPhysical;
				C.DayPhysical.TimeOfDayHours = 16.75f; C.DayPhysical.SunOrMoonLux = 60000.0f; C.DayPhysical.LockedEV100 = 14.3f;
			}
			else if (A[0].Equals(TEXT("night"), ESearchCase::IgnoreCase))
			{
				C.Profile = ETricityLightProfile::Night;
			}
			SetCalibration(C);
		});

	Add(TEXT("tricity.light.set"),
		TEXT("tricity.light.set <key> <value> on the ACTIVE profile/lamps. Keys: time decl azimuth sun sky evlock ev evmin evmax | ")
		TEXT("lamps lampcd inner outer reach tilt shadows hyst | headlights(auto|on|off) headcd | foliage(0|1) | ")
		TEXT("daylight: manual(0|1) elev heading temp angle comp haze aerial bloom bounce(0|1) cards(0|1) treegroup(0|1)"),
		[this](const TArray<FString>& A)
		{
			if (A.Num() < 2) { return; }
			FTricityLightCalibration C = Calib;
			FTricityLightProfileValues& V = C.Active();
			const FString K = A[0].ToLower();
			const float F = FCString::Atof(*A[1]);
			if (K == TEXT("time")) V.TimeOfDayHours = F;
			else if (K == TEXT("decl")) V.SolarDeclinationDeg = F;
			else if (K == TEXT("azimuth")) V.SunAzimuthOffsetDeg = F;
			else if (K == TEXT("sun") || K == TEXT("moon")) V.SunOrMoonLux = F;
			else if (K == TEXT("sky")) V.SkyFill = F;
			else if (K == TEXT("evlock")) V.bExposureLocked = F != 0.0f;
			else if (K == TEXT("ev")) { V.LockedEV100 = F; V.bExposureLocked = true; }
			else if (K == TEXT("evmin")) V.AutoMinEV100 = F;
			else if (K == TEXT("evmax")) V.AutoMaxEV100 = F;
			else if (K == TEXT("lamps")) C.Lamps.bEnabled = F != 0.0f;
			else if (K == TEXT("lampcd")) C.Lamps.IntensityCd = F;
			else if (K == TEXT("inner")) C.Lamps.InnerConeDeg = F;
			else if (K == TEXT("outer")) C.Lamps.OuterConeDeg = F;
			else if (K == TEXT("reach")) C.Lamps.ReachCm = F;
			else if (K == TEXT("tilt")) C.Lamps.OutwardTiltDeg = F;
			else if (K == TEXT("shadows")) C.Lamps.ShadowBudget = FMath::RoundToInt(F);
			else if (K == TEXT("hyst")) C.Lamps.ShadowHysteresisCm = F;
			else if (K == TEXT("headcd")) C.HeadlightCd = F;
			else if (K == TEXT("foliage")) C.bFoliageTestMaterial = F != 0.0f;
			else if (K == TEXT("manual")) V.bManualSun = F != 0.0f;
			else if (K == TEXT("elev")) { V.SunElevationDeg = F; V.bManualSun = true; }
			else if (K == TEXT("heading")) { V.SunHeadingDeg = F; V.bManualSun = true; }
			else if (K == TEXT("temp")) V.SunTemperatureK = F;
			else if (K == TEXT("angle")) V.SunSourceAngleDeg = F;
			else if (K == TEXT("comp")) V.ExposureCompensationEV = F;
			else if (K == TEXT("haze")) V.HazeMieScale = F;
			else if (K == TEXT("aerial")) V.AerialPerspectiveScale = F;
			else if (K == TEXT("bloom")) V.BloomIntensity = F;
			else if (K == TEXT("bounce")) V.bLowerHemisphereBounce = F != 0.0f;
			else if (K == TEXT("cards")) C.bShowCalibrationCards = F != 0.0f;
			else if (K == TEXT("treegroup")) C.bShowReviewTreeGroup = F != 0.0f;
			else if (K == TEXT("headlights"))
			{
				const FString M = A[1].ToLower();
				C.Headlights = M == TEXT("on") ? ETricityCalibHeadlightMode::On : (M == TEXT("off") ? ETricityCalibHeadlightMode::Off : ETricityCalibHeadlightMode::Auto);
			}
			else { UE_LOG(LogTricityLightCalib, Warning, TEXT("[TricityLight] unknown key %s"), *K); return; }
			SetCalibration(C);
		});

	Add(TEXT("tricity.light.ab"), TEXT("tricity.light.ab <baseline|preview>"),
		[this](const TArray<FString>& A) { SetCalibrationShowBaseline(A.Num() >= 1 && A[0].Equals(TEXT("baseline"), ESearchCase::IgnoreCase)); });
	Add(TEXT("tricity.light.reset"), TEXT("Restore the state recorded when the preview started; preview off"),
		[this](const TArray<FString>&) { ResetCalibration(); });
	Add(TEXT("tricity.light.save"), TEXT("Save the calibration (Saved/Config/TricityLighting/CorridorLightingCalibration.json)"),
		[this](const TArray<FString>&) { SaveCalibration(); });
	Add(TEXT("tricity.light.clearsaved"), TEXT("Delete the saved calibration"),
		[this](const TArray<FString>&) { ClearSavedCalibration(); });
	Add(TEXT("tricity.light.greycard"), TEXT("Spawn a transient 18% grey cube + sphere 2 m from the nearest tree"),
		[this](const TArray<FString>&) { UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityLight] %s"), *SpawnGreyCardAtNearestTree()); });
	Add(TEXT("tricity.light.show"), TEXT("Log the effective lighting values"),
		[this](const TArray<FString>&) { UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityLight]\n%s"), *GetCalibrationReadout()); });
	Add(TEXT("tricity.daylight.show"), TEXT("Log the Daylight tab read-back and daylight health warnings"),
		[this](const TArray<FString>&) { UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityDaylight] %s"), *GetDaylightReadout().Replace(LINE_TERMINATOR, TEXT(" | ")).Replace(TEXT("\n"), TEXT(" | "))); });
	Add(TEXT("tricity.daylight.recapture"), TEXT("One controlled sky recapture (no-op when the sky light is real-time captured)"),
		[this](const TArray<FString>&) { UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityDaylight] %s"), *RequestDaylightSkyRecapture()); });
	Add(TEXT("tricity.daylight.selftest"), TEXT("Headless daylight self-test: tricity.daylight.selftest [out.json]"),
		[this](const TArray<FString>& A) { RunDaylightSelfTest(A.Num() >= 1 ? A[0] : FString()); });
	Add(TEXT("tricity.light.view"), TEXT("Fixed view for headless checks: tricity.light.view <x> <y> <z> [yaw] [pitch] | off"),
		[this](const TArray<FString>& A)
		{
			if (A.Num() >= 1 && A[0].Equals(TEXT("off"), ESearchCase::IgnoreCase)) { bViewOverride = false; return; }
			if (A.Num() >= 3)
			{
				bViewOverride = true;
				ViewOverrideLoc = FVector(FCString::Atod(*A[0]), FCString::Atod(*A[1]), FCString::Atod(*A[2]));
				ViewOverrideRot = FRotator(A.Num() >= 5 ? FCString::Atof(*A[4]) : 0.0f, A.Num() >= 4 ? FCString::Atof(*A[3]) : 0.0f, 0.0f);
				RefreshCalibrationNow();
			}
		});
	Add(TEXT("tricity.light.selftest"), TEXT("Headless calibration self-test: tricity.light.selftest [out.json]"),
		[this](const TArray<FString>& A) { RunCalibrationSelfTest(A.Num() >= 1 ? A[0] : FString()); });
}

// ============================================================================
// Self-test (headless)
// ============================================================================
FString UTricityEnvironmentSubsystem::RunCalibrationSelfTest(const FString& OutPath)
{
	UWorld* World = GetWorld();
	const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	TArray<TSharedPtr<FJsonValue>> Checks;
	bool bAllPass = true;
	auto Check = [&](const FString& Name, bool bPass, const FString& Detail, bool bSkipped = false)
	{
		const TSharedRef<FJsonObject> C = MakeShared<FJsonObject>();
		C->SetStringField(TEXT("name"), Name);
		C->SetStringField(TEXT("result"), bSkipped ? TEXT("SKIPPED") : (bPass ? TEXT("PASS") : TEXT("FAIL")));
		C->SetStringField(TEXT("detail"), Detail);
		Checks.Add(MakeShared<FJsonValueObject>(C));
		if (!bSkipped && !bPass) { bAllPass = false; }
		UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityLight][selftest] %s %s - %s"), bSkipped ? TEXT("SKIPPED") : (bPass ? TEXT("PASS") : TEXT("FAIL")), *Name, *Detail);
	};
	Root->SetStringField(TEXT("map"), World ? World->GetOutermost()->GetName() : TEXT("?"));
	Root->SetStringField(TEXT("utc"), FDateTime::UtcNow().ToIso8601());

	// dirty-package snapshot (no production asset may be dirtied by the preview)
	auto DirtyPackages = []()
	{
		TSet<FString> Out;
		for (TObjectIterator<UPackage> It; It; ++It)
		{
			const FString N = It->GetName();
			if (It->IsDirty() && N.StartsWith(TEXT("/Game/")) && !N.Contains(TEXT("UEDPIE")) && !It->HasAnyFlags(RF_Transient)) { Out.Add(N); }
		}
		return Out;
	};
	const TSet<FString> DirtyBefore = DirtyPackages();
	if (!bDirectorActive) { ActivateDirector(); }
	const FTricityLightCalibration SavedCalib = Calib;
	const bool bSavedInitialised = bCalibValuesInitialised;
	const bool bSavedLegacyRecorded = bCalibDayLegacyRecorded;
	const bool bWasActive = bCalibActive;
	if (bWasActive) { ResetCalibration(); }

	// 1. distinct profiles
	{
		const FTricityLightCalibration D = MakeDefaultCalibration();
		const FTricityLightProfileBounds BN = FTricityLightProfileBounds::Get(ETricityLightProfile::Night);
		const FTricityLightProfileBounds BP = FTricityLightProfileBounds::Get(ETricityLightProfile::DayPhysical);
		const bool bPass = BN.MaxEV < BP.MinEV && IsNightHours(D.Night.TimeOfDayHours) && !IsNightHours(D.DayPhysical.TimeOfDayHours)
			&& D.Night.SunOrMoonLux < 2.0f && D.DayPhysical.SunOrMoonLux >= 1000.0f && D.Night.LockedEV100 != D.DayPhysical.LockedEV100;
		Check(TEXT("profiles_distinct"), bPass, FString::Printf(TEXT("night EV100 bounds [%.1f..%.1f] vs physical day [%.1f..%.1f]; night moon %.2f lx, day sun %.0f lx; locked EV100 night %.2f / day %.2f"),
			BN.MinEV, BN.MaxEV, BP.MinEV, BP.MaxEV, D.Night.SunOrMoonLux, D.DayPhysical.SunOrMoonLux, D.Night.LockedEV100, D.DayPhysical.LockedEV100));
	}
	// 2. bounds
	{
		FTricityLightCalibration C = MakeDefaultCalibration();
		C.Night.LockedEV100 = 14.0f;            // a day EV at night must be refused
		C.Night.TimeOfDayHours = 12.0f;         // a day hour in the night profile
		C.DayPhysical.SunOrMoonLux = 1.0e7f;
		C.DayLegacy.SunOrMoonLux = 95000.0f;    // physical lux on the legacy scale must be refused
		C.DayPhysical.AutoMinEV100 = 16.9f; C.DayPhysical.AutoMaxEV100 = 9.0f;
		C.Lamps.InnerConeDeg = 90.0f; C.Lamps.OuterConeDeg = 5.0f; C.Lamps.ShadowBudget = 99; C.Lamps.ReachCm = 0.0f;
		C.HeadlightCd = -50.0f;
		const int32 Changed = SanitizeCalibration(C);
		const bool bPass = Changed >= 8 && C.Night.LockedEV100 <= 6.0f && IsNightHours(FMath::Fmod(C.Night.TimeOfDayHours, 24.0f))
			&& C.DayPhysical.SunOrMoonLux <= 150000.0f && C.DayLegacy.SunOrMoonLux <= 50.0f && C.DayPhysical.AutoMinEV100 < C.DayPhysical.AutoMaxEV100
			&& C.Lamps.InnerConeDeg < C.Lamps.OuterConeDeg && C.Lamps.ShadowBudget <= 6 && C.Lamps.ReachCm >= 500.0f && FMath::IsFinite(C.HeadlightCd);
		Check(TEXT("bounds_clamp"), bPass, FString::Printf(TEXT("%d fields clamped; night EV100 14 -> %.2f, night 12:00 -> %.2f h, legacy sun 95000 -> %.1f, physical auto [%.2f..%.2f], cones %.0f/%.0f, budget %d"),
			Changed, C.Night.LockedEV100, C.Night.TimeOfDayHours, C.DayLegacy.SunOrMoonLux, C.DayPhysical.AutoMinEV100, C.DayPhysical.AutoMaxEV100, C.Lamps.InnerConeDeg, C.Lamps.OuterConeDeg, C.Lamps.ShadowBudget));
	}
	// baseline read-back helpers
	const UDirectionalLightComponent* DLC = SunLight.IsValid() ? Cast<UDirectionalLightComponent>(SunLight->GetLightComponent()) : nullptr;
	const USkyLightComponent* SLC = SkyLight.IsValid() ? SkyLight->GetLightComponent() : nullptr;
	const ETricityWeatherPreset Preset0 = TargetPreset;
	const FTricityWeatherState State0 = CurrentState;
	const float Sun0 = DLC ? DLC->Intensity : -1.0f;
	const float Sky0 = SLC ? SLC->Intensity : -1.0f;
	const float Prio0 = PostProcessVolume.IsValid() ? PostProcessVolume->Priority : -1.0f;
	const float MinEV0 = PostProcessVolume.IsValid() ? PostProcessVolume->Settings.AutoExposureMinBrightness : 0.0f;

	// 3. profiles apply (read back from the live components)
	{
		SetCalibrationPreview(true);
		FString Detail;
		bool bPass = DLC && SLC && PostProcessVolume.IsValid();
		for (ETricityLightProfile P : { ETricityLightProfile::Night, ETricityLightProfile::DayLegacy, ETricityLightProfile::DayPhysical, ETricityLightProfile::DayPhysicalB, ETricityLightProfile::DayPhysicalC, ETricityLightProfile::DayPhysicalD, ETricityLightProfile::DayPhysicalE })
		{
			FTricityLightCalibration C = Calib;
			C.Profile = P;
			SetCalibration(C);
			const FTricityLightProfileValues& V = Calib.Active();
			const float Sun = DLC ? DLC->Intensity : -1.0f;
			const float Sky = SLC ? SLC->Intensity : -1.0f;
			const float Mn = PostProcessVolume.IsValid() ? PostProcessVolume->Settings.AutoExposureMinBrightness : 0.0f;
			const float Mx = PostProcessVolume.IsValid() ? PostProcessVolume->Settings.AutoExposureMaxBrightness : 0.0f;
			const bool bOk = FMath::IsNearlyEqual(Sun, V.SunOrMoonLux, 0.001f + V.SunOrMoonLux * 1e-4f) && FMath::IsNearlyEqual(Sky, V.SkyFill, 1e-3f)
				&& (V.bExposureLocked ? (FMath::IsNearlyEqual(Mn, V.LockedEV100, 1e-3f) && FMath::IsNearlyEqual(Mx, V.LockedEV100, 1e-3f))
					: (FMath::IsNearlyEqual(Mn, V.AutoMinEV100, 1e-3f) && FMath::IsNearlyEqual(Mx, V.AutoMaxEV100, 1e-3f)));
			bPass &= bOk;
			Detail += FString::Printf(TEXT("%s: sun %.4g lx (want %.4g), sky %.3g, EV100 [%.2f..%.2f] %s; "), *ProfileName(P), Sun, V.SunOrMoonLux, Sky, Mn, Mx, bOk ? TEXT("ok") : TEXT("MISMATCH"));
		}
		Detail += FString::Printf(TEXT("owned PPV priority %.1f (was %.1f), competing exposure volumes %d"), PostProcessVolume.IsValid() ? PostProcessVolume->Priority : -1.0f, Prio0, CompetingExposureVolumes.Num());
		Check(TEXT("profiles_apply_readback"), bPass, Detail);
	}
	// 4. a weather update does not overwrite the preview
	{
		FTricityLightCalibration C = Calib; C.Profile = ETricityLightProfile::Night; SetCalibration(C);
		const float SunBefore = DLC ? DLC->Intensity : -1.0f;
		TransitionToPreset(ETricityWeatherPreset::OvercastMonsoon, 0.0f);
		const float SunAfter = DLC ? DLC->Intensity : -1.0f;
		const bool bPass = FMath::IsNearlyEqual(SunBefore, SunAfter) && !CalibHeldWeatherNote.IsEmpty();
		Check(TEXT("weather_does_not_overwrite_preview"), bPass, FString::Printf(TEXT("moon %.4g -> %.4g lx after switching weather to OvercastMonsoon; note: %s"), SunBefore, SunAfter, *CalibHeldWeatherNote));
	}
	// 5. luminaires + lamp OFF + no stacking
	{
		if (!bLuminairesGathered) { GatherLuminaires(); }
		int32 Verified = 0;
		for (const FTricityLuminaire& L : Luminaires) { Verified += L.bVerifiedLayout ? 1 : 0; }
		if (Luminaires.Num() == 0)
		{
			Check(TEXT("luminaires"), true, TEXT("no lamp meshes in this world"), true);
		}
		else
		{
			const bool bPrevOverride = bViewOverride; const FVector PrevLoc = ViewOverrideLoc; const FRotator PrevRot = ViewOverrideRot;
			bViewOverride = true;
			ViewOverrideLoc = Luminaires[Luminaires.Num() / 2].Pos - FVector(0, 0, 900);
			ViewOverrideRot = FRotator(0, (Luminaires[Luminaires.Num() / 2].ArmDir.Rotation().Yaw + 90.0), 0);
			FTricityLightCalibration C = Calib; C.Profile = ETricityLightProfile::Night; C.Lamps.bEnabled = true; C.Lamps.ShadowBudget = 2; SetCalibration(C);
			int32 Lit = 0, Shadowed = 0, OnLens = 0, LegacyVis = 0, AdoptedVisible = 0;
			for (int32 k = 0; k < LuminairePool.Num(); ++k)
			{
				const USpotLightComponent* S = LuminairePool[k].Get();
				if (!S || !S->IsVisible()) { continue; }
				++Lit; Shadowed += S->CastShadows ? 1 : 0;
				if (LuminaireSlot.IsValidIndex(k) && LuminaireSlot[k] != INDEX_NONE && FVector::Dist(S->GetComponentLocation(), Luminaires[LuminaireSlot[k]].Pos) < 1.0) { ++OnLens; }
			}
			for (const auto& P : LampPool) { LegacyVis += (P.IsValid() && P->IsVisible()) ? 1 : 0; }
			for (const auto& A : AdoptedLevelLights) { AdoptedVisible += (A.IsValid() && A->IsVisible()) ? 1 : 0; }
			const bool bOnPass = Lit > 0 && Lit <= LuminairePool.Num() && Shadowed == FMath::Min(2, Lit) && OnLens == Lit && LegacyVis == 0 && AdoptedVisible == 0;
			Check(TEXT("luminaires_night_on"), bOnPass, FString::Printf(TEXT("%d luminaires on %d fixtures (%d verified); lit %d/%d, on lens %d, shadowed %d (budget 2); legacy pool visible %d; adopted level lights %d, still visible %d"),
				Luminaires.Num(), LuminaireFixtureCount, Verified, Lit, LuminairePool.Num(), OnLens, Shadowed, LegacyVis, AdoptedLevelLights.Num(), AdoptedVisible));
			C.Lamps.bEnabled = false; SetCalibration(C);
			int32 LitOff = 0;
			for (const auto& S : LuminairePool) { LitOff += (S.IsValid() && S->IsVisible()) ? 1 : 0; }
			AdoptedVisible = 0;
			for (const auto& A : AdoptedLevelLights) { AdoptedVisible += (A.IsValid() && A->IsVisible()) ? 1 : 0; }
			Check(TEXT("lamps_off_removes_lamp_light"), LitOff == 0 && AdoptedVisible == 0, FString::Printf(TEXT("lamps OFF: director luminaires lit %d, level lamp lights visible %d"), LitOff, AdoptedVisible));
			C.Lamps.bEnabled = true; SetCalibration(C);
			bViewOverride = bPrevOverride; ViewOverrideLoc = PrevLoc; ViewOverrideRot = PrevRot;
		}
	}
	// 6. headlights OFF removes the beam
	{
		FTricityLightCalibration C = Calib; C.Headlights = ETricityCalibHeadlightMode::Off; SetCalibration(C);
		if (AWheeledVehiclePawn* Car = TrackedVehicle.Get())
		{
			int32 Emitting = 0, Cones = 0;
			TArray<ULightComponent*> Lights;
			Car->GetComponents<ULightComponent>(Lights);
			for (const ULightComponent* LC : Lights) { Emitting += (LC->IsVisible() && LC->bAffectsWorld && LC->Intensity > 0.0f) ? 1 : 0; }
			for (const auto& Cn : HeadlightConeComps) { Cones += (Cn.IsValid() && Cn->IsVisible()) ? 1 : 0; }
			Check(TEXT("headlights_off_removes_beam"), Emitting == 0 && Cones == 0, FString::Printf(TEXT("%d light components on %s, emitting %d, beam cones visible %d"), Lights.Num(), *Car->GetName(), Emitting, Cones));
		}
		else
		{
			Check(TEXT("headlights_off_removes_beam"), true, TEXT("no vehicle in this world (Simulate has no player pawn); covered in the PIE/game pass"), true);
		}
		C.Headlights = ETricityCalibHeadlightMode::Auto; SetCalibration(C);
	}
	// 7. foliage A/B (component overrides only)
	{
		TArray<UMaterialInterface*> MeshMatsBefore;
		for (TObjectIterator<UStaticMesh> It; It; ++It) { if (IsTreeMesh(*It)) { for (const FStaticMaterial& M : It->GetStaticMaterials()) { MeshMatsBefore.Add(M.MaterialInterface); } } }
		FTricityLightCalibration C = Calib; C.bFoliageTestMaterial = true; SetCalibration(C);
		const int32 Swapped = FoliageSwappedComps.Num();
		C.bFoliageTestMaterial = false; SetCalibration(C);
		int32 StillOverridden = 0;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			TArray<UStaticMeshComponent*> Comps; It->GetComponents<UStaticMeshComponent>(Comps);
			for (UStaticMeshComponent* Cm : Comps) { if (IsTreeMesh(Cm->GetStaticMesh())) { for (UMaterialInterface* M : Cm->OverrideMaterials) { StillOverridden += (M && FoliageTestMaterials.Contains(M)) ? 1 : 0; } } }
		}
		TArray<UMaterialInterface*> MeshMatsAfter;
		for (TObjectIterator<UStaticMesh> It; It; ++It) { if (IsTreeMesh(*It)) { for (const FStaticMaterial& M : It->GetStaticMaterials()) { MeshMatsAfter.Add(M.MaterialInterface); } } }
		if (FoliageTestMaterials.Num() == 0)
		{
			Check(TEXT("foliage_ab"), true, TEXT("private test materials not found"), true);
		}
		else
		{
			Check(TEXT("foliage_ab"), Swapped > 0 && StillOverridden == 0 && MeshMatsBefore == MeshMatsAfter,
				FString::Printf(TEXT("test leaf MIs on %d tree components, restored (%d left), shared mesh material slots unchanged: %s"), Swapped, StillOverridden, MeshMatsBefore == MeshMatsAfter ? TEXT("yes") : TEXT("NO")));
		}
	}
	// 8. save/load round trip (temp file; the user's saved file is not touched)
	{
		const FString Tmp = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Diagnostics"), TEXT("Lighting"), TEXT("selftest_calibration_roundtrip.json"));
		FTricityLightCalibration C = Calib; C.Night.LockedEV100 = 1.75f; C.Lamps.IntensityCd = 3333.0f;
		FTricityLightCalibration Back;
		const bool bPass = WriteCalibrationFile(C, Tmp) && ReadCalibrationFile(Tmp, Back) && FMath::IsNearlyEqual(Back.Night.LockedEV100, 1.75f) && FMath::IsNearlyEqual(Back.Lamps.IntensityCd, 3333.0f);
		IFileManager::Get().Delete(*Tmp);
		Check(TEXT("save_load_roundtrip"), bPass, TEXT("temp file only; the user's saved calibration is untouched"));
	}
	// 9. baseline restoration
	{
		ResetCalibration();
		const float Sun1 = DLC ? DLC->Intensity : -1.0f;
		const float Sky1 = SLC ? SLC->Intensity : -1.0f;
		const float Prio1 = PostProcessVolume.IsValid() ? PostProcessVolume->Priority : -1.0f;
		const float MinEV1 = PostProcessVolume.IsValid() ? PostProcessVolume->Settings.AutoExposureMinBrightness : 0.0f;
		int32 AdoptedWrong = 0;
		for (int32 i = 0; i < AdoptedLevelLights.Num(); ++i) { if (AdoptedLevelLights[i].IsValid() && AdoptedLevelLights[i]->IsVisible() != AdoptedPrevVisible[i]) { ++AdoptedWrong; } }
		int32 PoolLit = 0;
		for (const auto& S : LuminairePool) { PoolLit += (S.IsValid() && S->IsVisible()) ? 1 : 0; }
		const bool bStateSame = FTricityWeatherState::StaticStruct()->CompareScriptStruct(&State0, &CurrentState, PPF_None);
		const bool bPass = TargetPreset == Preset0 && bStateSame && FMath::IsNearlyEqual(Sun0, Sun1) && FMath::IsNearlyEqual(Sky0, Sky1)
			&& FMath::IsNearlyEqual(Prio0, Prio1) && FMath::IsNearlyEqual(MinEV0, MinEV1) && AdoptedWrong == 0 && PoolLit == 0 && !bFoliageTestApplied && GreyCards.Num() == 0;
		Check(TEXT("baseline_restored"), bPass, FString::Printf(TEXT("preset %s->%s, weather state identical %s, sun %.4g->%.4g, sky %.3g->%.3g, PPV priority %.1f->%.1f, min EV100 %.2f->%.2f, level lights mismatched %d, director luminaires lit %d"),
			*GetPresetName(Preset0), *GetPresetName(TargetPreset), bStateSame ? TEXT("yes") : TEXT("NO"), Sun0, Sun1, Sky0, Sky1, Prio0, Prio1, MinEV0, MinEV1, AdoptedWrong, PoolLit));
	}
	// 10. shadow hysteresis on synthetic drives (fixtures every 35 m, 2 luminaires each, focus 12 m ahead of the camera)
	{
		TArray<FVector> Lum;
		for (int32 f = 0; f < 20; ++f) { Lum.Add(FVector(f * 3500.0, 228.0, 1066.0)); Lum.Add(FVector(f * 3500.0, -228.0, 1066.0)); }
		// bLookAround: stop-and-go creeping (0..100 cm per 0.2 s update) while the driver looks around (+-120 deg);
		// otherwise a steady 50 km/h drive with a +-35 deg view sway.
		auto Simulate = [&Lum](float Hyst, bool bLookAround, int32& OutFlipFlops)
		{
			TArray<int32> Set; int32 Changes = 0; OutFlipFlops = 0;
			TMap<int32, double> LastRemovedAt;
			double X = 0.0;
			for (int32 Step = 0; X <= 60000.0 && Step < 4000; ++Step)
			{
				X += bLookAround ? 50.0 * (1.0 + FMath::Sin(Step * 0.05)) : 100.0;
				const double Yaw = FMath::DegreesToRadians((bLookAround ? 120.0 : 35.0) * FMath::Sin(Step * (bLookAround ? 0.13 : 0.35)));
				const FVector Pos(X, 0.0, 150.0);
				const FVector Focus = Pos + FVector(FMath::Cos(Yaw), FMath::Sin(Yaw), 0.0) * 1200.0;
				TArray<TPair<float, int32>> Ranked;
				for (int32 i = 0; i < Lum.Num(); ++i) { if (FVector::Dist(Lum[i], Pos) < 9000.0) { Ranked.Emplace((float)FVector::Dist(Lum[i], Focus), i); } }
				Ranked.Sort([](const TPair<float, int32>& A, const TPair<float, int32>& B) { return A.Key < B.Key; });
				const TArray<int32> Before = Set;
				Changes += UpdateShadowSetWithHysteresis(Set, Ranked, 2, Hyst, true);
				for (int32 b : Before) { if (!Set.Contains(b)) { LastRemovedAt.Add(b, X); } }
				for (int32 sI : Set) { if (!Before.Contains(sI) && LastRemovedAt.Contains(sI) && X - LastRemovedAt[sI] < 500.0) { ++OutFlipFlops; } }
			}
			return Changes;
		};
		int32 FlipDriveH = 0, FlipDrive0 = 0, FlipLookH = 0, FlipLook0 = 0;
		const int32 DriveH = Simulate(1500.0f, false, FlipDriveH);
		const int32 Drive0 = Simulate(0.0f, false, FlipDrive0);
		const int32 LookH = Simulate(1500.0f, true, FlipLookH);
		const int32 Look0 = Simulate(0.0f, true, FlipLook0);
		// pass: no extra changes on a straight drive, >= 2x fewer changes and >= 10x fewer flip-flops when looking around
		// (a few remaining swaps are legitimate: the driver looked backwards, so the relevant poles really changed)
		Check(TEXT("shadow_hysteresis"), DriveH <= Drive0 && FlipDriveH == 0 && LookH * 2 <= Look0 && FlipLookH * 10 <= FMath::Max(1, FlipLook0),
			FString::Printf(TEXT("steady 50 km/h, +-35 deg view sway: %d shadow changes with 15 m hysteresis vs %d without (flip-flops %d / %d); stop-and-go while looking around +-120 deg: %d vs %d (flip-flops within 5 m of travel %d / %d)"),
				DriveH, Drive0, FlipDriveH, FlipDrive0, LookH, Look0, FlipLookH, FlipLook0));
	}
	// 11. no production asset dirtied
	{
		const TSet<FString> DirtyAfter = DirtyPackages();
		TArray<FString> New;
		for (const FString& P : DirtyAfter) { if (!DirtyBefore.Contains(P)) { New.Add(P); } }
		Check(TEXT("no_asset_mutation"), New.Num() == 0, New.Num() == 0 ? FString(TEXT("no /Game package became dirty")) : FString::Join(New, TEXT(", ")));
	}

	// restore the caller's preview state (values AND the "initialised / legacy recorded" flags, so the next preview
	// starts from the real defaults instead of an uninitialised struct)
	Calib = SavedCalib;
	bCalibValuesInitialised = bSavedInitialised;
	bCalibDayLegacyRecorded = bSavedLegacyRecorded;
	if (bWasActive) { SetCalibrationPreview(true); }

	Root->SetBoolField(TEXT("all_pass"), bAllPass);
	Root->SetArrayField(TEXT("checks"), Checks);
	FString Path = OutPath;
	if (Path.IsEmpty())
	{
		Path = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Diagnostics"), TEXT("Lighting"), FString::Printf(TEXT("lightcalib_selftest_%s.json"), *FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S"))));
	}
	FString Out;
	const TSharedRef<TJsonWriter<>> W = TJsonWriterFactory<>::Create(&Out);
	FJsonSerializer::Serialize(Root, W);
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
	FFileHelper::SaveStringToFile(Out, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityLight] SELFTEST %s -> %s"), bAllPass ? TEXT("ALL PASS") : TEXT("HAS FAILURES"), *Path);
	return Path;
}

// ============================================================================
// Headless verification sequence (command line only)
// ============================================================================
void UTricityEnvironmentSubsystem::ScheduleCalibrationVerifyFromCommandLine(UWorld& InWorld)
{
	FString BeechPackTestDir;
	if (FParse::Value(FCommandLine::Get(), TEXT("TricityBeechPackTest="), BeechPackTestDir) && !BeechPackTestDir.IsEmpty())
	{
		ScheduleBeechPackTestFromCommandLine(InWorld, BeechPackTestDir);
		return;
	}
	FString LeafTestDir;
	if (FParse::Value(FCommandLine::Get(), TEXT("TricityLeafTest="), LeafTestDir) && !LeafTestDir.IsEmpty())
	{
		ScheduleLeafTestFromCommandLine(InWorld, LeafTestDir);
		return;
	}
	FString DaylightCaptureDir;
	if (FParse::Value(FCommandLine::Get(), TEXT("TricityDaylightCapture="), DaylightCaptureDir) && !DaylightCaptureDir.IsEmpty())
	{
		ScheduleDaylightCaptureFromCommandLine(InWorld, DaylightCaptureDir);
		return;
	}
	FString DaylightVerifyDir;
	if (FParse::Value(FCommandLine::Get(), TEXT("TricityDaylightVerify="), DaylightVerifyDir) && !DaylightVerifyDir.IsEmpty())
	{
		// headless (no screenshots): baseline dump, daylight self-test, Preview A / B dumps, reset dump, quit
		float After = 60.0f;
		FParse::Value(FCommandLine::Get(), TEXT("TricityDaylightVerifyAfter="), After);
		TWeakObjectPtr<UTricityEnvironmentSubsystem> WeakThis(this);
		const FString D = DaylightVerifyDir;
		auto Later = [&InWorld, WeakThis](float T, TFunction<void(UTricityEnvironmentSubsystem*)> Fn)
		{
			FTimerHandle H;
			InWorld.GetTimerManager().SetTimer(H, FTimerDelegate::CreateLambda([WeakThis, Fn]() { if (UTricityEnvironmentSubsystem* S = WeakThis.Get()) { Fn(S); } }), T, false);
		};
		Later(After, [D](UTricityEnvironmentSubsystem* S) { S->DumpRuntimeState(FPaths::Combine(D, TEXT("01_envdump_baseline_entry.json"))); });
		Later(After + 2.0f, [D](UTricityEnvironmentSubsystem* S) { S->RunDaylightSelfTest(FPaths::Combine(D, TEXT("02_daylight_selftest.json"))); });
		Later(After + 4.0f, [](UTricityEnvironmentSubsystem* S) { FTricityLightCalibration C = S->GetCalibration(); C.Profile = ETricityLightProfile::DayPhysical; S->SetCalibration(C); S->SetCalibrationShowBaseline(false); });
		Later(After + 8.0f, [D](UTricityEnvironmentSubsystem* S) { S->DumpRuntimeState(FPaths::Combine(D, TEXT("03_envdump_preview_A.json"))); });
		Later(After + 9.0f, [](UTricityEnvironmentSubsystem* S) { FTricityLightCalibration C = S->GetCalibration(); C.Profile = ETricityLightProfile::DayPhysicalB; S->SetCalibration(C); });
		Later(After + 13.0f, [D](UTricityEnvironmentSubsystem* S) { S->DumpRuntimeState(FPaths::Combine(D, TEXT("04_envdump_preview_B.json"))); });
		Later(After + 14.0f, [](UTricityEnvironmentSubsystem* S) { S->ResetCalibration(); });
		Later(After + 17.0f, [D](UTricityEnvironmentSubsystem* S) { S->DumpRuntimeState(FPaths::Combine(D, TEXT("05_envdump_after_reset.json"))); });
		Later(After + 18.0f, [](UTricityEnvironmentSubsystem*) { UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityDaylight] VERIFY DONE")); FPlatformMisc::RequestExit(false); });
		return;
	}
	FString CaptureDir;
	if (FParse::Value(FCommandLine::Get(), TEXT("TricityLightCapture="), CaptureDir) && !CaptureDir.IsEmpty())
	{
		ScheduleCalibrationCaptureFromCommandLine(InWorld, CaptureDir);
		return;
	}
	FString Dir;
	if (!FParse::Value(FCommandLine::Get(), TEXT("TricityLightVerify="), Dir) || Dir.IsEmpty())
	{
		return;
	}
	float After = 45.0f;
	FParse::Value(FCommandLine::Get(), TEXT("TricityLightVerifyAfter="), After);
	struct FStep { float Delay; TFunction<void(UTricityEnvironmentSubsystem*)> Fn; };
	TSharedRef<TArray<FStep>> Steps = MakeShared<TArray<FStep>>();
	Steps->Add({ After, [Dir](UTricityEnvironmentSubsystem* S) { S->DumpRuntimeState(FPaths::Combine(Dir, TEXT("01_envdump_baseline.json"))); } });
	Steps->Add({ 1.0f, [Dir](UTricityEnvironmentSubsystem* S) { S->RunCalibrationSelfTest(FPaths::Combine(Dir, TEXT("02_selftest.json"))); } });
	Steps->Add({ 1.0f, [](UTricityEnvironmentSubsystem* S)
	{
		S->SetCalibrationPreview(true);
		FTricityLightCalibration C = S->GetCalibration(); C.Profile = ETricityLightProfile::Night; S->SetCalibration(C);
	} });
	Steps->Add({ 4.0f, [Dir](UTricityEnvironmentSubsystem* S) { S->DumpRuntimeState(FPaths::Combine(Dir, TEXT("03_envdump_night_preview.json"))); } });
	Steps->Add({ 0.5f, [](UTricityEnvironmentSubsystem* S)
	{
		FTricityLightCalibration C = S->GetCalibration(); C.Headlights = ETricityCalibHeadlightMode::Off; S->SetCalibration(C);
	} });
	Steps->Add({ 1.0f, [Dir](UTricityEnvironmentSubsystem* S) { S->DumpRuntimeState(FPaths::Combine(Dir, TEXT("04_envdump_night_headlights_off.json"))); } });
	Steps->Add({ 0.5f, [](UTricityEnvironmentSubsystem* S)
	{
		FTricityLightCalibration C = S->GetCalibration(); C.Headlights = ETricityCalibHeadlightMode::Auto; C.Profile = ETricityLightProfile::DayPhysical; S->SetCalibration(C);
	} });
	Steps->Add({ 4.0f, [Dir](UTricityEnvironmentSubsystem* S) { S->DumpRuntimeState(FPaths::Combine(Dir, TEXT("05_envdump_day_physical.json"))); } });
	Steps->Add({ 0.5f, [](UTricityEnvironmentSubsystem* S) { S->ResetCalibration(); } });
	Steps->Add({ 2.0f, [Dir](UTricityEnvironmentSubsystem* S) { S->DumpRuntimeState(FPaths::Combine(Dir, TEXT("06_envdump_after_reset.json"))); } });
	Steps->Add({ 1.0f, [](UTricityEnvironmentSubsystem*) { UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityLight] VERIFY SEQUENCE DONE")); FPlatformMisc::RequestExit(false); } });

	TSharedRef<int32> Index = MakeShared<int32>(0);
	TSharedRef<TFunction<void()>> Next = MakeShared<TFunction<void()>>();
	TWeakObjectPtr<UTricityEnvironmentSubsystem> WeakThis(this);
	TWeakObjectPtr<UWorld> WeakWorld(&InWorld);
	*Next = [Steps, Index, Next, WeakThis, WeakWorld]()
	{
		UWorld* W = WeakWorld.Get();
		UTricityEnvironmentSubsystem* S = WeakThis.Get();
		if (!W || !S || *Index >= Steps->Num()) { return; }
		const FStep& Step = (*Steps)[*Index];
		FTimerHandle H;
		W->GetTimerManager().SetTimer(H, FTimerDelegate::CreateLambda([Steps, Index, Next, WeakThis]()
		{
			if (UTricityEnvironmentSubsystem* S2 = WeakThis.Get())
			{
				(*Steps)[*Index].Fn(S2);
				++(*Index);
				(*Next)();
			}
		}), FMath::Max(0.01f, Step.Delay), false);
	};
	(*Next)();
	UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityLight] Verify sequence scheduled (%d steps, first after %.0f s) -> %s"), Steps->Num(), After, *Dir);
}

// ============================================================================
// Same-camera A/B capture sequence (command line only; PREPARED - run only with the user's approval)
//   -TricityLightCapture=<dir> [-TricityLightCaptureWarmup=<s>]
// Conditions night / noon / late afternoon. A = the legacy state recorded when the preview starts, B = the preview
// profile. Every camera tagged LightCalibCam; same viewport resolution and weather within each A/B; GPU ms averaged
// over 90 frames before each shot; then a night moving pass (50 km/h along LC_Cam_DriverRoad, A then B).
// Screenshots exclude UI. Writes capture_index.json and quits.
// ============================================================================
namespace
{
	struct FTricityCapState
	{
		TArray<TWeakObjectPtr<ACameraActor>> Cams;
		TArray<TSharedPtr<FJsonValue>> Rows;
		TArray<float> GpuSamples;
		FString Condition, AB;
		FTransform MoveStart;
		bool bMoveStartSet = false;
	};
}

void UTricityEnvironmentSubsystem::ScheduleCalibrationCaptureFromCommandLine(UWorld& InWorld, const FString& Dir)
{
	float Warmup = 150.0f;
	FParse::Value(FCommandLine::Get(), TEXT("TricityLightCaptureWarmup="), Warmup);
	TSharedRef<FTricityCapState> St = MakeShared<FTricityCapState>();
	struct FStep { float Delay; TFunction<void(UTricityEnvironmentSubsystem*)> Fn; };
	TSharedRef<TArray<FStep>> Steps = MakeShared<TArray<FStep>>();
	auto Add = [Steps](float D, TFunction<void(UTricityEnvironmentSubsystem*)> F) { Steps->Add({ D, MoveTemp(F) }); };

	Add(Warmup, [St](UTricityEnvironmentSubsystem* S)
	{
		for (TActorIterator<ACameraActor> It(S->GetWorld()); It; ++It) { if (It->ActorHasTag(TEXT("LightCalibCam"))) { St->Cams.Add(*It); } }
		St->Cams.Sort([](const TWeakObjectPtr<ACameraActor>& A, const TWeakObjectPtr<ACameraActor>& B) { return A->GetName() < B->GetName(); });
		UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityLight] capture: %d LightCalibCam cameras"), St->Cams.Num());
	});
	auto SampleGpu = [St](UTricityEnvironmentSubsystem* S)
	{
		St->GpuSamples.Reset();
		TSharedRef<FTimerHandle> H = MakeShared<FTimerHandle>();
		TWeakObjectPtr<UWorld> W(S->GetWorld());
		S->GetWorld()->GetTimerManager().SetTimer(*H, FTimerDelegate::CreateLambda([St, H, W]()
		{
			St->GpuSamples.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()));
			if (St->GpuSamples.Num() >= 90 && W.IsValid()) { W->GetTimerManager().ClearTimer(*H); }
		}), 0.001f, true);
	};
	auto CamTag = [](const ACameraActor* C) -> FString
	{
		for (const FName& T : C->Tags) { if (T.ToString().StartsWith(TEXT("LC_Cam_"))) { return T.ToString(); } }
		return C->GetName();
	};
	auto Shoot = [St, Dir](UTricityEnvironmentSubsystem* S, const FString& CamName)
	{
		float Sum = 0.0f;
		TArray<float> Sorted = St->GpuSamples;
		Sorted.Sort();
		for (float G : St->GpuSamples) { Sum += G; }
		const FString File = FPaths::Combine(Dir, FString::Printf(TEXT("%s_%s_%s.png"), *St->Condition, *CamName, *St->AB));
		FScreenshotRequest::RequestScreenshot(File, false, false);
		const TSharedRef<FJsonObject> R = MakeShared<FJsonObject>();
		R->SetStringField(TEXT("condition"), St->Condition);
		R->SetStringField(TEXT("ab"), St->AB);
		R->SetStringField(TEXT("camera"), CamName);
		R->SetStringField(TEXT("file"), File);
		R->SetNumberField(TEXT("gpu_ms_mean"), St->GpuSamples.Num() ? Sum / St->GpuSamples.Num() : -1.0f);
		R->SetNumberField(TEXT("gpu_ms_median"), Sorted.Num() ? Sorted[Sorted.Num() / 2] : -1.0f);
		R->SetNumberField(TEXT("gpu_samples"), St->GpuSamples.Num());
		R->SetStringField(TEXT("readout"), S->GetCalibrationReadout());
		St->Rows.Add(MakeShared<FJsonValueObject>(R));
	};
	struct FCond { const TCHAR* Name; ETricityWeatherPreset Preset; float Hours; ETricityLightProfile Profile; float Lux; float EV; };
	static const FCond Conds[] = {
		{ TEXT("night"), ETricityWeatherPreset::ClearNight, 22.5f, ETricityLightProfile::Night, 0.0f, 0.0f },
		{ TEXT("noon"), ETricityWeatherPreset::ClearSummerDay, 12.5f, ETricityLightProfile::DayPhysical, 95000.0f, 15.0f },
		{ TEXT("lateafternoon"), ETricityWeatherPreset::ClearSummerDay, 16.75f, ETricityLightProfile::DayPhysical, 60000.0f, 14.3f },
	};
	const int32 MaxCams = 6;
	for (const FCond& Cd : Conds)
	{
		Add(1.0f, [Cd, St](UTricityEnvironmentSubsystem* S)
		{
			S->ResetCalibration();
			S->SetPresetImmediate(Cd.Preset);
			S->SetTimeOfDay(Cd.Hours);
			S->SetCalibrationPreview(true);   // records THIS legacy state as A
			FTricityLightCalibration C = S->GetCalibration();
			C.Profile = Cd.Profile;
			if (Cd.Profile == ETricityLightProfile::DayPhysical)
			{
				C.DayPhysical.TimeOfDayHours = Cd.Hours; C.DayPhysical.SunOrMoonLux = Cd.Lux; C.DayPhysical.LockedEV100 = Cd.EV; C.DayPhysical.bExposureLocked = true;
			}
			S->SetCalibration(C);
			St->Condition = Cd.Name;
		});
		for (int32 ab = 0; ab < 2; ++ab)
		{
			const bool bBaseline = (ab == 0);
			Add(0.5f, [St, bBaseline](UTricityEnvironmentSubsystem* S) { S->SetCalibrationShowBaseline(bBaseline); St->AB = bBaseline ? TEXT("A_baseline") : TEXT("B_preview"); });
			for (int32 c = 0; c < MaxCams; ++c)
			{
				Add(bBaseline ? 6.0f : 3.0f, [St, c](UTricityEnvironmentSubsystem* S)
				{
					if (!St->Cams.IsValidIndex(c) || !St->Cams[c].IsValid()) { return; }
					if (APlayerController* PC = S->GetWorld()->GetFirstPlayerController()) { PC->SetViewTarget(St->Cams[c].Get()); }
				});
				Add(3.0f, [SampleGpu, St, c](UTricityEnvironmentSubsystem* S) { if (St->Cams.IsValidIndex(c)) { SampleGpu(S); } });
				Add(2.5f, [Shoot, CamTag, St, c](UTricityEnvironmentSubsystem* S) { if (St->Cams.IsValidIndex(c) && St->Cams[c].IsValid()) { Shoot(S, CamTag(St->Cams[c].Get())); } });
			}
		}
	}
	// foliage isolation at noon (B lighting): tree cameras, native resolution without temporal AA/upscaling, buffer views
	// Lit / Lighting Only / Base Color / World Normal, leaves SOURCE vs TEST (Normal Strength 1)
	{
		static const TCHAR* Modes[][2] = {
			{ TEXT("lit"), TEXT("viewmode lit") },
			{ TEXT("lightingonly"), TEXT("viewmode lightingonly") },
			{ TEXT("basecolor"), TEXT("r.BufferVisualizationTarget BaseColor | viewmode visualizebuffer") },
			{ TEXT("worldnormal"), TEXT("r.BufferVisualizationTarget WorldNormal | viewmode visualizebuffer") },
		};
		Add(1.0f, [St](UTricityEnvironmentSubsystem* S)
		{
			S->ResetCalibration();
			S->SetPresetImmediate(ETricityWeatherPreset::ClearSummerDay);
			S->SetCalibrationPreview(true);
			FTricityLightCalibration C = S->GetCalibration();
			C.Profile = ETricityLightProfile::DayPhysical;
			C.DayPhysical.TimeOfDayHours = 12.5f; C.DayPhysical.SunOrMoonLux = 95000.0f; C.DayPhysical.LockedEV100 = 15.0f; C.DayPhysical.bExposureLocked = true;
			S->SetCalibration(C);
			GEngine->Exec(S->GetWorld(), TEXT("r.AntiAliasingMethod 0"));
			GEngine->Exec(S->GetWorld(), TEXT("r.ScreenPercentage 100"));
			St->Condition = TEXT("buffers_noon_native_noAA");
		});
		for (const TCHAR* CamName : { TEXT("LC_Cam_Tree2m"), TEXT("LC_Cam_TreeAcrossRoad") })
		{
			for (int32 Fol = 0; Fol < 2; ++Fol)
			{
				Add(1.0f, [St, CamTag, CamName, Fol](UTricityEnvironmentSubsystem* S)
				{
					FTricityLightCalibration C = S->GetCalibration(); C.bFoliageTestMaterial = (Fol == 1); S->SetCalibration(C);
					for (const auto& Cm : St->Cams) { if (Cm.IsValid() && CamTag(Cm.Get()) == CamName) { if (APlayerController* PC = S->GetWorld()->GetFirstPlayerController()) { PC->SetViewTarget(Cm.Get()); } } }
				});
				for (const auto& M : Modes)
				{
					const FString ModeName = M[0];
					const FString ModeCmd = M[1];
					Add(2.0f, [St, ModeName, ModeCmd, Fol](UTricityEnvironmentSubsystem* S)
					{
						TArray<FString> Cmds; ModeCmd.ParseIntoArray(Cmds, TEXT(" | "));
						// 2026-12-01 fix: "viewmode" is handled by the game viewport client; route through the player controller
						// (GEngine->Exec(World) never reached it: the first capture run's buffer views were all Lit)
						APlayerController* PC = S->GetWorld()->GetFirstPlayerController();
						for (const FString& Cm : Cmds) { if (PC) { PC->ConsoleCommand(Cm); } else { GEngine->Exec(S->GetWorld(), *Cm); } }
						St->AB = FString::Printf(TEXT("%s_%s"), *ModeName, Fol == 1 ? TEXT("leavesTEST") : TEXT("leavesSOURCE"));
					});
					Add(2.0f, [Shoot, CamName](UTricityEnvironmentSubsystem* S) { Shoot(S, CamName); });
				}
			}
		}
		Add(1.0f, [](UTricityEnvironmentSubsystem* S)
		{
			if (APlayerController* PC = S->GetWorld()->GetFirstPlayerController()) { PC->ConsoleCommand(TEXT("viewmode lit")); }
			GEngine->Exec(S->GetWorld(), TEXT("r.AntiAliasingMethod 4"));
			FTricityLightCalibration C = S->GetCalibration(); C.bFoliageTestMaterial = false; S->SetCalibration(C);
		});
	}
	// moving pass at night: A then B, same path, 50 km/h for 12 s, shots every 3 s
	for (int32 ab = 0; ab < 2; ++ab)
	{
		const bool bBaseline = (ab == 0);
		Add(1.0f, [St, bBaseline](UTricityEnvironmentSubsystem* S)
		{
			if (bBaseline)
			{
				S->ResetCalibration();
				S->SetPresetImmediate(ETricityWeatherPreset::ClearNight);
				S->SetCalibrationPreview(true);
				FTricityLightCalibration C = S->GetCalibration(); C.Profile = ETricityLightProfile::Night; S->SetCalibration(C);
			}
			S->SetCalibrationShowBaseline(bBaseline);
			St->Condition = TEXT("moving");
			St->AB = bBaseline ? TEXT("A_baseline") : TEXT("B_preview");
		});
		Add(4.0f, [St, CamTag](UTricityEnvironmentSubsystem* S)
		{
			ACameraActor* Cam = nullptr;
			for (const auto& C : St->Cams) { if (C.IsValid() && CamTag(C.Get()) == TEXT("LC_Cam_DriverRoad")) { Cam = C.Get(); } }
			if (!Cam) { return; }
			if (!St->bMoveStartSet) { St->MoveStart = Cam->GetActorTransform(); St->bMoveStartSet = true; }
			Cam->SetActorTransform(St->MoveStart);
			if (APlayerController* PC = S->GetWorld()->GetFirstPlayerController()) { PC->SetViewTarget(Cam); }
			TSharedRef<FTimerHandle> H = MakeShared<FTimerHandle>();
			TSharedRef<double> T0 = MakeShared<double>(S->GetWorld()->GetTimeSeconds());
			TWeakObjectPtr<ACameraActor> WC(Cam);
			TWeakObjectPtr<UWorld> W(S->GetWorld());
			St->GpuSamples.Reset();
			S->GetWorld()->GetTimerManager().SetTimer(*H, FTimerDelegate::CreateLambda([H, T0, WC, W, St]()
			{
				if (!WC.IsValid() || !W.IsValid()) { return; }
				const double T = W->GetTimeSeconds() - *T0;
				FVector Fwd = St->MoveStart.GetRotation().GetForwardVector();
				Fwd.Z = 0.0;
				Fwd.Normalize();
				WC->SetActorLocation(St->MoveStart.GetLocation() + Fwd * (1389.0 * FMath::Min(T, 12.0)));
				St->GpuSamples.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()));
				if (T >= 12.0) { W->GetTimerManager().ClearTimer(*H); }
			}), 0.001f, true);
		});
		for (int32 k = 0; k < 4; ++k)
		{
			Add(3.0f, [Shoot, k](UTricityEnvironmentSubsystem* S) { Shoot(S, FString::Printf(TEXT("LC_Cam_DriverRoad_t%02ds"), (k + 1) * 3)); });
		}
	}
	Add(2.0f, [St, Dir](UTricityEnvironmentSubsystem* S)
	{
		S->ResetCalibration();
		const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
		Root->SetStringField(TEXT("note"), TEXT("Same camera, same viewport resolution and weather within each A/B. A = recorded legacy state, B = preview profile. GPU ms from RHIGetGPUFrameCycles (offscreen D3D12; compare A vs B, not against windowed play)."));
		Root->SetArrayField(TEXT("shots"), St->Rows);
		FString Out;
		const TSharedRef<TJsonWriter<>> W = TJsonWriterFactory<>::Create(&Out);
		FJsonSerializer::Serialize(Root, W);
		FFileHelper::SaveStringToFile(Out, *FPaths::Combine(Dir, TEXT("capture_index.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityLight] CAPTURE SEQUENCE DONE (%d shots)"), St->Rows.Num());
		FPlatformMisc::RequestExit(false);
	});

	TSharedRef<int32> Index = MakeShared<int32>(0);
	TSharedRef<TFunction<void()>> Next = MakeShared<TFunction<void()>>();
	TWeakObjectPtr<UTricityEnvironmentSubsystem> WeakThis(this);
	TWeakObjectPtr<UWorld> WeakWorld(&InWorld);
	*Next = [Steps, Index, Next, WeakThis, WeakWorld]()
	{
		UWorld* W = WeakWorld.Get();
		if (!W || !WeakThis.IsValid() || *Index >= Steps->Num()) { return; }
		FTimerHandle H;
		W->GetTimerManager().SetTimer(H, FTimerDelegate::CreateLambda([Steps, Index, Next, WeakThis]()
		{
			if (UTricityEnvironmentSubsystem* S2 = WeakThis.Get()) { (*Steps)[*Index].Fn(S2); ++(*Index); (*Next)(); }
		}), FMath::Max(0.01f, (*Steps)[*Index].Delay), false);
	};
	(*Next)();
	UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityLight] Capture sequence scheduled (%d steps, warm-up %.0f s) -> %s"), Steps->Num(), Warmup, *Dir);
}

// ============================================================================
// Chandigarh Daylight v1 (2026-12-01)
// ============================================================================
bool UTricityEnvironmentSubsystem::GetCalibManualSunRotation(FRotator& OutRot) const
{
	if (!IsCalibOverlayApplied() || !FTricityLightCalibration::IsPhysical(Calib.Profile))
	{
		return false;
	}
	const FTricityLightProfileValues& V = Calib.Active();
	if (!V.bManualSun)
	{
		return false;
	}
	// Same convention as ComputeTricitySunRotation: bearing 0 = N (-Y), 90 = E (+X); the light travels away from the sun.
	OutRot = FRotator(-V.SunElevationDeg, FRotator::NormalizeAxis(V.SunHeadingDeg - 90.0f + 180.0f), 0.0f);
	return true;
}

void UTricityEnvironmentSubsystem::ApplyReviewHelperVisibility()
{
	const bool bOverlay = IsCalibOverlayApplied();
	const int32 Mask = bOverlay ? ((Calib.bShowCalibrationCards ? 1 : 0) | (Calib.bShowReviewTreeGroup ? 2 : 0)) : 0;
	if (Mask == AppliedHelperMask)
	{
		return;   // only on change: no per-frame actor enumeration
	}
	AppliedHelperMask = Mask;
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	int32 Cards = 0, Trees = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (It->ActorHasTag(TEXT("DaylightCalibCard"))) { It->SetActorHiddenInGame((Mask & 1) == 0); ++Cards; }
		else if (It->ActorHasTag(TEXT("DaylightReviewTreeGroup"))) { It->SetActorHiddenInGame((Mask & 2) == 0); ++Trees; }
	}
	if (Cards + Trees > 0)
	{
		UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityDaylight] calibration cards %s (%d), review tree group %s (%d)"),
			(Mask & 1) ? TEXT("shown") : TEXT("hidden"), Cards, (Mask & 2) ? TEXT("shown") : TEXT("hidden"), Trees);
	}
}

FString UTricityEnvironmentSubsystem::RequestDaylightSkyRecapture()
{
	const USkyLightComponent* SLC = SkyLight.IsValid() ? SkyLight->GetLightComponent() : nullptr;
	if (!SLC)
	{
		return TEXT("No sky light owned by the director.");
	}
	if (SLC->IsRealTimeCaptureEnabled())
	{
		return TEXT("Sky light is real-time captured from the SkyAtmosphere: it already updates every frame, no recapture needed.");
	}
	bSkyCaptureInvalid = true;
	bSkyRecaptureRequested = true;
	ApplyLightingAndAtmosphere(CurrentState, true);
	return FString::Printf(TEXT("Sky recaptured once (static capture; %d captures this session)."), SkyRecaptureCount);
}

TArray<FString> UTricityEnvironmentSubsystem::CollectDaylightHealthWarnings() const
{
	TArray<FString> W;
	UWorld* World = GetWorld();
	if (!World)
	{
		return W;
	}
	const FTricityWeatherState Eff = ComposeEffectiveState(CurrentState);
	const bool bDay = !IsNightHours(Eff.TimeOfDayHours);
	for (const auto& Pair : CompetingEnvActors)
	{
		if ((Pair.Key == TEXT("DirectionalLight") || Pair.Key == TEXT("SkyLight") || Pair.Key == TEXT("SkyAtmosphere")) && Pair.Value.Num() > 0)
		{
			W.Add(FString::Printf(TEXT("DUPLICATE %s: %d extra actor(s) not owned by the director (%s)"), *Pair.Key, Pair.Value.Num(), *Pair.Value[0]));
		}
	}
	if (bCaptureMode)
	{
		W.Add(TEXT("STALE CAPTURE MODE: deterministic capture mode is on (transitions/cloud drift frozen, exposure pinned)."));
	}
	if (bExposureOverride && !bCaptureMode)
	{
		W.Add(FString::Printf(TEXT("STALE EXPOSURE PIN: runtime exposure override at EV100 %.2f is active outside capture mode."), ExposureOverrideEV100));
	}
	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		if (AActor* VT = PC->GetViewTarget())
		{
			if (const UCameraComponent* CC = VT->FindComponentByClass<UCameraComponent>())
			{
				const FPostProcessSettings& P = CC->PostProcessSettings;
				if (CC->PostProcessBlendWeight > 0.0f && (P.bOverride_AutoExposureMethod || P.bOverride_AutoExposureMinBrightness || P.bOverride_AutoExposureMaxBrightness || P.bOverride_AutoExposureBias))
				{
					W.Add(FString::Printf(TEXT("CAMERA POST-PROCESS overrides exposure on %s (wins over every volume)."), *VT->GetName()));
				}
				if (CC->PostProcessBlendWeight > 0.0f && (P.bOverride_ColorGradingLUT || P.bOverride_ColorSaturation || P.bOverride_ColorContrast || P.bOverride_ColorGain))
				{
					W.Add(FString::Printf(TEXT("CAMERA POST-PROCESS applies colour grading on %s."), *VT->GetName()));
				}
			}
		}
	}
	for (TActorIterator<APostProcessVolume> It(World); It; ++It)
	{
		if (*It != PostProcessVolume.Get() && It->bEnabled && (It->Settings.bOverride_ColorGradingLUT || It->Settings.bOverride_ColorSaturation || It->Settings.bOverride_ColorContrast))
		{
			W.Add(FString::Printf(TEXT("GRADING: %s applies a LUT/saturation/contrast override."), *It->GetName()));
		}
	}
	if (bDay)
	{
		int32 LevelLightsOn = 0, PoolOn = 0, LegacyOn = 0;
		if (bLuminairesGathered)
		{
			for (const auto& A : AdoptedLevelLights) { LevelLightsOn += (A.IsValid() && A->IsVisible() && A->Intensity > 0.0f) ? 1 : 0; }
		}
		else
		{
			// luminaires not gathered yet: report every movable local light on a non-pawn actor that is on in daytime
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				if (It->IsA<APawn>() || *It == LampPoolActor.Get() || *It == LuminairePoolActor.Get()) { continue; }
				TArray<ULocalLightComponent*> Ls; It->GetComponents<ULocalLightComponent>(Ls);
				for (const ULocalLightComponent* L : Ls) { LevelLightsOn += (L->IsVisible() && L->Intensity > 0.0f && L->Mobility == EComponentMobility::Movable) ? 1 : 0; }
			}
		}
		for (const auto& P : LuminairePool) { PoolOn += (P.IsValid() && P->IsVisible()) ? 1 : 0; }
		for (const auto& P : LampPool) { LegacyOn += (P.IsValid() && P->IsVisible()) ? 1 : 0; }
		if (LevelLightsOn > 0) { W.Add(FString::Printf(TEXT("NIGHT LIGHTS IN DAYTIME: %d level point/spot lights are on (the M3.7 lamp spots are authored always-on)."), LevelLightsOn)); }
		if (PoolOn + LegacyOn > 0) { W.Add(FString::Printf(TEXT("NIGHT LIGHTS IN DAYTIME: %d director lamp lights visible."), PoolOn + LegacyOn)); }
		if (const AWheeledVehiclePawn* Car = TrackedVehicle.Get())
		{
			int32 Emitting = 0;
			TArray<ULightComponent*> Ls; Car->GetComponents<ULightComponent>(Ls);
			for (const ULightComponent* L : Ls) { Emitting += (L->IsVisible() && L->bAffectsWorld && L->Intensity > 0.0f) ? 1 : 0; }
			if (Emitting > 0) { W.Add(FString::Printf(TEXT("HEADLIGHTS IN DAYTIME: %d emitting light components on %s."), Emitting, *Car->GetName())); }
		}
	}
	// TricityDaylightReview is a private-map startup adapter. It applies one preset on BeginPlay,
	// then UTricityEnvironmentSubsystem remains the sole runtime light writer; it is not a competing driver.
	return W;
}

FString UTricityEnvironmentSubsystem::GetDaylightReadout() const
{
	TArray<FString> Lines;
	const FTricityWeatherState Eff = ComposeEffectiveState(CurrentState);
	const UDirectionalLightComponent* DLC = SunLight.IsValid() ? Cast<UDirectionalLightComponent>(SunLight->GetLightComponent()) : nullptr;
	const USkyLightComponent* SLC = SkyLight.IsValid() ? SkyLight->GetLightComponent() : nullptr;
	const bool bPhys = IsCalibOverlayApplied() && FTricityLightCalibration::IsPhysical(Calib.Profile);
	FString Mode;
	if (!bCalibActive) { Mode = FString::Printf(TEXT("BASELINE (preview off): weather preset %s"), *GetPresetName(TargetPreset)); }
	else if (bCalibShowBaseline) { Mode = TEXT("BASELINE (A/B): recorded entry state"); }
	else if (Calib.Profile == ETricityLightProfile::DayPhysical) { Mode = TEXT("PREVIEW A"); }
	else if (Calib.Profile == ETricityLightProfile::DayPhysicalB) { Mode = TEXT("PREVIEW B"); }
	else if (Calib.Profile == ETricityLightProfile::DayPhysicalC) { Mode = TEXT("PREVIEW C"); }
	else if (Calib.Profile == ETricityLightProfile::DayPhysicalD) { Mode = TEXT("PREVIEW D"); }
	else if (Calib.Profile == ETricityLightProfile::DayPhysicalE) { Mode = TEXT("PREVIEW E"); }
	else { Mode = TEXT("another profile is active (Lighting tab)"); }
	Lines.Add(Mode);
	if (DLC && SunLight.IsValid())
	{
		const FRotator R = SunLight->GetActorRotation();
		const float Bearing = FMath::Fmod(R.Yaw + 90.0f - 180.0f + 720.0f, 360.0f);
		Lines.Add(FString::Printf(TEXT("Sun: elevation %.1f deg, bearing %.0f deg (0=N) [%s] - %.0f lx - %.0f K - diameter %.3f deg"),
			-R.Pitch, Bearing, (bPhys && Calib.Active().bManualSun) ? TEXT("manual") : TEXT("geographic time"),
			DLC->Intensity, DLC->Temperature, DLC->LightSourceAngle));
	}
	if (SLC)
	{
		const FString Src = SLC->IsRealTimeCaptureEnabled() ? FString(TEXT("real-time capture of SkyAtmosphere")) : FString::Printf(TEXT("static capture (%d recaptures)"), SkyRecaptureCount);
		Lines.Add(FString::Printf(TEXT("Sky light: x%.2f - %s - lower hemisphere %s"), SLC->Intensity, *Src,
			SLC->LowerHemisphereColor.IsAlmostBlack() ? TEXT("black (Lumen bounce only)") : TEXT("synthetic bounce ON")));
	}
	if (PostProcessVolume.IsValid())
	{
		const FPostProcessSettings& P = PostProcessVolume->Settings;
		const float Measured = ReadEyeAdaptationExposure();
		const FString Pol = FMath::IsNearlyEqual(P.AutoExposureMinBrightness, P.AutoExposureMaxBrightness)
			? FString::Printf(TEXT("LOCKED EV100 %.2f"), P.AutoExposureMinBrightness)
			: FString::Printf(TEXT("AUTO EV100 %.2f..%.2f"), P.AutoExposureMinBrightness, P.AutoExposureMaxBrightness);
		const FString Meas = Measured > 0.0f ? FString::Printf(TEXT("%.2f"), EffectiveExposureBias(Eff) - FMath::Log2(Measured)) : FString(TEXT("n/a"));
		Lines.Add(FString::Printf(TEXT("Exposure: %s, compensation %+.2f - measured EV100 %s - bloom %.2f"), *Pol, P.AutoExposureBias, *Meas, P.BloomIntensity));
	}
	if (SkyAtmosphere.IsValid())
	{
		if (const USkyAtmosphereComponent* SAC = SkyAtmosphere->FindComponentByClass<USkyAtmosphereComponent>())
		{
			const USkyAtmosphereComponent* N = GetDefault<USkyAtmosphereComponent>();
			const UExponentialHeightFogComponent* F = HeightFog.IsValid() ? HeightFog->GetComponent() : nullptr;
			Lines.Add(FString::Printf(TEXT("Atmosphere: Mie x%.2f of native, aerial perspective x%.2f, height fog %.4f from %.0f m"),
				SAC->MieScatteringScale / FMath::Max(1e-6f, N->MieScatteringScale),
				SAC->AerialPespectiveViewDistanceScale / FMath::Max(1e-6f, N->AerialPespectiveViewDistanceScale),
				F ? F->FogDensity : 0.0f, F ? F->StartDistance / 100.0f : 0.0f));
		}
	}
	{
		const FString GIv = CVarStr(TEXT("r.DynamicGlobalIlluminationMethod"));
		const FString GI = GIv == TEXT("1") ? FString(TEXT("Lumen")) : (GIv == TEXT("2") ? FString(TEXT("SSGI")) : FString(TEXT("none")));
		const bool bHwrt = CVarStr(TEXT("r.Lumen.HardwareRayTracing")) == TEXT("1") && IsRayTracingEnabled();
		Lines.Add(FString::Printf(TEXT("GI: %s%s - reflections %s - shadows: %s (read-only; the graphics menu owns quality)"),
			*GI, GI == TEXT("Lumen") ? (bHwrt ? TEXT(" (hardware RT requested + RHI enabled)") : TEXT(" (software)")) : TEXT(""),
			CVarStr(TEXT("r.ReflectionMethod")) == TEXT("1") ? TEXT("Lumen") : TEXT("SSR/other"),
			CVarStr(TEXT("r.Shadow.Virtual.Enable")) == TEXT("1") ? TEXT("Virtual Shadow Maps") : TEXT("cascaded shadow maps")));
	}
	{
		UWorld* World = GetWorld();
		APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		ULocalPlayer* LP = PC ? PC->GetLocalPlayer() : nullptr;
		FViewport* VP = (LP && LP->ViewportClient) ? LP->ViewportClient->Viewport : nullptr;
		const IConsoleVariable* SPV = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
		const float SP = SPV ? SPV->GetFloat() : 100.0f;
		// GPU time: rolling mean of the readout's own samples (no per-frame work while the panel is closed)
		const float Gpu = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
		if (GpuMsRing.Num() < 120) { GpuMsRing.Add(Gpu); } else { GpuMsRing[GpuMsRingNext] = Gpu; GpuMsRingNext = (GpuMsRingNext + 1) % 120; }
		float Sum = 0.0f;
		for (float G : GpuMsRing) { Sum += G; }
		if (VP)
		{
			const FIntPoint O = VP->GetSizeXY();
			const FString AA = CVarStr(TEXT("r.AntiAliasingMethod")) == TEXT("4") ? FString(TEXT("TSR")) : CVarStr(TEXT("r.AntiAliasingMethod"));
			Lines.Add(FString::Printf(TEXT("Resolution: output %dx%d, internal ~%dx%d (r.ScreenPercentage %.0f, AA %s) - GPU %.2f ms (mean of %d samples)"),
				O.X, O.Y, FMath::RoundToInt(O.X * SP / 100.0f), FMath::RoundToInt(O.Y * SP / 100.0f), SP, *AA, Sum / FMath::Max(1, GpuMsRing.Num()), GpuMsRing.Num()));
		}
	}
	for (const FString& Warn : CollectDaylightHealthWarnings())
	{
		Lines.Add(TEXT("! ") + Warn);
	}
	return FString::Join(Lines, TEXT("\n"));
}

// ============================================================================
// Chandigarh Daylight v1: headless self-test (no screenshots)
// ============================================================================
namespace
{
	struct FDaylightSnap
	{
		float SunLux = 0, SunTempK = 0, SunAngle = 0, SunPitch = 0, SunYaw = 0, Sky = 0, MinEV = 0, MaxEV = 0, Bias = 0, Bloom = 0, Mie = 0, Aerial = 0, Fog = 0, FogStart = 0, FogOpacity = 0, MotionBlur = -1;
		FLinearColor Lower = FLinearColor::Black;
		bool bMotionBlurOv = false;
	};
}

FString UTricityEnvironmentSubsystem::RunDaylightSelfTest(const FString& OutPath)
{
	UWorld* World = GetWorld();
	const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	TArray<TSharedPtr<FJsonValue>> Checks;
	bool bAllPass = true;
	auto Check = [&](const FString& Name, bool bPass, const FString& Detail, bool bInfo = false)
	{
		const TSharedRef<FJsonObject> C = MakeShared<FJsonObject>();
		C->SetStringField(TEXT("name"), Name);
		C->SetStringField(TEXT("result"), bInfo ? TEXT("INFO") : (bPass ? TEXT("PASS") : TEXT("FAIL")));
		C->SetStringField(TEXT("detail"), Detail);
		Checks.Add(MakeShared<FJsonValueObject>(C));
		if (!bInfo && !bPass) { bAllPass = false; }
		UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityDaylight][selftest] %s %s - %s"), bInfo ? TEXT("INFO") : (bPass ? TEXT("PASS") : TEXT("FAIL")), *Name, *Detail);
	};
	auto Snap = [this]() -> FDaylightSnap
	{
		FDaylightSnap S;
		if (const UDirectionalLightComponent* D = SunLight.IsValid() ? Cast<UDirectionalLightComponent>(SunLight->GetLightComponent()) : nullptr)
		{
			S.SunLux = D->Intensity; S.SunTempK = D->Temperature; S.SunAngle = D->LightSourceAngle;
			S.SunPitch = SunLight->GetActorRotation().Pitch; S.SunYaw = FRotator::NormalizeAxis(SunLight->GetActorRotation().Yaw);
		}
		if (const USkyLightComponent* L = SkyLight.IsValid() ? SkyLight->GetLightComponent() : nullptr) { S.Sky = L->Intensity; S.Lower = L->LowerHemisphereColor; }
		if (PostProcessVolume.IsValid())
		{
			const FPostProcessSettings& P = PostProcessVolume->Settings;
			S.MinEV = P.AutoExposureMinBrightness; S.MaxEV = P.AutoExposureMaxBrightness; S.Bias = P.AutoExposureBias; S.Bloom = P.BloomIntensity;
			S.bMotionBlurOv = P.bOverride_MotionBlurAmount != 0; S.MotionBlur = P.MotionBlurAmount;
		}
		if (const USkyAtmosphereComponent* A = SkyAtmosphere.IsValid() ? SkyAtmosphere->FindComponentByClass<USkyAtmosphereComponent>() : nullptr) { S.Mie = A->MieScatteringScale; S.Aerial = A->AerialPespectiveViewDistanceScale; }
		if (const UExponentialHeightFogComponent* F = HeightFog.IsValid() ? HeightFog->GetComponent() : nullptr) { S.Fog = F->FogDensity; S.FogStart = F->StartDistance; S.FogOpacity = F->FogMaxOpacity; }
		return S;
	};
	auto Same = [](const FDaylightSnap& A, const FDaylightSnap& B)
	{
		auto E = [](float X, float Y) { return FMath::IsNearlyEqual(X, Y, 1e-3f * FMath::Max(1.0f, FMath::Abs(X))); };
		return E(A.SunLux, B.SunLux) && E(A.SunTempK, B.SunTempK) && E(A.SunAngle, B.SunAngle) && E(A.SunPitch, B.SunPitch) && E(A.SunYaw, B.SunYaw)
			&& E(A.Sky, B.Sky) && E(A.MinEV, B.MinEV) && E(A.MaxEV, B.MaxEV) && E(A.Bias, B.Bias) && E(A.Bloom, B.Bloom) && E(A.Mie, B.Mie) && E(A.Aerial, B.Aerial)
			&& E(A.Fog, B.Fog) && E(A.FogStart, B.FogStart) && E(A.FogOpacity, B.FogOpacity) && A.Lower.Equals(B.Lower, 1e-4f) && A.bMotionBlurOv == B.bMotionBlurOv;
	};
	auto Desc = [](const FDaylightSnap& S)
	{
		return FString::Printf(TEXT("sun %.0f lx %.0f K %.3f deg pitch %.1f yaw %.1f, sky %.2f, EV100 %.2f..%.2f bias %.2f, bloom %.2f, Mie %.5f, aerial %.2f, fog %.4f from %.0f cm op %.2f"),
			S.SunLux, S.SunTempK, S.SunAngle, S.SunPitch, S.SunYaw, S.Sky, S.MinEV, S.MaxEV, S.Bias, S.Bloom, S.Mie, S.Aerial, S.Fog, S.FogStart, S.FogOpacity);
	};
	auto DirtyPackages = []()
	{
		TSet<FString> Out;
		for (TObjectIterator<UPackage> It; It; ++It)
		{
			const FString N = It->GetName();
			if (It->IsDirty() && N.StartsWith(TEXT("/Game/")) && !N.Contains(TEXT("UEDPIE")) && !It->HasAnyFlags(RF_Transient)) { Out.Add(N); }
		}
		return Out;
	};
	Root->SetStringField(TEXT("map"), World ? World->GetOutermost()->GetName() : TEXT("?"));
	const TSet<FString> DirtyBefore = DirtyPackages();
	if (!bDirectorActive) { ActivateDirector(); }
	const FTricityLightCalibration SavedCalib = Calib;
	const bool bSavedInit = bCalibValuesInitialised, bSavedRec = bCalibDayLegacyRecorded, bWasActive = bCalibActive;
	if (bWasActive) { ResetCalibration(); }
	Calib = MakeDefaultCalibration();
	bCalibValuesInitialised = true;

	// 0. entry state + daylight health at the entry state
	const FDaylightSnap Entry = Snap();
	const FTricityWeatherState EntryState = CurrentState;
	const ETricityWeatherPreset EntryPreset = TargetPreset;
	Check(TEXT("entry_state"), true, Desc(Entry), true);
	{
		const TArray<FString> W = CollectDaylightHealthWarnings();
		Check(TEXT("daylight_health_at_entry"), true, W.Num() ? FString::Join(W, TEXT(" | ")) : FString(TEXT("no warnings")), true);
	}
	// 1. Preview A read-back = the existing physical review values
	auto Show = [this](ETricityLightProfile P) { FTricityLightCalibration X = Calib; X.Profile = P; SetCalibration(X); SetCalibrationShowBaseline(false); };
	Show(ETricityLightProfile::DayPhysical);
	const FDaylightSnap A = Snap();
	const USkyAtmosphereComponent* Native = GetDefault<USkyAtmosphereComponent>();
	{
		const bool bPass = FMath::IsNearlyEqual(A.SunLux, 60000.0f, 1.0f) && FMath::IsNearlyEqual(A.SunTempK, 5800.0f, 0.5f) && FMath::IsNearlyEqual(A.SunAngle, 0.545f, 1e-4f)
			&& FMath::IsNearlyEqual(A.SunPitch, -40.0f, 0.05f) && FMath::IsNearlyEqual(A.Sky, 1.0f, 1e-3f) && FMath::IsNearlyEqual(A.MinEV, 13.5f, 1e-3f) && FMath::IsNearlyEqual(A.MaxEV, 13.5f, 1e-3f)
			&& FMath::IsNearlyEqual(A.Bias, 0.0f, 1e-4f) && FMath::IsNearlyEqual(A.Bloom, 0.05f, 1e-4f) && A.Lower.IsAlmostBlack()
			&& FMath::IsNearlyEqual(A.Mie, Native->MieScatteringScale, 1e-6f) && FMath::IsNearlyEqual(A.Aerial, Native->AerialPespectiveViewDistanceScale, 1e-4f)
			&& A.bMotionBlurOv && FMath::IsNearlyEqual(A.MotionBlur, 0.0f);
		const float Bearing = FMath::Fmod(A.SunYaw + 90.0f - 180.0f + 720.0f, 360.0f);
		Check(TEXT("preview_A_readback"), bPass && FMath::IsNearlyEqual(Bearing, 271.0f, 0.1f), Desc(A) + FString::Printf(TEXT(", bearing %.1f, motion blur %s %.2f, lower hemisphere black %s"),
			Bearing, A.bMotionBlurOv ? TEXT("override") : TEXT("level"), A.MotionBlur, A.Lower.IsAlmostBlack() ? TEXT("yes") : TEXT("no")));
	}
	// 2. Preview B differs by exactly one variable (EV100 12.5)
	{
		Show(ETricityLightProfile::DayPhysicalB);
		const FDaylightSnap B = Snap();
		FDaylightSnap Bx = B; Bx.MinEV = A.MinEV; Bx.MaxEV = A.MaxEV;
		Check(TEXT("preview_B_one_variable"), Same(A, Bx) && FMath::IsNearlyEqual(B.MinEV, 12.5f, 1e-3f) && FMath::IsNearlyEqual(B.MaxEV, 12.5f, 1e-3f),
			FString::Printf(TEXT("B EV100 %.2f..%.2f vs A %.2f; every other read-back equal: %s"), B.MinEV, B.MaxEV, A.MinEV, Same(A, Bx) ? TEXT("yes") : TEXT("NO")));
		Show(ETricityLightProfile::DayPhysical);
	}
	// 3. sun mode: manual vs geographic, never both
	{
		FTricityLightCalibration X = Calib; X.Profile = ETricityLightProfile::DayPhysical; X.DayPhysical.bManualSun = false; X.DayPhysical.SunAzimuthOffsetDeg = 0.0f;
		X.DayPhysical.SunElevationDeg = 70.0f;   // must be ignored in geographic mode
		SetCalibration(X);
		const FDaylightSnap G = Snap();
		const FRotator Expect = ComputeTricitySunRotation(X.DayPhysical.TimeOfDayHours, X.DayPhysical.SolarDeclinationDeg);
		const bool bGeo = FMath::IsNearlyEqual(G.SunPitch, Expect.Pitch, 0.05f) && FMath::IsNearlyEqual(G.SunYaw, FRotator::NormalizeAxis(Expect.Yaw), 0.05f);
		X.DayPhysical.bManualSun = true; X.DayPhysical.SunElevationDeg = 30.0f; X.DayPhysical.SunHeadingDeg = 180.0f; X.DayPhysical.TimeOfDayHours = 9.0f;   // time must be ignored
		SetCalibration(X);
		const FDaylightSnap M = Snap();
		const bool bMan = FMath::IsNearlyEqual(M.SunPitch, -30.0f, 0.05f) && FMath::IsNearlyEqual(FMath::Fmod(M.SunYaw + 90.0f - 180.0f + 720.0f, 360.0f), 180.0f, 0.1f);
		Check(TEXT("sun_mode_exclusive"), bGeo && bMan, FString::Printf(TEXT("geographic (15.64 h, decl 20, manual elev 70 ignored): pitch %.2f yaw %.2f expect %.2f %.2f; manual (30 deg, bearing 180, time 9 h ignored): pitch %.2f bearing %.1f"),
			G.SunPitch, G.SunYaw, Expect.Pitch, FRotator::NormalizeAxis(Expect.Yaw), M.SunPitch, FMath::Fmod(M.SunYaw + 90.0f - 180.0f + 720.0f, 360.0f)));
		Calib.DayPhysical = MakeDefaultCalibration().DayPhysical;
		Show(ETricityLightProfile::DayPhysical);
	}
	// 4. a normal weather update + ticks do not overwrite the preview; no per-frame light writes when nothing changed
	{
		const FDaylightSnap Before = Snap();
		TransitionToPreset(ETricityWeatherPreset::OvercastMonsoon, 1.0f);
		for (int32 i = 0; i < 12; ++i) { Tick(0.2f); }
		const FDaylightSnap After = Snap();
		const int32 Applies0 = LightingApplyCount, Rc0 = SkyRecaptureCount;
		for (int32 i = 0; i < 30; ++i) { Tick(0.1f); }
		const int32 Applies = LightingApplyCount - Applies0, Rc = SkyRecaptureCount - Rc0;
		const bool bSun = FMath::IsNearlyEqual(Before.SunLux, After.SunLux) && FMath::IsNearlyEqual(Before.SunPitch, After.SunPitch) && FMath::IsNearlyEqual(Before.MinEV, After.MinEV) && FMath::IsNearlyEqual(Before.Sky, After.Sky);
		Check(TEXT("survives_weather_tick"), bSun, FString::Printf(TEXT("OvercastMonsoon blend + 2.4 s of ticks: sun %.0f->%.0f lx, pitch %.1f->%.1f, EV100 %.2f->%.2f, sky %.2f->%.2f"),
			Before.SunLux, After.SunLux, Before.SunPitch, After.SunPitch, Before.MinEV, After.MinEV, Before.Sky, After.Sky));
		Check(TEXT("no_per_frame_light_writes"), Applies == 0 && Rc == 0, FString::Printf(TEXT("30 settled ticks: %d lighting writes, %d sky recaptures"), Applies, Rc));
	}
	// 5. review helpers: hidden by default, shown on demand, hidden again after reset
	int32 Cards = 0, CardsHidden0 = 0, Trees = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (It->ActorHasTag(TEXT("DaylightCalibCard"))) { ++Cards; CardsHidden0 += It->IsHidden() ? 1 : 0; }
		if (It->ActorHasTag(TEXT("DaylightReviewTreeGroup"))) { ++Trees; }
	}
	{
		FTricityLightCalibration X = Calib; X.bShowCalibrationCards = true; X.bShowReviewTreeGroup = true; SetCalibration(X);
		int32 CardsShown = 0, TreesShown = 0;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (It->ActorHasTag(TEXT("DaylightCalibCard"))) { CardsShown += It->IsHidden() ? 0 : 1; }
			if (It->ActorHasTag(TEXT("DaylightReviewTreeGroup"))) { TreesShown += It->IsHidden() ? 0 : 1; }
		}
		X.bShowCalibrationCards = false; X.bShowReviewTreeGroup = false; SetCalibration(X);
		Check(TEXT("review_helpers"), Cards == 0 || (CardsHidden0 == Cards && CardsShown == Cards && TreesShown == Trees),
			FString::Printf(TEXT("%d cards (hidden at entry %d, shown on demand %d), %d review trees (shown on demand %d)"), Cards, CardsHidden0, CardsShown, Trees, TreesShown));
	}
	// 6. bounds
	{
		FTricityLightCalibration X = MakeDefaultCalibration();
		X.DayPhysical.SunSourceAngleDeg = 3.0f; X.DayPhysical.SunElevationDeg = 95.0f; X.DayPhysical.SunHeadingDeg = -30.0f; X.DayPhysical.HazeMieScale = 10.0f;
		X.DayPhysical.ExposureCompensationEV = 9.0f; X.DayPhysical.LockedEV100 = 2.0f; X.DayPhysicalB.SunTemperatureK = 20000.0f;
		SanitizeCalibration(X);
		const FTricityLightProfileValues& V = X.DayPhysical;
		const bool bPass = V.SunSourceAngleDeg <= 1.0f && V.SunElevationDeg <= 85.0f && FMath::IsNearlyEqual(V.SunHeadingDeg, 330.0f) && V.HazeMieScale <= 4.0f
			&& V.ExposureCompensationEV <= 3.0f && V.LockedEV100 >= 8.0f && X.DayPhysicalB.SunTemperatureK <= 7500.0f;
		Check(TEXT("daylight_bounds"), bPass, FString::Printf(TEXT("diameter 3 -> %.2f deg (no enlarged sun), elevation 95 -> %.0f, heading -30 -> %.0f, haze 10 -> %.1f, comp 9 -> %.1f, night-like EV 2 -> %.1f, 20000 K -> %.0f K"),
			V.SunSourceAngleDeg, V.SunElevationDeg, V.SunHeadingDeg, V.HazeMieScale, V.ExposureCompensationEV, V.LockedEV100, X.DayPhysicalB.SunTemperatureK));
	}
	// 7. night unchanged by the daylight work
	{
		const FTricityLightProfileValues N = MakeDefaultCalibration().Night;
		const bool bPass = FMath::IsNearlyEqual(N.SunOrMoonLux, 0.14f) && FMath::IsNearlyEqual(N.SkyFill, 0.16f) && FMath::IsNearlyEqual(N.LockedEV100, 1.0f)
			&& FMath::IsNearlyEqual(N.TimeOfDayHours, 22.5f) && !N.bManualSun && N.SunTemperatureK <= 0.0f && N.BloomIntensity < 0.0f && FMath::IsNearlyEqual(N.HazeMieScale, 1.0f);
		Check(TEXT("night_unchanged"), bPass, FString::Printf(TEXT("night defaults: moon %.2f lx, sky %.2f, EV100 %.2f, %.1f h; daylight-only fields inert (manual %d, temp %.0f, bloom %.2f)"),
			N.SunOrMoonLux, N.SkyFill, N.LockedEV100, N.TimeOfDayHours, N.bManualSun ? 1 : 0, N.SunTemperatureK, N.BloomIntensity));
	}
	// 8. reset restores the exact entry state
	{
		ResetCalibration();
		const FDaylightSnap R = Snap();
		const bool bState = FTricityWeatherState::StaticStruct()->CompareScriptStruct(&EntryState, &CurrentState, PPF_None);
		Check(TEXT("reset_exact_entry_state"), Same(Entry, R) && bState && TargetPreset == EntryPreset,
			FString::Printf(TEXT("after reset: %s; weather state identical %s; preset %s"), *Desc(R), bState ? TEXT("yes") : TEXT("NO"), *GetPresetName(TargetPreset)));
	}
	// 9. no asset dirtied
	{
		const TSet<FString> DirtyAfter = DirtyPackages();
		TArray<FString> New;
		for (const FString& P : DirtyAfter) { if (!DirtyBefore.Contains(P)) { New.Add(P); } }
		Check(TEXT("no_asset_mutation"), New.Num() == 0, New.Num() ? FString::Join(New, TEXT(", ")) : FString(TEXT("no /Game package became dirty")));
	}
	Calib = SavedCalib; bCalibValuesInitialised = bSavedInit; bCalibDayLegacyRecorded = bSavedRec;
	if (bWasActive) { SetCalibrationPreview(true); }

	Root->SetBoolField(TEXT("all_pass"), bAllPass);
	Root->SetArrayField(TEXT("checks"), Checks);
	FString Path = OutPath.IsEmpty() ? FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Diagnostics"), TEXT("Lighting"), TEXT("daylight_selftest.json")) : OutPath;
	FString Out;
	const TSharedRef<TJsonWriter<>> Wr = TJsonWriterFactory<>::Create(&Out);
	FJsonSerializer::Serialize(Root, Wr);
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
	FFileHelper::SaveStringToFile(Out, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityDaylight] SELFTEST %s -> %s"), bAllPass ? TEXT("ALL PASS") : TEXT("HAS FAILURES"), *Path);
	return Path;
}

// ============================================================================
// Chandigarh Daylight v1: comparison ladder capture (PREPARED - run only with the user's approval)
//   -TricityDaylightCapture=<dir> [-TricityDaylightCaptureWarmup=<s>]
// Rows: S0 current corridor -> S1 sun/exposure only -> S2 + sky/fill/haze -> S3 + foliage/shadow placement -> S4 final.
// Views: every CameraActor tagged DaylightView + the vehicle's own camera at DaylightGameplaySpot. Output resolution,
// material quality and weather are fixed within the run. Per shot: GPU ms over 90 frames (one sample per frame) and the
// screen position of every DaylightSample / DaylightCalibCard for the analyzer. Extra rows: cards shown (calibration only),
// buffer views at native 100% without temporal AA and at the player's TSR setting, and two warmed drive passes
// (S0 and S4 with bounded auto exposure) recording GPU ms, frame ms (1% lows) and the per-frame exposure trace.
// ============================================================================
namespace
{
	struct FDaylightCap
	{
		TArray<TWeakObjectPtr<AActor>> Views;
		TArray<TPair<FString, FVector>> Samples;
		FTransform GameplaySpot;
		bool bHasSpot = false;
		TArray<TSharedPtr<FJsonValue>> Rows;
		TArray<float> Gpu, Frame, EV;
		FString Stage;
		FTSTicker::FDelegateHandle Sampler;
		FTricityLightCalibration Tuned;
	};

	FString ViewName(const AActor* A)
	{
		// the actor's own name tag, skipping the role tags (2026-12-01 fix: samples were all named "DaylightSample")
		for (const FName& T : A->Tags)
		{
			if (T != TEXT("DaylightView") && T != TEXT("DaylightSample") && T != TEXT("DaylightCalibCard") && T != TEXT("DaylightGameplaySpot")) { return T.ToString(); }
		}
		return A->GetName();
	}
}

void UTricityEnvironmentSubsystem::ScheduleDaylightCaptureFromCommandLine(UWorld& InWorld, const FString& Dir)
{
	float Warmup = 150.0f;
	FParse::Value(FCommandLine::Get(), TEXT("TricityDaylightCaptureWarmup="), Warmup);
	TSharedRef<FDaylightCap> St = MakeShared<FDaylightCap>();
	struct FStep { float Delay; TFunction<void(UTricityEnvironmentSubsystem*)> Fn; };
	TSharedRef<TArray<FStep>> Steps = MakeShared<TArray<FStep>>();
	auto Add = [Steps](float D, TFunction<void(UTricityEnvironmentSubsystem*)> F) { Steps->Add({ D, MoveTemp(F) }); };
	auto PC = [](UTricityEnvironmentSubsystem* S) { return S->GetWorld()->GetFirstPlayerController(); };

	auto StartSampling = [St](UTricityEnvironmentSubsystem* S, bool bWithEV)
	{
		St->Gpu.Reset(); St->Frame.Reset(); St->EV.Reset();
		if (St->Sampler.IsValid()) { FTSTicker::GetCoreTicker().RemoveTicker(St->Sampler); }
		TWeakObjectPtr<UTricityEnvironmentSubsystem> W(S);
		St->Sampler = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([St, W, bWithEV](float Dt)
		{
			St->Gpu.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()));   // one sample per engine frame
			St->Frame.Add(Dt * 1000.0f);
			if (bWithEV && W.IsValid())
			{
				const float X = W->ReadEyeAdaptationExposure();
				St->EV.Add(X > 0.0f ? W->EffectiveExposureBias(W->ComposeEffectiveState(W->CurrentState)) - FMath::Log2(X) : -99.0f);
			}
			return true;
		}));
	};
	auto StopSampling = [St]() { if (St->Sampler.IsValid()) { FTSTicker::GetCoreTicker().RemoveTicker(St->Sampler); St->Sampler.Reset(); } };
	auto Stats = [](TArray<float> V, TSharedRef<FJsonObject> R, const TCHAR* Key)
	{
		if (V.Num() == 0) { return; }
		float Sum = 0.0f; for (float X : V) { Sum += X; }
		V.Sort();
		R->SetNumberField(FString(Key) + TEXT("_mean"), Sum / V.Num());
		R->SetNumberField(FString(Key) + TEXT("_p50"), V[V.Num() / 2]);
		R->SetNumberField(FString(Key) + TEXT("_p99"), V[FMath::Min(V.Num() - 1, (int32)(V.Num() * 0.99f))]);
		R->SetNumberField(FString(Key) + TEXT("_n"), V.Num());
	};
	auto Shoot = [St, Dir, Stats, StopSampling](UTricityEnvironmentSubsystem* S, const FString& View, const FString& Tag)
	{
		StopSampling();
		const FString File = FPaths::Combine(Dir, FString::Printf(TEXT("%s__%s%s.png"), *St->Stage, *View, *Tag));
		FScreenshotRequest::RequestScreenshot(File, false, false);
		const TSharedRef<FJsonObject> R = MakeShared<FJsonObject>();
		R->SetStringField(TEXT("stage"), St->Stage); R->SetStringField(TEXT("view"), View); R->SetStringField(TEXT("variant"), Tag); R->SetStringField(TEXT("file"), File);
		Stats(St->Gpu, R, TEXT("gpu_ms")); Stats(St->Frame, R, TEXT("frame_ms"));
		if (APlayerController* P = S->GetWorld()->GetFirstPlayerController())
		{
			const TSharedRef<FJsonObject> Px = MakeShared<FJsonObject>();
			auto Proj = [&](const FString& N, const FVector& W)
			{
				FVector2D Sc;
				if (P->ProjectWorldLocationToScreen(W, Sc, false)) { TArray<TSharedPtr<FJsonValue>> A; A.Add(MakeShared<FJsonValueNumber>(Sc.X)); A.Add(MakeShared<FJsonValueNumber>(Sc.Y)); Px->SetArrayField(N, A); }
			};
			for (const auto& Sm : St->Samples) { Proj(Sm.Key, Sm.Value); }
			for (TActorIterator<AActor> It(S->GetWorld()); It; ++It) { if (It->ActorHasTag(TEXT("DaylightCalibCard"))) { Proj(ViewName(*It), It->GetActorLocation()); } }
			R->SetObjectField(TEXT("sample_pixels"), Px);
			int32 VX = 0, VY = 0; P->GetViewportSize(VX, VY);
			R->SetNumberField(TEXT("viewport_w"), VX); R->SetNumberField(TEXT("viewport_h"), VY);
		}
		R->SetStringField(TEXT("readout"), S->GetDaylightReadout());
		St->Rows.Add(MakeShared<FJsonValueObject>(R));
	};
	auto SetView = [St, PC](UTricityEnvironmentSubsystem* S, int32 Index)
	{
		APlayerController* P = PC(S);
		if (!P) { return; }
		if (Index < St->Views.Num()) { if (St->Views[Index].IsValid()) { P->SetViewTarget(St->Views[Index].Get()); } return; }
		// gameplay view: the vehicle's own camera at the gameplay spot
		if (AWheeledVehiclePawn* Car = S->TrackedVehicle.Get())
		{
			if (St->bHasSpot) { Car->SetActorLocationAndRotation(St->GameplaySpot.GetLocation(), St->GameplaySpot.Rotator(), false, nullptr, ETeleportType::ResetPhysics); }
			P->SetViewTarget(Car);
		}
	};
	auto ViewLabel = [St](int32 Index) { return Index < St->Views.Num() ? (St->Views[Index].IsValid() ? ViewName(St->Views[Index].Get()) : FString(TEXT("missing"))) : FString(TEXT("View_Gameplay_Chase")); };
	// stage configuration from the tuned Preview A (saved profile if one exists, defaults otherwise)
	auto ApplyStage = [St](UTricityEnvironmentSubsystem* S, int32 Stage)
	{
		if (Stage == 0) { S->SetCalibrationShowBaseline(true); St->Stage = TEXT("S0_current"); return; }
		FTricityLightCalibration X = St->Tuned;
		X.Profile = ETricityLightProfile::DayPhysical;
		FTricityLightProfileValues& V = X.DayPhysical;
		X.bShowCalibrationCards = false;
		X.bFoliageTestMaterial = (Stage >= 3) && St->Tuned.bFoliageTestMaterial;
		X.bShowReviewTreeGroup = (Stage >= 3);
		V.bExposureLocked = true;
		if (Stage <= 1) { V.SkyFill = 1.0f; V.HazeMieScale = 1.0f; V.AerialPerspectiveScale = 1.0f; V.bLowerHemisphereBounce = false; }
		if (Stage <= 3) { V.BloomIntensity = 0.05f; V.ExposureCompensationEV = 0.0f; }
		S->SetCalibration(X);
		S->SetCalibrationShowBaseline(false);
		St->Stage = Stage == 1 ? TEXT("S1_sun_exposure") : (Stage == 2 ? TEXT("S2_sky_fill") : (Stage == 3 ? TEXT("S3_foliage_shadow") : TEXT("S4_final")));
	};

	Add(Warmup, [St](UTricityEnvironmentSubsystem* S)
	{
		for (TActorIterator<AActor> It(S->GetWorld()); It; ++It)
		{
			if (It->ActorHasTag(TEXT("DaylightView"))) { St->Views.Add(*It); }
			if (It->ActorHasTag(TEXT("DaylightSample"))) { St->Samples.Emplace(ViewName(*It), It->GetActorLocation()); }
			if (It->ActorHasTag(TEXT("DaylightGameplaySpot"))) { St->GameplaySpot = It->GetActorTransform(); St->bHasSpot = true; }
		}
		St->Views.Sort([](const TWeakObjectPtr<AActor>& A, const TWeakObjectPtr<AActor>& B) { return ViewName(A.Get()) < ViewName(B.Get()); });
		St->Tuned = S->GetCalibration();
		S->SetPresetImmediate(ETricityWeatherPreset::ClearSummerDay);   // one clear-day weather for the whole run
		S->SetCalibrationPreview(true);
		UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityDaylight] capture: %d views + gameplay, %d samples"), St->Views.Num(), St->Samples.Num());
	});
	const int32 NumViews = 5;   // A, B, C, Overhead + gameplay (sorted names: View_A, View_B, View_C, View_Overhead, then gameplay)
	for (int32 Stage = 0; Stage <= 4; ++Stage)
	{
		Add(1.0f, [ApplyStage, Stage](UTricityEnvironmentSubsystem* S) { ApplyStage(S, Stage); });
		for (int32 v = 0; v < NumViews; ++v)
		{
			Add(Stage == 0 ? 6.0f : 3.0f, [SetView, v](UTricityEnvironmentSubsystem* S) { SetView(S, v); });
			Add(1.0f, [StartSampling](UTricityEnvironmentSubsystem* S) { StartSampling(S, false); });
			Add(2.0f, [Shoot, ViewLabel, v](UTricityEnvironmentSubsystem* S) { Shoot(S, ViewLabel(v), TEXT("")); });
		}
	}
	// calibration-only rows: cards shown, S2 and S4, View A
	for (int32 Stage : { 2, 4 })
	{
		Add(1.0f, [ApplyStage, Stage](UTricityEnvironmentSubsystem* S) { ApplyStage(S, Stage); FTricityLightCalibration X = S->GetCalibration(); X.bShowCalibrationCards = true; S->SetCalibration(X); });
		Add(2.0f, [SetView](UTricityEnvironmentSubsystem* S) { SetView(S, 0); });
		Add(1.0f, [StartSampling](UTricityEnvironmentSubsystem* S) { StartSampling(S, false); });
		Add(2.0f, [Shoot, ViewLabel](UTricityEnvironmentSubsystem* S) { Shoot(S, ViewLabel(0), TEXT("__CARDS")); });
	}
	// buffer views (S4, View A + Overhead): native 100% without temporal AA, then the player's TSR setting (Lit only)
	{
		static const TCHAR* Modes[][2] = {
			{ TEXT("lit"), TEXT("viewmode lit") },
			{ TEXT("lightingonly"), TEXT("viewmode lightingonly") },
			{ TEXT("basecolor"), TEXT("r.BufferVisualizationTarget BaseColor|viewmode visualizebuffer") },
			{ TEXT("worldnormal"), TEXT("r.BufferVisualizationTarget WorldNormal|viewmode visualizebuffer") },
		};
		TSharedRef<FString> PrevAA = MakeShared<FString>(), PrevSP = MakeShared<FString>();
		Add(1.0f, [ApplyStage, PrevAA, PrevSP, PC](UTricityEnvironmentSubsystem* S)
		{
			ApplyStage(S, 4);
			*PrevAA = CVarStr(TEXT("r.AntiAliasingMethod")); *PrevSP = CVarStr(TEXT("r.ScreenPercentage"));
			if (APlayerController* P = PC(S)) { P->ConsoleCommand(TEXT("r.AntiAliasingMethod 0")); P->ConsoleCommand(TEXT("r.ScreenPercentage 100")); }
		});
		for (int32 v : { 0, 3 })
		{
			Add(2.0f, [SetView, v](UTricityEnvironmentSubsystem* S) { SetView(S, v); });
			for (const auto& M : Modes)
			{
				const FString Name = M[0], Cmd = M[1];
				Add(1.5f, [Cmd, PC](UTricityEnvironmentSubsystem* S)
				{
					TArray<FString> Parts; Cmd.ParseIntoArray(Parts, TEXT("|"));
					if (APlayerController* P = PC(S)) { for (const FString& C : Parts) { P->ConsoleCommand(C); } }   // viewport-client commands
				});
				Add(1.5f, [Shoot, ViewLabel, v, Name](UTricityEnvironmentSubsystem* S) { Shoot(S, ViewLabel(v), TEXT("__native100_noTAA__") + Name); });
			}
		}
		Add(1.0f, [PrevAA, PrevSP, PC](UTricityEnvironmentSubsystem* S)
		{
			if (APlayerController* P = PC(S)) { P->ConsoleCommand(TEXT("viewmode lit")); P->ConsoleCommand(TEXT("r.AntiAliasingMethod ") + *PrevAA); P->ConsoleCommand(TEXT("r.ScreenPercentage ") + *PrevSP); }
		});
		for (int32 v : { 0, 3 })
		{
			Add(2.0f, [SetView, v](UTricityEnvironmentSubsystem* S) { SetView(S, v); });
			Add(1.0f, [StartSampling](UTricityEnvironmentSubsystem* S) { StartSampling(S, false); });
			Add(2.0f, [Shoot, ViewLabel, v](UTricityEnvironmentSubsystem* S) { Shoot(S, ViewLabel(v), TEXT("__player_TSR__lit")); });
		}
	}
	// warmed drive passes: S0 (current) and S4 with bounded auto exposure, 50 km/h for 20 s from the gameplay spot
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		Add(1.0f, [ApplyStage, Pass, St](UTricityEnvironmentSubsystem* S)
		{
			ApplyStage(S, Pass == 0 ? 0 : 4);
			if (Pass == 1) { FTricityLightCalibration X = S->GetCalibration(); X.DayPhysical.bExposureLocked = false; S->SetCalibration(X); }
			St->Stage = Pass == 0 ? TEXT("DRIVE_S0_current") : TEXT("DRIVE_S4_final_autoexposure");
		});
		Add(1.0f, [St, PC](UTricityEnvironmentSubsystem* S)
		{
			// a camera actor that moves along the gameplay-spot heading (same path both passes); warm-up: 6 s before sampling
			APlayerController* P = PC(S);
			if (!P || !St->bHasSpot) { return; }
			FActorSpawnParameters SP; SP.ObjectFlags |= RF_Transient;
			// 2026-12-01 fix: the first run drove NE off the corridor end into open fields. Start 150 m up the corridor
			// (NE of the gameplay spot) and drive SW along it, past the View A canopy at ~8 s, following the ground.
			FVector Fwd = St->GameplaySpot.Rotator().Vector(); Fwd.Z = 0.0; Fwd.Normalize();
			const FVector Start = St->GameplaySpot.GetLocation() + Fwd * 15000.0;
			const FVector Dir = -Fwd;
			ACameraActor* Cam = S->GetWorld()->SpawnActor<ACameraActor>(Start + FVector(0, 0, 150), Dir.Rotation(), SP);
			if (!Cam) { return; }
			Cam->GetCameraComponent()->SetFieldOfView(90.0f);
			P->SetViewTarget(Cam);
			TSharedRef<double> T0 = MakeShared<double>(S->GetWorld()->GetTimeSeconds());
			TWeakObjectPtr<ACameraActor> WC(Cam);
			TWeakObjectPtr<UWorld> W(S->GetWorld());
			FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([T0, WC, W, Start, Dir](float)
			{
				if (!WC.IsValid() || !W.IsValid()) { return false; }
				const double T = W->GetTimeSeconds() - *T0;
				FVector Pos = Start + Dir * (1389.0 * FMath::Min(T, 28.0));
				FHitResult Hit;
				FCollisionQueryParams Q(SCENE_QUERY_STAT(TricityDaylightDrive), false, WC.Get());
				if (W->LineTraceSingleByChannel(Hit, Pos + FVector(0, 0, 3000), Pos - FVector(0, 0, 5000), ECC_Visibility, Q)) { Pos.Z = Hit.ImpactPoint.Z + 150.0; }
				WC->SetActorLocation(Pos);
				if (T >= 28.0) { WC->Destroy(); return false; }
				return true;
			}));
		});
		Add(6.0f, [StartSampling](UTricityEnvironmentSubsystem* S) { StartSampling(S, true); });
		for (int32 k = 0; k < 5; ++k)
		{
			Add(4.0f, [St, Dir, Stats, k](UTricityEnvironmentSubsystem* S)
			{
				FScreenshotRequest::RequestScreenshot(FPaths::Combine(Dir, FString::Printf(TEXT("%s__t%02ds.png"), *St->Stage, (k + 1) * 4)), false, false);
			});
		}
		Add(0.5f, [St, Stats, StopSampling](UTricityEnvironmentSubsystem* S)
		{
			StopSampling();
			const TSharedRef<FJsonObject> R = MakeShared<FJsonObject>();
			R->SetStringField(TEXT("stage"), St->Stage); R->SetStringField(TEXT("view"), TEXT("drive_50kmh_20s"));
			Stats(St->Gpu, R, TEXT("gpu_ms")); Stats(St->Frame, R, TEXT("frame_ms"));
			TArray<float> EV; for (float E : St->EV) { if (E > -50.0f) { EV.Add(E); } }
			if (EV.Num() > 1)
			{
				float Mn = EV[0], Mx = EV[0], MaxStep = 0.0f;
				for (int32 i = 1; i < EV.Num(); ++i) { Mn = FMath::Min(Mn, EV[i]); Mx = FMath::Max(Mx, EV[i]); MaxStep = FMath::Max(MaxStep, FMath::Abs(EV[i] - EV[i - 1])); }
				R->SetNumberField(TEXT("exposure_ev100_min"), Mn); R->SetNumberField(TEXT("exposure_ev100_max"), Mx); R->SetNumberField(TEXT("exposure_max_step_per_frame_ev"), MaxStep);
				TArray<TSharedPtr<FJsonValue>> Tr; for (int32 i = 0; i < EV.Num(); i += 4) { Tr.Add(MakeShared<FJsonValueNumber>(EV[i])); }
				R->SetArrayField(TEXT("exposure_trace_every_4th_frame"), Tr);
			}
			St->Rows.Add(MakeShared<FJsonValueObject>(R));
		});
	}
	Add(2.0f, [St, Dir](UTricityEnvironmentSubsystem* S)
	{
		S->ResetCalibration();
		const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
		Root->SetStringField(TEXT("note"), TEXT("Chandigarh Daylight comparison ladder. Same output resolution, material quality and weather (ClearSummerDay clouds) within the run. GPU ms = RHIGetGPUFrameCycles once per frame; 1% low = p99 frame ms."));
		Root->SetArrayField(TEXT("shots"), St->Rows);
		FString Out;
		const TSharedRef<TJsonWriter<>> W = TJsonWriterFactory<>::Create(&Out);
		FJsonSerializer::Serialize(Root, W);
		FFileHelper::SaveStringToFile(Out, *FPaths::Combine(Dir, TEXT("daylight_capture_index.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityDaylight] CAPTURE LADDER DONE (%d rows)"), St->Rows.Num());
		FPlatformMisc::RequestExit(false);
	});

	TSharedRef<int32> Index = MakeShared<int32>(0);
	TSharedRef<TFunction<void()>> Next = MakeShared<TFunction<void()>>();
	TWeakObjectPtr<UTricityEnvironmentSubsystem> WeakThis(this);
	TWeakObjectPtr<UWorld> WeakWorld(&InWorld);
	*Next = [Steps, Index, Next, WeakThis, WeakWorld]()
	{
		UWorld* W = WeakWorld.Get();
		if (!W || !WeakThis.IsValid() || *Index >= Steps->Num()) { return; }
		FTimerHandle H;
		W->GetTimerManager().SetTimer(H, FTimerDelegate::CreateLambda([Steps, Index, Next, WeakThis]()
		{
			if (UTricityEnvironmentSubsystem* S2 = WeakThis.Get()) { (*Steps)[*Index].Fn(S2); ++(*Index); (*Next)(); }
		}), FMath::Max(0.01f, (*Steps)[*Index].Delay), false);
	};
	(*Next)();
	UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityDaylight] Capture ladder scheduled (%d steps, warm-up %.0f s) -> %s"), Steps->Num(), Warmup, *Dir);
}

// ============================================================================
// One-tree leaf-albedo A/B (command line only; run only with the user's approval)
//   -TricityLeafTest=<dir> [-TricityLeafTestWarmup=<s>]
// View A, fixed: physical sun 60 klx at 40 deg / bearing 271, sky x1, locked EV100 12.5, bloom 0.05, no motion blur,
// native 100% without temporal AA, test tree forced to LOD0. Only the test tree's leaf slot changes:
//   SRC = shared STF leaf MI, A = copied-MI control, B = neutral-0.18 diagnostic mask.
// Per state: 4 Lit frames 0.5 s apart + 1 Base Color buffer frame. Three 18% grey cards (sun, shade, crown-sun probe)
// are visible only during the test. Writes leaf_test_index.json with projected card/tree pixels.
// ============================================================================
void UTricityEnvironmentSubsystem::ScheduleLeafTestFromCommandLine(UWorld& InWorld, const FString& Dir)
{
	float Warmup = 90.0f;
	FParse::Value(FCommandLine::Get(), TEXT("TricityLeafTestWarmup="), Warmup);
	struct FLeafState
	{
		TWeakObjectPtr<UStaticMeshComponent> Tree;
		TArray<int32> LeafSlots;
		TArray<TWeakObjectPtr<AActor>> Cards;
		TWeakObjectPtr<AActor> View;
		TArray<TSharedPtr<FJsonValue>> Rows;
		FString State;
		FString PrevAA, PrevSP;
	};
	TSharedRef<FLeafState> St = MakeShared<FLeafState>();
	struct FStep { float Delay; TFunction<void(UTricityEnvironmentSubsystem*)> Fn; };
	TSharedRef<TArray<FStep>> Steps = MakeShared<TArray<FStep>>();
	auto Add = [Steps](float D, TFunction<void(UTricityEnvironmentSubsystem*)> F) { Steps->Add({ D, MoveTemp(F) }); };
	auto PC = [](UTricityEnvironmentSubsystem* S) { return S->GetWorld()->GetFirstPlayerController(); };
	static const TCHAR* SrcMI = TEXT("/Game/STF/Pack03-LandscapePro/Environment/Foliage/GreenTrees/tree01/MI_dead-tree-leafs_master_Inst_Inst.MI_dead-tree-leafs_master_Inst_Inst");
	static const TCHAR* MIA = TEXT("/Game/Tricity_UT/Experiments/M37/DaylightReview/LeafTest/MI_DR_Leaf_A_Copy.MI_DR_Leaf_A_Copy");
	static const TCHAR* MIB = TEXT("/Game/Tricity_UT/Experiments/M37/DaylightReview/LeafTest/MI_DR_Leaf_B_Neutral.MI_DR_Leaf_B_Neutral");

	Add(Warmup, [St, PC](UTricityEnvironmentSubsystem* S)
	{
		UWorld* W = S->GetWorld();
		for (TActorIterator<AActor> It(W); It; ++It)
		{
			if (It->ActorHasTag(TEXT("DaylightLeafTestTree"))) { St->Tree = It->FindComponentByClass<UStaticMeshComponent>(); }
			if (It->ActorHasTag(TEXT("DaylightLeafTestCard"))) { St->Cards.Add(*It); It->SetActorHiddenInGame(false); }
			if (It->ActorHasTag(TEXT("View_A_Avenue"))) { St->View = *It; }
		}
		if (UStaticMeshComponent* T = St->Tree.Get())
		{
			const TArray<FStaticMaterial>& Slots = T->GetStaticMesh()->GetStaticMaterials();
			for (int32 i = 0; i < Slots.Num(); ++i) { if (Slots[i].MaterialInterface && Slots[i].MaterialInterface->GetPathName() == SrcMI) { St->LeafSlots.Add(i); } }
		}
		S->SetPresetImmediate(ETricityWeatherPreset::ClearSummerDay);
		S->SetCalibrationPreview(true);
		FTricityLightCalibration C = S->GetCalibration();
		C.Profile = ETricityLightProfile::DayPhysical;
		C.DayPhysical = MakeDefaultCalibration().DayPhysical;   // review values: 60 klx, 5800 K, 0.545 deg, manual 40 / 271, sky 1
		C.DayPhysical.LockedEV100 = 12.5f;
		C.DayPhysical.bExposureLocked = true;
		C.bShowCalibrationCards = false; C.bShowReviewTreeGroup = false; C.bFoliageTestMaterial = false;
		S->SetCalibration(C);
		S->SetCalibrationShowBaseline(false);
		if (APlayerController* P = PC(S))
		{
			if (St->View.IsValid()) { P->SetViewTarget(St->View.Get()); }
			St->PrevAA = CVarStr(TEXT("r.AntiAliasingMethod")); St->PrevSP = CVarStr(TEXT("r.ScreenPercentage"));
			P->ConsoleCommand(TEXT("r.AntiAliasingMethod 0")); P->ConsoleCommand(TEXT("r.ScreenPercentage 100"));
		}
		UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityLeafTest] tree %s, leaf slots %d, cards %d, view %s"),
			St->Tree.IsValid() ? *St->Tree->GetOwner()->GetName() : TEXT("MISSING"), St->LeafSlots.Num(), St->Cards.Num(), St->View.IsValid() ? TEXT("ok") : TEXT("MISSING"));
	});
	auto Shot = [St, Dir, PC](UTricityEnvironmentSubsystem* S, const FString& Tag)
	{
		const FString File = FPaths::Combine(Dir, FString::Printf(TEXT("leaf_%s__%s.png"), *St->State, *Tag));
		FScreenshotRequest::RequestScreenshot(File, false, false);
		const TSharedRef<FJsonObject> R = MakeShared<FJsonObject>();
		R->SetStringField(TEXT("state"), St->State); R->SetStringField(TEXT("shot"), Tag); R->SetStringField(TEXT("file"), File);
		if (APlayerController* P = PC(S))
		{
			const TSharedRef<FJsonObject> Px = MakeShared<FJsonObject>();
			auto Proj = [&](const FString& N, const FVector& Wp)
			{
				FVector2D Sc;
				if (P->ProjectWorldLocationToScreen(Wp, Sc, false)) { TArray<TSharedPtr<FJsonValue>> A; A.Add(MakeShared<FJsonValueNumber>(Sc.X)); A.Add(MakeShared<FJsonValueNumber>(Sc.Y)); Px->SetArrayField(N, A); }
			};
			for (const auto& C : St->Cards) { if (C.IsValid()) { Proj(ViewName(C.Get()), C->GetActorLocation()); } }
			if (St->Tree.IsValid()) { Proj(TEXT("tree_base"), St->Tree->GetComponentLocation()); Proj(TEXT("tree_bounds_top"), St->Tree->Bounds.Origin + FVector(0, 0, St->Tree->Bounds.BoxExtent.Z)); Proj(TEXT("tree_bounds_center"), St->Tree->Bounds.Origin); }
			R->SetObjectField(TEXT("pixels"), Px);
			int32 VX = 0, VY = 0; P->GetViewportSize(VX, VY);
			R->SetNumberField(TEXT("viewport_w"), VX); R->SetNumberField(TEXT("viewport_h"), VY);
		}
		R->SetStringField(TEXT("readout"), S->GetDaylightReadout());
		St->Rows.Add(MakeShared<FJsonValueObject>(R));
	};
	struct FMat { const TCHAR* Name; const TCHAR* Path; };
	static const FMat States[] = { { TEXT("SRC_source_mi"), nullptr }, { TEXT("A_copy_master"), MIA },
		{ TEXT("B_neutral_basecolor"), MIB } };
	for (const FMat& M : States)
	{
		Add(1.0f, [St, M](UTricityEnvironmentSubsystem* S)
		{
			St->State = M.Name;
			UMaterialInterface* Mat = M.Path ? LoadObject<UMaterialInterface>(nullptr, M.Path) : nullptr;
			if (UStaticMeshComponent* T = St->Tree.Get()) { for (int32 Slot : St->LeafSlots) { T->SetMaterial(Slot, Mat); } }   // nullptr = mesh default (source MI)
			UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityLeafTest] state %s (%s)"), M.Name, M.Path ? M.Path : TEXT("mesh default"));
		});
		for (int32 k = 0; k < 4; ++k)
		{
			Add(k == 0 ? 3.0f : 0.5f, [Shot, k](UTricityEnvironmentSubsystem* S) { Shot(S, FString::Printf(TEXT("lit_%d"), k)); });
		}
		Add(0.5f, [PC](UTricityEnvironmentSubsystem* S) { if (APlayerController* P = PC(S)) { P->ConsoleCommand(TEXT("r.BufferVisualizationTarget BaseColor")); P->ConsoleCommand(TEXT("viewmode visualizebuffer")); } });
		Add(1.5f, [Shot](UTricityEnvironmentSubsystem* S) { Shot(S, TEXT("basecolor")); });
		Add(0.5f, [PC](UTricityEnvironmentSubsystem* S) { if (APlayerController* P = PC(S)) { P->ConsoleCommand(TEXT("viewmode lit")); } });
	}
	Add(1.0f, [St, Dir, PC](UTricityEnvironmentSubsystem* S)
	{
		if (UStaticMeshComponent* T = St->Tree.Get()) { for (int32 Slot : St->LeafSlots) { T->SetMaterial(Slot, nullptr); } }
		for (const auto& C : St->Cards) { if (C.IsValid()) { C->SetActorHiddenInGame(true); } }
		if (APlayerController* P = PC(S)) { P->ConsoleCommand(TEXT("r.AntiAliasingMethod ") + St->PrevAA); P->ConsoleCommand(TEXT("r.ScreenPercentage ") + St->PrevSP); }
		S->ResetCalibration();
		const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
		Root->SetStringField(TEXT("note"), TEXT("One-tree leaf baseline/neutral diagnostic at View A. Fixed sun 60 klx 40 deg/271, sky x1, locked EV100 12.5, bloom 0.05, native 100% no TAA, LOD0, cards and camera."));
		Root->SetNumberField(TEXT("leaf_slots"), St->LeafSlots.Num());
		Root->SetArrayField(TEXT("shots"), St->Rows);
		FString Out;
		const TSharedRef<TJsonWriter<>> Wr = TJsonWriterFactory<>::Create(&Out);
		FJsonSerializer::Serialize(Root, Wr);
		FFileHelper::SaveStringToFile(Out, *FPaths::Combine(Dir, TEXT("leaf_test_index.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityLeafTest] DONE (%d shots)"), St->Rows.Num());
		FPlatformMisc::RequestExit(false);
	});

	TSharedRef<int32> Index = MakeShared<int32>(0);
	TSharedRef<TFunction<void()>> Next = MakeShared<TFunction<void()>>();
	TWeakObjectPtr<UTricityEnvironmentSubsystem> WeakThis(this);
	TWeakObjectPtr<UWorld> WeakWorld(&InWorld);
	*Next = [Steps, Index, Next, WeakThis, WeakWorld]()
	{
		UWorld* W = WeakWorld.Get();
		if (!W || !WeakThis.IsValid() || *Index >= Steps->Num()) { return; }
		FTimerHandle H;
		W->GetTimerManager().SetTimer(H, FTimerDelegate::CreateLambda([Steps, Index, Next, WeakThis]()
		{
			if (UTricityEnvironmentSubsystem* S2 = WeakThis.Get()) { (*Steps)[*Index].Fn(S2); ++(*Index); (*Next)(); }
		}), FMath::Max(0.01f, (*Steps)[*Index].Delay), false);
	};
	(*Next)();
	UE_LOG(LogTricityLightCalib, Display, TEXT("[TricityLeafTest] scheduled (%d steps, warm-up %.0f s) -> %s"), Steps->Num(), Warmup, *Dir);
}

// ============================================================================
// European Beech complete-pack comparison (private review map only)
// -TricityBeechPackTest=<dir> [-TricityBeechPackTestWarmup=<s>]
// Swaps each of the 17 SimpleWind meshes onto the same review actor, same transform,
// same View A, physical daylight preset and locked exposure. Normalizes by growth
// class (forest/field 8 m, saplings 3 m, seedlings 1 m) so seedlings remain inspectable;
// this is a foliage/material/silhouette comparison, not a production-scale check.
// One Lit and one BaseColor frame per mesh are recorded, then the actor is restored.
// ============================================================================
void UTricityEnvironmentSubsystem::ScheduleBeechPackTestFromCommandLine(UWorld& InWorld, const FString& Dir)
{
	float Warmup = 60.0f;
	FParse::Value(FCommandLine::Get(), TEXT("TricityBeechPackTestWarmup="), Warmup);
	struct FTreeSpec { const TCHAR* Name; const TCHAR* Path; };
	static const FTreeSpec Specs[] = {
		{ TEXT("Forest_01"), TEXT("/Game/EuropeanBeech/Geometry/SimpleWind/SM_EuropeanBeech_Forest_01.SM_EuropeanBeech_Forest_01") },
		{ TEXT("Forest_02"), TEXT("/Game/EuropeanBeech/Geometry/SimpleWind/SM_EuropeanBeech_Forest_02.SM_EuropeanBeech_Forest_02") },
		{ TEXT("Forest_03"), TEXT("/Game/EuropeanBeech/Geometry/SimpleWind/SM_EuropeanBeech_Forest_03.SM_EuropeanBeech_Forest_03") },
		{ TEXT("Forest_04"), TEXT("/Game/EuropeanBeech/Geometry/SimpleWind/SM_EuropeanBeech_Forest_04.SM_EuropeanBeech_Forest_04") },
		{ TEXT("Forest_05"), TEXT("/Game/EuropeanBeech/Geometry/SimpleWind/SM_EuropeanBeech_Forest_05.SM_EuropeanBeech_Forest_05") },
		{ TEXT("Forest_06"), TEXT("/Game/EuropeanBeech/Geometry/SimpleWind/SM_EuropeanBeech_Forest_06.SM_EuropeanBeech_Forest_06") },
		{ TEXT("Forest_07"), TEXT("/Game/EuropeanBeech/Geometry/SimpleWind/SM_EuropeanBeech_Forest_07.SM_EuropeanBeech_Forest_07") },
		{ TEXT("Forest_08"), TEXT("/Game/EuropeanBeech/Geometry/SimpleWind/SM_EuropeanBeech_Forest_08.SM_EuropeanBeech_Forest_08") },
		{ TEXT("Field_01"), TEXT("/Game/EuropeanBeech/Geometry/SimpleWind/SM_EuropeanBeech_Field_01.SM_EuropeanBeech_Field_01") },
		{ TEXT("Sapling_01"), TEXT("/Game/EuropeanBeech/Geometry/SimpleWind/SM_EuropeanBeech_Sapling_01.SM_EuropeanBeech_Sapling_01") },
		{ TEXT("Sapling_02"), TEXT("/Game/EuropeanBeech/Geometry/SimpleWind/SM_EuropeanBeech_Sapling_02.SM_EuropeanBeech_Sapling_02") },
		{ TEXT("Sapling_03"), TEXT("/Game/EuropeanBeech/Geometry/SimpleWind/SM_EuropeanBeech_Sapling_03.SM_EuropeanBeech_Sapling_03") },
		{ TEXT("Sapling_04"), TEXT("/Game/EuropeanBeech/Geometry/SimpleWind/SM_EuropeanBeech_Sapling_04.SM_EuropeanBeech_Sapling_04") },
		{ TEXT("Seedling_01"), TEXT("/Game/EuropeanBeech/Geometry/SimpleWind/SM_EuropeanBeech_Seedling_01.SM_EuropeanBeech_Seedling_01") },
		{ TEXT("Seedling_02"), TEXT("/Game/EuropeanBeech/Geometry/SimpleWind/SM_EuropeanBeech_Seedling_02.SM_EuropeanBeech_Seedling_02") },
		{ TEXT("Seedling_03"), TEXT("/Game/EuropeanBeech/Geometry/SimpleWind/SM_EuropeanBeech_Seedling_03.SM_EuropeanBeech_Seedling_03") },
		{ TEXT("Seedling_04"), TEXT("/Game/EuropeanBeech/Geometry/SimpleWind/SM_EuropeanBeech_Seedling_04.SM_EuropeanBeech_Seedling_04") },
	};
	struct FPackState
	{
		TWeakObjectPtr<UStaticMeshComponent> Tree;
		TWeakObjectPtr<AActor> View;
		TWeakObjectPtr<UTricityEnvironmentSubsystem> Subsystem;
		UStaticMesh* OriginalMesh = nullptr;
		FVector OriginalScale = FVector::OneVector;
		FVector OriginalViewLocation = FVector::ZeroVector;
		FRotator OriginalViewRotation = FRotator::ZeroRotator;
		float OriginalViewFov = 90.0f;
		FString PrevAA, PrevSP;
		TArray<TSharedPtr<FJsonValue>> Rows;
		FString CurrentName;
	};
	TSharedRef<FPackState> St = MakeShared<FPackState>();
	struct FStep { float Delay; TFunction<void(UTricityEnvironmentSubsystem*)> Fn; };
	TSharedRef<TArray<FStep>> Steps = MakeShared<TArray<FStep>>();
	auto Add = [Steps](float D, TFunction<void(UTricityEnvironmentSubsystem*)> F) { Steps->Add({ D, MoveTemp(F) }); };
	auto PC = [](UTricityEnvironmentSubsystem* S) { return S->GetWorld()->GetFirstPlayerController(); };
	Add(Warmup, [St, PC](UTricityEnvironmentSubsystem* S)
	{
		for (TActorIterator<AActor> It(S->GetWorld()); It; ++It)
		{
			if (It->ActorHasTag(TEXT("DaylightLeafTestTree"))) { St->Tree = It->FindComponentByClass<UStaticMeshComponent>(); }
			if (It->ActorHasTag(TEXT("View_A_Avenue"))) { St->View = *It; }
			if (It->ActorHasTag(TEXT("DaylightLeafTestCard"))) { It->SetActorHiddenInGame(true); }
		}
		UStaticMeshComponent* T = St->Tree.Get();
		if (T) { St->OriginalMesh = T->GetStaticMesh(); St->OriginalScale = T->GetOwner()->GetActorScale3D(); }
		if (St->View.IsValid())
		{
			St->OriginalViewLocation = St->View->GetActorLocation(); St->OriginalViewRotation = St->View->GetActorRotation();
			if (UCameraComponent* Camera = St->View->FindComponentByClass<UCameraComponent>()) { St->OriginalViewFov = Camera->FieldOfView; }
		}
		S->SetPresetImmediate(ETricityWeatherPreset::ClearSummerDay);
		S->SetCalibrationPreview(true);
		FTricityLightCalibration C = S->GetCalibration();
		C.Profile = ETricityLightProfile::DayPhysical; C.DayPhysical = MakeDefaultCalibration().DayPhysical;
		C.DayPhysical.LockedEV100 = 12.5f; C.DayPhysical.bExposureLocked = true;
		C.bShowCalibrationCards = false; C.bShowReviewTreeGroup = false; C.bFoliageTestMaterial = false;
		S->SetCalibration(C); S->SetCalibrationShowBaseline(false);
		if (APlayerController* P = PC(S))
		{
			if (St->View.IsValid()) { P->SetViewTarget(St->View.Get()); }
			St->PrevAA = CVarStr(TEXT("r.AntiAliasingMethod")); St->PrevSP = CVarStr(TEXT("r.ScreenPercentage"));
			P->ConsoleCommand(TEXT("r.AntiAliasingMethod 0")); P->ConsoleCommand(TEXT("r.ScreenPercentage 100"));
			P->ConsoleCommand(TEXT("viewmode lit"));
		}
		UE_LOG(LogTricityLightCalib, Display, TEXT("[BeechPackTest] target=%s view=%s"), T ? *T->GetOwner()->GetName() : TEXT("MISSING"), St->View.IsValid() ? TEXT("ok") : TEXT("MISSING"));
	});
	for (const FTreeSpec& Spec : Specs)
	{
		Add(0.75f, [St, Spec, Dir, PC](UTricityEnvironmentSubsystem* S)
		{
			UStaticMeshComponent* T = St->Tree.Get();
			UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Spec.Path);
			if (!T || !Mesh) { UE_LOG(LogTricityLightCalib, Error, TEXT("[BeechPackTest] missing target or mesh %s"), Spec.Path); return; }
			T->SetStaticMesh(Mesh); T->EmptyOverrideMaterials();
			const float Height = Mesh->GetBounds().BoxExtent.Z * 2.0f;
			const FString TreeName(Spec.Name);
			const float TargetHeight = TreeName.StartsWith(TEXT("Seedling")) ? 100.0f :
				(TreeName.StartsWith(TEXT("Sapling")) ? 300.0f : 800.0f);
			if (Height > KINDA_SMALL_NUMBER)
			{
				const float CurrentWorldHeight = Height * FMath::Max(KINDA_SMALL_NUMBER, St->OriginalScale.Z);
				const float Uniform = TargetHeight / CurrentWorldHeight;
				T->GetOwner()->SetActorScale3D(St->OriginalScale * Uniform);
			}
			// Keep the camera actor at its original position (avoid walls), aim at the specimen,
			// and zoom to the same approximate screen height. Sun/sky/exposure/materials stay fixed.
			T->UpdateBounds();
			if (AActor* V = St->View.Get())
			{
				const FVector Center = T->Bounds.Origin;
				const float WorldHeight = T->Bounds.BoxExtent.Z * 2.0f;
			V->SetActorLocationAndRotation(St->OriginalViewLocation, (Center - St->OriginalViewLocation).Rotation());
			if (UCameraComponent* Camera = V->FindComponentByClass<UCameraComponent>())
			{
				const float Distance = FVector::Distance(St->OriginalViewLocation, Center);
				const float Aspect = 16.0f / 9.0f;
				const float FovRad = 2.0f * FMath::Atan((WorldHeight / (2.0f * FMath::Max(1.0f, Distance) * 0.70f)) * Aspect);
				Camera->SetFieldOfView(FMath::Clamp(FMath::RadiansToDegrees(FovRad), 8.0f, 75.0f));
			}
			}
			St->CurrentName = Spec.Name;
			if (APlayerController* P = PC(S)) { P->ConsoleCommand(TEXT("viewmode lit")); }
			const FString File = FPaths::Combine(Dir, FString::Printf(TEXT("beech_%s__lit.png"), Spec.Name));
			FScreenshotRequest::RequestScreenshot(File, false, false);
			const TSharedRef<FJsonObject> R = MakeShared<FJsonObject>();
			R->SetStringField(TEXT("tree"), Spec.Name); R->SetStringField(TEXT("mesh"), Mesh->GetPathName());
			R->SetNumberField(TEXT("source_mesh_height_cm"), Height);
			R->SetNumberField(TEXT("target_height_cm"), TargetHeight);
			R->SetNumberField(TEXT("material_slots"), Mesh->GetStaticMaterials().Num());
			if (AActor* V = St->View.Get())
			{
				const FVector VL = V->GetActorLocation(); const FRotator VR = V->GetActorRotation();
				R->SetArrayField(TEXT("camera_location_cm"), { MakeShared<FJsonValueNumber>(VL.X), MakeShared<FJsonValueNumber>(VL.Y), MakeShared<FJsonValueNumber>(VL.Z) });
				R->SetArrayField(TEXT("camera_rotation_deg"), { MakeShared<FJsonValueNumber>(VR.Pitch), MakeShared<FJsonValueNumber>(VR.Yaw), MakeShared<FJsonValueNumber>(VR.Roll) });
			}
			R->SetStringField(TEXT("screenshot_lit"), File);
			St->Rows.Add(MakeShared<FJsonValueObject>(R));
			UE_LOG(LogTricityLightCalib, Display, TEXT("[BeechPackTest] captured %s height=%.1f cm"), Spec.Name, Height);
		});
		Add(0.5f, [PC](UTricityEnvironmentSubsystem* S) { if (APlayerController* P = PC(S)) { P->ConsoleCommand(TEXT("r.BufferVisualizationTarget BaseColor")); P->ConsoleCommand(TEXT("viewmode visualizebuffer")); } });
		Add(0.75f, [St, Spec, Dir](UTricityEnvironmentSubsystem*)
		{
			const FString File = FPaths::Combine(Dir, FString::Printf(TEXT("beech_%s__basecolor.png"), Spec.Name));
			FScreenshotRequest::RequestScreenshot(File, false, false);
			if (St->Rows.Num() > 0) { St->Rows.Last()->AsObject()->SetStringField(TEXT("screenshot_basecolor"), File); }
		});
	}
	Add(0.75f, [St, Dir, PC](UTricityEnvironmentSubsystem* S)
	{
		if (UStaticMeshComponent* T = St->Tree.Get()) { T->SetStaticMesh(St->OriginalMesh); T->EmptyOverrideMaterials(); T->GetOwner()->SetActorScale3D(St->OriginalScale); }
		if (AActor* V = St->View.Get())
		{
			V->SetActorLocationAndRotation(St->OriginalViewLocation, St->OriginalViewRotation);
			if (UCameraComponent* Camera = V->FindComponentByClass<UCameraComponent>()) { Camera->SetFieldOfView(St->OriginalViewFov); }
		}
		if (APlayerController* P = PC(S)) { P->ConsoleCommand(TEXT("viewmode lit")); P->ConsoleCommand(TEXT("r.AntiAliasingMethod ") + St->PrevAA); P->ConsoleCommand(TEXT("r.ScreenPercentage ") + St->PrevSP); }
		S->ResetCalibration();
		const TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
		Root->SetStringField(TEXT("note"), TEXT("All 17 European Beech SimpleWind meshes; identical ClearSummerDay and physical daylight settings: 60 klx sun, sky x1, locked EV100 12.5, 100% screen percentage, no TAA. Camera actor position fixed; aim/FOV adjusted per specimen to frame it. Uniform target heights by growth class: forest/field 8 m, saplings 3 m, seedlings 1 m; not production placement scale."));
		Root->SetArrayField(TEXT("trees"), St->Rows);
		FString Out; const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Out); FJsonSerializer::Serialize(Root, Writer);
		IFileManager::Get().MakeDirectory(*Dir, true);
		FFileHelper::SaveStringToFile(Out, *FPaths::Combine(Dir, TEXT("beech_pack_test_index.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		UE_LOG(LogTricityLightCalib, Display, TEXT("[BeechPackTest] DONE (%d meshes)"), St->Rows.Num());
		FPlatformMisc::RequestExit(false);
	});
	TSharedRef<int32> Index = MakeShared<int32>(0); TSharedRef<TFunction<void()>> Next = MakeShared<TFunction<void()>>();
	TWeakObjectPtr<UTricityEnvironmentSubsystem> WeakThis(this); TWeakObjectPtr<UWorld> WeakWorld(&InWorld);
	*Next = [Steps, Index, Next, WeakThis, WeakWorld]()
	{
		UWorld* W = WeakWorld.Get(); if (!W || !WeakThis.IsValid() || *Index >= Steps->Num()) { return; }
		FTimerHandle H; W->GetTimerManager().SetTimer(H, FTimerDelegate::CreateLambda([Steps, Index, Next, WeakThis]()
		{
			if (UTricityEnvironmentSubsystem* S2 = WeakThis.Get()) { (*Steps)[*Index].Fn(S2); ++(*Index); (*Next)(); }
		}), FMath::Max(0.01f, (*Steps)[*Index].Delay), false);
	};
	(*Next)();
	UE_LOG(LogTricityLightCalib, Display, TEXT("[BeechPackTest] scheduled %d meshes, warm-up %.0f s -> %s"), UE_ARRAY_COUNT(Specs), Warmup, *Dir);
}
