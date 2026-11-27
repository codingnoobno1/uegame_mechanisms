#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TricityProductionUIHost.generated.h"

/**
 * Mounts Tricity's independent Production UI Slate layers into UTricityUIManagerSubsystem on client startup.
 * Completely skipped on Dedicated Server (IsRunningDedicatedServer() == true).
 */
UCLASS()
class TRICITYNETWORK_API UTricityProductionUIHostSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintCallable, Category = "Tricity|UI")
	void OpenMainMenuScreen();

	UFUNCTION(BlueprintCallable, Category = "Tricity|UI")
	void CloseMainMenuScreen();
};
