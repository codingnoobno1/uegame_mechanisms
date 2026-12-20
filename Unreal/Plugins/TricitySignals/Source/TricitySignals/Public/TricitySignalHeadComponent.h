#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TricitySignalTypes.h"
#include "TricitySignalHeadComponent.generated.h"

class ATricityJunctionTrafficController;
class UPrimitiveComponent;

UCLASS(ClassGroup=(Tricity), meta=(BlueprintSpawnableComponent))
class TRICITYSIGNALS_API UTricitySignalHeadComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UTricitySignalHeadComponent();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Signals") FName SignalGroupId;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Signals") TObjectPtr<ATricityJunctionTrafficController> Controller;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Signals") TArray<TObjectPtr<UPrimitiveComponent>> VisualPrimitives;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Signals") int32 AspectCustomDataIndex = 0;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Signals") bool bAutoFindController = true;

    UFUNCTION(BlueprintCallable, Category="Signals") void RefreshVisuals();
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="Signals") ETricitySignalAspect GetAspect() const;

protected:
    virtual void BeginPlay() override;

private:
    UFUNCTION() void HandleSignalChanged(const FTricitySignalRuntimeState& State);
};
