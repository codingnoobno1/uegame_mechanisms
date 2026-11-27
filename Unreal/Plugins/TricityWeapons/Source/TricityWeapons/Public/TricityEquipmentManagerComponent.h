#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/DataAsset.h"
#include "GameplayTagContainer.h"
#include "TricityDomainKernel.h"
#include "TricityEquipmentManagerComponent.generated.h"

class ATricityWeaponBase;
class UAnimMontage;
class USkeletalMesh;
class USoundBase;
class UStaticMesh;
class UTricityInventoryComponent;

UENUM(BlueprintType)
enum class ETricityWeaponCategory : uint8 { Melee, HandheldRanged, LongRange, NonCombatTool, Throwable };

UENUM(BlueprintType)
enum class ETricityWeaponAnimState : uint8 { Unarmed, Holstered, EquippedIdle, Aiming, Firing, Reloading, MeleeSwing };

UENUM(BlueprintType)
enum class ETricityEquipmentSlot : uint8
{
	Unarmed = 0,
	PrimaryRanged = 1,
	Melee = 2,
	UtilityTool = 3
};

USTRUCT(BlueprintType)
struct TRICITYWEAPONS_API FTricityEquipmentPersistenceRecord
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite) FName EquippedWeaponId = NAME_None;
	UPROPERTY(BlueprintReadWrite) ETricityEquipmentSlot ActiveSlot = ETricityEquipmentSlot::Unarmed;
	UPROPERTY(BlueprintReadWrite) bool bIsHolstered = false;
	UPROPERTY(BlueprintReadWrite) int32 MagazineAmmo = 0;
};

USTRUCT(BlueprintType)
struct TRICITYWEAPONS_API FTricityWeaponSpec
{
	GENERATED_BODY()
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FName WeaponId;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FString DisplayName;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FString RarityLabel = TEXT("RARE");
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) ETricityWeaponCategory Category = ETricityWeaponCategory::NonCombatTool;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) ETricityEquipmentSlot EquipmentSlot = ETricityEquipmentSlot::PrimaryRanged;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) float FireCooldownSec = 0.28f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) int32 MaxMagazine = 12;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) float ReloadDurationSec = 1.5f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) float BaseGameplayDamage = 22.0f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) float EffectiveRangeCm = 4500.0f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FName AbstractAmmoItemId = TEXT("item.ammo.9mm_abstract");
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FName InventoryItemId = TEXT("item.weapon.vektor_p9");
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TSoftObjectPtr<USkeletalMesh> WeaponSkeletalMesh;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TSoftObjectPtr<USoundBase> FireSoundAsset;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FName EquipSocketName = TEXT("hand_r");
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FName HolsterSocketName = TEXT("spine_03");
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FTransform EquipRelativeOffset = FTransform(FRotator(0.0, 90.0, 0.0), FVector(6.0, 2.0, 2.0), FVector(0.65, 0.65, 0.65));
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FTransform HolsterRelativeOffset = FTransform(FRotator(0.0, 0.0, 90.0), FVector(-14.0, 10.0, 8.0), FVector(0.65, 0.65, 0.65));
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FGameplayTag WeaponStateTag;
};

UCLASS(BlueprintType)
class TRICITYWEAPONS_API UTricityWeaponDefinition : public UPrimaryDataAsset
{
	GENERATED_BODY()
public:
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FName WeaponId;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FString DisplayName;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FString RarityLabel = TEXT("RARE");
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) ETricityWeaponCategory Category = ETricityWeaponCategory::NonCombatTool;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) ETricityEquipmentSlot EquipmentSlot = ETricityEquipmentSlot::PrimaryRanged;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) float FireCooldownSec = 0.28f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) int32 MaxMagazine = 12;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) float ReloadDurationSec = 1.6f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) float BaseGameplayDamage = 20.0f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) float EffectiveRangeCm = 4500.0f;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FName AbstractAmmoItemId = TEXT("item.ammo.9mm_abstract");
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FName InventoryItemId = TEXT("item.weapon.vektor_p9");
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FGameplayTag WeaponStateTag;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FGameplayTag FireAudioTag;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TSoftObjectPtr<USkeletalMesh> WeaponSkeletalMesh;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TSoftObjectPtr<USoundBase> FireSoundAsset;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FName EquipSocketName = TEXT("hand_r");
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FName HolsterSocketName = TEXT("spine_03");
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FTransform EquipRelativeOffset = FTransform(FRotator(0.0, 90.0, 0.0), FVector(6.0, 2.0, 2.0), FVector(0.65, 0.65, 0.65));
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) FTransform HolsterRelativeOffset = FTransform(FRotator(0.0, 0.0, 90.0), FVector(-14.0, 10.0, 8.0), FVector(0.65, 0.65, 0.65));
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TSoftObjectPtr<UAnimMontage> EquipMontage;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TSoftObjectPtr<UAnimMontage> HolsterMontage;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TSoftObjectPtr<UAnimMontage> FireMontage;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TSoftObjectPtr<UAnimMontage> ReloadMontage;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TSoftObjectPtr<UStaticMesh> PlaceholderMesh;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTricityWeaponFired, FName, WeaponId, int32, RemainingMag);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_FourParams(FOnTricityWeaponActionCue, FName, WeaponId, ETricityWeaponAnimState, ActionState, FVector, ImpactPoint, bool, bHitTarget);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTricityWeaponEquippedChanged, FName, WeaponId, ETricityWeaponCategory, Category);

UCLASS(ClassGroup=(Tricity), meta=(BlueprintSpawnableComponent))
class TRICITYWEAPONS_API UTricityEquipmentManagerComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UTricityEquipmentManagerComponent();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Optional list of DataAsset weapon definitions registered automatically at BeginPlay (zero hardcoded character meshes). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Weapons|Data")
	TArray<TObjectPtr<UTricityWeaponDefinition>> WeaponDefinitions;

	UFUNCTION(BlueprintCallable, Category = "Tricity|Weapons") void RegisterDefaultFictionalWeapons();
	UFUNCTION(BlueprintCallable, Category = "Tricity|Weapons") void RegisterWeaponDefinition(const UTricityWeaponDefinition* Def);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Weapons") void EquipWeapon(const UTricityWeaponDefinition* Def);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Weapons") bool EquipWeaponById(FName WeaponId);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Weapons") void UnequipWeapon();
	UFUNCTION(BlueprintCallable, Category = "Tricity|Weapons") bool SetHolstered(bool bNewHolstered);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Weapons") bool ToggleHolster();
	UFUNCTION(BlueprintCallable, Category = "Tricity|Weapons") bool SwitchToSlot(ETricityEquipmentSlot TargetSlot);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Weapons") bool SelectWeaponWheelIndex(int32 WheelIndex);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Weapons") void SetAiming(bool bNewAiming);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Weapons") bool TryFireGameplayEvent();
	UFUNCTION(BlueprintCallable, Category = "Tricity|Weapons") bool TryFireAuthoritative(FVector AimOrigin, FVector AimDirection, AActor*& OutHitActor, float& OutDamageDealt);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Weapons") bool TryReloadFromInventory(UTricityInventoryComponent* Inv);
	UFUNCTION(BlueprintCallable, Category = "Tricity|Weapons") void HandleEquipmentAnimNotifyTag(FGameplayTag NotifyTag, uint8 NotifyEventCode);

	// ---- Persistence across vehicle possession & Claude MODE A/B interior transitions ----
	UFUNCTION(BlueprintCallable, Category = "Tricity|Weapons|Persistence")
	FTricityEquipmentPersistenceRecord ExportPersistenceState() const;

	UFUNCTION(BlueprintCallable, Category = "Tricity|Weapons|Persistence")
	void ImportPersistenceState(const FTricityEquipmentPersistenceRecord& Record);

	// ---- Client -> Server Authoritative RPCs ----
	UFUNCTION(Server, Reliable) void Server_EquipWeaponById(FName WeaponId);
	UFUNCTION(Server, Reliable) void Server_UnequipWeapon();
	UFUNCTION(Server, Reliable) void Server_SetHolstered(bool bNewHolstered);
	UFUNCTION(Server, Reliable) void Server_SwitchToSlot(ETricityEquipmentSlot TargetSlot);
	UFUNCTION(Server, Reliable) void Server_SetAiming(bool bNewAiming);
	UFUNCTION(Server, Reliable) void Server_RequestFire(FVector_NetQuantize AimOrigin, FVector_NetQuantizeNormal AimDirection);
	UFUNCTION(Server, Reliable) void Server_RequestReload();

	// ---- Cosmetic Fan-Out ----
	UFUNCTION(NetMulticast, Unreliable) void Multicast_OnWeaponAction(FName WeaponId, ETricityWeaponAnimState ActionState, FVector_NetQuantize ImpactPoint, bool bHitTarget);

	// ---- Replicated Read-Only Queries ----
	UFUNCTION(BlueprintPure, Category = "Tricity|Weapons") FName GetEquippedWeaponId() const { return EquippedWeaponId; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Weapons") FString GetEquippedDisplayName() const;
	UFUNCTION(BlueprintPure, Category = "Tricity|Weapons") ETricityWeaponCategory GetActiveCategory() const { return ActiveCategory; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Weapons") ETricityEquipmentSlot GetActiveSlot() const { return ActiveSlot; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Weapons") ETricityWeaponAnimState GetAnimState() const { return AnimState; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Weapons") bool IsHolstered() const { return bIsHolstered; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Weapons") int32 GetMagAmmo() const { return ReplicatedMagAmmo; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Weapons") int32 GetMaxMagAmmo() const { return ReplicatedMaxMag; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Weapons") bool IsReloading() const { return bIsReloading; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Weapons") int32 GetTotalShotsFired() const { return TotalShotsFired; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Weapons") const FGameplayTagContainer& GetActiveEquipmentTags() const { return ActiveEquipmentTags; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Weapons") ATricityWeaponBase* GetSpawnedWeaponActor() const { return SpawnedWeaponActor; }
	UFUNCTION(BlueprintPure, Category = "Tricity|Weapons") bool GetWeaponSpec(FName WeaponId, FTricityWeaponSpec& OutSpec) const;
	UFUNCTION(BlueprintPure, Category = "Tricity|Weapons") TArray<FTricityWeaponSpec> GetAvailableWheelSpecs() const;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Weapons") FOnTricityWeaponFired OnWeaponFired;
	UPROPERTY(BlueprintAssignable, Category = "Tricity|Weapons") FOnTricityWeaponActionCue OnWeaponActionCue;
	UPROPERTY(BlueprintAssignable, Category = "Tricity|Weapons") FOnTricityWeaponEquippedChanged OnWeaponEquippedChanged;

private:
	bool IsAuthoritative() const;
	void ApplyWeaponSpec(const FTricityWeaponSpec& Spec);
	void RefreshVisualWeaponAttachment();
	void SyncReplicatedWeaponState();
	void UpdateEquipmentGameplayTags();

	UPROPERTY(ReplicatedUsing = OnRep_EquippedWeapon) FName EquippedWeaponId;
	UPROPERTY(Replicated) ETricityWeaponCategory ActiveCategory = ETricityWeaponCategory::NonCombatTool;
	UPROPERTY(Replicated) ETricityEquipmentSlot ActiveSlot = ETricityEquipmentSlot::Unarmed;
	UPROPERTY(ReplicatedUsing = OnRep_Holstered) bool bIsHolstered = false;
	UPROPERTY(Replicated) ETricityWeaponAnimState AnimState = ETricityWeaponAnimState::Unarmed;
	UPROPERTY(Replicated) int32 ReplicatedMagAmmo = 0;
	UPROPERTY(Replicated) int32 ReplicatedMaxMag = 0;
	UPROPERTY(Replicated) bool bIsReloading = false;
	UPROPERTY(Replicated) int32 TotalShotsFired = 0;
	UPROPERTY(Replicated) FGameplayTagContainer ActiveEquipmentTags;
	UPROPERTY(Replicated) TObjectPtr<ATricityWeaponBase> SpawnedWeaponActor = nullptr;

	UPROPERTY() TObjectPtr<const UTricityWeaponDefinition> ActiveDef;

	TMap<FName, FTricityWeaponSpec> BuiltinSpecs;
	FTricityWeaponSpec ActiveSpec;
	bool bHasActiveSpec = false;
	double LastMeleeSwingSec = -10.0;
	tricity::domain::WeaponState State;

	UFUNCTION() void OnRep_EquippedWeapon();
	UFUNCTION() void OnRep_Holstered();
};
