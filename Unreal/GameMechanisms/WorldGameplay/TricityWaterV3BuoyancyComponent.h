#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TricityWaterV3BuoyancyComponent.generated.h"

class UPrimitiveComponent;
class ATricityWaterV2Controller;

/** Opt-in four-pontoon approximation for a simple physics body in a known test basin.
 * No world scan, swimming system, hull collision, fluid solver or automatic boat integration.
 */
UCLASS(ClassGroup=(Tricity), meta=(BlueprintSpawnableComponent))
class AMITYHORROR_API UTricityWaterV3BuoyancyComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UTricityWaterV3BuoyancyComponent();
    virtual void BeginPlay() override;
    virtual void TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* ThisTickFunction) override;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WaterV3")
    TObjectPtr<ATricityWaterV2Controller> WaterBody;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WaterV3")
    TObjectPtr<UPrimitiveComponent> PhysicsBody;
    /** Points in the body's unscaled local mesh coordinates, transformed including scale. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WaterV3")
    TArray<FVector> LocalPontoonPoints;
    /** Actual total displaced volume at complete submersion, in cubic metres. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WaterV3", meta=(ClampMin="0.001",ClampMax="1000"))
    float DisplacedVolumeM3=0.125f;
    /** World-space height represented by a pontoon's 0..1 submersion. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WaterV3", meta=(ClampMin="1",ClampMax="1000"))
    float PontoonDepthCm=50.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WaterV3", meta=(ClampMin="1",ClampMax="1500"))
    float FluidDensityKgM3=1000.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WaterV3", meta=(ClampMin="0",ClampMax="10"))
    float LinearDragPerSecond=1.8f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WaterV3", meta=(ClampMin="0",ClampMax="10"))
    float AngularDragPerSecond=1.f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WaterV3")
    FVector WaterCurrentCmPerSecond=FVector::ZeroVector;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WaterV3")
    bool bEmitEntryRipples=true;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="WaterV3")
    bool bEmitMotionRipples=false;

    UFUNCTION(BlueprintPure, Category="WaterV3")
    float GetSubmergedFraction() const { return SubmergedFraction; }
    /** Pure force-units check, not a stability/Chaos runtime test. */
    UFUNCTION(BlueprintPure, Category="WaterV3")
    static float ComputeBuoyancyForceCm(float DensityKgM3,float VolumeM3,float GravityCmS2,float Fraction);

private:
    float SubmergedFraction=0;
    float RippleCooldown=0;
    bool bWasSubmerged=false;
    FVector LastRipplePosition=FVector::ZeroVector;
};
