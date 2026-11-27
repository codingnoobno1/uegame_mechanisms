#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Widgets/SWidget.h"
#include "LiftInsidePanel.generated.h"

USTRUCT(BlueprintType)
struct FLiftDestination
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    FString DisplayName;

    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    FString LevelPath;

    UPROPERTY(EditAnywhere, BlueprintReadWrite)
    FString FloorLabel;
};

UCLASS()
class AMITYHORROR_API ALiftInsidePanel : public AActor
{
    GENERATED_BODY()

public:
    ALiftInsidePanel();

    UPROPERTY(EditAnywhere, Category="Lift")
    TArray<FLiftDestination> Destinations;

    UPROPERTY(EditAnywhere, Category="Lift")
    float FadeDuration = 1.2f;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
    UPROPERTY(VisibleAnywhere)
    UStaticMeshComponent* PanelMesh;

    UPROPERTY(VisibleAnywhere)
    UBoxComponent* CabinVolume;

    bool bPlayerInside = false;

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
    void OnInteractPressed();

    void ShowHint();
    void HideHint();
    void ShowMenu();
    void HideMenu();
    void TravelToLevel(FString Path);
};
