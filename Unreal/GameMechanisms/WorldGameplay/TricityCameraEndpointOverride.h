#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TricityCameraEndpointOverride.generated.h"

class UCameraComponent;

/** Place only in a review map that opts into the spring-arm endpoint camera. */
UCLASS()
class AMITYHORROR_API ATricityCameraEndpointOverride : public AActor
{
	GENERATED_BODY()
public:
	ATricityCameraEndpointOverride();
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	/** Zero keeps the previous map-wide behavior; positive confines it to this actor's vicinity. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Camera", meta=(ClampMin="0")) float ActivationRadiusCm = 0.0f;
private:
	void RestoreCamera();
	TWeakObjectPtr<UCameraComponent> AdjustedCamera;
	FVector OriginalLocation = FVector::ZeroVector;
};
