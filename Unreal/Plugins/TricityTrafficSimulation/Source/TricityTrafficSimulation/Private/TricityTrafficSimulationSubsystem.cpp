#include "TricityTrafficSimulationSubsystem.h"
#include "TricityTrafficAgentComponent.h"
#include "TricityTrafficVehicleProfile.h"
#include "TricityMobilitySubsystem.h"
#include "TricityMobilityTypes.h"

void UTricityTrafficSimulationSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    NextAgentId = 1;
}

void UTricityTrafficSimulationSubsystem::Deinitialize()
{
    Agents.Reset(); LaneOccupancy.Reset(); LaneMetrics.Reset();
    Super::Deinitialize();
}

TStatId UTricityTrafficSimulationSubsystem::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UTricityTrafficSimulationSubsystem, STATGROUP_Tickables);
}

bool UTricityTrafficSimulationSubsystem::IsTickable() const
{
    return bTrafficEnabled && GetWorld() && !GetWorld()->IsNetMode(NM_Client);
}

void UTricityTrafficSimulationSubsystem::Tick(float DeltaTime)
{
    AccumulatedSeconds += FMath::Min(DeltaTime, 0.25f);
    const float Step = FMath::Max(0.02f, DensitySettings.SimulationStepSeconds);
    int32 CatchUpSteps = 0;
    while (AccumulatedSeconds >= Step && CatchUpSteps++ < 3)
    {
        AccumulatedSeconds -= Step;
        RunFixedStep(Step);
    }
}

int32 UTricityTrafficSimulationSubsystem::RegisterAgent(UTricityTrafficAgentComponent* Agent)
{
    if (!IsValid(Agent)) return INDEX_NONE;
    if (Agents.Contains(Agent)) return Agent->GetTrafficAgentId();
    const int32 Id = NextAgentId++;
    Agent->SetTrafficAgentId(Id);
    Agent->SetTrafficPaused(!bTrafficEnabled);
    Agents.Add(Agent);
    OnAgentRegistered.Broadcast(Id, Agent->GetOwner());
    return Id;
}

void UTricityTrafficSimulationSubsystem::UnregisterAgent(UTricityTrafficAgentComponent* Agent)
{
    if (!Agent) return;
    const int32 Id = Agent->GetTrafficAgentId();
    AActor* Actor = Agent->GetOwner();
    Agents.Remove(Agent);
    OnAgentUnregistered.Broadcast(Id, Actor);
}

void UTricityTrafficSimulationSubsystem::SetSimulationFocus(AActor* FocusActor) { SimulationFocus = FocusActor; }
int32 UTricityTrafficSimulationSubsystem::GetActiveAgentCount() const { return Agents.Num(); }
void UTricityTrafficSimulationSubsystem::SetTrafficEnabled(bool bEnabled)
{
    if (bTrafficEnabled == bEnabled) return;
    bTrafficEnabled = bEnabled;
    for (UTricityTrafficAgentComponent* Agent : Agents)
        if (IsValid(Agent)) Agent->SetTrafficPaused(!bTrafficEnabled);
}

void UTricityTrafficSimulationSubsystem::ConfigureDensitySettings(const FTricityTrafficDensitySettings& NewSettings)
{
    DensitySettings = NewSettings;
    DensitySettings.MaximumActiveVehicles = FMath::Max(0, DensitySettings.MaximumActiveVehicles);
    DensitySettings.MaximumFullDetailVehicles = FMath::Max(0, DensitySettings.MaximumFullDetailVehicles);
    DensitySettings.MaximumReducedDetailVehicles = FMath::Max(0, DensitySettings.MaximumReducedDetailVehicles);
    DensitySettings.FullDetailRadiusM = FMath::Max(1.0f, DensitySettings.FullDetailRadiusM);
    DensitySettings.ReducedDetailRadiusM = FMath::Max(DensitySettings.FullDetailRadiusM, DensitySettings.ReducedDetailRadiusM);
    DensitySettings.DespawnRadiusM = FMath::Max(DensitySettings.ReducedDetailRadiusM, DensitySettings.DespawnRadiusM);
    DensitySettings.SimulationStepSeconds = FMath::Clamp(DensitySettings.SimulationStepSeconds, 0.02f, 1.0f);
    DensitySettings.MaximumAgentsPerStep = FMath::Max(1, DensitySettings.MaximumAgentsPerStep);
}

TArray<FTricityTrafficAgentSnapshot> UTricityTrafficSimulationSubsystem::GetLaneAgents(FName LaneId) const
{
    const TArray<FTricityTrafficAgentSnapshot>* Found = LaneOccupancy.Find(LaneId);
    return Found ? *Found : TArray<FTricityTrafficAgentSnapshot>();
}

bool UTricityTrafficSimulationSubsystem::GetLaneMetrics(FName LaneId, FTricityLaneTrafficMetrics& Out) const
{
    const FTricityLaneTrafficMetrics* Found = LaneMetrics.Find(LaneId);
    if (!Found) return false;
    Out = *Found; return true;
}

void UTricityTrafficSimulationSubsystem::CompactAgents()
{
    Agents.RemoveAll([](const TObjectPtr<UTricityTrafficAgentComponent>& Agent) { return !IsValid(Agent) || !IsValid(Agent->GetOwner()); });
    if (StepCursor >= Agents.Num()) StepCursor = 0;
}

void UTricityTrafficSimulationSubsystem::RebuildOccupancyNow()
{
    LaneOccupancy.Reset();
    UTricityMobilitySubsystem* Mobility = GetWorld() ? GetWorld()->GetSubsystem<UTricityMobilitySubsystem>() : nullptr;
    for (UTricityTrafficAgentComponent* Agent : Agents)
    {
        if (!IsValid(Agent) || Agent->GetCurrentLaneId().IsNone()) continue;
        FTricityTrafficAgentSnapshot Snapshot;
        Snapshot.AgentId = Agent->GetTrafficAgentId();
        Snapshot.CurrentLaneId = Agent->GetCurrentLaneId();
        Snapshot.DistanceAlongLaneM = Agent->RouteProgress.DistanceAlongLaneM;
        Snapshot.SpeedKmh = Agent->GetObservedSpeedKmh();
        Snapshot.LengthM = Agent->Profile ? Agent->Profile->LengthM : 4.5f;
        Snapshot.State = Agent->State;
        Snapshot.DetailTier = Agent->DetailTier;
        Snapshot.Actor = Agent->GetOwner();
        LaneOccupancy.FindOrAdd(Snapshot.CurrentLaneId).Add(Snapshot);

        if (Mobility && Agent->RouteProgress.LaneLengthM <= 0.0f)
        {
            FTricityLaneRecord Lane;
            if (Mobility->FindLane(Snapshot.CurrentLaneId, Lane))
            {
                float LengthCm = 0.0f;
                for (int32 I = 1; I < Lane.CenterlineCm.Num(); ++I) LengthCm += FVector::Distance(Lane.CenterlineCm[I - 1], Lane.CenterlineCm[I]);
                Agent->RouteProgress.LaneLengthM = LengthCm / 100.0f;
            }
        }
    }
    for (TPair<FName, TArray<FTricityTrafficAgentSnapshot>>& Pair : LaneOccupancy)
        Pair.Value.Sort([](const FTricityTrafficAgentSnapshot& A, const FTricityTrafficAgentSnapshot& B) { return A.DistanceAlongLaneM < B.DistanceAlongLaneM; });
    BuildMetrics();
}

void UTricityTrafficSimulationSubsystem::BuildMetrics()
{
    LaneMetrics.Reset();
    for (const TPair<FName, TArray<FTricityTrafficAgentSnapshot>>& Pair : LaneOccupancy)
    {
        FTricityLaneTrafficMetrics& M = LaneMetrics.Add(Pair.Key);
        M.LaneId = Pair.Key; M.VehicleCount = Pair.Value.Num();
        float SpeedSum = 0.0f; float OccupiedM = 0.0f; float QueueM = 0.0f;
        for (const FTricityTrafficAgentSnapshot& S : Pair.Value)
        {
            SpeedSum += S.SpeedKmh; OccupiedM += S.LengthM + 2.0f;
            if (S.SpeedKmh < 5.0f) QueueM += S.LengthM + 2.0f;
        }
        M.MeanSpeedKmh = M.VehicleCount > 0 ? SpeedSum / M.VehicleCount : 0.0f;
        M.Occupancy01 = FMath::Clamp(OccupiedM / 100.0f, 0.0f, 1.0f);
        M.QueueLengthM = QueueM;
    }
}

void UTricityTrafficSimulationSubsystem::UpdateDetailTiers()
{
    AActor* Focus = SimulationFocus.Get();
    if (!Focus)
    {
        if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) Focus = PC->GetPawn();
    }
    if (!Focus) return;
    struct FCandidate { UTricityTrafficAgentComponent* Agent; double DistanceSq; };
    TArray<FCandidate> Candidates;
    for (UTricityTrafficAgentComponent* Agent : Agents)
        if (IsValid(Agent) && IsValid(Agent->GetOwner())) Candidates.Add({Agent, FVector::DistSquared(Focus->GetActorLocation(), Agent->GetOwner()->GetActorLocation())});
    Candidates.Sort([](const FCandidate& A, const FCandidate& B) { return A.DistanceSq < B.DistanceSq; });
    int32 FullCount = 0, ReducedCount = 0;
    const double FullSq = FMath::Square(static_cast<double>(DensitySettings.FullDetailRadiusM) * 100.0);
    const double ReducedSq = FMath::Square(static_cast<double>(DensitySettings.ReducedDetailRadiusM) * 100.0);
    for (const FCandidate& C : Candidates)
    {
        ETricityTrafficDetailTier Tier = ETricityTrafficDetailTier::Kinematic;
        if (C.DistanceSq <= FullSq && FullCount++ < DensitySettings.MaximumFullDetailVehicles) Tier = ETricityTrafficDetailTier::Full;
        else if (C.DistanceSq <= ReducedSq && ReducedCount++ < DensitySettings.MaximumReducedDetailVehicles) Tier = ETricityTrafficDetailTier::Reduced;
        C.Agent->SetDetailTier(Tier);
    }
}

void UTricityTrafficSimulationSubsystem::RunFixedStep(float Step)
{
    CompactAgents();
    if (Agents.IsEmpty()) return;
    RebuildOccupancyNow();
    UpdateDetailTiers();
    const int32 Count = FMath::Min(DensitySettings.MaximumAgentsPerStep, Agents.Num());
    for (int32 N = 0; N < Count; ++N)
    {
        if (StepCursor >= Agents.Num()) StepCursor = 0;
        UTricityTrafficAgentComponent* Agent = Agents[StepCursor++];
        if (!IsValid(Agent)) continue;
        const TArray<FTricityTrafficAgentSnapshot>* Lane = LaneOccupancy.Find(Agent->GetCurrentLaneId());
        const FTricityTrafficAgentSnapshot* Leader = nullptr;
        float Gap = TNumericLimits<float>::Max();
        if (Lane)
        {
            for (const FTricityTrafficAgentSnapshot& Candidate : *Lane)
            {
                if (Candidate.AgentId == Agent->GetTrafficAgentId() || Candidate.DistanceAlongLaneM <= Agent->RouteProgress.DistanceAlongLaneM) continue;
                Leader = &Candidate;
                const float OwnLength = Agent->Profile ? Agent->Profile->LengthM : 4.5f;
                Gap = Candidate.DistanceAlongLaneM - Agent->RouteProgress.DistanceAlongLaneM - 0.5f * (Candidate.LengthM + OwnLength);
                break;
            }
        }
        Agent->SimulateTrafficStep(Step, Leader, Gap);
    }
}
