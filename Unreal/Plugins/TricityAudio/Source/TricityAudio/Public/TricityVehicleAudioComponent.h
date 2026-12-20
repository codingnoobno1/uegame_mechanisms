#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TricityAudioCatalog.h"
#include "TricityVehicleAudioComponent.generated.h"

class UAudioComponent;

UCLASS(ClassGroup=(Tricity), meta=(BlueprintSpawnableComponent))
class TRICITYAUDIO_API UTricityVehicleAudioComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTricityVehicleAudioComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Vehicle Audio", meta=(ClampMin="500")) float IdleRpm = 850.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Vehicle Audio", meta=(ClampMin="1000")) float RedlineRpm = 6500.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Vehicle Audio", meta=(ClampMin="0.01")) float SmoothingSeconds = 0.12f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Vehicle Audio") bool bInteriorView = false;

	UFUNCTION(BlueprintCallable, Category="Vehicle Audio") void StartEngine();
	UFUNCTION(BlueprintCallable, Category="Vehicle Audio") void StopEngine();
	UFUNCTION(BlueprintCallable, Category="Vehicle Audio") void SetTelemetry(float EngineRpm, float Throttle01, float SpeedKmh, float WheelSlip01);
	UFUNCTION(BlueprintCallable, Category="Vehicle Audio") void PlayHorn(bool bDoubleBeep = false);
	UFUNCTION(BlueprintCallable, Category="Vehicle Audio") void PlayDoor(bool bOpening);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

private:
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> IdleLayer;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> MidLayer;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> HighLayer;
	UPROPERTY(Transient) TObjectPtr<UAudioComponent> SlipLayer;
	float TargetRpm = 0.0f;
	float SmoothedRpm = 0.0f;
	float TargetThrottle = 0.0f;
	float TargetSlip = 0.0f;
	bool bEngineRunning = false;

	FName GetLayerHandle(ETricityAudioEvent Event) const;
	UAudioComponent* SpawnLayer(ETricityAudioEvent Event);
	void StopLayers(float FadeSeconds);
};
