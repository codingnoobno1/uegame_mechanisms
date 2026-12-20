#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Widgets/SWidget.h"
#include "LiftInsidePanel.generated.h"

class ALiftDoor;
class ACharacter;

USTRUCT(BlueprintType)
struct FLiftDestination
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    FString DisplayName;

    /** Legacy hard-load map path (OpenLevel). Used only when TargetStopId is empty and bUseWorldLocation is false. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    FString LevelPath;

    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    FString FloorLabel;

    /** Seamless in-world / Mode B lift stop ID matching another ALiftInsidePanel::LiftStopId in this world (or streamed interior). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    FString TargetStopId;

    /** Mode B BuildingId registered with UTricityPortalSubsystem (triggers async ATricityBuildingInterior load & occupancy). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    FString TargetBuildingId;

    /** True when travelling to this stop leaves an expanded Mode B interior back to the persistent exterior world. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    bool bLeavesInterior = false;

    /** Optional direct world-space fallback when no destination ALiftInsidePanel exists. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    bool bUseWorldLocation = false;

    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    FVector TargetWorldLocation = FVector::ZeroVector;

    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    float TargetWorldYaw = 0.0f;
};

UCLASS()
class AMITYHORROR_API ALiftInsidePanel : public AActor
{
    GENERATED_BODY()

public:
    ALiftInsidePanel();

    /** Stable stop ID so other lift panels in this tower (and streamed Mode B apartments) can target this cabin seamlessly. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lift")
    FString LiftStopId;

    /** Header shown at top of the Slate floor-selection panel. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lift")
    FString LiftTitle = TEXT("SELECT FLOOR");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lift")
    TArray<FLiftDestination> Destinations;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lift")
    float FadeDuration = 0.65f;

    /** Local offset inside this cabin where arriving passengers are placed (floor trace snaps exact Z). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lift")
    FVector LandingOffsetLocal = FVector(0.0f, 0.0f, 95.0f);

    /** Extra yaw (deg) added to actor yaw so arriving passengers face directly out the open lift door. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lift")
    float LandingYawOffset = 0.0f;

    /** Editable cabin trigger half-extent (cm). Applied in BeginPlay. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lift")
    FVector CabinBoxExtent = FVector(135.0f, 135.0f, 160.0f);

    /** Optional sliding ALiftDoor linked to this cabin landing (auto-opens on approach and on arrival). */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lift")
    TObjectPtr<ALiftDoor> LinkedDoor = nullptr;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Lift")
    bool bAutoOpenDoorOnApproach = true;

    /** Finds a loaded ALiftInsidePanel in the given world by its LiftStopId. */
    static ALiftInsidePanel* FindLiftStop(UWorld* World, const FString& StopId);

    /** Opens this landing's LinkedDoor if assigned. */
    UFUNCTION(BlueprintCallable, Category="Lift")
    void OpenLinkedDoor();

    /** Programmatic floor selection (exercises the exact same BeginTravel path as clicking a Slate button). */
    UFUNCTION(BlueprintCallable, Category="Lift")
    bool TriggerFloorTravelByStopId(const FString& TargetStopId, ACharacter* OptionalPassenger = nullptr);

    UFUNCTION(BlueprintPure, Category="Lift")
    bool IsTravelInProgress() const { return bTravelInProgress; }

    UFUNCTION(BlueprintPure, Category="Lift")
    FString GetLastTravelStatus() const { return LastTravelStatus; }

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    UPROPERTY(VisibleAnywhere)
    UStaticMeshComponent* PanelMesh;

    UPROPERTY(VisibleAnywhere)
    UBoxComponent* CabinVolume;

    UPROPERTY(VisibleAnywhere)
    UBoxComponent* ApproachVolume;

    bool bPlayerInside = false;
    bool bTravelInProgress = false;
    int32 PendingPollAttempts = 0;
    FString LastTravelStatus = TEXT("idle");

    TWeakObjectPtr<ACharacter> ActivePassenger;
    FLiftDestination PendingDest;
    FTimerHandle TravelTimerHandle;
    FTimerHandle DoorCloseTimerHandle;

    TSharedPtr<SWidget> HintWidget;
    TSharedPtr<SWidget> MenuWidget;

    UFUNCTION()
    void OnPlayerEnter(UPrimitiveComponent* Overlapped, AActor* Other,
                       UPrimitiveComponent* OtherComp, int32 OtherBodyIndex,
                       bool bFromSweep, const FHitResult& Hit);

    UFUNCTION()
    void OnPlayerExit(UPrimitiveComponent* Overlapped, AActor* Other,
                      UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

    UFUNCTION()
    void OnApproachEnter(UPrimitiveComponent* Overlapped, AActor* Other,
                         UPrimitiveComponent* OtherComp, int32 OtherBodyIndex,
                         bool bFromSweep, const FHitResult& Hit);

    UFUNCTION()
    void OnApproachExit(UPrimitiveComponent* Overlapped, AActor* Other,
                        UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

    UFUNCTION()
    void OnInteractPressed();

    void ShowHint();
    void HideHint();
    void ShowMenu();
    void HideMenu();
    void BeginTravel(const FLiftDestination& Dest);
    void TravelToLevel(FString Path);
    void PollSeamlessTravel();
    void AbortSeamlessTravel(const FString& Reason);
    bool ValidateSafeLanding(const FVector& DesiredLoc, ACharacter* Ch, const ALiftInsidePanel* DestPanel, FVector& OutSafeLoc, FString& OutReason) const;
};
