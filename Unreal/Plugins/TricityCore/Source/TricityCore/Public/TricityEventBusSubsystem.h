#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TricityCoreTypes.h"
#include "TricityEventBusSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnTricityGameplayEvent, const FTricityGameplayEventPayload&, Payload);

/** Decoupled event dispatch preventing concrete dependencies between Inventory, Map, Phone, UI, and Audio. */
UCLASS()
class TRICITYCORE_API UTricityEventBusSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Tricity|Events")
	void BroadcastEvent(const FTricityGameplayEventPayload& Payload) { OnGameplayEvent.Broadcast(Payload); }

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Events")
	FOnTricityGameplayEvent OnGameplayEvent;
};
