#include "TricityDaylightReview.h"
#include "TricityEnvironmentSubsystem.h"
#include "TricityLightingCalibrationTypes.h"
#include "AmityGraphicsSettings.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Materials/Material.h"
#include "RenderUtils.h"
#include "RHI.h"

namespace
{
    bool ReviewHardwareAvailable()
    {
#if RHI_RAYTRACING
        return GRHISupportsRayTracing && IsRayTracingEnabled();
#else
        return false;
#endif
    }
}

ATricityDaylightReview::ATricityDaylightReview() { PrimaryActorTick.bCanEverTick=false; }
bool ATricityDaylightReview::IsPrivateReviewWorld() const
{
    return GetWorld() && GetWorld()->GetOutermost()->GetName().StartsWith(TEXT("/Game/Tricity_UT/Experiments/SukhnaDaylight_v2/"));
}
FTricityWeatherState ATricityDaylightReview::MakeReviewState()
{
    auto S=UTricityEnvironmentSubsystem::MakeBuiltinPresetState(ETricityWeatherPreset::ExpPhysicalDaylight);
    S.SunIlluminanceLux=60000; S.SunTemperatureK=5800; S.SunSourceAngleDeg=.545f;
    S.SunColor=FLinearColor::White; S.SkyLightTint=FLinearColor::White; S.SkyLightIntensity=1;
    // Lumen supplies ground bounce from scene surfaces; don't add a second synthetic lower-hemisphere bounce.
    S.LowerHemisphereBounceColor=FLinearColor::Black;
    S.ExposureMode=ETricityExposureMode::FixedEV100;
    S.FixedExposureEV100=13.5f; S.ExposureCompensationEV=-1;
    S.LocalExposureHighlightContrastScale=1; S.LocalExposureShadowContrastScale=1;
    S.BloomIntensity=.05f; S.MotionBlurAmount=0;
    S.FogDensity=.0006f; S.FogStartDistance=10000; S.FogMaxOpacity=.25f;
    S.CloudCoverage=.12f; S.CloudDensity=.6f;
    return S;
}
FRotator ATricityDaylightReview::ReviewSunRotation()
{
    const auto S=MakeReviewState();
    return UTricityEnvironmentSubsystem::ComputeTricitySunRotation(S.TimeOfDayHours,S.SolarDeclinationDeg);
}
void ATricityDaylightReview::SetReviewCVar(const TCHAR* Name,int32 Value)
{
    if (IConsoleVariable* V=IConsoleManager::Get().FindConsoleVariable(Name))
    {
        if (!Restores.ContainsByPredicate([Name](const FCVarRestore& R){ return R.Name==Name; }))
        {
            FCVarRestore R; R.Name=Name; R.Prior=V->GetInt(); R.Flags=V->GetFlags()&ECVF_SetByMask; R.Applied=Value; Restores.Add(R);
        }
        V->Set(Value,ECVF_SetByCode);
    }
}
TMap<FName,int32> ATricityDaylightReview::RenderingStatus()
{
    TMap<FName,int32> Out;
    for (const TCHAR* Name : {TEXT("r.RayTracing"),TEXT("r.SkinCache.CompileShaders"),TEXT("r.DynamicGlobalIlluminationMethod"),TEXT("r.ReflectionMethod"),TEXT("r.Lumen.HardwareRayTracing"),TEXT("r.Lumen.DiffuseIndirect.Allow"),TEXT("r.Lumen.Reflections.Allow"),TEXT("r.Shadow.Virtual.Enable")})
    {
        const IConsoleVariable* V=IConsoleManager::Get().FindConsoleVariable(Name); Out.Add(FName(Name),V ? V->GetInt():-1);
    }
    Out.Add(TEXT("HardwareRayTracingRHI"), ReviewHardwareAvailable() ? 1:0);
    return Out;
}
bool ATricityDaylightReview::ApplyRenderingForReview()
{
    if (!IsPrivateReviewWorld()) return false;
	if (auto* GI=GetWorld()->GetGameInstance()) if (auto* Gfx=GI->GetSubsystem<UAmityGraphicsSettingsSubsystem>())
		if (Gfx->GetConfig().bAdvancedMenuSettings)
		{
			Gfx->ApplyConfig(Gfx->GetConfig(),false);
			bHardwareRTActive=Gfx->GetConfig().bHardwareRayTracing && UAmityGraphicsSettingsSubsystem::HardwareRTAvailable();
			return true;
		}
    const bool bLumen=Tier!=ETricityDaylightTier::MediumFallback;
    bHardwareRTActive=bLumen && Tier==ETricityDaylightTier::LumenHardware && ReviewHardwareAvailable();
    SetReviewCVar(TEXT("sg.GlobalIlluminationQuality"),bLumen?2:0);
    SetReviewCVar(TEXT("sg.ReflectionQuality"),bLumen?2:1);
    SetReviewCVar(TEXT("sg.ShadowQuality"),bLumen?2:1);
    SetReviewCVar(TEXT("r.DynamicGlobalIlluminationMethod"),bLumen?1:0);
    SetReviewCVar(TEXT("r.ReflectionMethod"),bLumen?1:2);
    SetReviewCVar(TEXT("r.Lumen.DiffuseIndirect.Allow"),bLumen?1:0);
    SetReviewCVar(TEXT("r.Lumen.Reflections.Allow"),bLumen?1:0);
    SetReviewCVar(TEXT("r.Lumen.HardwareRayTracing"),bHardwareRTActive?1:0);
    SetReviewCVar(TEXT("r.Shadow.Virtual.Enable"),bLumen?1:0);
    // VSM for foliage direct shadows; HWRT for Lumen. Do not stack standalone RT shadow/AO systems.
    SetReviewCVar(TEXT("r.RayTracing.Shadows"),0);
    // UE 5.3: -1 evaluates instanced WPO only where the component explicitly opts in.
    SetReviewCVar(TEXT("r.RayTracing.Geometry.InstancedStaticMeshes.EvaluateWPO"),bHardwareRTActive?-1:0);
    SetReviewCVar(TEXT("r.AntiAliasingMethod"),bLumen?4:2);
    if (Tier==ETricityDaylightTier::LumenHardware && !bHardwareRTActive)
        UE_LOG(LogTemp,Warning,TEXT("[DaylightReview] Hardware RT unavailable at startup; using Lumen software. Enable session startup prerequisites; do not toggle r.RayTracing live."));
    return true;
}
bool ATricityDaylightReview::ApplyReview()
{
    if (bApplied) return true;
    if (IsRunningDedicatedServer() || !IsPrivateReviewWorld() || !GetWorld()->IsGameWorld() || !IsValid(DaylightPreset) ||
        !DaylightPreset->GetPathName().StartsWith(TEXT("/Game/Tricity_UT/Experiments/SukhnaDaylight_v2/"))) return false;
    auto* Env=GetWorld()->GetSubsystem<UTricityEnvironmentSubsystem>();
    if (!Env) return false;
    Env->ActivateDirector();
    Env->ApplyEnvironmentProfile(Tier==ETricityDaylightTier::MediumFallback ? ETricityEnvironmentProfile::WindowsMedium:ETricityEnvironmentProfile::WindowsHigh);
    Env->SetCaptureMode(false); Env->SetExposureOverride(false); Env->SetNativeAtmosphereOverride(false);
    const UTricityWeatherPresetDataAsset* AppliedPreset=DaylightPreset;
    if (Tier==ETricityDaylightTier::MediumFallback)
    {
        // Only the no-GI fallback needs an approximate ground contribution. Never alter the authored asset.
        RuntimeFallbackPreset=NewObject<UTricityWeatherPresetDataAsset>(this);
        RuntimeFallbackPreset->PresetId=DaylightPreset->PresetId;
        RuntimeFallbackPreset->WeatherState=DaylightPreset->WeatherState;
        RuntimeFallbackPreset->WeatherState.LowerHemisphereBounceColor=FLinearColor(.16f,.15f,.12f);
        AppliedPreset=RuntimeFallbackPreset;
    }
    Env->TransitionToDataAsset(AppliedPreset,0);
    if (!ApplyRenderingForReview()) return false;
    if (!ReviewProfileOverride.IsEmpty())
    {
        FTricityLightCalibration C = Env->GetCalibration();
        const FString Key = ReviewProfileOverride.ToLower();
        C.Profile = Key == TEXT("b") ? ETricityLightProfile::DayPhysicalB : Key == TEXT("c") ? ETricityLightProfile::DayPhysicalC : Key == TEXT("d") ? ETricityLightProfile::DayPhysicalD : Key == TEXT("e") ? ETricityLightProfile::DayPhysicalE : ETricityLightProfile::DayPhysical;
        Env->SetCalibration(C);
        Env->SetCalibrationShowBaseline(false);
    }
    Env->RequestSkyRecapture(); bApplied=true;
    UE_LOG(LogTemp,Display,TEXT("[DaylightReview] Physical preset applied: %s HWRT=%d"),*DaylightPreset->GetPathName(),bHardwareRTActive);
    return true;
}
void ATricityDaylightReview::BeginPlay()
{
    Super::BeginPlay();
    FParse::Value(FCommandLine::Get(), TEXT("TricityReviewProfile="), ReviewProfileOverride);
    ApplyReview();
}
void ATricityDaylightReview::EndPlay(const EEndPlayReason::Type Reason)
{
    // Restore only values still owned by us. Never overwrite a later menu/user choice.
    for (const auto& R:Restores)
        if (IConsoleVariable* V=IConsoleManager::Get().FindConsoleVariable(*R.Name))
            if (V->GetInt()==R.Applied) { V->ClearFlags(ECVF_SetByMask); V->Set(R.Prior,static_cast<EConsoleVariableFlags>(R.Flags)); }
    Restores.Reset(); Super::EndPlay(Reason);
}
bool ATricityDaylightReview::ConfigurePrivateLeafMaterial(UMaterial* Material)
{
#if WITH_EDITOR
    if (!Material || !Material->GetPathName().StartsWith(TEXT("/Game/Tricity_UT/Experiments/SukhnaDaylight_v2/"))) return false;
    Material->SetShadingModel(MSM_TwoSidedFoliage); Material->TwoSided=true; Material->BlendMode=BLEND_Masked;
    Material->PostEditChange(); return true;
#else
    return false;
#endif
}
