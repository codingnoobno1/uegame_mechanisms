#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TricityWeatherTypes.h"
#include "TricityDaylightReview.generated.h"

class UMaterial;
UENUM(BlueprintType)
enum class ETricityDaylightTier : uint8 { MediumFallback, LumenSoftware, LumenHardware };

/** Explicit, private-map startup adapter. The existing environment director remains the only light writer. */
UCLASS()
class AMITYHORROR_API ATricityDaylightReview : public AActor
{
    GENERATED_BODY()
public:
    ATricityDaylightReview();
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Daylight") TObjectPtr<UTricityWeatherPresetDataAsset> DaylightPreset;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Daylight") ETricityDaylightTier Tier=ETricityDaylightTier::LumenHardware;
    /** Optional private capture profile (A/B/C/D) applied after the calibrated startup preset. */
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Daylight") FString ReviewProfileOverride;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Daylight") bool bHardwareRTActive=false;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="Daylight") bool bApplied=false;
    /** Called once at startup, not a mid-session quality switch. */
    UFUNCTION(BlueprintCallable,Category="Daylight") bool ApplyReview();
    /** Headless editor preparation in this private map only; no simulation. */
    UFUNCTION(BlueprintCallable,CallInEditor,Category="Daylight") bool ApplyRenderingForReview();
    UFUNCTION(BlueprintPure,Category="Daylight") static FTricityWeatherState MakeReviewState();
    UFUNCTION(BlueprintPure,Category="Daylight") static FRotator ReviewSunRotation();
    UFUNCTION(BlueprintPure,Category="Daylight") static TMap<FName,int32> RenderingStatus();
    /** Private cloned material only. Does not touch the source or replace its texture/wind graph. */
    UFUNCTION(BlueprintCallable,Category="Daylight|Editor") static bool ConfigurePrivateLeafMaterial(UMaterial* Material);
private:
    UPROPERTY(Transient) TObjectPtr<UTricityWeatherPresetDataAsset> RuntimeFallbackPreset;
    struct FCVarRestore { FString Name; int32 Prior=0; int32 Applied=0; uint32 Flags=0; };
    TArray<FCVarRestore> Restores;
    void SetReviewCVar(const TCHAR* Name,int32 Value);
    bool IsPrivateReviewWorld() const;
};
