#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TricityInteractable.h"
#include "TricityWorldPickup.generated.h"

class UStaticMeshComponent;
class USphereComponent;
class UTricityInventoryComponent;

/** Authoritative world pickup actor with atomic single-claim protection against multiplayer duplication. */
UCLASS(BlueprintType, Blueprintable)
class TRICITYINVENTORY_API ATricityWorldPickup : public AActor, public ITricityInteractable
{
	GENERATED_BODY()

public:
	ATricityWorldPickup();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "Tricity|Pickup")
	FName ItemId = TEXT("item.drink.water_bottle");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "Tricity|Pickup")
	int32 Quantity = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Replicated, Category = "Tricity|Pickup")
	FString DisplayLabel = TEXT("Water Bottle");

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, ReplicatedUsing = OnRep_Claimed, Category = "Tricity|Pickup")
	bool bClaimed = false;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Pickup")
	TObjectPtr<USphereComponent> TriggerSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Pickup")
	TObjectPtr<UStaticMeshComponent> VisualMesh;

	/** Server-only atomic claim + insert into Collector's inventory. Prevents two players collecting the same pickup. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Pickup")
	bool ServerTryCollect(AActor* Collector, const FString& TxNonce = TEXT(""));

	// ITricityInteractable
	virtual FText GetInteractionPrompt_Implementation(AActor* Interactor) const override;
	virtual bool CanInteract_Implementation(AActor* Interactor) const override;
	virtual void ExecuteInteraction_Implementation(AActor* Interactor) override;

protected:
	UFUNCTION()
	void OnRep_Claimed();
};
