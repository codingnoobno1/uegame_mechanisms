// Tricity: get in and out of a Chaos car with the E key (minimal, no animations).
//
// Same player loop as vehicle-ref-research/Drivable_Car: walk up to a car, press E, possess it
// and drive. That project does it with BPI_Interaction::fnInteract on BP_Car_Base, fired from the
// third-person character's Interaction overlap. Its demo map says "Approach the car and press E to enter".
// Those Blueprints are a UE 4.22 PhysX sample, so this subsystem does the same possess / hide /
// restore on every Chaos wheeled vehicle already in this project.
//
// * On foot, E within reach of a car (default 1.5 m from its body) possesses the car. The on-foot
//   character is hidden and parked; the same actor comes back when you get out. A car held by AI
//   or traffic is released first. A car another player is driving is left alone.
// * In the car, E below 10 km/h puts the character beside the driver door (right-hand side first,
//   because Indian cars are right-hand drive; then left, rear, front, roof) and parks the car.
// * In maps whose GameMode lives under /Game/Tricity_UT/ (the lab maps), a player who starts in a car
//   is moved out beside it, so the session starts on foot.
//
// Standalone and separate from Plugins/TricityVehicleInteraction (another agent's richer system,
// which is not wired to any key or pawn yet). Switches:
//   -NoTricityEnterExit           do not create this subsystem
//   -TricityStartInCar            keep the lab's start-in-car behaviour
//   -TricityStartOnFoot           force the on-foot start even under -TricityDriveTest
//   tricity.EnterExit.Enable 0/1, tricity.EnterExit.Range <cm>, tricity.EnterExit.MaxExitKph <kph>

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricityVehicleEnterExit.generated.h"

class AWheeledVehiclePawn;
class ATricityAmbientCar;
class ACharacter;
class APawn;
class APlayerController;
class UInputAction;
class UInputMappingContext;
class UEnhancedInputComponent;
class SWidget;

UCLASS()
class AMITYHORROR_API UTricityVehicleEnterExitSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual void Deinitialize() override;

	/** What the E key does: get out when in a car, otherwise get into the nearest car in reach. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle")
	void Interact();

	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle")
	bool EnterNearestVehicle();

	/** bForce ignores the speed limit (used for the on-foot start). */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle")
	bool ExitVehicle(bool bForce = false);

	/** The car the player is in, or the last car they drove. */
	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle")
	AWheeledVehiclePawn* GetVehicle() const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle")
	bool IsOnFoot() const;

	/** "entered", "exited", "too_fast", "no_vehicle_in_range", "no_exit_space", ... (for tests and logs) */
	const FString& GetLastResult() const { return LastResult; }
	int32 GetInteractCount() const { return InteractCount; }

	/** Skip the lab's auto "start on foot" eject (loads that restore you inside a car). */
	void SuppressStartOnFoot();

private:
	APlayerController* GetPC() const;
	void SetupInput(APlayerController* PC);
	/** Keeps exactly one movement mapping context active: the car's or the walker's. Both map W/A/S/D
	 *  and Space, and Enhanced Input lets the first context consume a key, so they must not overlap. */
	void EnsureMappingContexts(APlayerController* PC);
	void CollectWalkerContexts(APawn* InWalker);
	UClass* ResolveWalkerClass() const;
	AWheeledVehiclePawn* FindVehicleInRange(const APawn* From, float* OutDist = nullptr) const;
	ATricityAmbientCar* FindAmbientInRange(const APawn* From, float* OutDist = nullptr) const;
	bool IsDriveablePawn(const APawn* Pawn) const;
	/** Drivable_Car's CanInteract: a player-occupied car is not enterable. AI and traffic are. */
	void ReleaseAutomatedDriver(AWheeledVehiclePawn* Car) const;
	bool FindExitSpot(AActor* Car, float Radius, float HalfHeight, FVector& Out, FString& OutSide) const;
	void SetPrompt(const FString& Text, double HoldS);
	void UpdatePrompt();
	void CreatePromptWidget();
	bool IsTricityLabWorld() const;
	void Finish(const FString& Result, const FString& Detail = FString());

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> InteractAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> InteractContext;

	UPROPERTY(Transient)
	TObjectPtr<UEnhancedInputComponent> InputComp;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> VehicleContext;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UInputMappingContext>> WalkerContexts;

	/** Set after the first enter/exit; before that the subsystem never touches other mapping contexts. */
	bool bManaged = false;

	TWeakObjectPtr<APlayerController> BoundPC;
	TWeakObjectPtr<AWheeledVehiclePawn> Vehicle;
	TWeakObjectPtr<ACharacter> Walker;

	bool bStartDecided = false;
	bool bStartOnFootPending = false;
	bool bSuppressStartOnFoot = false;
	double Now = 0.0;
	double InVehicleSince = -1.0;
	double LastInteract = -10.0;
	double NextContextCheck = 0.0;
	FString LastResult;
	int32 InteractCount = 0;

	FText PromptText;
	double PromptHoldUntil = 0.0;
	TSharedPtr<SWidget> PromptWidget;
};
