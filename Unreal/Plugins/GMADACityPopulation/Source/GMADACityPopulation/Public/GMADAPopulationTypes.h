#pragma once

#include "CoreMinimal.h"
#include "GMADAPopulationTypes.generated.h"

/** The four GTA population budgets. This plugin admits only the first two, and only as a decision. */
UENUM()
enum class EGMADAPopulationKind : uint8
{
	AmbientWalker,
	Scenario,
	Driving,
	Parked
};

/** One group inside a two-hour schedule line. Percents on a line must sum to 100. */
USTRUCT(BlueprintType)
struct GMADACITYPOPULATION_API FGMADAPopulationGroupWeight
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FName GroupId;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	int32 Percent = 0;
};

/**
 * One two-hour slot for one zone.
 * HourSlot 0 is 00:00-02:00. Weekday and weekend are separate lines, as in popcycle.dat.
 */
USTRUCT(BlueprintType)
struct GMADACITYPOPULATION_API FGMADAPopulationSchedule
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FName ZoneId;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	int32 HourSlot = 0;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	bool bWeekend = false;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	int32 MaxAmbient = 0;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	int32 MaxScenario = 0;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	int32 MaxDriving = 0;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	int32 MaxParked = 0;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	TArray<FGMADAPopulationGroupWeight> PedGroups;
};

/** An authored place a person may occupy. Walking traffic is not placed from this record. */
USTRUCT(BlueprintType)
struct GMADACITYPOPULATION_API FGMADAScenarioPoint
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FName PointId;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FName ZoneId;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FName GroupId;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FVector PositionCm = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	float HeadingDegrees = 0.f;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	int32 Probability = 0;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	int32 HourStart = 0;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	int32 HourEnd = 24;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	float StaySeconds = 0.f;
};

/** Player focus used to decide which points are ahead of travel. */
USTRUCT(BlueprintType)
struct GMADACITYPOPULATION_API FGMADAPopulationFocus
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FVector PositionCm = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FVector VelocityCmPerSecond = FVector::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	int32 Hour = 12;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	bool bWeekend = false;
};

/** Result of one admission. A true placement still does not spawn an actor. */
USTRUCT(BlueprintType)
struct GMADACITYPOPULATION_API FGMADAPopulationAdmission
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, Category = "GMADA")
	bool bAdmitted = false;

	UPROPERTY(VisibleAnywhere, Category = "GMADA")
	bool bPlacementReady = false;

	UPROPERTY(VisibleAnywhere, Category = "GMADA")
	EGMADAPopulationKind Kind = EGMADAPopulationKind::AmbientWalker;

	UPROPERTY(VisibleAnywhere, Category = "GMADA")
	FName GroupId;

	UPROPERTY(VisibleAnywhere, Category = "GMADA")
	int32 ScenarioPointIndex = INDEX_NONE;

	UPROPERTY(VisibleAnywhere, Category = "GMADA")
	int32 AmbientCap = 0;

	UPROPERTY(VisibleAnywhere, Category = "GMADA")
	int32 ScenarioCap = 0;

	UPROPERTY(VisibleAnywhere, Category = "GMADA")
	int32 DrivingCap = 0;

	UPROPERTY(VisibleAnywhere, Category = "GMADA")
	int32 ParkedCap = 0;

	UPROPERTY(VisibleAnywhere, Category = "GMADA")
	FName Rejection;
};
