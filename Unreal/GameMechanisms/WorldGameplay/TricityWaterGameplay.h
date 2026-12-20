#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PhysicsVolume.h"
#include "TricityWaterGameplay.generated.h"

class ATricityWaterV2Controller;
class UTricityWaterV3BuoyancyComponent;
class UPrimitiveComponent;
class UBoxComponent;
class UChaosWheeledVehicleMovementComponent;

UENUM(BlueprintType)
enum class ETricityPersonWaterState : uint8 { Dry, Wading, Swimming, Submerged, OutOfBreath };
UENUM(BlueprintType)
enum class ETricityCarWaterState : uint8 { Dry, Wading, Floating, Submerged };
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTricityPersonWaterChanged,ETricityPersonWaterState,State);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTricityCarWaterChanged,ETricityCarWaterState,State);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTricityWaterEngineFlooded);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FTricityWaterDrowningRequest,float,Damage);

/** Box-backed physics volume for the isolated basin. No production registration or world scanning. */
UCLASS()
class AMITYHORROR_API ATricityWaterGameplayVolume : public APhysicsVolume
{
    GENERATED_BODY()
public:
    ATricityWaterGameplayVolume(const FObjectInitializer& ObjectInitializer);
    virtual void OnConstruction(const FTransform& Transform) override;
    bool ContainsWaterPoint(FVector Point,float SphereRadius=0) const;
    virtual bool IsOverlapInVolume(const USceneComponent& Component) const override;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="WaterGameplay") TObjectPtr<UBoxComponent> BasinBox;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="WaterGameplay") TObjectPtr<ATricityWaterV2Controller> WaterBody;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="WaterGameplay",meta=(ClampMin="100",ClampMax="10000")) float TestDepthCm=500;
    UFUNCTION(BlueprintCallable,Category="WaterGameplay") void SyncBounds();
};

/** Accurate capsule immersion for our explicitly bound height field, not an empty volume brush trace. */
UCLASS()
class AMITYHORROR_API UTricityWaterCharacterMovement : public UCharacterMovementComponent
{
    GENERATED_BODY()
public:
    virtual float ImmersionDepth() const override;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="WaterGameplay") TObjectPtr<ATricityWaterV2Controller> WaterBody;
};

/** Native opt-in character prototype. Skin/animations/input integration belong to a private child BP. */
UCLASS()
class AMITYHORROR_API ATricityWaterGameplayCharacter : public ACharacter
{
    GENERATED_BODY()
public:
    ATricityWaterGameplayCharacter(const FObjectInitializer& ObjectInitializer);
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="WaterGameplay") TObjectPtr<ATricityWaterV2Controller> WaterBody;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="WaterGameplay",meta=(ClampMin="5",ClampMax="300")) float BreathCapacitySeconds=45;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="WaterGameplay") float DrowningDamagePerSecond=10;
    /** Delegates only by default; integrating damage/death requires the existing health owner. */
    UPROPERTY(BlueprintAssignable,Category="WaterGameplay") FTricityWaterDrowningRequest OnDrowningDamageRequested;
    UPROPERTY(BlueprintAssignable,Category="WaterGameplay") FTricityPersonWaterChanged OnWaterStateChanged;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="WaterGameplay") ETricityPersonWaterState WaterState=ETricityPersonWaterState::Dry;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="WaterGameplay") float BreathRemainingSeconds=45;
    UFUNCTION(BlueprintCallable,Category="WaterGameplay") void SetWaterMoveInput(FVector2D ForwardRight,float SwimVertical);
    UFUNCTION(BlueprintPure,Category="WaterGameplay") static ETricityPersonWaterState ClassifyPersonWater(float FeetDepthCm,float HeadDepthCm,bool bSwimming,float BreathSeconds);
private:
    FVector2D MoveInput=FVector2D::ZeroVector;
    float VerticalInput=0;
    float DamageClock=0;
    float RippleClock=0;
    bool bHeadUnder=false;
    float OriginalWalkSpeed=0;
    bool bOwnWadeSpeed=false;
};

/** Explicitly attached to a test Chaos car. Never discovers or modifies production vehicles. */
UCLASS(ClassGroup=(Tricity),meta=(BlueprintSpawnableComponent))
class AMITYHORROR_API UTricityVehicleWaterGameplayComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UTricityVehicleWaterGameplayComponent();
    virtual void BeginPlay() override;
    virtual void TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* Function) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="WaterGameplay") TObjectPtr<ATricityWaterV2Controller> WaterBody;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="WaterGameplay") TObjectPtr<UPrimitiveComponent> VehicleBody;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="WaterGameplay") TObjectPtr<UTricityWaterV3BuoyancyComponent> Buoyancy;
    /** Explicit opt-in: this component then owns runtime Chaos engine torque until removed. */
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="WaterGameplay") bool bControlEngineTorque=false;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="WaterGameplay") FVector IntakeLocalCm=FVector(130,0,60);
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="WaterGameplay") FVector RoofLocalCm=FVector(0,0,110);
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="WaterGameplay",meta=(ClampMin="0.1",ClampMax="30")) float IntakeFloodDelaySeconds=2;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="WaterGameplay",meta=(ClampMin="1",ClampMax="60")) float AirLossSeconds=20;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="WaterGameplay",meta=(ClampMin="0",ClampMax="1")) float FloodedVolumeRatio=.35f;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="WaterGameplay") bool bEngineFlooded=false;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="WaterGameplay") ETricityCarWaterState WaterState=ETricityCarWaterState::Dry;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="WaterGameplay") float FloodFraction=0;
    UPROPERTY(BlueprintAssignable,Category="WaterGameplay") FTricityWaterEngineFlooded OnEngineFlooded;
    UPROPERTY(BlueprintAssignable,Category="WaterGameplay") FTricityCarWaterChanged OnWaterStateChanged;
    /** Explicit repair only after five seconds dry; never automatically restarts an engine. */
    UFUNCTION(BlueprintCallable,Category="WaterGameplay") bool TryRepairAfterDry();
    /** Clearance-checked swimming candidate only. Does not teleport or change possession. */
    UFUNCTION(BlueprintCallable,Category="WaterGameplay") bool FindSwimmingExit(ACharacter* Occupant,FVector& ExitPositionCm) const;
    UFUNCTION(BlueprintPure,Category="WaterGameplay") static ETricityCarWaterState ClassifyCarWater(float Fraction,bool bRoofUnder);
private:
    UPROPERTY(Transient) TObjectPtr<UChaosWheeledVehicleMovementComponent> ChaosMove;
    float IntakeSeconds=0;
    float DrySeconds=0;
    float InitialVolume=0;
    float OriginalTorque=0;
    bool bTorqueOwned=false;
};
