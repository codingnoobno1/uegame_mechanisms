#include "TricityHealthComponent.h"
#include "GameFramework/Actor.h"
#include "Net/UnrealNetwork.h"

UTricityHealthComponent::UTricityHealthComponent()
{
	SetIsReplicatedByDefault(true);
}

UTricityHealthComponent* UTricityHealthComponent::FindHealthComponent(const AActor* Actor)
{
	return Actor ? Actor->FindComponentByClass<UTricityHealthComponent>() : nullptr;
}

void UTricityHealthComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UTricityHealthComponent, MaxHealth);
	DOREPLIFETIME(UTricityHealthComponent, Health);
	DOREPLIFETIME(UTricityHealthComponent, MaxShield);
	DOREPLIFETIME(UTricityHealthComponent, Shield);
	DOREPLIFETIME(UTricityHealthComponent, DeathState);
	DOREPLIFETIME(UTricityHealthComponent, bEliminated);
	DOREPLIFETIME(UTricityHealthComponent, bDamageImmune);
	DOREPLIFETIME(UTricityHealthComponent, LastDamageSource);
}

float UTricityHealthComponent::ServerApplyDamage(float RawDamage, AActor* InstigatorActor, const FString& WeaponName)
{
	if (GetOwner() && !GetOwner()->HasAuthority())
	{
		return 0.0f;
	}
	if (IsDeadOrDying() || bDamageImmune || RawDamage <= 0.0f)
	{
		return 0.0f;
	}

	float RemainingDamage = RawDamage;
	float TotalApplied = 0.0f;

	// Shield absorbs damage first (Lyra shield-before-health pattern)
	if (Shield > 0.0f && RemainingDamage > 0.0f)
	{
		const float PrevShield = Shield;
		Shield = FMath::Clamp(Shield - RemainingDamage, 0.0f, MaxShield);
		const float ShieldAbsorbed = PrevShield - Shield;
		RemainingDamage -= ShieldAbsorbed;
		TotalApplied += ShieldAbsorbed;
		if (ShieldAbsorbed > 0.0f)
		{
			OnShieldChanged.Broadcast(Shield, MaxShield, InstigatorActor);
		}
	}

	LastDamageSource = WeaponName.IsEmpty() ? TEXT("Unknown") : WeaponName;

	if (RemainingDamage > 0.0f)
	{
		const float PrevHealth = Health;
		Health = FMath::Clamp(Health - RemainingDamage, 0.0f, MaxHealth);
		const float HealthLost = PrevHealth - Health;
		TotalApplied += HealthLost;
		OnHealthChanged.Broadcast(Health, MaxHealth, InstigatorActor);
	}

	if (Health <= 0.0f && !IsDeadOrDying())
	{
		StartDeathInternal(InstigatorActor);
	}
	return TotalApplied;
}

float UTricityHealthComponent::ServerHeal(float HealAmount)
{
	if (GetOwner() && !GetOwner()->HasAuthority()) return 0.0f;
	if (IsDeadOrDying() || HealAmount <= 0.0f) return 0.0f;
	const float Prev = Health;
	Health = FMath::Clamp(Health + HealAmount, 0.0f, MaxHealth);
	const float Delta = Health - Prev;
	if (Delta > 0.0f)
	{
		OnHealthChanged.Broadcast(Health, MaxHealth, GetOwner());
	}
	return Delta;
}

float UTricityHealthComponent::ServerRestoreShield(float ShieldAmount)
{
	if (GetOwner() && !GetOwner()->HasAuthority()) return 0.0f;
	if (IsDeadOrDying() || ShieldAmount <= 0.0f || MaxShield <= 0.0f) return 0.0f;
	const float Prev = Shield;
	Shield = FMath::Clamp(Shield + ShieldAmount, 0.0f, MaxShield);
	const float Delta = Shield - Prev;
	if (Delta > 0.0f)
	{
		OnShieldChanged.Broadcast(Shield, MaxShield, GetOwner());
	}
	return Delta;
}

void UTricityHealthComponent::ServerSetDamageImmunity(bool bImmune)
{
	if (GetOwner() && !GetOwner()->HasAuthority()) return;
	bDamageImmune = bImmune;
}

void UTricityHealthComponent::ServerDamageSelfDestruct(bool bFellOutOfWorld)
{
	if (GetOwner() && !GetOwner()->HasAuthority()) return;
	if (IsDeadOrDying()) return;

	if (Shield > 0.0f)
	{
		Shield = 0.0f;
		OnShieldChanged.Broadcast(Shield, MaxShield, GetOwner());
	}
	Health = 0.0f;
	LastDamageSource = bFellOutOfWorld ? TEXT("FellOutOfWorld") : TEXT("SelfDestruct");
	OnHealthChanged.Broadcast(Health, MaxHealth, GetOwner());
	StartDeathInternal(GetOwner());
}

void UTricityHealthComponent::ServerFinishDeath()
{
	if (GetOwner() && !GetOwner()->HasAuthority()) return;
	if (DeathState != ETricityDeathState::DeathStarted) return;

	DeathState = ETricityDeathState::DeathFinished;
	OnDeathFinished.Broadcast(GetOwner());
}

void UTricityHealthComponent::ServerResetHealth()
{
	if (GetOwner() && !GetOwner()->HasAuthority()) return;
	bEliminated = false;
	bDamageImmune = false;
	DeathState = ETricityDeathState::NotDead;
	Health = MaxHealth;
	Shield = 0.0f;
	LastDamageSource.Empty();
	OnHealthChanged.Broadcast(Health, MaxHealth, GetOwner());
	OnShieldChanged.Broadcast(Shield, MaxShield, GetOwner());
}

void UTricityHealthComponent::StartDeathInternal(AActor* InstigatorActor)
{
	if (DeathState != ETricityDeathState::NotDead)
	{
		return;
	}
	DeathState = ETricityDeathState::DeathStarted;
	bEliminated = true;
	OnDeathStarted.Broadcast(GetOwner());
	OnEliminated.Broadcast(GetOwner(), InstigatorActor);
}

void UTricityHealthComponent::OnRep_Health()
{
	OnHealthChanged.Broadcast(Health, MaxHealth, nullptr);
}

void UTricityHealthComponent::OnRep_Shield()
{
	OnShieldChanged.Broadcast(Shield, MaxShield, nullptr);
}

void UTricityHealthComponent::OnRep_DeathState(ETricityDeathState OldDeathState)
{
	if (OldDeathState == ETricityDeathState::NotDead)
	{
		if (DeathState == ETricityDeathState::DeathStarted)
		{
			OnDeathStarted.Broadcast(GetOwner());
		}
		else if (DeathState == ETricityDeathState::DeathFinished)
		{
			OnDeathStarted.Broadcast(GetOwner());
			OnDeathFinished.Broadcast(GetOwner());
		}
	}
	else if (OldDeathState == ETricityDeathState::DeathStarted && DeathState == ETricityDeathState::DeathFinished)
	{
		OnDeathFinished.Broadcast(GetOwner());
	}
}

void UTricityHealthComponent::OnRep_Eliminated()
{
	if (bEliminated)
	{
		OnEliminated.Broadcast(GetOwner(), nullptr);
	}
}
