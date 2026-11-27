#pragma once
#include "CoreMinimal.h"
#include "ReplicationGraph.h"
#include "TricityReplicationGraph.generated.h"

class UReplicationGraphNode_ActorList;
class UReplicationGraphNode_GridSpatialization2D;

/**
 * Tricity Phase 3E spatial ReplicationGraph (UE 5.3.2 verified):
 * - Separates AlwaysRelevant global state (GameState, PlayerState) from spatially partitioned world actors.
 * - 100 m (10,000 cm) 2D spatial grid spanning Mohali Sector 82A -> Chandigarh Sukhna Lake ENU bounds.
 * - Initial experimental update frequencies:
 *   Players & Chaos Vehicles: 25-30 Hz | Dynamic Pickups: 10 Hz | Static Dormant Objects: event-driven.
 */
UCLASS(Transient, config = Engine)
class TRICITYNETWORK_API UTricityReplicationGraph : public UReplicationGraph
{
	GENERATED_BODY()

public:
	UTricityReplicationGraph();

	virtual void InitGlobalActorClassSettings() override;
	virtual void InitGlobalGraphNodes() override;
	virtual void InitConnectionGraphNodes(UNetReplicationGraphConnection* ConnectionManager) override;
	virtual void RouteAddNetworkActorToNodes(const FNewReplicatedActorInfo& ActorInfo, FGlobalActorReplicationInfo& GlobalInfo) override;
	virtual void RouteRemoveNetworkActorToNodes(const FNewReplicatedActorInfo& ActorInfo) override;

	UPROPERTY()
	TObjectPtr<UReplicationGraphNode_GridSpatialization2D> GridNode;

	UPROPERTY()
	TObjectPtr<UReplicationGraphNode_ActorList> AlwaysRelevantNode;

	UPROPERTY()
	TMap<TObjectPtr<UNetConnection>, TObjectPtr<UReplicationGraphNode_AlwaysRelevant_ForConnection>> AlwaysRelevantForConnectionNodes;

private:
	bool IsAlwaysRelevantClass(const UClass* ActorClass) const;
	bool IsSpatialDormantClass(const UClass* ActorClass) const;
};
