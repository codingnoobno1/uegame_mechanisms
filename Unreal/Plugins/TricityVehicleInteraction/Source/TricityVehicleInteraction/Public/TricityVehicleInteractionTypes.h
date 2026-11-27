// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Net/Serialization/FastArraySerializer.h"
#include "TricityVehicleInteractionTypes.generated.h"

class ACharacter;
class UAnimMontage;
class UAnimSequence;
class UCurveFloat;
class UTricityVehicleInteractionComponent;

DECLARE_LOG_CATEGORY_EXTERN(LogTricityVehicleInteract, Log, All);

UENUM(BlueprintType)
enum class ETricityDriveHandedness : uint8
{
	RightHandDrive UMETA(DisplayName = "Right-Hand Drive (India / Tricity)"),
	LeftHandDrive  UMETA(DisplayName = "Left-Hand Drive (US / City Sample)")
};

UENUM(BlueprintType)
enum class ETricitySeatRole : uint8
{
	Driver         UMETA(DisplayName = "Driver"),
	FrontPassenger UMETA(DisplayName = "Front Passenger"),
	RearPassenger  UMETA(DisplayName = "Rear Passenger")
};

UENUM(BlueprintType)
enum class ETricityVehicleSide : uint8
{
	Left  UMETA(DisplayName = "Left (-Y)"),
	Right UMETA(DisplayName = "Right (+Y)"),
	Rear  UMETA(DisplayName = "Rear (-X)")
};

UENUM(BlueprintType)
enum class ETricityDoorState : uint8
{
	Closed   UMETA(DisplayName = "Closed"),
	Opening  UMETA(DisplayName = "Opening"),
	Open     UMETA(DisplayName = "Open"),
	Closing  UMETA(DisplayName = "Closing"),
	Detached UMETA(DisplayName = "Detached")
};

UENUM(BlueprintType)
enum class ETricityDoorCommand : uint8
{
	Open  UMETA(DisplayName = "Open"),
	Close UMETA(DisplayName = "Close"),
	Latch UMETA(DisplayName = "Latch")
};

UENUM(BlueprintType)
enum class ETricitySeatPhase : uint8
{
	Empty               UMETA(DisplayName = "Empty"),
	ReservedApproaching UMETA(DisplayName = "Reserved Approaching"),
	Entering            UMETA(DisplayName = "Entering"),
	Seated              UMETA(DisplayName = "Seated"),
	Shuffling           UMETA(DisplayName = "Shuffling Seat"),
	Exiting             UMETA(DisplayName = "Exiting")
};

UENUM(BlueprintType)
enum class ETricityVehicleInteractState : uint8
{
	OnFoot               UMETA(DisplayName = "On Foot"),
	ValidatingEntry      UMETA(DisplayName = "Validating Entry"),
	ApproachingDoor      UMETA(DisplayName = "Approaching Door"),
	OpeningDoor          UMETA(DisplayName = "Opening Door"),
	EnteringSeat         UMETA(DisplayName = "Entering Seat"),
	ClosingDoor          UMETA(DisplayName = "Closing Door"),
	Seated               UMETA(DisplayName = "Seated"),
	ShiftingSeat         UMETA(DisplayName = "Shifting Seat"),
	OpeningDoorForExit   UMETA(DisplayName = "Opening Door For Exit"),
	ExitingSeat          UMETA(DisplayName = "Exiting Seat"),
	ClosingDoorAfterExit UMETA(DisplayName = "Closing Door After Exit"),
	AbortingEntry        UMETA(DisplayName = "Aborting Entry"),
	EmergencyBailout     UMETA(DisplayName = "Emergency Bailout")
};

UENUM(BlueprintType)
enum class ETricityHandSlot : uint8
{
	Left  UMETA(DisplayName = "Left Hand"),
	Right UMETA(DisplayName = "Right Hand"),
	Both  UMETA(DisplayName = "Both Hands")
};

UENUM(BlueprintType)
enum class ETricityHandIKTarget : uint8
{
	None           UMETA(DisplayName = "None"),
	ExteriorHandle UMETA(DisplayName = "Exterior Door Handle"),
	InteriorHandle UMETA(DisplayName = "Interior Door Handle"),
	SteeringWheel  UMETA(DisplayName = "Steering Wheel"),
	GearShifter    UMETA(DisplayName = "Gear Shifter")
};

UENUM(BlueprintType)
enum class ETricityVehicleEntryRejectReason : uint8
{
	None               UMETA(DisplayName = "Accepted"),
	NoSeatProfile      UMETA(DisplayName = "Missing Seat Profile"),
	InvalidCharacter   UMETA(DisplayName = "Invalid Character"),
	AlreadyOccupied    UMETA(DisplayName = "Vehicle Full"),
	AlreadyInVehicle   UMETA(DisplayName = "Character Already In Vehicle"),
	MovingTooFast      UMETA(DisplayName = "Vehicle Moving Too Fast"),
	AllDoorsBlocked    UMETA(DisplayName = "All Doors Blocked"),
	AllExitsBlocked    UMETA(DisplayName = "All Exits Blocked"),
	OutOfRange         UMETA(DisplayName = "Out Of Range"),
	NotAuthority       UMETA(DisplayName = "Not Authoritative")
};

USTRUCT(BlueprintType)
struct TRICITYVEHICLEINTERACTION_API FTricityDoorConfig
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Door")
	FName DoorId = TEXT("FR");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Door")
	FName HingeBoneName = TEXT("door_fr");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Door")
	ETricityVehicleSide Side = ETricityVehicleSide::Right;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Door")
	float ClosedAngleDeg = 0.0f;

	/** Magnitude in degrees (signed automatically by Side: Right = +Yaw, Left = -Yaw). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Door")
	float MaxOpenAngleDeg = 65.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Door")
	float MinUsableOpenAngleDeg = 45.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Door")
	float DoorLengthCm = 105.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Door")
	float DoorHeightCm = 80.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Door")
	float DefaultOpenDurationSec = 0.45f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Door")
	float DefaultCloseDurationSec = 0.35f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Door")
	TObjectPtr<UCurveFloat> OpenSwingCurve = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Door")
	TObjectPtr<UCurveFloat> CloseSwingCurve = nullptr;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Door")
	FName ExteriorHandleSocket = TEXT("DoorHandle_Out_FR");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Door")
	FName InteriorHandleSocket = TEXT("DoorHandle_In_FR");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Door")
	FTransform FallbackExteriorHandleLocal = FTransform(FVector(-30.0, 104.0, 78.0));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Door")
	FTransform FallbackInteriorHandleLocal = FTransform(FVector(-25.0, 88.0, 72.0));
};

USTRUCT(BlueprintType)
struct TRICITYVEHICLEINTERACTION_API FTricitySeatDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Seat")
	FName SeatId = TEXT("FR");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Seat")
	ETricitySeatRole Role = ETricitySeatRole::Driver;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Seat")
	ETricityVehicleSide Side = ETricityVehicleSide::Right;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Seat")
	FName DoorId = TEXT("FR");

	/** Opposite seat on the same row used for cabin slide-across when primary door is blocked. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Seat")
	FName PairedShuffleSeatId = TEXT("FL");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Seat")
	FName ApproachSocket = TEXT("DoorApproach_FR");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Seat")
	FName SeatSocket = TEXT("Seat_FR");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Seat")
	FName ExitSocket = TEXT("DoorExit_FR");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Seat")
	FName InteriorCameraSocket = TEXT("Camera_Interior_FR");

	/** Fallback component-space transforms used when the vehicle SkeletalMesh has no authored sockets. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Seat|Fallback")
	FTransform FallbackApproachLocal = FTransform(FRotator(0.0, -90.0, 0.0), FVector(-5.0, 145.0, 0.0));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Seat|Fallback")
	FTransform FallbackSeatLocal = FTransform(FRotator::ZeroRotator, FVector(-15.0, 42.0, 36.0));

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Seat|Fallback")
	FTransform FallbackExitLocal = FTransform(FRotator::ZeroRotator, FVector(-10.0, 155.0, 0.0));

	/** Per-character-proportion seat tweak (e.g., slight Quinn bolster adjustment). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Seat")
	FVector QuinnSeatOffsetCm = FVector(2.5, 0.0, 1.5);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Seat|Animation")
	TSoftObjectPtr<UAnimMontage> EnterMontage;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Seat|Animation")
	TSoftObjectPtr<UAnimMontage> ExitMontage;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Seat|Animation")
	TSoftObjectPtr<UAnimMontage> ShuffleAcrossMontage;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Seat|Animation")
	TSoftObjectPtr<UAnimSequence> SeatedIdleAnim;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Seat|Animation")
	bool bMirrorMontages = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Vehicle|Seat|Animation")
	bool bUsesSteeringWheelIK = true;
};

/**
 * Runtime IK & procedural driving telemetry consumed by Character AnimBP / CR_TricityVehicleIK.
 */
USTRUCT(BlueprintType)
struct TRICITYVEHICLEINTERACTION_API FTricityVehicleHandIKState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|IK")
	bool bIsInVehicleOrTransition = false;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|IK")
	bool bDisableGroundFootIK = false;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|IK")
	bool bUseSteeringWheelIK = false;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|IK")
	float LeftHandIKAlpha = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|IK")
	FTransform LeftHandTargetWorld = FTransform::Identity;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|IK")
	float RightHandIKAlpha = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|IK")
	FTransform RightHandTargetWorld = FTransform::Identity;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|IK")
	float SteeringNormalized = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|IK")
	float LateralGSpineRollDeg = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|IK")
	float HeadLookIntoTurnYawDeg = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|IK")
	ETricityHandIKTarget ActiveLeftTargetType = ETricityHandIKTarget::None;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|IK")
	ETricityHandIKTarget ActiveRightTargetType = ETricityHandIKTarget::None;
};

// ============================================================================
// Delta-Replicated FastArray State (Compatible with TricityNetworking)
// ============================================================================

USTRUCT(BlueprintType)
struct TRICITYVEHICLEINTERACTION_API FTricityVehicleSeatRepItem : public FFastArraySerializerItem
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|Net")
	uint8 SeatIndex = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|Net")
	TObjectPtr<ACharacter> Occupant = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|Net")
	FString OccupantPlayerId;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|Net")
	ETricitySeatPhase Phase = ETricitySeatPhase::Empty;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|Net")
	float ServerPhaseStartTime = 0.0f;

	/** 0 = normal, 1 = mirrored, 2 = shuffle-across */
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|Net")
	uint8 MontageVariant = 0;
};

USTRUCT()
struct TRICITYVEHICLEINTERACTION_API FTricityVehicleSeatRepArray : public FFastArraySerializer
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FTricityVehicleSeatRepItem> Items;

	UPROPERTY(NotReplicated)
	TWeakObjectPtr<UTricityVehicleInteractionComponent> OwnerComponent;

	void PostReplicatedAdd(const TArrayView<int32> AddedIndices, int32 FinalSize);
	void PostReplicatedChange(const TArrayView<int32> ChangedIndices, int32 FinalSize);
	void PreReplicatedRemove(const TArrayView<int32> RemovedIndices, int32 FinalSize);

	bool NetDeltaSerialize(FNetDeltaSerializeInfo& DeltaParms)
	{
		return FFastArraySerializer::FastArrayDeltaSerialize<FTricityVehicleSeatRepItem, FTricityVehicleSeatRepArray>(Items, DeltaParms, *this);
	}
};

template <>
struct TStructOpsTypeTraits<FTricityVehicleSeatRepArray> : public TStructOpsTypeTraitsBase2<FTricityVehicleSeatRepArray>
{
	enum
	{
		WithNetDeltaSerializer = true
	};
};

USTRUCT(BlueprintType)
struct TRICITYVEHICLEINTERACTION_API FTricityDoorRepItem : public FFastArraySerializerItem
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|Net")
	uint8 DoorIndex = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|Net")
	ETricityDoorState State = ETricityDoorState::Closed;

	/** Quantized max swing angle in degrees (0..90) computed from blocked-door sweep. */
	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|Net")
	uint8 ClampedMaxAngleDeg = 65;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Vehicle|Net")
	float TransitionDurationSec = 0.45f;
};

USTRUCT()
struct TRICITYVEHICLEINTERACTION_API FTricityDoorRepArray : public FFastArraySerializer
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FTricityDoorRepItem> Items;

	UPROPERTY(NotReplicated)
	TWeakObjectPtr<UTricityVehicleInteractionComponent> OwnerComponent;

	void PostReplicatedAdd(const TArrayView<int32> AddedIndices, int32 FinalSize);
	void PostReplicatedChange(const TArrayView<int32> ChangedIndices, int32 FinalSize);

	bool NetDeltaSerialize(FNetDeltaSerializeInfo& DeltaParms)
	{
		return FFastArraySerializer::FastArrayDeltaSerialize<FTricityDoorRepItem, FTricityDoorRepArray>(Items, DeltaParms, *this);
	}
};

template <>
struct TStructOpsTypeTraits<FTricityDoorRepArray> : public TStructOpsTypeTraitsBase2<FTricityDoorRepArray>
{
	enum
	{
		WithNetDeltaSerializer = true
	};
};
