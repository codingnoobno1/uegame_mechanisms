// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricityVehicleInteractionTypes.h"
#include "TricityPersistentVehicleRegistry.generated.h"

class AActor;

UENUM(BlueprintType)
enum class ETricityHeadlightMode : uint8
{
	Off = 0,
	LowBeam = 1,
	HighBeam = 2
};

UENUM(BlueprintType)
enum class ETricityIndicatorMode : uint8
{
	Off = 0,
	Left = 1,
	Right = 2,
	Hazard = 3
};

/**
 * Stable persistent vehicle record shared with Claude's Interior Engine (MODE A in-place & MODE B expanded portals).
 * Guarantees the SAME parked vehicle actor remains visible through ordinary and mapped windows:
 *   - NEVER duplicated for the interior scene
 *   - NEVER destroyed when the player enters a building interior
 *   - Retains exterior World Partition cells via UWorldPartitionStreamingSourceComponent while player is inside
 */
USTRUCT(BlueprintType)
struct TRICITYVEHICLEINTERACTION_API FTricityPersistentVehicleRecord
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|InteriorContract")
	FGuid PersistentVehicleId;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|InteriorContract")
	FName VehicleTagId = NAME_None;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|InteriorContract")
	TWeakObjectPtr<AActor> VehicleActor;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|InteriorContract")
	FTransform ParkedWorldTransform = FTransform::Identity;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|InteriorContract")
	bool bIsParked = true;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|InteriorContract")
	bool bEngineRunning = false;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|InteriorContract")
	ETricityHeadlightMode HeadlightMode = ETricityHeadlightMode::Off;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|InteriorContract")
	ETricityIndicatorMode IndicatorMode = ETricityIndicatorMode::Off;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|InteriorContract")
	float FuelNormalized = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|InteriorContract")
	float HealthNormalized = 1.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|InteriorContract")
	bool bIsDestroyed = false;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|InteriorContract")
	FString OwnerPlayerId;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|InteriorContract")
	FString AssociatedBuildingId;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|InteriorContract")
	FString ParkingPortalId;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|InteriorContract")
	bool bExteriorStreamingRetained = false;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|InteriorContract")
	FName ActiveMissionRetainId = NAME_None;
};

/** Cross-system handoff snapshot for Player Identity, Inventory, Equipment, Interaction, Building Entrance & Mission state. */
USTRUCT(BlueprintType)
struct TRICITYVEHICLEINTERACTION_API FTricityInteriorPlayerHandoff
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "Tricity|InteriorContract")
	FString PlayerId;

	UPROPERTY(BlueprintReadWrite, Category = "Tricity|InteriorContract")
	FString BuildingId;

	UPROPERTY(BlueprintReadWrite, Category = "Tricity|InteriorContract")
	FString EntranceId;

	UPROPERTY(BlueprintReadWrite, Category = "Tricity|InteriorContract")
	FGuid ParkedVehicleId;

	UPROPERTY(BlueprintReadWrite, Category = "Tricity|InteriorContract")
	FName EquippedWeaponId = NAME_None;

	UPROPERTY(BlueprintReadWrite, Category = "Tricity|InteriorContract")
	bool bWeaponHolstered = false;

	UPROPERTY(BlueprintReadWrite, Category = "Tricity|InteriorContract")
	FName ActiveMissionId = NAME_None;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTricityVehicleInteriorRetentionChanged, FGuid, PersistentVehicleId, bool, bRetained);

/**
 * Authoritative World Subsystem tracking stable persistent vehicle identities across exterior driving,
 * MODE A in-place interiors, and MODE B expanded-interior mapped window/entrance portals.
 */
UCLASS()
class TRICITYVEHICLEINTERACTION_API UTricityPersistentVehicleRegistrySubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|InteriorContract")
	FGuid RegisterVehicleActor(AActor* VehicleActor, FName PreferredTagId = NAME_None, const FString& OwnerPlayerId = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|InteriorContract")
	void UnregisterVehicle(FGuid PersistentVehicleId);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|InteriorContract")
	void UpdateVehicleRuntimeState(
		FGuid PersistentVehicleId,
		const FTransform& WorldTransform,
		bool bParked,
		bool bEngineRunning,
		ETricityHeadlightMode Headlights,
		ETricityIndicatorMode Indicators,
		float Fuel01,
		float Health01,
		bool bDestroyed);

	/**
	 * Called when a player enters a MODE A or MODE B building interior:
	 * retains the player's parked exterior vehicle without duplicating or destroying it,
	 * and activates exterior streaming retention for Claude's ATricityExteriorStreamingSource / World Partition.
	 */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|InteriorContract")
	bool NotifyPlayerEnteredBuildingInterior(const FTricityInteriorPlayerHandoff& Handoff);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Vehicle|InteriorContract")
	bool NotifyPlayerExitedBuildingInterior(const FString& PlayerId, const FString& BuildingId);

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|InteriorContract")
	bool FindVehicleRecordById(FGuid PersistentVehicleId, FTricityPersistentVehicleRecord& OutRecord) const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|InteriorContract")
	bool FindVehicleRecordForActor(const AActor* VehicleActor, FTricityPersistentVehicleRecord& OutRecord) const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|InteriorContract")
	TArray<FTricityPersistentVehicleRecord> GetAllPersistentVehicles() const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Vehicle|InteriorContract")
	int32 GetRetainedExteriorVehicleCount() const;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Vehicle|InteriorContract")
	FOnTricityVehicleInteriorRetentionChanged OnVehicleRetentionChanged;

private:
	void ApplyExteriorRetentionToVehicle(FTricityPersistentVehicleRecord& Record, bool bRetain, const FString& BuildingId);

	TMap<FGuid, FTricityPersistentVehicleRecord> RecordsById;
	TMap<FString, FTricityInteriorPlayerHandoff> ActiveInteriorHandoffsByPlayer;
};
