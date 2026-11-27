#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "LiftCabin.h"
#include "LiftCallPanel.generated.h"

// Wall-mounted call button at each floor landing
UCLASS()
class AMITYHORROR_API ALiftCallPanel : public AActor
{
    GENERATED_BODY()

public:
    ALiftCallPanel();

    // Which floor this panel calls the lift TO
    UPROPERTY(EditAnywhere, Category="Lift")
    int32 ThisFloor = 0;

    // The cabin to signal — assign in editor
    UPROPERTY(EditAnywhere, Category="Lift")
    ALiftCabin* LiftCabin;

protected:
    virtual void BeginPlay() override;

private:
    UPROPERTY(VisibleAnywhere)
    UStaticMeshComponent* PanelMesh;

    // Button mesh lights up when pressed
    UPROPERTY(VisibleAnywhere)
    UStaticMeshComponent* ButtonMesh;

    UPROPERTY(VisibleAnywhere)
    UBoxComponent* InteractTrigger;

    UPROPERTY()
    UMaterialInstanceDynamic* ButtonMID;

    UFUNCTION()
    void OnInteractOverlap(UPrimitiveComponent* Overlapped,
                           AActor* OtherActor,
                           UPrimitiveComponent* OtherComp,
                           int32 OtherBodyIndex,
                           bool bFromSweep,
                           const FHitResult& Hit);

    void SetButtonLit(bool bLit);
};
