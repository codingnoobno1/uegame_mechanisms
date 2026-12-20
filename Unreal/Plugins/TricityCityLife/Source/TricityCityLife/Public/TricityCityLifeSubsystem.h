#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricityCityLifeTypes.h"
#include "TricityCityLifeSubsystem.generated.h"

class UTricityNpcAgentComponent;
class UTricityNpcProfile;

UCLASS(BlueprintType)
class TRICITYCITYLIFE_API UTricityCityLifeSubsystem : public UTickableWorldSubsystem
{
    GENERATED_BODY()

public:
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="City Life", meta=(ClampMin="0.05")) float SimulationStepSeconds = 0.5f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="City Life", meta=(ClampMin="1")) int32 AgentsPerStep = 32;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="City Life", meta=(ClampMin="0.1")) float GameMinutesPerRealSecond = 1.0f;
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="City Life") float CurrentGameHour = 8.0f;

    virtual void Tick(float DeltaTime) override;
    virtual TStatId GetStatId() const override;
    virtual bool IsTickable() const override;
    virtual void Deinitialize() override;

    UFUNCTION(BlueprintCallable, Category="City Life") void RegisterNpc(UTricityNpcAgentComponent* Npc);
    UFUNCTION(BlueprintCallable, Category="City Life") void UnregisterNpc(UTricityNpcAgentComponent* Npc);
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="City Life") int32 GetNpcCount() const;
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="City Life") int32 CountArchetype(ETricityNpcArchetype Archetype) const;
    UFUNCTION(BlueprintCallable, Category="City Life") void SetGameHour(float Hour);
    UFUNCTION(BlueprintCallable, BlueprintPure, Category="City Life") TArray<UTricityNpcAgentComponent*> FindNearbyNpcs(FVector Location, float RadiusM) const;

private:
    UPROPERTY(Transient) TArray<TObjectPtr<UTricityNpcAgentComponent>> Npcs;
    float Accumulator = 0.0f;
    int32 Cursor = 0;
    void RunStep(float StepSeconds);
};
