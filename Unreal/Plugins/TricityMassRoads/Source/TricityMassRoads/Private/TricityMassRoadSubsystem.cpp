#include "TricityMassRoadSubsystem.h"

#include "TricityMassRoads.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "MassTrafficSubsystem.h"
#include "TimerManager.h"
#include "TricityMapDataSubsystem.h"
#include "ZoneGraphData.h"
#include "ZoneGraphSubsystem.h"
#include "ZoneGraphTypes.h"

struct FZoneGraphBVTreeAccess : FZoneGraphBVTree
{
	using FZoneGraphBVTree::MaxQuantizedCoord;
	using FZoneGraphBVTree::Nodes;
	using FZoneGraphBVTree::Origin;
	using FZoneGraphBVTree::QuantizationScale;

	static FZoneGraphBVTreeAccess& As(FZoneGraphBVTree& Tree)
	{
		return static_cast<FZoneGraphBVTreeAccess&>(Tree);
	}
};

namespace
{
	constexpr float SampleStepCm = 1000.f;
	constexpr float LaneWidthCm = 350.f;
	constexpr float LaneOffsetCm = 150.f;
	constexpr float LinkDistanceCm = 400.f;
	constexpr float MinimumLengthCm = 1200.f;
	constexpr double SearchRadiusM = 15000.0;
	constexpr int32 VehicleTagBit = 1;

	FIntPoint CellOf(const FVector& Point)
	{
		return FIntPoint(FMath::FloorToInt(Point.X / LinkDistanceCm), FMath::FloorToInt(Point.Y / LinkDistanceCm));
	}

	int32 LongestAxis(const FZoneGraphBVNode& Node)
	{
		const uint16 DimX = Node.MaxX - Node.MinX;
		const uint16 DimY = Node.MaxY - Node.MinY;
		const uint16 DimZ = Node.MaxZ - Node.MinZ;
		if (DimX > DimY && DimX > DimZ)
		{
			return 0;
		}
		return DimY > DimZ ? 1 : 2;
	}

	FZoneGraphBVNode BoundsOf(const TArray<FZoneGraphBVNode>& Items, const int32 BeginIndex, const int32 EndIndex)
	{
		FZoneGraphBVNode Result = Items[BeginIndex];
		for (int32 Index = BeginIndex + 1; Index < EndIndex; ++Index)
		{
			const FZoneGraphBVNode& Node = Items[Index];
			Result.MinX = FMath::Min(Result.MinX, Node.MinX);
			Result.MinY = FMath::Min(Result.MinY, Node.MinY);
			Result.MinZ = FMath::Min(Result.MinZ, Node.MinZ);
			Result.MaxX = FMath::Max(Result.MaxX, Node.MaxX);
			Result.MaxY = FMath::Max(Result.MaxY, Node.MaxY);
			Result.MaxZ = FMath::Max(Result.MaxZ, Node.MaxZ);
		}
		return Result;
	}

	void Subdivide(TArray<FZoneGraphBVNode>& Items, const int32 BeginIndex, const int32 EndIndex, TArray<FZoneGraphBVNode>& OutNodes)
	{
		const int32 Count = EndIndex - BeginIndex;
		const int32 CurrentNodeIndex = OutNodes.Num();
		FZoneGraphBVNode& Node = OutNodes.AddDefaulted_GetRef();
		if (Count == 1)
		{
			Node = Items[BeginIndex];
			return;
		}

		Node = BoundsOf(Items, BeginIndex, EndIndex);
		const int32 Axis = LongestAxis(Node);
		Algo::Sort(MakeArrayView(Items.GetData() + BeginIndex, Count), [Axis](const FZoneGraphBVNode& A, const FZoneGraphBVNode& B)
		{
			return (&A.MinX)[Axis] < (&B.MinX)[Axis];
		});
		const int32 SplitIndex = BeginIndex + Count / 2;
		Subdivide(Items, BeginIndex, SplitIndex, OutNodes);
		Subdivide(Items, SplitIndex, EndIndex, OutNodes);
		Node.Index = -(OutNodes.Num() - CurrentNodeIndex);
	}

	// FZoneGraphBVTree::Build is not exported from the ZoneGraph DLL.
	void BuildZoneBoundsTree(FZoneGraphBVTree& Tree, const TArray<FBox>& Boxes)
	{
		FZoneGraphBVTreeAccess& Access = FZoneGraphBVTreeAccess::As(Tree);
		Access.Nodes.Reset();
		Access.Origin = FVector::ZeroVector;
		Access.QuantizationScale = 0.f;
		if (Boxes.Num() == 0)
		{
			return;
		}

		FBox TotalBounds(ForceInit);
		for (const FBox& Box : Boxes)
		{
			TotalBounds += Box;
		}
		const float MaxDimension = FMath::Max(1.f, TotalBounds.GetSize().GetMax());
		Access.QuantizationScale = FZoneGraphBVTreeAccess::MaxQuantizedCoord / MaxDimension;
		Access.Origin = TotalBounds.Min;

		TArray<FZoneGraphBVNode> Items;
		for (int32 Index = 0; Index < Boxes.Num(); ++Index)
		{
			FZoneGraphBVNode& Item = Items.AddDefaulted_GetRef();
			Item = Access.CalcNodeBounds(Boxes[Index]);
			Item.Index = Index;
		}
		Access.Nodes.Reserve(Items.Num() * 2 - 1);
		Subdivide(Items, 0, Items.Num(), Access.Nodes);
	}
}

bool UTricityMassRoadSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UTricityMassRoadSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (UGameInstance* Game = InWorld.GetGameInstance())
	{
		if (UTricityMapDataSubsystem* Map = Game->GetSubsystem<UTricityMapDataSubsystem>())
		{
			NavGraphChangedHandle = Map->OnNavGraphChanged.AddUObject(this, &UTricityMassRoadSubsystem::RequestRebuildLanes);
		}
	}
	BuildLanes();
}

void UTricityMassRoadSubsystem::DestroyRoadGraph()
{
	if (UWorld* World = GetWorld())
	{
		if (IsValid(RoadGraph))
		{
			if (RoadGraph->IsRegistered())
			{
				if (UZoneGraphSubsystem* ZoneGraph = World->GetSubsystem<UZoneGraphSubsystem>())
				{
					ZoneGraph->UnregisterZoneGraphData(*RoadGraph);
				}
			}
			RoadGraph->Destroy();
		}
	}
	RoadGraph = nullptr;
	LaneCount = 0;
}

void UTricityMassRoadSubsystem::RequestRebuildLanes()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	World->GetTimerManager().ClearTimer(RetryTimer);
	DestroyRoadGraph();
	BuildAttempts = 0;
	BuildLanes();
}

void UTricityMassRoadSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RetryTimer);
		if (NavGraphChangedHandle.IsValid())
		{
			if (UGameInstance* Game = World->GetGameInstance())
			{
				if (UTricityMapDataSubsystem* Map = Game->GetSubsystem<UTricityMapDataSubsystem>())
				{
					Map->OnNavGraphChanged.Remove(NavGraphChangedHandle);
				}
			}
			NavGraphChangedHandle.Reset();
		}
	}
	DestroyRoadGraph();
	Super::Deinitialize();
}

void UTricityMassRoadSubsystem::BuildLanes()
{
	UWorld* World = GetWorld();
	UGameInstance* Game = World ? World->GetGameInstance() : nullptr;
	UTricityMapDataSubsystem* Map = Game ? Game->GetSubsystem<UTricityMapDataSubsystem>() : nullptr;
	const APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = Player ? Player->GetPawn() : nullptr;
	if (LaneCount > 0 || IsValid(RoadGraph))
	{
		return;
	}
	if (!World || !Map || !Pawn)
	{
		// Menu and interior maps never get a pawn on a road; stop asking after a minute.
		if (World && ++BuildAttempts < 30)
		{
			World->GetTimerManager().SetTimer(RetryTimer, this, &UTricityMassRoadSubsystem::BuildLanes, 2.f, false);
		}
		else if (World)
		{
			UE_LOG(LogTricityMassRoads, Log, TEXT("[TricityMass] no player pawn or map data after %d tries; no zone lanes"), BuildAttempts);
		}
		return;
	}

	const FVector Origin = Pawn->GetActorLocation();
	const TArray<FTricityNavRouteSegment> Roads = Map->GetNearbyVehicleRoads(Origin, SearchRadiusM);
	if (Roads.IsEmpty())
	{
		if (++BuildAttempts < 30)
		{
			World->GetTimerManager().SetTimer(RetryTimer, this, &UTricityMassRoadSubsystem::BuildLanes, 2.f, false);
		}
		return;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AZoneGraphData* Graph = World->SpawnActor<AZoneGraphData>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (!Graph)
	{
		return;
	}
	if (Graph->IsRegistered())
	{
		if (UZoneGraphSubsystem* ZoneGraph = World->GetSubsystem<UZoneGraphSubsystem>())
		{
			ZoneGraph->UnregisterZoneGraphData(*Graph);
		}
	}

	const FZoneGraphTagMask VehicleMask{FZoneGraphTag(VehicleTagBit)};
	FZoneGraphStorage& Storage = Graph->GetStorageMutable();
	TArray<FVector> LaneEnds;
	TArray<FVector> LaneStarts;
	TArray<FBox> ZoneBounds;
	for (const FTricityNavRouteSegment& Road : Roads)
	{
		const FVector A = UTricityMapDataSubsystem::EnuMToUnrealWorldCm(Road.StartEnuM, Origin.Z);
		const FVector B = UTricityMapDataSubsystem::EnuMToUnrealWorldCm(Road.EndEnuM, Origin.Z);
		const FVector Direction = (B - A).GetSafeNormal2D();
		const float Length = FVector::Dist2D(A, B);
		if (Direction.IsNearlyZero() || Length < MinimumLengthCm)
		{
			continue;
		}
		const FVector Offset = FVector(Direction.Y, -Direction.X, 0.f) * LaneOffsetCm;
		FZoneLaneData Lane;
		Lane.Width = LaneWidthCm;
		Lane.Tags = VehicleMask;
		Lane.ZoneIndex = Storage.Zones.Num();
		Lane.PointsBegin = Storage.LanePoints.Num();
		Lane.LinksBegin = 0;
		Lane.LinksEnd = 0;
		FBox Bounds(ForceInit);
		for (float Distance = 0.f; Distance <= Length; Distance += SampleStepCm)
		{
			const FVector Point = A + Direction * FMath::Min(Distance, Length) + Offset;
			Storage.LanePoints.Add(Point);
			Storage.LaneUpVectors.Add(FVector::UpVector);
			Storage.LaneTangentVectors.Add(Direction);
			Storage.LanePointProgressions.Add(Distance);
			Bounds += Point;
		}
		Lane.PointsEnd = Storage.LanePoints.Num();
		if (Lane.GetNumPoints() < 2)
		{
			continue;
		}
		LaneStarts.Add(Storage.LanePoints[Lane.PointsBegin]);
		LaneEnds.Add(Storage.LanePoints[Lane.GetLastPoint()]);
		const int32 LaneIndex = Storage.Lanes.Num();
		Storage.Lanes.Add(Lane);
		FZoneData Zone;
		Zone.LanesBegin = LaneIndex;
		Zone.LanesEnd = LaneIndex + 1;
		Zone.Bounds = Bounds;
		Zone.Tags = VehicleMask;
		Storage.Zones.Add(Zone);
		ZoneBounds.Add(Bounds);
		Storage.Bounds += Bounds;
	}

	TMap<FIntPoint, TArray<int32>> StartsByCell;
	for (int32 Index = 0; Index < LaneStarts.Num(); ++Index)
	{
		StartsByCell.FindOrAdd(CellOf(LaneStarts[Index])).Add(Index);
	}
	for (int32 Index = 0; Index < LaneEnds.Num(); ++Index)
	{
		const FIntPoint Cell = CellOf(LaneEnds[Index]);
		for (int32 Y = -1; Y <= 1; ++Y)
		{
			for (int32 X = -1; X <= 1; ++X)
			{
				const TArray<int32>* Neighbors = StartsByCell.Find(Cell + FIntPoint(X, Y));
				if (!Neighbors)
				{
					continue;
				}
				for (const int32 Next : *Neighbors)
				{
					if (Next == Index || FVector::DistSquared2D(LaneEnds[Index], LaneStarts[Next]) > FMath::Square(LinkDistanceCm))
					{
						continue;
					}
					if (Storage.Lanes[Index].LinksBegin == 0 && Storage.Lanes[Index].LinksEnd == 0)
					{
						Storage.Lanes[Index].LinksBegin = Storage.LaneLinks.Num();
					}
					Storage.LaneLinks.Add(FZoneLaneLinkData(Next, EZoneLaneLinkType::Outgoing, EZoneLaneLinkFlags::None));
					Storage.Lanes[Index].LinksEnd = Storage.LaneLinks.Num();
				}
			}
		}
	}
	BuildZoneBoundsTree(Storage.ZoneBVTree, ZoneBounds);

	LaneCount = Storage.Lanes.Num();
	RoadGraph = Graph;
	if (UZoneGraphSubsystem* ZoneGraph = World->GetSubsystem<UZoneGraphSubsystem>())
	{
		ZoneGraph->RegisterZoneGraphData(*Graph);
	}
	const UMassTrafficSubsystem* Traffic = World->GetSubsystem<UMassTrafficSubsystem>();
	UE_LOG(LogTricityMassRoads, Log, TEXT("[TricityMass] zone lanes %d from %d roads, mass traffic %s"),
		LaneCount, Roads.Num(), Traffic ? TEXT("ready") : TEXT("missing"));
}
