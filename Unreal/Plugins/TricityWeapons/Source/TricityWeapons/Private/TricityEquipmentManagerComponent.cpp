#include "TricityEquipmentManagerComponent.h"
#include "TricityProjectile.h"
#include "TricityWeaponBase.h"
#include "TricityHealthComponent.h"
#include "TricityInventoryComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundBase.h"

UTricityEquipmentManagerComponent::UTricityEquipmentManagerComponent()
{
	SetIsReplicatedByDefault(true);
	RegisterDefaultFictionalWeapons();
}

void UTricityEquipmentManagerComponent::BeginPlay()
{
	Super::BeginPlay();
	RegisterDefaultFictionalWeapons();
	for (const UTricityWeaponDefinition* Def : WeaponDefinitions)
	{
		if (Def)
		{
			RegisterWeaponDefinition(Def);
		}
	}
	RefreshVisualWeaponAttachment();
}

void UTricityEquipmentManagerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (SpawnedWeaponActor && IsAuthoritative())
	{
		SpawnedWeaponActor->Destroy();
		SpawnedWeaponActor = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void UTricityEquipmentManagerComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UTricityEquipmentManagerComponent, EquippedWeaponId);
	DOREPLIFETIME(UTricityEquipmentManagerComponent, ActiveCategory);
	DOREPLIFETIME(UTricityEquipmentManagerComponent, ActiveSlot);
	DOREPLIFETIME(UTricityEquipmentManagerComponent, bIsHolstered);
	DOREPLIFETIME(UTricityEquipmentManagerComponent, bIsAiming);
	DOREPLIFETIME(UTricityEquipmentManagerComponent, AnimState);
	DOREPLIFETIME(UTricityEquipmentManagerComponent, ReplicatedMagAmmo);
	DOREPLIFETIME(UTricityEquipmentManagerComponent, ReplicatedMaxMag);
	DOREPLIFETIME(UTricityEquipmentManagerComponent, bIsReloading);
	DOREPLIFETIME(UTricityEquipmentManagerComponent, TotalShotsFired);
	DOREPLIFETIME(UTricityEquipmentManagerComponent, ActiveEquipmentTags);
	DOREPLIFETIME(UTricityEquipmentManagerComponent, SpawnedWeaponActor);
}

bool UTricityEquipmentManagerComponent::IsAuthoritative() const
{
	const AActor* Owner = GetOwner();
	return (Owner == nullptr) || Owner->HasAuthority();
}

void UTricityEquipmentManagerComponent::RegisterDefaultFictionalWeapons()
{
	if (BuiltinSpecs.Num() > 0) return;

	// 1. Primary fictional ranged weapon (uses verified legal UE 5.3.2 SK_FPGun skeletal mesh — ZERO placeholder cube!)
	FTricityWeaponSpec Pistol;
	Pistol.WeaponId = TEXT("wep.vektor_p9");
	Pistol.DisplayName = TEXT("Vektor P9");
	Pistol.RarityLabel = TEXT("RARE");
	Pistol.Category = ETricityWeaponCategory::HandheldRanged;
	Pistol.EquipmentSlot = ETricityEquipmentSlot::PrimaryRanged;
	Pistol.FireCooldownSec = 0.26f;
	Pistol.MaxMagazine = 12;
	Pistol.ReloadDurationSec = 1.45f;
	Pistol.BaseGameplayDamage = 22.0f;
	Pistol.EffectiveRangeCm = 5000.0f;
	Pistol.AbstractAmmoItemId = TEXT("item.ammo.9mm_abstract");
	Pistol.InventoryItemId = TEXT("item.weapon.vektor_p9");
	Pistol.WeaponSkeletalMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/FPWeapon/Mesh/SK_FPGun.SK_FPGun")));
	Pistol.FireSoundAsset = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/FPWeapon/Audio/FirstPersonTemplateWeaponFire02.FirstPersonTemplateWeaponFire02")));
	Pistol.EquipSocketName = TEXT("hand_r");
	Pistol.HolsterSocketName = TEXT("spine_03");
	Pistol.EquipRelativeOffset = FTransform(FRotator(0.0, 90.0, 0.0), FVector(5.0, 2.0, 2.0), FVector(0.62, 0.62, 0.62));
	Pistol.HolsterRelativeOffset = FTransform(FRotator(15.0, 0.0, 90.0), FVector(-14.0, 12.0, 10.0), FVector(0.62, 0.62, 0.62));
	BuiltinSpecs.Add(Pistol.WeaponId, Pistol);
	BuiltinSpecs.Add(TEXT("item.weapon.vektor_p9"), Pistol);

	// 2. Fictional melee item (uses skeletal weapon actor with distinct compact scale until FPS Weapon Bundle melee mesh swapped in via DataAsset)
	FTricityWeaponSpec Machete;
	Machete.WeaponId = TEXT("wep.tactical_machete");
	Machete.DisplayName = TEXT("Tactical Machete");
	Machete.RarityLabel = TEXT("UNCOMMON");
	Machete.Category = ETricityWeaponCategory::Melee;
	Machete.EquipmentSlot = ETricityEquipmentSlot::Melee;
	Machete.FireCooldownSec = 0.52f;
	Machete.MaxMagazine = 0;
	Machete.ReloadDurationSec = 0.0f;
	Machete.BaseGameplayDamage = 35.0f;
	Machete.EffectiveRangeCm = 240.0f;
	Machete.AbstractAmmoItemId = NAME_None;
	Machete.InventoryItemId = TEXT("item.weapon.tactical_machete");
	Machete.WeaponSkeletalMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/FPWeapon/Mesh/SK_FPGun.SK_FPGun")));
	Machete.EquipSocketName = TEXT("hand_r");
	Machete.HolsterSocketName = TEXT("thigh_r");
	Machete.EquipRelativeOffset = FTransform(FRotator(0.0, 90.0, 0.0), FVector(8.0, 0.0, 0.0), FVector(0.95, 0.28, 0.35));
	Machete.HolsterRelativeOffset = FTransform(FRotator(90.0, 0.0, 0.0), FVector(0.0, 10.0, -4.0), FVector(0.95, 0.28, 0.35));
	BuiltinSpecs.Add(Machete.WeaponId, Machete);
	BuiltinSpecs.Add(TEXT("item.weapon.tactical_machete"), Machete);

	// 3. Fictional ballistic projectile rifle (Blaster-pattern muzzle-to-crosshair projectile convergence + ADS zoom)
	FTricityWeaponSpec Carbine;
	Carbine.WeaponId = TEXT("wep.tricity_carbine");
	Carbine.DisplayName = TEXT("Tricity Mk-4 Carbine");
	Carbine.RarityLabel = TEXT("EPIC");
	Carbine.Category = ETricityWeaponCategory::LongRange;
	Carbine.EquipmentSlot = ETricityEquipmentSlot::PrimaryRanged;
	Carbine.FireCooldownSec = 0.12f;
	Carbine.MaxMagazine = 30;
	Carbine.ReloadDurationSec = 1.75f;
	Carbine.BaseGameplayDamage = 18.0f;
	Carbine.EffectiveRangeCm = 9000.0f;
	Carbine.AbstractAmmoItemId = TEXT("item.ammo.9mm_abstract");
	Carbine.InventoryItemId = TEXT("item.weapon.tricity_carbine");
	Carbine.WeaponSkeletalMesh = TSoftObjectPtr<USkeletalMesh>(FSoftObjectPath(TEXT("/Game/FPWeapon/Mesh/SK_FPGun.SK_FPGun")));
	Carbine.FireSoundAsset = TSoftObjectPtr<USoundBase>(FSoftObjectPath(TEXT("/Game/FPWeapon/Audio/FirstPersonTemplateWeaponFire02.FirstPersonTemplateWeaponFire02")));
	Carbine.EquipSocketName = TEXT("hand_r");
	Carbine.HolsterSocketName = TEXT("spine_03");
	Carbine.EquipRelativeOffset = FTransform(FRotator(0.0, 90.0, 0.0), FVector(6.0, 2.0, 2.0), FVector(0.82, 0.72, 0.72));
	Carbine.HolsterRelativeOffset = FTransform(FRotator(15.0, 0.0, 90.0), FVector(-14.0, 12.0, 10.0), FVector(0.82, 0.72, 0.72));
	Carbine.bUseProjectileFire = true;
	Carbine.ProjectileClass = ATricityProjectile::StaticClass();
	Carbine.ProjectileSpeedCmPerSec = 22000.0f;
	Carbine.ZoomedFOV = 56.0f;
	Carbine.ZoomInterpSpeed = 20.0f;
	Carbine.RecoilPitchDeg = 0.65f;
	Carbine.RecoilYawJitterDeg = 0.24f;
	Carbine.BaseCrosshairSpreadPx = 9.0f;
	Carbine.AimCrosshairSpreadPx = 2.0f;
	BuiltinSpecs.Add(Carbine.WeaponId, Carbine);
	BuiltinSpecs.Add(TEXT("item.weapon.tricity_carbine"), Carbine);
}

void UTricityEquipmentManagerComponent::RegisterWeaponDefinition(const UTricityWeaponDefinition* Def)
{
	if (!Def || Def->WeaponId.IsNone()) return;
	FTricityWeaponSpec Spec;
	Spec.WeaponId = Def->WeaponId;
	Spec.DisplayName = Def->DisplayName.IsEmpty() ? Def->WeaponId.ToString() : Def->DisplayName;
	Spec.RarityLabel = Def->RarityLabel;
	Spec.Category = Def->Category;
	Spec.EquipmentSlot = Def->EquipmentSlot;
	Spec.FireCooldownSec = Def->FireCooldownSec;
	Spec.MaxMagazine = Def->MaxMagazine;
	Spec.ReloadDurationSec = Def->ReloadDurationSec;
	Spec.BaseGameplayDamage = Def->BaseGameplayDamage;
	Spec.EffectiveRangeCm = Def->EffectiveRangeCm;
	Spec.AbstractAmmoItemId = Def->AbstractAmmoItemId;
	Spec.InventoryItemId = Def->InventoryItemId;
	Spec.WeaponSkeletalMesh = Def->WeaponSkeletalMesh;
	Spec.FireSoundAsset = Def->FireSoundAsset;
	Spec.EquipSocketName = Def->EquipSocketName;
	Spec.HolsterSocketName = Def->HolsterSocketName;
	Spec.EquipRelativeOffset = Def->EquipRelativeOffset;
	Spec.HolsterRelativeOffset = Def->HolsterRelativeOffset;
	Spec.WeaponStateTag = Def->WeaponStateTag;
	Spec.bUseProjectileFire = Def->bUseProjectileFire;
	Spec.ProjectileClass = Def->ProjectileClass;
	Spec.ProjectileSpeedCmPerSec = Def->ProjectileSpeedCmPerSec;
	Spec.ZoomedFOV = Def->ZoomedFOV;
	Spec.ZoomInterpSpeed = Def->ZoomInterpSpeed;
	Spec.RecoilPitchDeg = Def->RecoilPitchDeg;
	Spec.RecoilYawJitterDeg = Def->RecoilYawJitterDeg;
	Spec.BaseCrosshairSpreadPx = Def->BaseCrosshairSpreadPx;
	Spec.AimCrosshairSpreadPx = Def->AimCrosshairSpreadPx;
	BuiltinSpecs.Add(Spec.WeaponId, Spec);
	if (!Spec.InventoryItemId.IsNone())
	{
		BuiltinSpecs.Add(Spec.InventoryItemId, Spec);
	}
}

bool UTricityEquipmentManagerComponent::GetWeaponSpec(FName WeaponId, FTricityWeaponSpec& OutSpec) const
{
	if (const FTricityWeaponSpec* Found = BuiltinSpecs.Find(WeaponId))
	{
		OutSpec = *Found;
		return true;
	}
	return false;
}

TArray<FTricityWeaponSpec> UTricityEquipmentManagerComponent::GetAvailableWheelSpecs() const
{
	TArray<FTricityWeaponSpec> Out;
	TSet<FName> Seen;
	for (const auto& KV : BuiltinSpecs)
	{
		if (!Seen.Contains(KV.Value.WeaponId))
		{
			Seen.Add(KV.Value.WeaponId);
			Out.Add(KV.Value);
		}
	}
	return Out;
}

FString UTricityEquipmentManagerComponent::GetEquippedDisplayName() const
{
	if (EquippedWeaponId.IsNone()) return TEXT("Unarmed");
	FTricityWeaponSpec Spec;
	if (GetWeaponSpec(EquippedWeaponId, Spec))
	{
		return bIsHolstered ? (Spec.DisplayName + TEXT(" (Holstered)")) : Spec.DisplayName;
	}
	return EquippedWeaponId.ToString();
}

void UTricityEquipmentManagerComponent::UpdateEquipmentGameplayTags()
{
	ActiveEquipmentTags.Reset();
	if (ActiveSpec.WeaponStateTag.IsValid() && !EquippedWeaponId.IsNone())
	{
		ActiveEquipmentTags.AddTag(ActiveSpec.WeaponStateTag);
	}
}

void UTricityEquipmentManagerComponent::ApplyWeaponSpec(const FTricityWeaponSpec& Spec)
{
	ActiveSpec = Spec;
	bHasActiveSpec = true;
	EquippedWeaponId = Spec.WeaponId;
	ActiveCategory = Spec.Category;
	ActiveSlot = Spec.EquipmentSlot;
	bIsHolstered = false;
	State = tricity::domain::WeaponState{};
	State.weapon_id = TCHAR_TO_UTF8(*Spec.WeaponId.ToString());
	State.max_mag = Spec.MaxMagazine;
	State.mag_ammo = Spec.MaxMagazine;
	State.cooldown_s = Spec.FireCooldownSec;
	State.reloading = false;
	AnimState = ETricityWeaponAnimState::EquippedIdle;
	UpdateEquipmentGameplayTags();
	SyncReplicatedWeaponState();
	RefreshVisualWeaponAttachment();
	OnWeaponEquippedChanged.Broadcast(EquippedWeaponId, ActiveCategory);
}

void UTricityEquipmentManagerComponent::EquipWeapon(const UTricityWeaponDefinition* Def)
{
	if (!IsAuthoritative()) return;
	ActiveDef = Def;
	if (!Def) { UnequipWeapon(); return; }
	RegisterWeaponDefinition(Def);
	FTricityWeaponSpec Spec;
	if (GetWeaponSpec(Def->WeaponId, Spec))
	{
		ApplyWeaponSpec(Spec);
	}
}

bool UTricityEquipmentManagerComponent::EquipWeaponById(FName WeaponId)
{
	if (!IsAuthoritative()) return false;
	RegisterDefaultFictionalWeapons();
	FTricityWeaponSpec Spec;
	if (!GetWeaponSpec(WeaponId, Spec)) return false;
	if (GetOwner())
	{
		if (UTricityInventoryComponent* Inv = GetOwner()->FindComponentByClass<UTricityInventoryComponent>())
		{
			if (!Spec.InventoryItemId.IsNone() && Inv->GetItemCount(Spec.InventoryItemId) <= 0)
			{
				return false;
			}
		}
	}
	ApplyWeaponSpec(Spec);
	return true;
}

void UTricityEquipmentManagerComponent::UnequipWeapon()
{
	if (!IsAuthoritative()) return;
	ActiveDef = nullptr;
	bHasActiveSpec = false;
	EquippedWeaponId = NAME_None;
	ActiveCategory = ETricityWeaponCategory::NonCombatTool;
	ActiveSlot = ETricityEquipmentSlot::Unarmed;
	bIsHolstered = false;
	bIsAiming = false;
	AnimState = ETricityWeaponAnimState::Unarmed;
	State = tricity::domain::WeaponState{};
	ActiveEquipmentTags.Reset();
	SyncReplicatedWeaponState();
	RefreshVisualWeaponAttachment();
	OnWeaponEquippedChanged.Broadcast(NAME_None, ActiveCategory);
}

bool UTricityEquipmentManagerComponent::SetHolstered(bool bNewHolstered)
{
	if (!IsAuthoritative() || !bHasActiveSpec) return false;
	bIsHolstered = bNewHolstered;
	if (bIsHolstered)
	{
		bIsAiming = false;
	}
	AnimState = bIsHolstered ? ETricityWeaponAnimState::Holstered : ETricityWeaponAnimState::EquippedIdle;
	RefreshVisualWeaponAttachment();
	OnWeaponEquippedChanged.Broadcast(EquippedWeaponId, ActiveCategory);
	return true;
}

bool UTricityEquipmentManagerComponent::ToggleHolster()
{
	if (!IsAuthoritative())
	{
		Server_SetHolstered(!bIsHolstered);
		return true;
	}
	return SetHolstered(!bIsHolstered);
}

bool UTricityEquipmentManagerComponent::SwitchToSlot(ETricityEquipmentSlot TargetSlot)
{
	if (!IsAuthoritative())
	{
		Server_SwitchToSlot(TargetSlot);
		return true;
	}
	if (TargetSlot == ETricityEquipmentSlot::Unarmed)
	{
		UnequipWeapon();
		return true;
	}
	RegisterDefaultFictionalWeapons();
	for (const auto& KV : BuiltinSpecs)
	{
		if (KV.Value.EquipmentSlot == TargetSlot)
		{
			if (EquipWeaponById(KV.Value.WeaponId))
			{
				return true;
			}
		}
	}
	return false;
}

bool UTricityEquipmentManagerComponent::SelectWeaponWheelIndex(int32 WheelIndex)
{
	if (WheelIndex <= 0)
	{
		return SwitchToSlot(ETricityEquipmentSlot::Unarmed);
	}
	const TArray<FTricityWeaponSpec> Specs = GetAvailableWheelSpecs();
	const int32 Idx = WheelIndex - 1;
	if (Specs.IsValidIndex(Idx))
	{
		if (!IsAuthoritative())
		{
			Server_EquipWeaponById(Specs[Idx].WeaponId);
			return true;
		}
		return EquipWeaponById(Specs[Idx].WeaponId);
	}
	return false;
}

void UTricityEquipmentManagerComponent::SetAiming(bool bNewAiming)
{
	const bool bAllowAim = bNewAiming && IsRangedWeaponReady();
	bIsAiming = bAllowAim;
	if (!IsAuthoritative())
	{
		Server_SetAiming(bAllowAim);
		return;
	}
	if (!bHasActiveSpec || bIsHolstered)
	{
		bIsAiming = false;
		return;
	}
	AnimState = bIsAiming ? ETricityWeaponAnimState::Aiming : ETricityWeaponAnimState::EquippedIdle;
}

bool UTricityEquipmentManagerComponent::IsRangedWeaponReady() const
{
	return !EquippedWeaponId.IsNone()
		&& !bIsHolstered
		&& (ActiveCategory == ETricityWeaponCategory::HandheldRanged || ActiveCategory == ETricityWeaponCategory::LongRange);
}

float UTricityEquipmentManagerComponent::GetDesiredZoomFOV(float DefaultFOV) const
{
	if (!bIsAiming || !IsRangedWeaponReady())
	{
		return DefaultFOV;
	}
	FTricityWeaponSpec Spec;
	if (GetWeaponSpec(EquippedWeaponId, Spec) && Spec.ZoomedFOV > 20.0f)
	{
		return Spec.ZoomedFOV;
	}
	return 62.0f;
}

float UTricityEquipmentManagerComponent::GetZoomInterpSpeed() const
{
	FTricityWeaponSpec Spec;
	if (GetWeaponSpec(EquippedWeaponId, Spec) && Spec.ZoomInterpSpeed > 1.0f)
	{
		return Spec.ZoomInterpSpeed;
	}
	return 18.0f;
}

void UTricityEquipmentManagerComponent::GetRecoilImpulse(float& OutPitchDeg, float& OutYawDeg) const
{
	FTricityWeaponSpec Spec;
	const bool bFound = GetWeaponSpec(EquippedWeaponId, Spec);
	const float AimScale = bIsAiming ? 0.65f : 1.0f;
	const float BasePitch = bFound ? Spec.RecoilPitchDeg : 0.85f;
	const float BaseYaw = bFound ? Spec.RecoilYawJitterDeg : 0.28f;
	OutPitchDeg = BasePitch * AimScale;
	OutYawDeg = FMath::FRandRange(-BaseYaw, BaseYaw) * AimScale;
}

FTricityCrosshairState UTricityEquipmentManagerComponent::ComputeCrosshairState(float VelocityRatio, bool bIsInAir, bool bTargetUnderCrosshair) const
{
	FTricityCrosshairState Out;
	Out.bShowCrosshair = IsRangedWeaponReady();
	Out.bIsAiming = bIsAiming && Out.bShowCrosshair;
	Out.bTargetInSight = bTargetUnderCrosshair && Out.bShowCrosshair;
	if (!Out.bShowCrosshair)
	{
		Out.SpreadPx = 0.0f;
		return Out;
	}
	FTricityWeaponSpec Spec;
	const bool bFound = GetWeaponSpec(EquippedWeaponId, Spec);
	const float BaseSpread = Out.bIsAiming
		? (bFound ? Spec.AimCrosshairSpreadPx : 2.5f)
		: (bFound ? Spec.BaseCrosshairSpreadPx : 8.0f);
	const float MoveSpread = FMath::Clamp(VelocityRatio, 0.0f, 1.5f) * (Out.bIsAiming ? 4.0f : 12.0f);
	const float AirSpread = bIsInAir ? (Out.bIsAiming ? 6.0f : 16.0f) : 0.0f;
	Out.SpreadPx = FMath::Clamp(BaseSpread + MoveSpread + AirSpread + LocalShootingBloomPx, 1.5f, 44.0f);
	return Out;
}

void UTricityEquipmentManagerComponent::NotifyLocalShotFired()
{
	LocalShootingBloomPx = FMath::Min(LocalShootingBloomPx + (bIsAiming ? 3.5f : 7.5f), 22.0f);
}

void UTricityEquipmentManagerComponent::DecayCrosshairBloom(float DeltaSeconds)
{
	if (LocalShootingBloomPx > 0.0f && DeltaSeconds > 0.0f)
	{
		LocalShootingBloomPx = FMath::FInterpTo(LocalShootingBloomPx, 0.0f, DeltaSeconds, 12.0f);
		if (LocalShootingBloomPx < 0.05f)
		{
			LocalShootingBloomPx = 0.0f;
		}
	}
}

void UTricityEquipmentManagerComponent::HandleEquipmentAnimNotifyTag(FGameplayTag NotifyTag, uint8 NotifyEventCode)
{
	if (NotifyTag.IsValid())
	{
		ActiveEquipmentTags.AddTag(NotifyTag);
	}
	// Event codes match ETricityEquipmentNotifyEvent (0=EquipAttach, 1=HolsterAttach, 4=ReloadComplete)
	if (NotifyEventCode == 0 && bIsHolstered && IsAuthoritative())
	{
		SetHolstered(false);
	}
	else if (NotifyEventCode == 1 && !bIsHolstered && IsAuthoritative())
	{
		SetHolstered(true);
	}
	else if (NotifyEventCode == 4 && bIsReloading && IsAuthoritative())
	{
		bIsReloading = false;
		AnimState = ETricityWeaponAnimState::EquippedIdle;
	}
}

FTricityEquipmentPersistenceRecord UTricityEquipmentManagerComponent::ExportPersistenceState() const
{
	FTricityEquipmentPersistenceRecord R;
	R.EquippedWeaponId = EquippedWeaponId;
	R.ActiveSlot = ActiveSlot;
	R.bIsHolstered = bIsHolstered;
	R.MagazineAmmo = ReplicatedMagAmmo;
	return R;
}

void UTricityEquipmentManagerComponent::ImportPersistenceState(const FTricityEquipmentPersistenceRecord& Record)
{
	if (!IsAuthoritative()) return;
	if (Record.EquippedWeaponId.IsNone())
	{
		UnequipWeapon();
		return;
	}
	if (EquipWeaponById(Record.EquippedWeaponId))
	{
		State.mag_ammo = FMath::Clamp(Record.MagazineAmmo, 0, State.max_mag);
		SyncReplicatedWeaponState();
		if (Record.bIsHolstered)
		{
			SetHolstered(true);
		}
	}
}

void UTricityEquipmentManagerComponent::SyncReplicatedWeaponState()
{
	ReplicatedMagAmmo = State.mag_ammo;
	ReplicatedMaxMag = State.max_mag;
	bIsReloading = State.reloading;
}

bool UTricityEquipmentManagerComponent::TryFireGameplayEvent()
{
	AActor* HitActor = nullptr;
	float DamageDealt = 0.0f;
	FVector Origin = GetOwner() ? (GetOwner()->GetActorLocation() + FVector(0.0f, 0.0f, 60.0f)) : FVector::ZeroVector;
	FVector Dir = GetOwner() ? GetOwner()->GetActorForwardVector() : FVector::ForwardVector;
	return TryFireAuthoritative(Origin, Dir, HitActor, DamageDealt);
}

bool UTricityEquipmentManagerComponent::TryFireAuthoritative(FVector AimOrigin, FVector AimDirection, AActor*& OutHitActor, float& OutDamageDealt)
{
	OutHitActor = nullptr;
	OutDamageDealt = 0.0f;
	if (!IsAuthoritative() || !bHasActiveSpec || bIsHolstered) return false;

	const double NowSec = GetWorld() ? GetWorld()->GetTimeSeconds() : 10.0;
	const FVector SafeDir = AimDirection.IsNearlyZero()
		? (GetOwner() ? GetOwner()->GetActorForwardVector() : FVector::ForwardVector)
		: AimDirection.GetSafeNormal();

	FVector AuthOrigin = AimOrigin;
	if (GetOwner())
	{
		const FVector OwnerEye = GetOwner()->GetActorLocation() + FVector(0.0f, 0.0f, 60.0f);
		if (FVector::Dist(AimOrigin, OwnerEye) > 220.0f)
		{
			AuthOrigin = OwnerEye;
		}
	}

	if (ActiveSpec.Category == ETricityWeaponCategory::Melee)
	{
		if (NowSec < LastMeleeSwingSec + ActiveSpec.FireCooldownSec)
		{
			return false;
		}
		LastMeleeSwingSec = NowSec;
		AnimState = ETricityWeaponAnimState::MeleeSwing;
		TotalShotsFired++;
	}
	else
	{
		if (!State.TryFire(NowSec))
		{
			SyncReplicatedWeaponState();
			return false;
		}
		AnimState = ETricityWeaponAnimState::Firing;
		TotalShotsFired++;
		SyncReplicatedWeaponState();
	}

	FVector ImpactPoint = AuthOrigin + SafeDir * ActiveSpec.EffectiveRangeCm;
	bool bHitTarget = false;

	if (UWorld* World = GetWorld())
	{
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(TricityWeaponTrace), false, GetOwner());
		if (SpawnedWeaponActor)
		{
			QueryParams.AddIgnoredActor(SpawnedWeaponActor);
		}
		FHitResult Hit;
		bool bBlockingHit = false;
		if (ActiveSpec.Category == ETricityWeaponCategory::Melee)
		{
			bBlockingHit = World->SweepSingleByChannel(
				Hit, AuthOrigin, ImpactPoint, FQuat::Identity, ECC_Visibility,
				FCollisionShape::MakeSphere(48.0f), QueryParams);
		}
		else if (ActiveSpec.bUseProjectileFire)
		{
			// Blaster muzzle-to-crosshair convergence: trace camera aim ray first, then fire projectile from muzzle to impact point
			FVector ConvergePoint = ImpactPoint;
			if (World->LineTraceSingleByChannel(Hit, AuthOrigin, ImpactPoint, ECC_Visibility, QueryParams))
			{
				ConvergePoint = Hit.ImpactPoint;
			}
			const FVector MuzzleLoc = SpawnedWeaponActor
				? SpawnedWeaponActor->GetMuzzleWorldTransform().GetLocation()
				: AuthOrigin;
			FVector ProjDir = (ConvergePoint - MuzzleLoc).GetSafeNormal();
			if (ProjDir.IsNearlyZero())
			{
				ProjDir = SafeDir;
			}
			UClass* SpawnCls = ActiveSpec.ProjectileClass ? ActiveSpec.ProjectileClass.Get() : ATricityProjectile::StaticClass();
			FActorSpawnParameters SpawnParams;
			SpawnParams.Owner = GetOwner();
			SpawnParams.Instigator = Cast<APawn>(GetOwner());
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (ATricityProjectile* Proj = World->SpawnActor<ATricityProjectile>(SpawnCls, MuzzleLoc, ProjDir.Rotation(), SpawnParams))
			{
				Proj->ConfigureProjectile(ActiveSpec.BaseGameplayDamage, ActiveSpec.ProjectileSpeedCmPerSec, ActiveSpec.DisplayName, SpawnedWeaponActor);
			}
			ImpactPoint = ConvergePoint;
		}
		else
		{
			bBlockingHit = World->LineTraceSingleByChannel(Hit, AuthOrigin, ImpactPoint, ECC_Visibility, QueryParams);
		}
		if (bBlockingHit && Hit.GetActor())
		{
			ImpactPoint = Hit.ImpactPoint;
			OutHitActor = Hit.GetActor();
			bHitTarget = true;
			if (UTricityHealthComponent* Health = OutHitActor->FindComponentByClass<UTricityHealthComponent>())
			{
				OutDamageDealt = Health->ServerApplyDamage(ActiveSpec.BaseGameplayDamage, GetOwner(), ActiveSpec.DisplayName);
			}
		}
	}

	OnWeaponFired.Broadcast(ActiveSpec.WeaponId, State.mag_ammo);
	Multicast_OnWeaponAction(ActiveSpec.WeaponId, AnimState, ImpactPoint, bHitTarget);
	return true;
}

bool UTricityEquipmentManagerComponent::TryReloadFromInventory(UTricityInventoryComponent* Inv)
{
	if (!IsAuthoritative() || !bHasActiveSpec || bIsHolstered || !Inv) return false;
	if (ActiveSpec.Category == ETricityWeaponCategory::Melee || ActiveSpec.AbstractAmmoItemId.IsNone()) return false;

	const double NowSec = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.0;
	const int32 Reserve = Inv->GetItemCount(ActiveSpec.AbstractAmmoItemId);
	int32 Consumed = 0;
	if (!State.StartReload(NowSec, ActiveSpec.ReloadDurationSec, Reserve, Consumed))
	{
		return false;
	}
	if (Consumed > 0)
	{
		Inv->RemoveItemById(ActiveSpec.AbstractAmmoItemId, Consumed);
	}
	AnimState = ETricityWeaponAnimState::Reloading;
	SyncReplicatedWeaponState();
	Multicast_OnWeaponAction(ActiveSpec.WeaponId, AnimState, GetOwner() ? GetOwner()->GetActorLocation() : FVector::ZeroVector, false);
	return true;
}

void UTricityEquipmentManagerComponent::RefreshVisualWeaponAttachment()
{
	AActor* Owner = GetOwner();
	if (!Owner) return;

	if (EquippedWeaponId.IsNone())
	{
		if (SpawnedWeaponActor && IsAuthoritative())
		{
			SpawnedWeaponActor->Destroy();
			SpawnedWeaponActor = nullptr;
		}
		else if (SpawnedWeaponActor)
		{
			SpawnedWeaponActor->SetActorHiddenInGame(true);
		}
		return;
	}

	FTricityWeaponSpec Spec;
	if (!GetWeaponSpec(EquippedWeaponId, Spec))
	{
		RegisterDefaultFictionalWeapons();
		if (!GetWeaponSpec(EquippedWeaponId, Spec))
		{
			return;
		}
	}

	if (!SpawnedWeaponActor && IsAuthoritative() && GetWorld())
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.Owner = Owner;
		SpawnParams.Instigator = Cast<APawn>(Owner);
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		SpawnedWeaponActor = GetWorld()->SpawnActor<ATricityWeaponBase>(
			ATricityWeaponBase::StaticClass(), Owner->GetActorTransform(), SpawnParams);
	}

	if (!SpawnedWeaponActor)
	{
		return;
	}

	SpawnedWeaponActor->SetActorHiddenInGame(false);
	SpawnedWeaponActor->ConfigureFromAsset(Spec.WeaponId, Spec.WeaponSkeletalMesh, Spec.WeaponStateTag, FTransform::Identity);

	if (ACharacter* Char = Cast<ACharacter>(Owner))
	{
		if (USkeletalMeshComponent* Skel = Char->GetMesh())
		{
			const FName Socket = bIsHolstered ? Spec.HolsterSocketName : Spec.EquipSocketName;
			const FTransform Offset = bIsHolstered ? Spec.HolsterRelativeOffset : Spec.EquipRelativeOffset;
			SpawnedWeaponActor->AttachToOwnerMesh(Skel, Socket, Offset, bIsHolstered);
		}
	}
	else
	{
		SpawnedWeaponActor->AttachToActor(Owner, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	}
}

void UTricityEquipmentManagerComponent::OnRep_EquippedWeapon()
{
	RefreshVisualWeaponAttachment();
	OnWeaponEquippedChanged.Broadcast(EquippedWeaponId, ActiveCategory);
}

void UTricityEquipmentManagerComponent::OnRep_Holstered()
{
	RefreshVisualWeaponAttachment();
	OnWeaponEquippedChanged.Broadcast(EquippedWeaponId, ActiveCategory);
}

void UTricityEquipmentManagerComponent::Server_EquipWeaponById_Implementation(FName WeaponId)
{
	EquipWeaponById(WeaponId);
}

void UTricityEquipmentManagerComponent::Server_UnequipWeapon_Implementation()
{
	UnequipWeapon();
}

void UTricityEquipmentManagerComponent::Server_SetHolstered_Implementation(bool bNewHolstered)
{
	SetHolstered(bNewHolstered);
}

void UTricityEquipmentManagerComponent::Server_SwitchToSlot_Implementation(ETricityEquipmentSlot TargetSlot)
{
	SwitchToSlot(TargetSlot);
}

void UTricityEquipmentManagerComponent::Server_SetAiming_Implementation(bool bNewAiming)
{
	SetAiming(bNewAiming);
}

void UTricityEquipmentManagerComponent::Server_RequestFire_Implementation(FVector_NetQuantize AimOrigin, FVector_NetQuantizeNormal AimDirection)
{
	AActor* HitActor = nullptr;
	float Damage = 0.0f;
	TryFireAuthoritative(AimOrigin, AimDirection, HitActor, Damage);
}

void UTricityEquipmentManagerComponent::Server_RequestReload_Implementation()
{
	if (GetOwner())
	{
		if (UTricityInventoryComponent* Inv = GetOwner()->FindComponentByClass<UTricityInventoryComponent>())
		{
			TryReloadFromInventory(Inv);
		}
	}
}

void UTricityEquipmentManagerComponent::Multicast_OnWeaponAction_Implementation(FName WeaponId, ETricityWeaponAnimState ActionState, FVector_NetQuantize ImpactPoint, bool bHitTarget)
{
	if (!IsRunningDedicatedServer())
	{
		if (ActionState == ETricityWeaponAnimState::Firing && SpawnedWeaponActor)
		{
			FTricityWeaponSpec Spec;
			if (GetWeaponSpec(WeaponId, Spec))
			{
				SpawnedWeaponActor->PlayFireAudioCue(Spec.FireSoundAsset);
			}
		}
		OnWeaponActionCue.Broadcast(WeaponId, ActionState, ImpactPoint, bHitTarget);
	}
}
