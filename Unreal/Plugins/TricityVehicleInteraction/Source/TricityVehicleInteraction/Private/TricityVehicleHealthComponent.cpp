// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#include "TricityVehicleHealthComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Net/UnrealNetwork.h"

UTricityVehicleHealthComponent::UTricityVehicleHealthComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetIsReplicatedByDefault(true);
}

UTricityVehicleHealthComponent* UTricityVehicleHealthComponent::FindVehicleHealthComponent(const AActor* Actor)
{
	return Actor ? Actor->FindComponentByClass<UTricityVehicleHealthComponent>() : nullptr;
}

void UTricityVehicleHealthComponent::BeginPlay()
{
	Super::BeginPlay();
	Health = MaxHealth;
	DamageStage = ETricityVehicleDamageStage::Pristine;

	if (bBindOwnerCollisionAutomatically && GetOwner() && GetOwner()->HasAuthority())
	{
		if (UPrimitiveComponent* RootPrim = Cast<UPrimitiveComponent>(GetOwner()->GetRootComponent()))
		{
			RootPrim->SetNotifyRigidBodyCollision(true);
			RootPrim->OnComponentHit.AddDynamic(this, &UTricityVehicleHealthComponent::HandleOwnerHit);
		}
	}
}

void UTricityVehicleHealthComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UTricityVehicleHealthComponent, MaxHealth);
	DOREPLIFETIME(UTricityVehicleHealthComponent, Health);
	DOREPLIFETIME(UTricityVehicleHealthComponent, ArmorTier);
	DOREPLIFETIME(UTricityVehicleHealthComponent, DamageStage);
	DOREPLIFETIME(UTricityVehicleHealthComponent, BlownTireMask);
}

void UTricityVehicleHealthComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	if (GetOwner() && GetOwner()->HasAuthority() && DamageStage == ETricityVehicleDamageStage::EngineFire && EngineFireDrainPerSec > 0.0f)
	{
		ServerApplyVehicleDamage(EngineFireDrainPerSec * DeltaTime, GetOwner(), true);
	}
}

float UTricityVehicleHealthComponent::ServerApplyVehicleDamage(float RawDamage, AActor* InstigatorActor, bool bIgnoreArmor)
{
	if (GetOwner() && !GetOwner()->HasAuthority())
	{
		return 0.0f;
	}
	if (IsDestroyed() || RawDamage <= 0.0f)
	{
		return 0.0f;
	}

	const float ScaledDamage = bIgnoreArmor ? RawDamage : (RawDamage * GetArmorMultiplier());
	const float PrevHealth = Health;
	Health = FMath::Clamp(Health - ScaledDamage, 0.0f, MaxHealth);
	const float Applied = PrevHealth - Health;

	if (Applied > 0.0f)
	{
		OnHealthChanged.Broadcast(Health, MaxHealth, InstigatorActor);
		RefreshDamageStage(InstigatorActor);
	}
	return Applied;
}

void UTricityVehicleHealthComponent::ServerSetArmorTier(int32 NewArmorTier)
{
	if (GetOwner() && !GetOwner()->HasAuthority())
	{
		return;
	}
	ArmorTier = FMath::Clamp(NewArmorTier, 0, 3);
}

bool UTricityVehicleHealthComponent::ServerBlowTire(int32 WheelIndex)
{
	if (GetOwner() && !GetOwner()->HasAuthority())
	{
		return false;
	}
	if (WheelIndex < 0 || WheelIndex >= 4)
	{
		return false;
	}
	const uint8 Bit = static_cast<uint8>(1u << WheelIndex);
	if ((BlownTireMask & Bit) != 0)
	{
		return false;
	}
	BlownTireMask |= Bit;
	OnTireBlown.Broadcast(WheelIndex, BlownTireMask);
	return true;
}

void UTricityVehicleHealthComponent::ServerRepairVehicle()
{
	if (GetOwner() && !GetOwner()->HasAuthority())
	{
		return;
	}
	const ETricityVehicleDamageStage OldStage = DamageStage;
	Health = MaxHealth;
	BlownTireMask = 0;
	DamageStage = ETricityVehicleDamageStage::Pristine;
	SetComponentTickEnabled(false);

	OnHealthChanged.Broadcast(Health, MaxHealth, GetOwner());
	if (OldStage != DamageStage)
	{
		OnDamageStageChanged.Broadcast(OldStage, DamageStage);
	}
}

bool UTricityVehicleHealthComponent::IsTireBlown(int32 WheelIndex) const
{
	if (WheelIndex < 0 || WheelIndex >= 4)
	{
		return false;
	}
	return (BlownTireMask & static_cast<uint8>(1u << WheelIndex)) != 0;
}

int32 UTricityVehicleHealthComponent::GetBlownTireCount() const
{
	int32 Count = 0;
	for (int32 i = 0; i < 4; ++i)
	{
		if (IsTireBlown(i))
		{
			++Count;
		}
	}
	return Count;
}

void UTricityVehicleHealthComponent::HandleOwnerHit(
	UPrimitiveComponent* HitComp,
	AActor* OtherActor,
	UPrimitiveComponent* OtherComp,
	FVector NormalImpulse,
	const FHitResult& Hit)
{
	AActor* Owner = GetOwner();
	if (!Owner || !Owner->HasAuthority() || IsDestroyed() || OtherActor == Owner)
	{
		return;
	}

	const UWorld* World = GetWorld();
	const double Now = World ? World->GetTimeSeconds() : 0.0;
	if (Now - LastImpactTimeSec < ImpactCooldownSec)
	{
		return;
	}

	const FVector MyVel = Owner->GetVelocity();
	const FVector OtherVel = OtherActor ? OtherActor->GetVelocity() : FVector::ZeroVector;
	const FVector RelVel = MyVel - OtherVel;
	const float ImpactSpeed = FMath::Abs(FVector::DotProduct(RelVel, Hit.ImpactNormal.GetSafeNormal()));

	if (ImpactSpeed < MinImpactSpeedCmPerSec)
	{
		return;
	}

	LastImpactTimeSec = Now;
	const float ExcessMps = (ImpactSpeed - MinImpactSpeedCmPerSec) / 100.0f;
	const float Damage = ExcessMps * ImpactDamagePerMps;
	ServerApplyVehicleDamage(Damage, OtherActor, false);
}

ETricityVehicleDamageStage UTricityVehicleHealthComponent::ComputeStageForHealth(float InHealth) const
{
	if (InHealth <= 0.0f || MaxHealth <= 0.0f)
	{
		return ETricityVehicleDamageStage::Destroyed;
	}
	const float Pct = InHealth / MaxHealth;
	if (Pct <= 0.15f) return ETricityVehicleDamageStage::EngineFire;
	if (Pct <= 0.35f) return ETricityVehicleDamageStage::HeavySmoke;
	if (Pct <= 0.65f) return ETricityVehicleDamageStage::LightSmoke;
	return ETricityVehicleDamageStage::Pristine;
}

void UTricityVehicleHealthComponent::RefreshDamageStage(AActor* InstigatorActor)
{
	const ETricityVehicleDamageStage OldStage = DamageStage;
	const ETricityVehicleDamageStage NewStage = ComputeStageForHealth(Health);
	if (OldStage == NewStage)
	{
		return;
	}

	DamageStage = NewStage;
	SetComponentTickEnabled(DamageStage == ETricityVehicleDamageStage::EngineFire);
	OnDamageStageChanged.Broadcast(OldStage, NewStage);

	if (DamageStage == ETricityVehicleDamageStage::Destroyed)
	{
		OnVehicleDestroyed.Broadcast(GetOwner(), InstigatorActor);
	}
}

float UTricityVehicleHealthComponent::GetArmorMultiplier() const
{
	switch (ArmorTier)
	{
	case 1: return 0.75f;
	case 2: return 0.55f;
	case 3: return 0.40f;
	default: return 1.0f;
	}
}

void UTricityVehicleHealthComponent::OnRep_Health()
{
	OnHealthChanged.Broadcast(Health, MaxHealth, nullptr);
}

void UTricityVehicleHealthComponent::OnRep_DamageStage(ETricityVehicleDamageStage OldStage)
{
	if (OldStage != DamageStage)
	{
		OnDamageStageChanged.Broadcast(OldStage, DamageStage);
		if (DamageStage == ETricityVehicleDamageStage::Destroyed)
		{
			OnVehicleDestroyed.Broadcast(GetOwner(), nullptr);
		}
	}
}

void UTricityVehicleHealthComponent::OnRep_BlownTireMask(uint8 OldMask)
{
	const uint8 Diff = static_cast<uint8>(BlownTireMask & ~OldMask);
	for (int32 i = 0; i < 4; ++i)
	{
		if ((Diff & static_cast<uint8>(1u << i)) != 0)
		{
			OnTireBlown.Broadcast(i, BlownTireMask);
		}
	}
}
