#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TricityTrafficBehaviorComponent.generated.h"

UCLASS(ClassGroup=(Tricity), meta=(BlueprintSpawnableComponent))
class TRICITYTRAFFICBEHAVIOR_API UTricityTrafficBehaviorComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UTricityTrafficBehaviorComponent();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic|View", meta=(ClampMin="5")) float ViewMaxDistanceM = 180.0f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic|View", meta=(ClampMin="5", ClampMax="89")) float ViewHalfAngleDegrees = 55.0f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic|View") bool bUseCameraManagerView = true;

    UFUNCTION(BlueprintCallable, BlueprintPure, Category="Traffic|View") bool IsVehicleInPlayerView(AActor* Vehicle) const;
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="Traffic|View") bool GetViewOriginAndForward(FVector& OutOrigin, FVector& OutForward) const;

protected:
    virtual void BeginPlay() override;
};