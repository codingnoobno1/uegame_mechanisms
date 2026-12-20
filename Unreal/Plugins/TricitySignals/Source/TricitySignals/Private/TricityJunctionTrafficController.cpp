#include "TricityJunctionTrafficController.h"
#include "TricitySignalPlan.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "GameFramework/GameStateBase.h"

ATricityJunctionTrafficController::ATricityJunctionTrafficController()
{
    PrimaryActorTick.bCanEverTick = false;
    bReplicates = true;
    bAlwaysRelevant = true;
    NetUpdateFrequency = 2.0f;
}

void ATricityJunctionTrafficController::BeginPlay()
{
    Super::BeginPlay();
    if (HasAuthority() && bStartAutomatically) StartController();
}

void ATricityJunctionTrafficController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ATricityJunctionTrafficController, RuntimeState);
    DOREPLIFETIME(ATricityJunctionTrafficController, bEmergencyAllRed);
}

bool ATricityJunctionTrafficController::StartController()
{
    if (!HasAuthority() || !IsValid(SignalPlan) || !SignalPlan->ValidatePlan().IsEmpty()) return false;
    bEmergencyAllRed = false;
    EnterPhase(0);
    return true;
}

void ATricityJunctionTrafficController::StopController()
{
    if (!HasAuthority()) return;
    GetWorldTimerManager().ClearTimer(PhaseTimer);
    RuntimeState = FTricitySignalRuntimeState();
    PendingPhaseIndex = INDEX_NONE;
    BroadcastState();
}

void ATricityJunctionTrafficController::RequestDemand(FName GroupId, ETricitySignalDemand Demand)
{
    if (!HasAuthority() || GroupId.IsNone()) return;
    if (Demand == ETricitySignalDemand::None) PendingDemand.Remove(GroupId); else PendingDemand.Add(GroupId, Demand);
}

void ATricityJunctionTrafficController::SetEmergencyAllRed(bool bEnabled)
{
    if (!HasAuthority() || bEmergencyAllRed == bEnabled) return;
    bEmergencyAllRed = bEnabled;
    if (bEnabled) GetWorldTimerManager().ClearTimer(PhaseTimer); else StartController();
    BroadcastState();
    ForceNetUpdate();
}

ETricitySignalAspect ATricityJunctionTrafficController::GetGroupAspect(FName GroupId) const
{
    if (bEmergencyAllRed) return ETricitySignalAspect::Red;
    for (const FTricitySignalGroupState& State : RuntimeState.GroupStates) if (State.GroupId == GroupId) return State.Aspect;
    return bFailSafeAllRed ? ETricitySignalAspect::Red : ETricitySignalAspect::Dark;
}

bool ATricityJunctionTrafficController::IsLaneProceedAllowed(FName LaneId) const
{
    if (bEmergencyAllRed || !SignalPlan || !SignalPlan->Phases.IsValidIndex(RuntimeState.PhaseIndex)) return false;
    const FTricitySignalPhase& Phase = SignalPlan->Phases[RuntimeState.PhaseIndex];
    if (!Phase.ServedIncomingLaneIds.Contains(LaneId)) return false;
    for (const FTricitySignalGroupState& State : RuntimeState.GroupStates)
        if (State.Aspect == ETricitySignalAspect::Green || State.Aspect == ETricitySignalAspect::FlashingAmber) return true;
    return false;
}

float ATricityJunctionTrafficController::GetPhaseElapsedSeconds() const
{
    const UWorld* World = GetWorld();
    return World ? FMath::Max(0.0f, World->GetGameState() ? World->GetGameState()->GetServerWorldTimeSeconds() - RuntimeState.PhaseStartedServerTime : 0.0f) : 0.0f;
}

void ATricityJunctionTrafficController::EnterPhase(int32 Index)
{
    if (!HasAuthority() || !SignalPlan || !SignalPlan->Phases.IsValidIndex(Index)) return;
    const FTricitySignalPhase& Phase = SignalPlan->Phases[Index];
    RuntimeState.PhaseIndex = Index;
    RuntimeState.PhaseId = Phase.PhaseId;
    RuntimeState.GroupStates = Phase.GroupStates;
    RuntimeState.PhaseStartedServerTime = GetWorld()->GetGameState() ? GetWorld()->GetGameState()->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    for (const FTricitySignalGroupState& State : Phase.GroupStates) PendingDemand.Remove(State.GroupId);
    GetWorldTimerManager().SetTimer(PhaseTimer, this, &ATricityJunctionTrafficController::EvaluatePhaseEnd, Phase.MinimumDurationSeconds, false);
    BroadcastState();
    ForceNetUpdate();
}

bool ATricityJunctionTrafficController::CurrentPhaseHasDemand() const
{
    if (!SignalPlan || !SignalPlan->Phases.IsValidIndex(RuntimeState.PhaseIndex)) return false;
    for (const FTricitySignalGroupState& State : SignalPlan->Phases[RuntimeState.PhaseIndex].GroupStates) if (PendingDemand.Contains(State.GroupId)) return true;
    return false;
}

void ATricityJunctionTrafficController::EvaluatePhaseEnd()
{
    if (!HasAuthority() || bEmergencyAllRed || !SignalPlan || !SignalPlan->Phases.IsValidIndex(RuntimeState.PhaseIndex)) return;
    const FTricitySignalPhase& Phase = SignalPlan->Phases[RuntimeState.PhaseIndex];
    const float Elapsed = GetPhaseElapsedSeconds();
    if (bUseDemandExtensions && Phase.bMayExtendForDemand && CurrentPhaseHasDemand() && Elapsed < Phase.MaximumDurationSeconds)
    {
        GetWorldTimerManager().SetTimer(PhaseTimer, this, &ATricityJunctionTrafficController::EvaluatePhaseEnd, FMath::Min(1.0f, Phase.MaximumDurationSeconds - Elapsed), false);
        return;
    }
    const int32 Next = RuntimeState.PhaseIndex + 1;
    if (SignalPlan->Phases.IsValidIndex(Next)) BeginClearance(Next);
    else if (SignalPlan->bLoop) BeginClearance(0);
    else StopController();
}

void ATricityJunctionTrafficController::BeginClearance(int32 NextPhaseIndex)
{
    if (!HasAuthority() || !SignalPlan || !SignalPlan->Phases.IsValidIndex(NextPhaseIndex)) return;
    PendingPhaseIndex = NextPhaseIndex;
    for (FTricitySignalGroupState& State : RuntimeState.GroupStates)
    {
        if (State.Aspect == ETricitySignalAspect::Green) State.Aspect = ETricitySignalAspect::Amber;
        else if (State.Aspect == ETricitySignalAspect::Walk) State.Aspect = ETricitySignalAspect::FlashingDontWalk;
    }
    RuntimeState.PhaseId = TEXT("ClearanceAmber");
    BroadcastState();
    ForceNetUpdate();
    if (SignalPlan->AmberSeconds > 0.0f) GetWorldTimerManager().SetTimer(PhaseTimer, this, &ATricityJunctionTrafficController::EnterAllRed, SignalPlan->AmberSeconds, false);
    else EnterAllRed();
}

void ATricityJunctionTrafficController::EnterAllRed()
{
    if (!HasAuthority() || !SignalPlan) return;
    for (FTricitySignalGroupState& State : RuntimeState.GroupStates)
    {
        State.Aspect = (State.Aspect == ETricitySignalAspect::Walk || State.Aspect == ETricitySignalAspect::FlashingDontWalk || State.Aspect == ETricitySignalAspect::DontWalk)
            ? ETricitySignalAspect::DontWalk : ETricitySignalAspect::Red;
    }
    RuntimeState.PhaseId = TEXT("ClearanceAllRed");
    BroadcastState();
    ForceNetUpdate();
    if (SignalPlan->AllRedSeconds > 0.0f) GetWorldTimerManager().SetTimer(PhaseTimer, this, &ATricityJunctionTrafficController::FinishClearance, SignalPlan->AllRedSeconds, false);
    else FinishClearance();
}

void ATricityJunctionTrafficController::FinishClearance()
{
    const int32 Next = PendingPhaseIndex;
    PendingPhaseIndex = INDEX_NONE;
    EnterPhase(Next);
}

void ATricityJunctionTrafficController::OnRep_RuntimeState() { BroadcastState(); }
void ATricityJunctionTrafficController::OnRep_EmergencyAllRed() { BroadcastState(); }
void ATricityJunctionTrafficController::BroadcastState() { OnSignalStateChanged.Broadcast(RuntimeState); }
