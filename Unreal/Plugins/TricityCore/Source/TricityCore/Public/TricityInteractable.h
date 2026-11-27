#pragma once
#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "TricityInteractable.generated.h"

UINTERFACE(MinimalAPI, Blueprintable)
class UTricityInteractable : public UInterface
{
	GENERATED_BODY()
};

class TRICITYCORE_API ITricityInteractable
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Tricity|Interaction")
	FText GetInteractionPrompt(AActor* Interactor) const;

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Tricity|Interaction")
	bool CanInteract(AActor* Interactor) const;

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Tricity|Interaction")
	void ExecuteInteraction(AActor* Interactor);
};
