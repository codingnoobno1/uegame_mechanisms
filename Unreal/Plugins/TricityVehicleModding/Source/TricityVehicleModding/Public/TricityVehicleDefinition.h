#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TricityVehicleDefinition.generated.h"

class AActor;
class APawn;
class UActorComponent;
class UAnimInstance;
class UPhysicsAsset;
class USkeletalMesh;
class UTricityVehicleSeatProfile;

UENUM(BlueprintType)
enum class ETricityVehicleBodyStyle : uint8
{
    Hatchback, Sedan, SUV, Van, Bus, Truck, AutoRickshaw, Motorcycle, Scooter, Custom
};

USTRUCT(BlueprintType)
struct TRICITYVEHICLEMODDING_API FTricityVehicleBoneContract
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Root = TEXT("root");
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName Chassis = TEXT("chassis");
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> WheelBones;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> DoorHingeBones;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName SteeringWheel = TEXT("steering_wheel");
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName GearShifter = TEXT("gear_shifter");
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> OptionalBones;
};

USTRUCT(BlueprintType)
struct TRICITYVEHICLEMODDING_API FTricityVehicleSocketContract
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> SeatSockets;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> DoorApproachSockets;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> ExteriorHandleSockets;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> InteriorHandleSockets;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> CameraSockets;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> ExhaustSockets;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FName> LightSockets;
};

USTRUCT(BlueprintType)
struct TRICITYVEHICLEMODDING_API FTricityVehicleFeatureSpec
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadOnly) FGameplayTag FeatureTag;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TSoftClassPtr<UActorComponent> ComponentClass;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bEnabledByDefault = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bRequired = false;
};

USTRUCT(BlueprintType)
struct TRICITYVEHICLEMODDING_API FTricityVehicleValidationIssue
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly) FName Code;
    UPROPERTY(BlueprintReadOnly) FString Message;
    UPROPERTY(BlueprintReadOnly) bool bError = true;
};

UCLASS(BlueprintType)
class TRICITYVEHICLEMODDING_API UTricityVehicleDefinition : public UPrimaryDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Identity") FName VehicleId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Identity") FText DisplayName;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Identity") int32 SchemaVersion = 1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Identity") ETricityVehicleBodyStyle BodyStyle = ETricityVehicleBodyStyle::Sedan;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Identity") FGameplayTagContainer Tags;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Assets") TSoftObjectPtr<USkeletalMesh> SkeletalMesh;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Assets") TSoftObjectPtr<UPhysicsAsset> PhysicsAsset;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Assets") TSoftClassPtr<UAnimInstance> VehicleAnimClass;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Assets") TSoftClassPtr<APawn> VehiclePawnClass;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Interaction") TSoftObjectPtr<UTricityVehicleSeatProfile> SeatProfile;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Contract") FTricityVehicleBoneContract Bones;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Contract") FTricityVehicleSocketContract Sockets;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Features") TArray<FTricityVehicleFeatureSpec> Features;

    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dimensions", meta=(ClampMin="1")) float WheelbaseCm = 265.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dimensions", meta=(ClampMin="1")) float TrackWidthCm = 155.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dimensions", meta=(ClampMin="1")) float BodyLengthCm = 440.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dimensions", meta=(ClampMin="1")) float BodyWidthCm = 178.0f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Dimensions", meta=(ClampMin="1")) float BodyHeightCm = 148.0f;

    virtual FPrimaryAssetId GetPrimaryAssetId() const override;
    UFUNCTION(BlueprintCallable, Category="Tricity|Vehicle|Modding") TArray<FTricityVehicleValidationIssue> ValidateDefinition(bool bLoadAssets) const;
    UFUNCTION(BlueprintPure, Category="Tricity|Vehicle|Modding") bool IsDefinitionValid() const;
};
