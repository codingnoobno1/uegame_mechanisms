// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TricityProjectile.generated.h"

class UProjectileMovementComponent;
class USoundBase;
class USphereComponent;
class UStaticMeshComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(
	FOnTricityProjectileImpacted,
	FVector, ImpactPoint,
	FVector, ImpactNormal,
	bool, bHitDamageableTarget);

/**
 * Replicated ballistic projectile actor (Blaster/UE5 pattern) for Tricity ranged weapons.
 * Server validates hits and routes damage exclusively through UTricityHealthComponent::ServerApplyDamage;
 * clients receive velocity replication via UProjectileMovementComponent and cosmetic impact cues via Multicast_OnImpact.
 */
UCLASS(Blueprintable)
class TRICITYWEAPONS_API ATricityProjectile : public AActor
{
	GENERATED_BODY()

public:
	ATricityProjectile();

	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Projectile")
	TObjectPtr<USphereComponent> CollisionSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Projectile")
	TObjectPtr<UStaticMeshComponent> TracerMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Projectile")
	TObjectPtr<UProjectileMovementComponent> ProjectileMovement;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tricity|Projectile")
	float BaseDamage = 20.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "Tricity|Projectile")
	FString WeaponSourceLabel = TEXT("Tricity Projectile");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|Projectile|FX")
	TSoftObjectPtr<USoundBase> ImpactSoundAsset;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Projectile|FX")
	FOnTricityProjectileImpacted OnProjectileImpacted;

	/** Configures speed, damage, source label, and ignored actors right after spawn on authority. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Projectile")
	void ConfigureProjectile(float InDamage, float InSpeedCmPerSec, const FString& InWeaponLabel, AActor* InOwnerWeapon);

protected:
	UFUNCTION()
	void HandleProjectileHit(
		UPrimitiveComponent* HitComp,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		FVector NormalImpulse,
		const FHitResult& Hit);

	UFUNCTION(NetMulticast, Unreliable)
	void Multicast_OnImpact(FVector_NetQuantize ImpactPoint, FVector_NetQuantizeNormal ImpactNormal, bool bHitDamageableTarget);

private:
	bool bHasImpacted = false;
};
