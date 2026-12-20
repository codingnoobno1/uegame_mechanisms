#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TricityPopulationTypes.h"
#include "TricityWorldPopulationSettings.generated.h"

USTRUCT(BlueprintType)
struct TRICITYWORLDPOPULATION_API FTricityWorldPopulationConfig
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadWrite) ETricityPopulationDensity Density = ETricityPopulationDensity::Moderate;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bNpcEnabled = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bTrafficEnabled = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bNpcVoiceEnabled = true;
    /** -1 follows population density; otherwise a session-independent ambient car cap. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 TrafficVehicleLimit = -1;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) float TrafficSpeedMultiplier = 1.0f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite) bool bUseAutomotivePaint = true;
};

UCLASS(BlueprintType)
class TRICITYWORLDPOPULATION_API UTricityWorldPopulationSettings : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    UFUNCTION(BlueprintPure) FTricityWorldPopulationConfig GetConfig() const { return Config; }
    UFUNCTION(BlueprintCallable) void SetDensity(ETricityPopulationDensity Value, bool bSave = true);
    UFUNCTION(BlueprintCallable) void SetNpcEnabled(bool Value, bool bSave = true);
    UFUNCTION(BlueprintCallable) void SetTrafficEnabled(bool Value, bool bSave = true);
    UFUNCTION(BlueprintCallable) void SetNpcVoiceEnabled(bool Value, bool bSave = true);
    UFUNCTION(BlueprintCallable) void SetTrafficVehicleLimit(int32 Value, bool bSave = true);
    UFUNCTION(BlueprintCallable) void SetTrafficSpeedMultiplier(float Value, bool bSave = true);
    UFUNCTION(BlueprintCallable) void SetAutomotivePaintEnabled(bool Value, bool bSave = true);
    UFUNCTION(BlueprintPure) int32 GetNpcActorBudget() const;
    UFUNCTION(BlueprintPure) int32 GetTrafficActorBudget() const;
    UFUNCTION(BlueprintPure) static FString DensityLabel(ETricityPopulationDensity Value);
private:
    FTricityWorldPopulationConfig Config;
    void Load(); void Save() const;
};
