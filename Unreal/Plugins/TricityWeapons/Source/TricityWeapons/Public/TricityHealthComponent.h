#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TricityHealthComponent.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnTricityHealthChanged, float, NewHealth, float, MaxHealth, AActor*, DamageCauser);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTricityEliminated, AActor*, Victim, AActor*, Eliminator);

/** Server-authoritative health & damage component. Clients cannot assign health or deal damage directly. */
UCLASS(ClassGroup=(Tricity), meta=(BlueprintSpawnableComponent))
class TRICITYWEAPONS_API UTricityHealthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTricityHealthComponent();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UFUNCTION(BlueprintCallable, Category = "Tricity|Health")
	float ServerApplyDamage(float RawDamage, AActor* InstigatorActor, const FString& WeaponName = TEXT(""));

	UFUNCTION(BlueprintCallable, Category = "Tricity|Health")
	float ServerHeal(float HealAmount);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Health")
	void ServerResetHealth();

	UFUNCTION(BlueprintPure, Category = "Tricity|Health")
	float GetHealth() const { return Health; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Health")
	float GetMaxHealth() const { return MaxHealth; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Health")
	float GetHealthNormalized() const { return MaxHealth > 0.0f ? FMath::Clamp(Health / MaxHealth, 0.0f, 1.0f) : 0.0f; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Health")
	bool IsEliminated() const { return bEliminated; }

	UFUNCTION(BlueprintPure, Category = "Tricity|Health")
	FString GetLastDamageSource() const { return LastDamageSource; }

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Health")
	FOnTricityHealthChanged OnHealthChanged;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Health")
	FOnTricityEliminated OnEliminated;

private:
	UPROPERTY(EditDefaultsOnly, Replicated, Category = "Tricity|Health")
	float MaxHealth = 100.0f;

	UPROPERTY(ReplicatedUsing = OnRep_Health)
	float Health = 100.0f;

	UPROPERTY(ReplicatedUsing = OnRep_Eliminated)
	bool bEliminated = false;

	UPROPERTY(Replicated)
	FString LastDamageSource;

	UFUNCTION() void OnRep_Health();
	UFUNCTION() void OnRep_Eliminated();
};
