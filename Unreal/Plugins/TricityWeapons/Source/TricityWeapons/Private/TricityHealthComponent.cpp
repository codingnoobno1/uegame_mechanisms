#include "TricityHealthComponent.h"
#include "GameFramework/Actor.h"
#include "Net/UnrealNetwork.h"

UTricityHealthComponent::UTricityHealthComponent()
{
	SetIsReplicatedByDefault(true);
}

void UTricityHealthComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UTricityHealthComponent, MaxHealth);
	DOREPLIFETIME(UTricityHealthComponent, Health);
	DOREPLIFETIME(UTricityHealthComponent, bEliminated);
	DOREPLIFETIME(UTricityHealthComponent, LastDamageSource);
}

float UTricityHealthComponent::ServerApplyDamage(float RawDamage, AActor* InstigatorActor, const FString& WeaponName)
{
	if (GetOwner() && !GetOwner()->HasAuthority())
	{
		return 0.0f;
	}
	if (bEliminated || RawDamage <= 0.0f)
	{
		return 0.0f;
	}
	const float Prev = Health;
	Health = FMath::Clamp(Health - RawDamage, 0.0f, MaxHealth);
	LastDamageSource = WeaponName.IsEmpty() ? TEXT("Unknown") : WeaponName;
	OnHealthChanged.Broadcast(Health, MaxHealth, InstigatorActor);

	if (Health <= 0.0f && !bEliminated)
	{
		bEliminated = true;
		OnEliminated.Broadcast(GetOwner(), InstigatorActor);
	}
	return Prev - Health;
}

float UTricityHealthComponent::ServerHeal(float HealAmount)
{
	if (GetOwner() && !GetOwner()->HasAuthority()) return 0.0f;
	if (bEliminated || HealAmount <= 0.0f) return 0.0f;
	const float Prev = Health;
	Health = FMath::Clamp(Health + HealAmount, 0.0f, MaxHealth);
	OnHealthChanged.Broadcast(Health, MaxHealth, GetOwner());
	return Health - Prev;
}

void UTricityHealthComponent::ServerResetHealth()
{
	if (GetOwner() && !GetOwner()->HasAuthority()) return;
	bEliminated = false;
	Health = MaxHealth;
	LastDamageSource.Empty();
	OnHealthChanged.Broadcast(Health, MaxHealth, GetOwner());
}

void UTricityHealthComponent::OnRep_Health()
{
	OnHealthChanged.Broadcast(Health, MaxHealth, nullptr);
}

void UTricityHealthComponent::OnRep_Eliminated()
{
	if (bEliminated)
	{
		OnEliminated.Broadcast(GetOwner(), nullptr);
	}
}
