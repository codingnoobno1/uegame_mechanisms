#include "TricityHighwayCorridorManager.h"
#include "TricityHighways.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

ATricityHighwayCorridorManager::ATricityHighwayCorridorManager()
{
	PrimaryActorTick.bCanEverTick = false;
	SetActorEnableCollision(true);
	bReplicates = false;

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("CorridorRoot"));
	Root->SetMobility(EComponentMobility::Static);
	SetRootComponent(Root);
}

void ATricityHighwayCorridorManager::InitializePools(FName InCorridorId, int32 CollisionPrewarm, int32 VisualPrewarm, int32 HismPrewarm)
{
	CorridorId = InCorridorId;
	Tags.AddUnique(FName(TEXT("TricityHighwayManager")));
	Tags.AddUnique(CorridorId);

	CollisionFree.Reserve(CollisionPrewarm);
	for (int32 i = 0; i < CollisionPrewarm; ++i)
	{
		CollisionFree.Add(CreatePooledStaticMeshComponent(true));
	}

	VisualFree.Reserve(VisualPrewarm);
	for (int32 i = 0; i < VisualPrewarm; ++i)
	{
		VisualFree.Add(CreatePooledStaticMeshComponent(false));
	}

	HismFree.Reserve(HismPrewarm);
	for (int32 i = 0; i < HismPrewarm; ++i)
	{
		HismFree.Add(CreatePooledHismComponent());
	}

	UE_LOG(LogTricityHighways, Log,
		TEXT("[TricityHwy] Manager '%s' pools prewarmed: col=%d vis=%d hism=%d"),
		*CorridorId.ToString(), CollisionFree.Num(), VisualFree.Num(), HismFree.Num());
}

UStaticMeshComponent* ATricityHighwayCorridorManager::CreatePooledStaticMeshComponent(bool bCollisionOnly)
{
	const FName CompName(*FString::Printf(TEXT("%s_%s_%d"),
		*CorridorId.ToString(), bCollisionOnly ? TEXT("ColPool") : TEXT("VisPool"), ++NextComponentSerial));
	UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this, CompName, RF_Transient);
	Comp->SetupAttachment(GetRootComponent());
	Comp->SetMobility(EComponentMobility::Movable); // Allows zero-cost pool relocation without destroying physics/render state
	Comp->SetGenerateOverlapEvents(false);
	Comp->SetComponentTickEnabled(false);

	if (bCollisionOnly)
	{
		Comp->SetVisibility(false, true);
		Comp->SetHiddenInGame(true, true);
		Comp->SetCastShadow(false);
		Comp->bAffectDistanceFieldLighting = false;
		Comp->bAffectDynamicIndirectLighting = false;
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCollisionProfileName(TEXT("BlockAll"));
		Comp->ComponentTags.Add(FName(TEXT("TricityHighwayCollision")));
	}
	else
	{
		Comp->SetVisibility(false, true);
		Comp->SetHiddenInGame(true, true);
		Comp->SetCastShadow(true);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetCollisionProfileName(TEXT("NoCollision"));
		Comp->ComponentTags.Add(FName(TEXT("TricityHighwayVisual")));
	}

	Comp->RegisterComponent();
	++TotalPoolAllocations;
	return Comp;
}

UHierarchicalInstancedStaticMeshComponent* ATricityHighwayCorridorManager::CreatePooledHismComponent()
{
	const FName CompName(*FString::Printf(TEXT("%s_HismPool_%d"), *CorridorId.ToString(), ++NextComponentSerial));
	UHierarchicalInstancedStaticMeshComponent* Comp = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, CompName, RF_Transient);
	Comp->SetupAttachment(GetRootComponent());
	Comp->SetMobility(EComponentMobility::Movable);
	Comp->SetVisibility(false, true);
	Comp->SetHiddenInGame(true, true);
	Comp->SetGenerateOverlapEvents(false);
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Comp->SetComponentTickEnabled(false);
	Comp->ComponentTags.Add(FName(TEXT("TricityHighwayHISM")));
	Comp->RegisterComponent();
	++TotalPoolAllocations;
	return Comp;
}

UStaticMeshComponent* ATricityHighwayCorridorManager::AcquireCollisionComponent(UStaticMesh* Mesh, const FVector& WorldOriginCm, FName ChunkTag)
{
	if (!Mesh)
	{
		return nullptr;
	}
	UStaticMeshComponent* Comp = nullptr;
	if (CollisionFree.Num() > 0)
	{
		Comp = CollisionFree.Pop(false);
		++TotalPoolReuses;
	}
	else
	{
		Comp = CreatePooledStaticMeshComponent(true);
	}

	Comp->SetWorldLocationAndRotation(WorldOriginCm, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
	Comp->SetStaticMesh(Mesh);
	Comp->SetCollisionProfileName(TEXT("BlockAll"));
	Comp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Comp->SetVisibility(false, true);
	Comp->SetHiddenInGame(true, true);
	Comp->ComponentTags.Reset();
	Comp->ComponentTags.Add(FName(TEXT("TricityHighwayCollision")));
	Comp->ComponentTags.Add(CorridorId);
	if (!ChunkTag.IsNone())
	{
		Comp->ComponentTags.Add(ChunkTag);
	}
	Comp->RecreatePhysicsState();
	CollisionInUse.Add(Comp);
	return Comp;
}

void ATricityHighwayCorridorManager::ReleaseCollisionComponent(UStaticMeshComponent* Comp)
{
	if (!Comp)
	{
		return;
	}
	CollisionInUse.RemoveSwap(Comp);
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Comp->SetStaticMesh(nullptr);
	CollisionFree.Add(Comp);
}

UStaticMeshComponent* ATricityHighwayCorridorManager::AcquireVisualComponent(UStaticMesh* Mesh, const FVector& WorldOriginCm, FName ChunkTag)
{
	if (!Mesh)
	{
		return nullptr;
	}
	UStaticMeshComponent* Comp = nullptr;
	if (VisualFree.Num() > 0)
	{
		Comp = VisualFree.Pop(false);
		++TotalPoolReuses;
	}
	else
	{
		Comp = CreatePooledStaticMeshComponent(false);
	}

	Comp->SetWorldLocationAndRotation(WorldOriginCm, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
	Comp->SetStaticMesh(Mesh);
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Comp->SetHiddenInGame(false, true);
	Comp->SetVisibility(true, true);
	Comp->ComponentTags.Reset();
	Comp->ComponentTags.Add(FName(TEXT("TricityHighwayVisual")));
	Comp->ComponentTags.Add(CorridorId);
	if (!ChunkTag.IsNone())
	{
		Comp->ComponentTags.Add(ChunkTag);
	}
	VisualInUse.Add(Comp);
	return Comp;
}

void ATricityHighwayCorridorManager::ReleaseVisualComponent(UStaticMeshComponent* Comp)
{
	if (!Comp)
	{
		return;
	}
	VisualInUse.RemoveSwap(Comp);
	Comp->SetVisibility(false, true);
	Comp->SetHiddenInGame(true, true);
	Comp->SetStaticMesh(nullptr);
	VisualFree.Add(Comp);
}

UHierarchicalInstancedStaticMeshComponent* ATricityHighwayCorridorManager::AcquireHismComponent(const FTricityHismPropBatch& Batch, UStaticMesh* LoadedMesh)
{
	if (!LoadedMesh || Batch.WorldTransforms.IsEmpty())
	{
		return nullptr;
	}
	UHierarchicalInstancedStaticMeshComponent* Comp = nullptr;
	if (HismFree.Num() > 0)
	{
		Comp = HismFree.Pop(false);
		++TotalPoolReuses;
	}
	else
	{
		Comp = CreatePooledHismComponent();
	}

	Comp->ClearInstances();
	Comp->SetWorldTransform(FTransform::Identity, false, nullptr, ETeleportType::TeleportPhysics);
	Comp->SetStaticMesh(LoadedMesh);
	Comp->SetCullDistances(Batch.StartCullDistanceCm, Batch.EndCullDistanceCm);
	Comp->SetCastShadow(Batch.bCastShadow);
	if (Batch.bEnableCollision)
	{
		Comp->SetCollisionProfileName(TEXT("BlockAll"));
		Comp->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	}
	else
	{
		Comp->SetCollisionProfileName(TEXT("NoCollision"));
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	Comp->AddInstances(Batch.WorldTransforms, false, true);
	Comp->SetHiddenInGame(false, true);
	Comp->SetVisibility(true, true);
	HismInUse.Add(Comp);
	return Comp;
}

void ATricityHighwayCorridorManager::ReleaseHismComponent(UHierarchicalInstancedStaticMeshComponent* Comp)
{
	if (!Comp)
	{
		return;
	}
	HismInUse.RemoveSwap(Comp);
	Comp->ClearInstances();
	Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Comp->SetVisibility(false, true);
	Comp->SetHiddenInGame(true, true);
	Comp->SetStaticMesh(nullptr);
	HismFree.Add(Comp);
}

void ATricityHighwayCorridorManager::ReleaseAllActive()
{
	while (CollisionInUse.Num() > 0)
	{
		ReleaseCollisionComponent(CollisionInUse.Last());
	}
	while (VisualInUse.Num() > 0)
	{
		ReleaseVisualComponent(VisualInUse.Last());
	}
	while (HismInUse.Num() > 0)
	{
		ReleaseHismComponent(HismInUse.Last());
	}
}

int32 ATricityHighwayCorridorManager::GetActiveHismInstanceCount() const
{
	int32 Total = 0;
	for (const TObjectPtr<UHierarchicalInstancedStaticMeshComponent>& Comp : HismInUse)
	{
		if (Comp)
		{
			Total += Comp->GetInstanceCount();
		}
	}
	return Total;
}
