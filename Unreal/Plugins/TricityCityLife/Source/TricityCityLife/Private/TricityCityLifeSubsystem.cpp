#include "TricityCityLifeSubsystem.h"
#include "TricityNpcAgentComponent.h"

void UTricityCityLifeSubsystem::Deinitialize() { Npcs.Reset(); Super::Deinitialize(); }
TStatId UTricityCityLifeSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UTricityCityLifeSubsystem, STATGROUP_Tickables); }
bool UTricityCityLifeSubsystem::IsTickable() const { return GetWorld() && !GetWorld()->IsNetMode(NM_Client); }

void UTricityCityLifeSubsystem::Tick(float DeltaTime)
{
    Accumulator += FMath::Min(DeltaTime, 0.25f);
    if (Accumulator >= SimulationStepSeconds) { const float Step = Accumulator; Accumulator = 0.0f; RunStep(Step); }
}

void UTricityCityLifeSubsystem::RegisterNpc(UTricityNpcAgentComponent* Npc) { if (IsValid(Npc)) Npcs.AddUnique(Npc); }
void UTricityCityLifeSubsystem::UnregisterNpc(UTricityNpcAgentComponent* Npc) { Npcs.Remove(Npc); if (Cursor >= Npcs.Num()) Cursor = 0; }
int32 UTricityCityLifeSubsystem::GetNpcCount() const { return Npcs.Num(); }
void UTricityCityLifeSubsystem::SetGameHour(float Hour) { CurrentGameHour = FMath::Fmod(FMath::Max(0.0f, Hour), 24.0f); }

int32 UTricityCityLifeSubsystem::CountArchetype(ETricityNpcArchetype Archetype) const
{
    int32 Count = 0; for (const UTricityNpcAgentComponent* N : Npcs) if (IsValid(N) && N->Identity.Archetype == Archetype) ++Count; return Count;
}

TArray<UTricityNpcAgentComponent*> UTricityCityLifeSubsystem::FindNearbyNpcs(FVector Location, float RadiusM) const
{
    TArray<UTricityNpcAgentComponent*> Out; const double RadiusSq = FMath::Square(static_cast<double>(RadiusM) * 100.0);
    for (UTricityNpcAgentComponent* N : Npcs) if (IsValid(N) && IsValid(N->GetOwner()) && FVector::DistSquared(Location, N->GetOwner()->GetActorLocation()) <= RadiusSq) Out.Add(N);
    return Out;
}

void UTricityCityLifeSubsystem::RunStep(float StepSeconds)
{
    Npcs.RemoveAll([](const TObjectPtr<UTricityNpcAgentComponent>& N) { return !IsValid(N) || !IsValid(N->GetOwner()); });
    if (Npcs.IsEmpty()) return;
    const float GameHoursDelta = StepSeconds * GameMinutesPerRealSecond / 60.0f;
    CurrentGameHour = FMath::Fmod(CurrentGameHour + GameHoursDelta, 24.0f);
    const int32 Count = FMath::Min(AgentsPerStep, Npcs.Num());
    for (int32 I = 0; I < Count; ++I) { if (Cursor >= Npcs.Num()) Cursor = 0; if (UTricityNpcAgentComponent* N = Npcs[Cursor++]) N->SimulateLifeStep(GameHoursDelta, CurrentGameHour); }
}
