#include "TricityReplicationGraph.h"
#include "TricityNetworkModule.h"
#include "TricityWorldPickup.h"
#include "Engine/NetConnection.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "WheeledVehiclePawn.h"

UTricityReplicationGraph::UTricityReplicationGraph()
{
}

void UTricityReplicationGraph::InitGlobalActorClassSettings()
{
	Super::InitGlobalActorClassSettings();

	auto ConfigureClass = [this](UClass* Class, float CullDistCm, uint32 RepPeriodFrames)
	{
		if (!Class) return;
		FClassReplicationInfo Info;
		Info.SetCullDistanceSquared(FMath::Square(CullDistCm));
		Info.ReplicationPeriodFrame = RepPeriodFrames;
		GlobalActorReplicationInfoMap.SetClassInfo(Class, Info);
	};

	// Experimental Tricity E10 replication tiers (benchmark hypotheses, logged during runtime tests):
	// Players & Vehicles: high relevance radius (450 m / 600 m), 30 Hz cadence (every frame at 30 Hz server)
	ConfigureClass(ACharacter::StaticClass(), 45000.0f, 1);
	ConfigureClass(AWheeledVehiclePawn::StaticClass(), 60000.0f, 1);
	// Dynamic interactive pickups: 150 m radius, ~10 Hz cadence (every 3 frames at 30 Hz)
	ConfigureClass(ATricityWorldPickup::StaticClass(), 15000.0f, 3);
}

void UTricityReplicationGraph::InitGlobalGraphNodes()
{
	// 100m spatial cells spanning Tricity Amity(-2km) -> Sukhna(+15km)
	GridNode = CreateNewNode<UReplicationGraphNode_GridSpatialization2D>();
	GridNode->CellSize = 10000.0f;
	GridNode->SpatialBias = FVector2D(-500000.0f, -1500000.0f);
	AddGlobalGraphNode(GridNode);

	AlwaysRelevantNode = CreateNewNode<UReplicationGraphNode_ActorList>();
	AddGlobalGraphNode(AlwaysRelevantNode);

	UE_LOG(LogTricityNet, Log, TEXT("UTricityReplicationGraph initialized (GridCellSize=100m, SpatialBias=(-5km,-15km))."));
}

void UTricityReplicationGraph::InitConnectionGraphNodes(UNetReplicationGraphConnection* ConnectionManager)
{
	Super::InitConnectionGraphNodes(ConnectionManager);
	if (!ConnectionManager || !ConnectionManager->NetConnection) return;

	UReplicationGraphNode_AlwaysRelevant_ForConnection* ConnNode = CreateNewNode<UReplicationGraphNode_AlwaysRelevant_ForConnection>();
	AddConnectionGraphNode(ConnNode, ConnectionManager);
	AlwaysRelevantForConnectionNodes.Add(ConnectionManager->NetConnection, ConnNode);
}

bool UTricityReplicationGraph::IsAlwaysRelevantClass(const UClass* ActorClass) const
{
	return ActorClass && (
		ActorClass->IsChildOf(AGameStateBase::StaticClass()) ||
		ActorClass->IsChildOf(APlayerState::StaticClass())
	);
}

bool UTricityReplicationGraph::IsSpatialDormantClass(const UClass* ActorClass) const
{
	return ActorClass && ActorClass->IsChildOf(ATricityWorldPickup::StaticClass());
}

void UTricityReplicationGraph::RouteAddNetworkActorToNodes(const FNewReplicatedActorInfo& ActorInfo, FGlobalActorReplicationInfo& GlobalInfo)
{
	AActor* Actor = ActorInfo.GetActor();
	if (!Actor) return;

	if (Actor->bAlwaysRelevant || IsAlwaysRelevantClass(ActorInfo.Class))
	{
		AlwaysRelevantNode->NotifyAddNetworkActor(ActorInfo);
		return;
	}

	if (Actor->bOnlyRelevantToOwner)
	{
		if (UNetConnection* NetConn = Actor->GetNetConnection())
		{
			if (auto* ConnNodePtr = AlwaysRelevantForConnectionNodes.Find(NetConn))
			{
				if (*ConnNodePtr)
				{
					(*ConnNodePtr)->NotifyAddNetworkActor(ActorInfo);
				}
			}
		}
		return;
	}

	if (IsSpatialDormantClass(ActorInfo.Class))
	{
		GridNode->AddActor_Dormancy(ActorInfo, GlobalInfo);
	}
	else
	{
		GridNode->AddActor_Dynamic(ActorInfo, GlobalInfo);
	}
}

void UTricityReplicationGraph::RouteRemoveNetworkActorToNodes(const FNewReplicatedActorInfo& ActorInfo)
{
	AActor* Actor = ActorInfo.GetActor();
	if (!Actor) return;

	if (Actor->bAlwaysRelevant || IsAlwaysRelevantClass(ActorInfo.Class))
	{
		AlwaysRelevantNode->NotifyRemoveNetworkActor(ActorInfo);
		return;
	}

	if (Actor->bOnlyRelevantToOwner)
	{
		if (UNetConnection* NetConn = Actor->GetNetConnection())
		{
			if (auto* ConnNodePtr = AlwaysRelevantForConnectionNodes.Find(NetConn))
			{
				if (*ConnNodePtr)
				{
					(*ConnNodePtr)->NotifyRemoveNetworkActor(ActorInfo);
				}
			}
		}
		return;
	}

	if (IsSpatialDormantClass(ActorInfo.Class))
	{
		GridNode->RemoveActor_Dormancy(ActorInfo);
	}
	else
	{
		GridNode->RemoveActor_Dynamic(ActorInfo);
	}
}
