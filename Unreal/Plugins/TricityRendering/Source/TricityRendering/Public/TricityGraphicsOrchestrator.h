#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TricityDomainKernel.h"
#include "TricityGraphicsOrchestrator.generated.h"

UENUM(BlueprintType)
enum class ETricityGraphicsProfile : uint8
{
	AndroidLow, AndroidMedium, WindowsLow, WindowsMedium, WindowsHigh, WindowsEpic, WindowsCinematic, Custom
};

USTRUCT(BlueprintType)
struct TRICITYRENDERING_API FTricityGraphicsSettings
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite) ETricityGraphicsProfile Profile = ETricityGraphicsProfile::WindowsMedium;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FIntPoint DisplayResolution = FIntPoint(1920, 1080);
	UPROPERTY(EditAnywhere, BlueprintReadWrite) uint8 WindowMode = 1; // 0=Fullscreen,1=WindowedFullscreen,2=Windowed
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 FrameRateLimit = 60;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bVSync = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 ResolutionScalePct = 90;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 AntiAliasingMethod = 2; // 0=Off,1=FXAA,2=TAA,4=TSR
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 TextureQuality = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 ViewDistanceQuality = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 ShadowQuality = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 FoliageQuality = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 EffectsQuality = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 PostProcessQuality = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 ReflectionMethod = 2; // 0=Off,1=Lumen,2=SSR
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 GlobalIlluminationMethod = 0; // 0=Off,1=Lumen,2=SSGI
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 WaterQuality = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 MotionBlurQuality = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 AmbientOcclusionLevels = 2;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bVolumetricFog = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 CloudQuality = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bAdaptiveScalingEnabled = false;
};

UCLASS()
class TRICITYRENDERING_API UTricityGraphicsOrchestratorSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	UFUNCTION(BlueprintCallable, Category = "Tricity|Rendering")
	static FTricityGraphicsSettings MakeProfileSettings(ETricityGraphicsProfile Profile);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Rendering")
	void ApplySettings(const FTricityGraphicsSettings& InSettings, bool bSaveToDisk = true);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Rendering")
	void TickAdaptiveController(float DeltaSec, float GpuMs, float GameMs, float VramPressure01);

	UFUNCTION(BlueprintPure, Category = "Tricity|Rendering")
	const FTricityGraphicsSettings& GetCurrentSettings() const { return CurrentSettings; }

private:
	FTricityGraphicsSettings CurrentSettings;
	tricity::domain::AdaptiveQualityController AdaptiveCtrl;
	static void SetCVarInt(const TCHAR* Name, int32 Value);
	static void SetCVarFloat(const TCHAR* Name, float Value);
};
