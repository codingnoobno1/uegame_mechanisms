// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameplayTagContainer.h"
#include "TricityWeaponBase.generated.h"

class USkeletalMeshComponent;
class USkeletalMesh;
class USoundBase;
class UTricityWeaponDefinition;

/**
 * Reusable data-driven fictional weapon actor replacing legacy /Engine/BasicShapes/Cube placeholders.
 * Configured exclusively via UTricityWeaponDefinition DataAssets (never hardcoded inside Character classes).
 * Supports skeletal mesh attachment, hand/holster socket switching, Left-Hand IK socket queries, and multiplayer replication.
 */
UCLASS(Blueprintable)
class TRICITYWEAPONS_API ATricityWeaponBase : public AActor
{
	GENERATED_BODY()

public:
	ATricityWeaponBase();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Weapon")
	TObjectPtr<USceneComponent> RootPivot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Tricity|Weapon")
	TObjectPtr<USkeletalMeshComponent> WeaponSkeletalMesh;

	UPROPERTY(ReplicatedUsing = OnRep_WeaponMesh, BlueprintReadOnly, Category = "Tricity|Weapon")
	TSoftObjectPtr<USkeletalMesh> ReplicatedSkeletalMesh;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tricity|Weapon")
	FName WeaponId = NAME_None;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Tricity|Weapon")
	FGameplayTag WeaponStateTag;

	UPROPERTY(ReplicatedUsing = OnRep_HolsteredState, BlueprintReadOnly, Category = "Tricity|Weapon")
	bool bIsHolstered = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|Weapon")
	FName MuzzleSocketName = TEXT("Muzzle");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|Weapon")
	FName LeftHandIKSocketName = TEXT("LeftHandIK");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Tricity|Weapon")
	FVector FallbackLeftHandIKLocal = FVector(18.0f, -2.5f, 3.0f);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Weapon")
	void ConfigureFromAsset(
		FName InWeaponId,
		TSoftObjectPtr<USkeletalMesh> InSkeletalMesh,
		FGameplayTag InStateTag,
		const FTransform& InMeshRelativeTransform);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Weapon")
	void AttachToOwnerMesh(USkeletalMeshComponent* OwnerMesh, FName SocketName, const FTransform& RelativeOffset, bool bHolstered);

	UFUNCTION(BlueprintPure, Category = "Tricity|Weapon")
	FTransform GetMuzzleWorldTransform() const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Weapon")
	FTransform GetLeftHandIKWorldTransform() const;

	UFUNCTION(BlueprintCallable, Category = "Tricity|Weapon")
	void PlayFireAudioCue(TSoftObjectPtr<USoundBase> FireSound);

protected:
	UFUNCTION()
	void OnRep_WeaponMesh();

	UFUNCTION()
	void OnRep_HolsteredState();

	void ApplySkeletalMeshAsset();
};
