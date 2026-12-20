#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "TricityAmbientCar.generated.h"
class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInterface;
class UBoxComponent;
class USceneComponent;
class USpringArmComponent;
class UCameraComponent;

USTRUCT()
struct FTricityAmbientVisualPart
{
    GENERATED_BODY()
    UPROPERTY() TObjectPtr<UStaticMesh> Mesh;
    UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> Materials;
    UPROPERTY() bool bWheel = false;
};

USTRUCT()
struct FTricityAmbientVisualVariant
{
    GENERATED_BODY()
    UPROPERTY() FString SourceVariant;
    UPROPERTY() TArray<FTricityAmbientVisualPart> Parts;
    UPROPERTY() TObjectPtr<UMaterialInterface> AutomotivePaint;
    UPROPERTY() int32 PaintMaterialIndex = 1;
};

/** City Sample traffic car. Drives the road until the player sits in it, then its mesh rides on a hidden Chaos sports car. */
UCLASS()
class TRICITYWORLDPOPULATION_API ATricityAmbientCar : public APawn
{
    GENERATED_BODY()
public:
    ATricityAmbientCar();
    UFUNCTION(BlueprintCallable, Category="Traffic|Visuals") void ConfigureVisualVariant(int32 Seed, bool bUseAutomotivePaint = true);
    UFUNCTION(BlueprintCallable, Category="Traffic") void InitializePath(const TArray<FVector>& Points, float SpeedKmh);
    UFUNCTION(BlueprintPure, Category="Traffic|Collision") UBoxComponent* GetTrafficCollider() const { return CollisionBody; }
    /** Stop the road path and keep the car so the player can possess it. */
    void ClaimForPlayer();
    void Park();
    UFUNCTION(BlueprintPure, Category="Traffic") float GetSpeedKph() const;
    bool WasClaimedByPlayer() const { return bClaimedByPlayer; }
    virtual void Tick(float DeltaSeconds) override;
    bool HasVisibleVehicleMesh() const;
private:
    void SpinWheels();
    void DriveTick(float DeltaSeconds);
    // Hard references on the CDO keep the catalog available to cooking and GC.
    UPROPERTY() TArray<FTricityAmbientVisualVariant> VisualVariants;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> VisualParts;
    UPROPERTY(VisibleAnywhere, Category="Traffic|Collision") TObjectPtr<UBoxComponent> CollisionBody;
    UPROPERTY() TObjectPtr<USceneComponent> VisualRoot;
    UPROPERTY(VisibleAnywhere, Category="Traffic|Camera") TObjectPtr<USpringArmComponent> DriveCameraArm;
    UPROPERTY(VisibleAnywhere, Category="Traffic|Camera") TObjectPtr<UCameraComponent> DriveCamera;
    bool bClaimedByPlayer = false;
    float DriveSpeedCm = 0.0f;
    TArray<FVector> WheelCenters;
    TArray<float> WheelRadii;
    TArray<FVector> Path;
    int32 VariantIndex = 0;
    int32 TargetIndex = 0;
    float SpeedCmPerSecond = 900.0f;
    float GroundOffsetCm = 3.0f;
    float TravelledCm = 0.0f;
};
