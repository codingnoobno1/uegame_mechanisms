#include "TricitySignalPlan.h"

FPrimaryAssetId UTricitySignalPlan::GetPrimaryAssetId() const
{
    return FPrimaryAssetId(TEXT("TricitySignalPlan"), PlanId.IsNone() ? GetFName() : PlanId);
}

TArray<FTricitySignalPlanIssue> UTricitySignalPlan::ValidatePlan() const
{
    TArray<FTricitySignalPlanIssue> Out;
    auto Add = [&Out](FName Code, const FString& Message) { FTricitySignalPlanIssue& I = Out.AddDefaulted_GetRef(); I.Code = Code; I.Message = Message; };
    if (PlanId.IsNone()) Add(TEXT("MissingPlanId"), TEXT("PlanId must be stable and non-empty."));
    if (JunctionId.IsNone()) Add(TEXT("MissingJunctionId"), TEXT("JunctionId must reference the mobility graph."));
    if (Phases.IsEmpty()) Add(TEXT("NoPhases"), TEXT("At least one phase is required."));

    TSet<FName> PhaseIds;
    for (const FTricitySignalPhase& Phase : Phases)
    {
        if (Phase.PhaseId.IsNone() || PhaseIds.Contains(Phase.PhaseId)) Add(TEXT("InvalidPhaseId"), FString::Printf(TEXT("Invalid or duplicate phase '%s'."), *Phase.PhaseId.ToString()));
        PhaseIds.Add(Phase.PhaseId);
        if (Phase.MaximumDurationSeconds < Phase.MinimumDurationSeconds) Add(TEXT("InvalidDuration"), FString::Printf(TEXT("Phase '%s' maximum is below minimum."), *Phase.PhaseId.ToString()));
        TSet<FName> Groups;
        for (const FTricitySignalGroupState& State : Phase.GroupStates)
        {
            if (State.GroupId.IsNone() || Groups.Contains(State.GroupId)) Add(TEXT("InvalidGroup"), FString::Printf(TEXT("Phase '%s' has an invalid or duplicate group."), *Phase.PhaseId.ToString()));
            Groups.Add(State.GroupId);
        }
    }
    return Out;
}

bool UTricitySignalPlan::FindGroupAspect(int32 PhaseIndex, FName GroupId, ETricitySignalAspect& OutAspect) const
{
    if (!Phases.IsValidIndex(PhaseIndex)) return false;
    for (const FTricitySignalGroupState& State : Phases[PhaseIndex].GroupStates)
    {
        if (State.GroupId == GroupId) { OutAspect = State.Aspect; return true; }
    }
    return false;
}
