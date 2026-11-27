#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/StaticMeshComponent.h"
#include "Components/AudioComponent.h"
#include "LiftDoor.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnDoorFullyOpen);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnDoorFullyClosed);

UCLASS()
class AMITYHORROR_API ALiftDoor : public AActor
{
    GENERATED_BODY()

public:
    ALiftDoor();
    virtual void Tick(float DeltaTime) override;

    UFUNCTION(BlueprintCallable, Category="Lift")
    void OpenDoor();

    UFUNCTION(BlueprintCallable, Category="Lift")
    void CloseDoor();

    UPROPERTY(BlueprintAssignable, Category="Lift")
    FOnDoorFullyOpen OnDoorFullyOpen;

    UPROPERTY(BlueprintAssignable, Category="Lift")
    FOnDoorFullyClosed OnDoorFullyClosed;

    // How far each panel slides (cm)
    UPROPERTY(EditAnywhere, Category="Lift|Door")
    float SlideDistance = 90.0f;

    // Seconds to fully open or close
    UPROPERTY(EditAnywhere, Category="Lift|Door")
    float SlideTime = 1.2f;

protected:
    virtual void BeginPlay() override;

private:
    UPROPERTY(VisibleAnywhere)
    UStaticMeshComponent* LeftPanel;

    UPROPERTY(VisibleAnywhere)
    UStaticMeshComponent* RightPanel;

    UPROPERTY(VisibleAnywhere)
    UAudioComponent* DoorAudio;

    FVector LeftClosed;
    FVector RightClosed;
    FVector LeftSlideAxis = FVector::XAxisVector;
    float RootScaleX = 1.0f;

    float Alpha = 0.0f;       // 0 = closed, 1 = open
    float TargetAlpha = 0.0f;
    bool bMoving = false;

    void UpdatePanels(float A);
};
