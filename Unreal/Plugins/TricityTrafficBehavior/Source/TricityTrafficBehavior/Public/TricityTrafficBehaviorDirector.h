#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TricityTrafficBehaviorTypes.h"
#include "TricityTrafficBehaviorDirector.generated.h"

class UTricityTrafficVehicleProfile;

UCLASS(BlueprintType)
class TRICITYTRAFFICBEHAVIOR_API ATricityTrafficBehaviorDirector : public AActor
{
    GENERATED_BODY()

public:
    ATricityTrafficBehaviorDirector();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic") FTricityTrafficBehaviorZoneSettings ZoneSettings;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic") TArray<TObjectPtr<UTricityTrafficVehicleProfile>> Profiles;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic") bool bAutoEnableOnBeginPlay = true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Traffic") FName DefaultDestinationLaneId;

    UFUNCTION(BlueprintCallable, Category="Traffic") void ApplyToSubsystem();

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
};