#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TricityDayExposureZone.generated.h"

class UBoxComponent;
class UPostProcessComponent;

/** Optional, bounded daylight-only review exposure. Place explicitly per map. */
UCLASS()
class AMITYHORROR_API ATricityDayExposureZone : public AActor
{
	GENERATED_BODY()
public:
	ATricityDayExposureZone();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UBoxComponent> Bounds;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UPostProcessComponent> PostProcess;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Day Exposure") float EV100 = 10.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Day Exposure") float BlendDistanceCm = 300.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Day Exposure") float DayStartHour = 7.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Day Exposure") float DayEndHour = 19.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Day Exposure") bool bOverrideNightExposure = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Day Exposure") float NightEV100 = 3.0f;
private:
	void ApplySettings();
};
