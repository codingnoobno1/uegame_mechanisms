#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricityTaxiTypes.h"
#include "TricityTaxiMissionSubsystem.generated.h"

class UTricityTaxiStopComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FTricityTaxiMissionChanged, const FTricityTaxiMissionSnapshot&, Snapshot, const FTricityTaxiRoute&, ActiveRoute);

/** World-local taxi mission flow, routed over the registered Tricity Mobility road graph. */
UCLASS(BlueprintType)
class TRICITYTAXI_API UTricityTaxiMissionSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	UPROPERTY(BlueprintAssignable, Category="Taxi|Mission") FTricityTaxiMissionChanged OnMissionChanged;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Taxi|Fare") FTricityTaxiFareSettings FareSettings;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Taxi|Routing", meta=(ClampMin="1")) float MaximumStopToRoadDistanceMetres = 80.0f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Taxi|Routing", meta=(ClampMin="1")) int32 MaximumVisitedLanes = 12000;

	UFUNCTION(BlueprintCallable, Category="Taxi|Mission") bool StartMission(AActor* TaxiVehicle, UTricityTaxiStopComponent* Pickup, UTricityTaxiStopComponent* Destination, FString& OutError);
	UFUNCTION(BlueprintCallable, Category="Taxi|Mission") bool ConfirmStop(FString& OutError);
	UFUNCTION(BlueprintCallable, Category="Taxi|Mission") void CancelMission(FName Reason = TEXT("cancelled"));
	UFUNCTION(BlueprintPure, Category="Taxi|Mission") FTricityTaxiMissionSnapshot GetMissionSnapshot() const { return Snapshot; }
	UFUNCTION(BlueprintPure, Category="Taxi|Mission") FTricityTaxiRoute GetActiveRoute() const { return ActiveRoute; }
	UFUNCTION(BlueprintPure, Category="Taxi|Mission") bool IsMissionActive() const;

	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override;
	virtual void Deinitialize() override;

private:
	bool BuildRoute(const FVector& From, const FVector& To, FTricityTaxiRoute& OutRoute, FString& OutError) const;
	void SetState(ETricityTaxiMissionState NewState, const FString& ResultCode = FString());
	void Publish();
	float CalculateFare(bool bFinal) const;
	void NotifyVehicleRoute();
	void NotifyPassenger(bool bOnboard);

	UPROPERTY(Transient) TObjectPtr<AActor> TaxiVehicle;
	UPROPERTY(Transient) TObjectPtr<UTricityTaxiStopComponent> PickupStop;
	UPROPERTY(Transient) TObjectPtr<UTricityTaxiStopComponent> DestinationStop;
	UPROPERTY(Transient) FTricityTaxiMissionSnapshot Snapshot;
	UPROPERTY(Transient) FTricityTaxiRoute ActiveRoute;
	UPROPERTY(Transient) FTricityTaxiRoute PassengerRoute;
	double MissionElapsedSeconds = 0.0;
	double PassengerElapsedSeconds = 0.0;
	int32 LastPublishedElapsedSecond = -1;
	bool bPassengerOnboard = false;
};

