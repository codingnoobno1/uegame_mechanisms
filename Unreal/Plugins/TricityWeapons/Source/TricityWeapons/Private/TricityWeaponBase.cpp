// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#include "TricityWeaponBase.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundBase.h"

ATricityWeaponBase::ATricityWeaponBase()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetReplicateMovement(false);

	RootPivot = CreateDefaultSubobject<USceneComponent>(TEXT("WeaponRoot"));
	SetRootComponent(RootPivot);

	WeaponSkeletalMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("WeaponSkeletalMesh"));
	WeaponSkeletalMesh->SetupAttachment(RootPivot);
	WeaponSkeletalMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeaponSkeletalMesh->SetCastShadow(true);
	WeaponSkeletalMesh->bReceivesDecals = false;
}

void ATricityWeaponBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATricityWeaponBase, ReplicatedSkeletalMesh);
	DOREPLIFETIME(ATricityWeaponBase, WeaponId);
	DOREPLIFETIME(ATricityWeaponBase, WeaponStateTag);
	DOREPLIFETIME(ATricityWeaponBase, bIsHolstered);
}

void ATricityWeaponBase::ConfigureFromAsset(
	FName InWeaponId,
	TSoftObjectPtr<USkeletalMesh> InSkeletalMesh,
	FGameplayTag InStateTag,
	const FTransform& InMeshRelativeTransform)
{
	WeaponId = InWeaponId;
	ReplicatedSkeletalMesh = InSkeletalMesh;
	WeaponStateTag = InStateTag;
	if (WeaponSkeletalMesh)
	{
		WeaponSkeletalMesh->SetRelativeTransform(InMeshRelativeTransform);
	}
	ApplySkeletalMeshAsset();
}

void ATricityWeaponBase::ApplySkeletalMeshAsset()
{
	if (IsRunningDedicatedServer() || !WeaponSkeletalMesh)
	{
		return;
	}
	if (!ReplicatedSkeletalMesh.IsNull())
	{
		if (USkeletalMesh* Loaded = ReplicatedSkeletalMesh.LoadSynchronous())
		{
			WeaponSkeletalMesh->SetSkeletalMesh(Loaded);
			WeaponSkeletalMesh->SetVisibility(true);
		}
	}
}

void ATricityWeaponBase::AttachToOwnerMesh(
	USkeletalMeshComponent* OwnerMesh, FName SocketName, const FTransform& RelativeOffset, bool bHolstered)
{
	bIsHolstered = bHolstered;
	if (!OwnerMesh)
	{
		return;
	}
	const FName ResolvedSocket = (!SocketName.IsNone() && OwnerMesh->DoesSocketExist(SocketName)) ? SocketName : NAME_None;
	AttachToComponent(OwnerMesh, FAttachmentTransformRules::SnapToTargetNotIncludingScale, ResolvedSocket);
	SetActorRelativeTransform(RelativeOffset);
}

FTransform ATricityWeaponBase::GetMuzzleWorldTransform() const
{
	if (WeaponSkeletalMesh && WeaponSkeletalMesh->DoesSocketExist(MuzzleSocketName))
	{
		return WeaponSkeletalMesh->GetSocketTransform(MuzzleSocketName, RTS_World);
	}
	return GetActorTransform();
}

FTransform ATricityWeaponBase::GetLeftHandIKWorldTransform() const
{
	if (WeaponSkeletalMesh && WeaponSkeletalMesh->DoesSocketExist(LeftHandIKSocketName))
	{
		return WeaponSkeletalMesh->GetSocketTransform(LeftHandIKSocketName, RTS_World);
	}
	return FTransform(FRotator::ZeroRotator, FallbackLeftHandIKLocal) * GetActorTransform();
}

void ATricityWeaponBase::PlayFireAudioCue(TSoftObjectPtr<USoundBase> FireSound)
{
	if (IsRunningDedicatedServer() || FireSound.IsNull())
	{
		return;
	}
	if (USoundBase* Sound = FireSound.LoadSynchronous())
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, GetActorLocation(), 0.75f, 1.0f);
	}
}

void ATricityWeaponBase::OnRep_WeaponMesh()
{
	ApplySkeletalMeshAsset();
}

void ATricityWeaponBase::OnRep_HolsteredState()
{
	// Attachment updates are driven by EquipmentManagerComponent on replication
}
