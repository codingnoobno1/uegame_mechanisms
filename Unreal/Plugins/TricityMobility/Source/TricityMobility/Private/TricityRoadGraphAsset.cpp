#include "TricityRoadGraphAsset.h"

namespace
{
    void Issue(TArray<FTricityMobilityIssue>& Out, FName Code, const FString& Subject, const FString& Message, bool bError = true)
    {
        FTricityMobilityIssue& I = Out.AddDefaulted_GetRef();
        I.Code = Code; I.Subject = Subject; I.Message = Message; I.bError = bError;
    }
}

FPrimaryAssetId UTricityRoadGraphAsset::GetPrimaryAssetId() const
{
    return FPrimaryAssetId(TEXT("TricityRoadGraph"), GraphId.IsNone() ? GetFName() : GraphId);
}

TArray<FTricityMobilityIssue> UTricityRoadGraphAsset::ValidateGraph() const
{
    TArray<FTricityMobilityIssue> Out;
    if (GraphId.IsNone()) Issue(Out, TEXT("Graph.IdMissing"), TEXT("Graph"), TEXT("GraphId is required."));
    if (SchemaVersion != 1) Issue(Out, TEXT("Graph.SchemaUnsupported"), GraphId.ToString(), FString::FromInt(SchemaVersion));
    TSet<FName> LaneIds;
    for (const FTricityLaneRecord& Lane : Lanes)
    {
        if (Lane.LaneId.IsNone()) { Issue(Out, TEXT("Lane.IdMissing"), Lane.RoadSegmentId.ToString(), TEXT("LaneId is required.")); continue; }
        if (LaneIds.Contains(Lane.LaneId)) Issue(Out, TEXT("Lane.Duplicate"), Lane.LaneId.ToString(), TEXT("Duplicate LaneId."));
        LaneIds.Add(Lane.LaneId);
        if (Lane.CenterlineCm.Num() < 2) Issue(Out, TEXT("Lane.Geometry"), Lane.LaneId.ToString(), TEXT("A lane needs at least two centerline points."));
        if (!Lane.bLeftHandTraffic && Lane.Use == ETricityLaneUse::GeneralTraffic) Issue(Out, TEXT("Lane.NotLHT"), Lane.LaneId.ToString(), TEXT("General Tricity traffic must be explicitly left-hand."));
        if (Lane.Use == ETricityLaneUse::Pedestrian && Lane.bMotorVehiclesAllowed) Issue(Out, TEXT("Lane.PedMotorConflict"), Lane.LaneId.ToString(), TEXT("Pedestrian lanes cannot allow motor vehicles."));
    }
    for (const FTricityLaneRecord& Lane : Lanes)
    {
        for (const FTricityLaneLink& Link : Lane.Successors)
        {
            if (!LaneIds.Contains(Link.TargetLaneId)) Issue(Out, TEXT("Link.TargetMissing"), Lane.LaneId.ToString(), Link.TargetLaneId.ToString());
            if (Link.bSignalControlled && Link.SignalGroupId.IsNone()) Issue(Out, TEXT("Link.SignalGroupMissing"), Lane.LaneId.ToString(), Link.TargetLaneId.ToString());
        }
    }
    TSet<FName> JunctionIds;
    for (const FTricityJunctionRecord& Junction : Junctions)
    {
        if (Junction.JunctionId.IsNone()) Issue(Out, TEXT("Junction.IdMissing"), TEXT("Junction"), TEXT("JunctionId is required."));
        else if (JunctionIds.Contains(Junction.JunctionId)) Issue(Out, TEXT("Junction.Duplicate"), Junction.JunctionId.ToString(), TEXT("Duplicate JunctionId."));
        JunctionIds.Add(Junction.JunctionId);
        for (FName LaneId : Junction.IncomingLaneIds) if (!LaneIds.Contains(LaneId)) Issue(Out, TEXT("Junction.IncomingMissing"), Junction.JunctionId.ToString(), LaneId.ToString());
        for (FName LaneId : Junction.OutgoingLaneIds) if (!LaneIds.Contains(LaneId)) Issue(Out, TEXT("Junction.OutgoingMissing"), Junction.JunctionId.ToString(), LaneId.ToString());
    }
    return Out;
}
