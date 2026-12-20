#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TricityIndoorExposureZone.generated.h"

class UBoxComponent;
class UPostProcessComponent;

/** A bounded, streamable interior look. Never changes the world's daylight exposure. */
UCLASS()
class AMITYHORROR_API ATricityIndoorExposureZone : public AActor
{
	GENERATED_BODY()
public:
	ATricityIndoorExposureZone();
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UBoxComponent> Bounds;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UPostProcessComponent> IndoorPostProcess;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Indoor Look", meta=(ClampMin="-10", ClampMax="20")) float MinEV100 = 7.5f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Indoor Look", meta=(ClampMin="-10", ClampMax="20")) float MaxEV100 = 11.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Indoor Look") float ExposureCompensation = 0.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Indoor Look", meta=(ClampMin="0")) float BlendDistanceCm = 250.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Indoor Look", meta=(ClampMin="0")) float ExposureSpeedUp = 3.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Indoor Look", meta=(ClampMin="0")) float ExposureSpeedDown = 1.5f;
	/** Runtime look change (map lighting profile of the interior's rig). */
	UFUNCTION(BlueprintCallable, Category="Indoor Look") void SetLook(float InMinEV100, float InMaxEV100, float InExposureCompensation);
private:
	void ApplyLook();
	uint32 AppliedPolicySignature = 0;
};
