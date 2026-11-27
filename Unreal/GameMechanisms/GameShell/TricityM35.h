// Tricity M35 (minimum viable connected open world): destination arrival zone.
//
// ATricityArrivalZone sits on the destination arrival pad. At BeginPlay it (optionally) selects its destination in the existing
// GPS (UTricityMapDataSubsystem::SelectDestinationById, the same call as the TricitySelectDest console command), tracks the local
// player's travelled distance and trip time, and declares ARRIVAL once the player's pawn is inside the zone and below the arrival
// speed for HoldSeconds. Logs machine-readable lines ([TricityArrival] ...) for the route validation and shows an on-screen message.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameFramework/GameModeBase.h"
#include "TricityM35.generated.h"

class UBoxComponent;

UCLASS()
class AMITYHORROR_API ATricityArrivalZone : public AActor
{
	GENERATED_BODY()

public:
	ATricityArrivalZone();

	/** GPS destination id from corridor_nav_graph_v3.json (e.g. DEST_SUKHNA_PARKING). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|M35") FName DestinationId = TEXT("DEST_SUKHNA_PARKING");
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|M35") FString DisplayName = TEXT("Sukhna Lake");
	/** Select the destination in the GPS automatically when the player spawns (players can still change it with TricitySelectDest). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|M35") bool bAutoSelectDestination = true;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|M35") FVector ZoneExtentCm = FVector(1500.f, 1000.f, 400.f);
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|M35") float ArrivalSpeedKph = 3.f;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|M35") float HoldSeconds = 1.f;
	/** The zone is a trip destination only if the player's first seen position is farther than this (the zone at the spawn end is the origin). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|M35") float MinTripStartDistanceM = 1000.f;

	UPROPERTY(VisibleAnywhere, Category = "Tricity|M35") TObjectPtr<UBoxComponent> Zone;

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(BlueprintPure, Category = "Tricity|M35") bool HasArrived() const { return bArrived; }
	UFUNCTION(BlueprintPure, Category = "Tricity|M35") float GetTravelledMeters() const { return TravelledCm / 100.f; }

private:
	void TrySelectDestination(class APawn* Pawn);

	int32 ArmState = 0;              // 0 = undecided, 1 = destination (armed), -1 = origin (idle)
	bool bDestinationSelected = false;
	bool bArrived = false;
	int32 SelectAttempts = 0;
	float SinceSelectTry = 10.f;
	float SlowInsideSeconds = 0.f;
	double TripStart = -1.0;
	double TravelledCm = 0.0;
	FVector LastPawnLoc = FVector::ZeroVector;
	bool bHaveLast = false;
	float SinceProgressLog = 0.f;
};

/** M35 game mode: picks the PlayerStart whose PlayerStartTag matches -TricityM35Start=<tag> (default Amity82A; e.g. SukhnaLake). */
UCLASS()
class AMITYHORROR_API ATricityM35GameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|M35") FName DefaultStartTag = TEXT("Amity82A");
	/** Vehicle input (hard reference so the cooker packages it); set to /Game/VehicleTemplate/Input/IMC_Default on BP_TricityM35GameMode. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|M35") TObjectPtr<class UInputMappingContext> VehicleInputContext;

	virtual AActor* ChoosePlayerStart_Implementation(AController* Player) override;
	/** The stock vehicle template adds IMC_Default from its own PlayerController BP; with the Tricity controller we add it here. */
	virtual void RestartPlayer(AController* NewPlayer) override;

	ATricityM35GameMode();
	virtual void Tick(float DeltaSeconds) override;

	/** L toggles headlights (2 front spots + 2 red rear lights) on the driven car; the stock template car has none. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|M35") void ToggleHeadlights();
	UFUNCTION(BlueprintPure, Category = "Tricity|M35") bool AreHeadlightsOn() const { return bHeadlightsOn; }

private:
	void EnsureLights(APawn* Pawn);
	UPROPERTY(Transient) TArray<TObjectPtr<class ULocalLightComponent>> CarLights;
	TWeakObjectPtr<APawn> LitPawn;
	bool bHeadlightsOn = false;
};
