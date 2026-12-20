#include "TricityMobilitySubsystem.h"
#include "TricityRoadGraphAsset.h"
#include "Algo/Reverse.h"

bool UTricityMobilitySubsystem::RegisterGraph(UTricityRoadGraphAsset* Graph, bool bReplaceExisting)
{
    if (!IsValid(Graph) || Graph->GraphId.IsNone()) return false;
    for (const FTricityMobilityIssue& I : Graph->ValidateGraph()) if (I.bError) return false;
    if (Graphs.Contains(Graph->GraphId) && !bReplaceExisting) return false;
    Graphs.Add(Graph->GraphId, Graph);
    RebuildIndex();
    OnGraphRegistered.Broadcast(Graph->GraphId);
    return true;
}

bool UTricityMobilitySubsystem::UnregisterGraph(FName GraphId)
{
    if (Graphs.Remove(GraphId) == 0) return false;
    RebuildIndex();
    return true;
}

void UTricityMobilitySubsystem::RebuildIndex()
{
    LaneIndex.Reset();
    for (const TPair<FName, TObjectPtr<UTricityRoadGraphAsset>>& Pair : Graphs)
    {
        if (!Pair.Value) continue;
        for (const FTricityLaneRecord& Lane : Pair.Value->Lanes) LaneIndex.Add(Lane.LaneId, Lane);
    }
}

bool UTricityMobilitySubsystem::FindLane(FName LaneId, FTricityLaneRecord& OutLane) const
{
    const FTricityLaneRecord* Lane = LaneIndex.Find(LaneId);
    if (!Lane) return false;
    OutLane = *Lane;
    return true;
}

bool UTricityMobilitySubsystem::FindNearestLane(const FVector& P, ETricityLaneUse RequiredUse, float MaxDistanceM, FTricityLaneRecord& OutLane, float& OutDistanceM) const
{
    double BestSq = FMath::Square(FMath::Max(0.0f, MaxDistanceM) * 100.0);
    const FTricityLaneRecord* Best = nullptr;
    for (const TPair<FName, FTricityLaneRecord>& Pair : LaneIndex)
    {
        const FTricityLaneRecord& Lane = Pair.Value;
        if (Lane.Use != RequiredUse) continue;
        for (int32 i = 1; i < Lane.CenterlineCm.Num(); ++i)
        {
            const FVector Closest = FMath::ClosestPointOnSegment(P, Lane.CenterlineCm[i - 1], Lane.CenterlineCm[i]);
            const double D2 = FVector::DistSquared(P, Closest);
            if (D2 < BestSq) { BestSq = D2; Best = &Lane; }
        }
    }
    if (!Best) return false;
    OutLane = *Best;
    OutDistanceM = FMath::Sqrt(BestSq) / 100.0f;
    return true;
}

FTricityRoute UTricityMobilitySubsystem::FindRoute(FName Start, FName Goal, ETricityLaneUse RequiredUse, int32 MaxVisited) const
{
    FTricityRoute Result;
    if (!LaneIndex.Contains(Start) || !LaneIndex.Contains(Goal) || MaxVisited <= 0) return Result;
    TMap<FName, float> Cost;
    TMap<FName, FName> Parent;
    TArray<FName> Open{Start};
    Cost.Add(Start, 0.0f);
    int32 Visited = 0;
    while (!Open.IsEmpty() && Visited++ < MaxVisited)
    {
        int32 BestIndex = 0;
        for (int32 i = 1; i < Open.Num(); ++i) if (Cost[Open[i]] < Cost[Open[BestIndex]]) BestIndex = i;
        const FName Current = Open[BestIndex];
        Open.RemoveAtSwap(BestIndex);
        if (Current == Goal) break;
        const FTricityLaneRecord& Lane = LaneIndex[Current];
        for (const FTricityLaneLink& Link : Lane.Successors)
        {
            const FTricityLaneRecord* Next = LaneIndex.Find(Link.TargetLaneId);
            if (!Next || Next->Use != RequiredUse) continue;
            const float LengthM = Next->CenterlineCm.Num() > 1 ? FVector::Distance(Next->CenterlineCm[0], Next->CenterlineCm.Last()) / 100.0f : 0.0f;
            const float NewCost = Cost[Current] + Link.CostSeconds + LengthM / FMath::Max(1.0f, Next->SpeedLimitKmh / 3.6f);
            const float* Old = Cost.Find(Link.TargetLaneId);
            if (!Old || NewCost < *Old)
            {
                Cost.Add(Link.TargetLaneId, NewCost);
                Parent.Add(Link.TargetLaneId, Current);
                Open.AddUnique(Link.TargetLaneId);
            }
        }
    }
    if (!Cost.Contains(Goal)) return Result;
    for (FName At = Goal; !At.IsNone(); At = Parent.FindRef(At))
    {
        Result.LaneIds.Add(At);
        if (At == Start) break;
    }
    Algo::Reverse(Result.LaneIds);
    Result.EstimatedSeconds = Cost[Goal];
    Result.bFound = !Result.LaneIds.IsEmpty() && Result.LaneIds[0] == Start;
    return Result;
}
