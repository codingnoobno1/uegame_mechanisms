#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/StaticMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/AudioComponent.h"
#include "LiftDoor.h"
#include "LiftCabin.generated.h"

UENUM(BlueprintType)
enum class ELiftState : uint8
{
    Idle,
    DoorsClosing,
    Moving,
    DoorsOpening,
    WaitingAtFloor,
};

UCLASS()
class AMITYHORROR_API ALiftCabin : public AActor
{
    GENERATED_BODY()

public:
    ALiftCabin();
    virtual void Tick(float DeltaTime) override;

    // Called by call panels or inside buttons
    UFUNCTION(BlueprintCallable, Category="Lift")
    void RequestFloor(int32 Floor);

    UFUNCTION(BlueprintPure, Category="Lift")
    int32 GetCurrentFloor() const { return CurrentFloor; }

    UFUNCTION(BlueprintPure, Category="Lift")
    ELiftState GetState() const { return State; }

    // Z position of each floor stop — set in editor
    UPROPERTY(EditAnywhere, Category="Lift")
    TArray<float> FloorHeights;

    // Seconds the door stays open before closing automatically
    UPROPERTY(EditAnywhere, Category="Lift")
    float DoorOpenDwell = 3.0f;

    // cm per second cabin travel speed
    UPROPERTY(EditAnywhere, Category="Lift")
    float TravelSpeed = 200.0f;

    // Soft acceleration zone (cm) at start and end of travel
    UPROPERTY(EditAnywhere, Category="Lift")
    float AccelZone = 80.0f;

    // Door actors — assign in editor (one per floor pair: cabin + shaft door)
    UPROPERTY(EditAnywhere, Category="Lift")
    TArray<ALiftDoor*> ShaftDoors;

    UPROPERTY(EditAnywhere, Category="Lift")
    ALiftDoor* CabinDoor;

protected:
    virtual void BeginPlay() override;

private:
    UPROPERTY(VisibleAnywhere)
    UStaticMeshComponent* CabinMesh;

    UPROPERTY(VisibleAnywhere)
    UBoxComponent* PassengerVolume;

    UPROPERTY(VisibleAnywhere)
    UAudioComponent* TravelAudio;

    UPROPERTY(VisibleAnywhere)
    UAudioComponent* MusicAudio;

    ELiftState State = ELiftState::Idle;
    int32 CurrentFloor = 0;
    int32 TargetFloor  = 0;
    float DwellTimer   = 0.0f;
    TArray<bool> FloorQueue;

    void BeginTravel();
    void ArriveAtFloor();
    void OpenDoors();
    void CloseDoors();

    UFUNCTION()
    void OnCabinDoorClosed();
};
