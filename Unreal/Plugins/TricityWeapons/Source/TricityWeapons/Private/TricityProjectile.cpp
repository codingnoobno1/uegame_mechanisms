// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#include "TricityProjectile.h"
#include "TricityHealthComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

ATricityProjectile::ATricityProjectile()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	SetReplicateMovement(true);
	InitialLifeSpan = 2.5f;

	CollisionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("CollisionSphere"));
	CollisionSphere->InitSphereRadius(6.0f);
	CollisionSphere->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	CollisionSphere->SetCollisionObjectType(ECC_WorldDynamic);
	CollisionSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	CollisionSphere->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	CollisionSphere->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	CollisionSphere->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
	CollisionSphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	CollisionSphere->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Block);
	CollisionSphere->SetNotifyRigidBodyCollision(true);
	SetRootComponent(CollisionSphere);

	TracerMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TracerMesh"));
	TracerMesh->SetupAttachment(CollisionSphere);
	TracerMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TracerMesh->SetCastShadow(false);
	TracerMesh->SetRelativeScale3D(FVector(0.32f, 0.03f, 0.03f));

	ProjectileMovement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("ProjectileMovement"));
	ProjectileMovement->UpdatedComponent = CollisionSphere;
	ProjectileMovement->InitialSpeed = 18000.0f;
	ProjectileMovement->MaxSpeed = 18000.0f;
	ProjectileMovement->bRotationFollowsVelocity = true;
	ProjectileMovement->bShouldBounce = false;
	ProjectileMovement->ProjectileGravityScale = 0.06f;
}

void ATricityProjectile::BeginPlay()
{
	Super::BeginPlay();

	if (GetOwner())
	{
		CollisionSphere->IgnoreActorWhenMoving(GetOwner(), true);
	}
	if (GetInstigator())
	{
		CollisionSphere->IgnoreActorWhenMoving(GetInstigator(), true);
	}

	if (!IsRunningDedicatedServer() && TracerMesh && !TracerMesh->GetStaticMesh())
	{
		if (UStaticMesh* SphereMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
		{
			TracerMesh->SetStaticMesh(SphereMesh);
		}
	}

	if (HasAuthority())
	{
		CollisionSphere->OnComponentHit.AddDynamic(this, &ATricityProjectile::HandleProjectileHit);
	}
}

void ATricityProjectile::ConfigureProjectile(float InDamage, float InSpeedCmPerSec, const FString& InWeaponLabel, AActor* InOwnerWeapon)
{
	BaseDamage = FMath::Max(0.0f, InDamage);
	WeaponSourceLabel = InWeaponLabel.IsEmpty() ? TEXT("Tricity Projectile") : InWeaponLabel;
	if (InOwnerWeapon && CollisionSphere)
	{
		CollisionSphere->IgnoreActorWhenMoving(InOwnerWeapon, true);
	}
	if (ProjectileMovement && InSpeedCmPerSec > 100.0f)
	{
		ProjectileMovement->InitialSpeed = InSpeedCmPerSec;
		ProjectileMovement->MaxSpeed = InSpeedCmPerSec;
		ProjectileMovement->Velocity = GetActorForwardVector() * InSpeedCmPerSec;
	}
}

void ATricityProjectile::HandleProjectileHit(
	UPrimitiveComponent* HitComp,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	FVector NormalImpulse,
	const FHitResult& Hit)
{
	if (!HasAuthority() || bHasImpacted)
	{
		return;
	}
	if (OtherActor == GetOwner() || OtherActor == GetInstigator())
	{
		return;
	}

	bHasImpacted = true;
	bool bHitDamageable = false;
	if (OtherActor)
	{
		if (UTricityHealthComponent* Health = OtherActor->FindComponentByClass<UTricityHealthComponent>())
		{
			Health->ServerApplyDamage(BaseDamage, GetInstigator() ? static_cast<AActor*>(GetInstigator()) : GetOwner(), WeaponSourceLabel);
			bHitDamageable = true;
		}
	}

	Multicast_OnImpact(Hit.ImpactPoint, Hit.ImpactNormal, bHitDamageable);
	Destroy();
}

void ATricityProjectile::Multicast_OnImpact_Implementation(
	FVector_NetQuantize ImpactPoint,
	FVector_NetQuantizeNormal ImpactNormal,
	bool bHitDamageableTarget)
{
	if (IsRunningDedicatedServer())
	{
		return;
	}
	if (!ImpactSoundAsset.IsNull())
	{
		if (USoundBase* Sound = ImpactSoundAsset.LoadSynchronous())
		{
			UGameplayStatics::PlaySoundAtLocation(this, Sound, ImpactPoint, 0.55f, bHitDamageableTarget ? 1.15f : 0.95f);
		}
	}
	OnProjectileImpacted.Broadcast(ImpactPoint, ImpactNormal, bHitDamageableTarget);
}
