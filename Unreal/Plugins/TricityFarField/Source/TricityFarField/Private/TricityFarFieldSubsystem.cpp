#include "TricityFarFieldSubsystem.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/StaticMesh.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/OutputDevice.h"
#include "TricityFarFieldSettings.h"
#include "TricityFarFieldTypes.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionRuntimeCell.h"
#include "WorldPartition/WorldPartitionStreamingSource.h"

DEFINE_LOG_CATEGORY_STATIC(LogTricityFarField, Log, All);

namespace TricityFarFieldPrivate
{
	TAutoConsoleVariable<int32> CVarEnable(
		TEXT("tff.Enable"), 1,
		TEXT("1 draws the far field on maps that have baked data, 0 hides it. Loading is decided at map start."),
		ECVF_Default);

	TAutoConsoleVariable<float> CVarScreenSize(
		TEXT("tff.ScreenSize"), -1.f,
		TEXT("Screen-size share below which a far building is no longer drawn. Negative uses the project setting (0.006)."),
		ECVF_Default);

	TAutoConsoleVariable<float> CVarConfirmSeconds(
		TEXT("tff.ConfirmSeconds"), -1.f,
		TEXT("Seconds the real building's cells must stay Activated before its proxy hides. Negative uses the project setting."),
		ECVF_Default);

	TAutoConsoleVariable<int32> CVarGroupsPerFrame(
		TEXT("tff.GroupsPerFrame"), 64,
		TEXT("Far-field groups checked against World Partition per frame."),
		ECVF_Default);

	TAutoConsoleVariable<float> CVarMinDistance(
		TEXT("tff.MinDistance"), 0.f,
		TEXT("Metres. Proxies are never drawn closer than this (use with building HLOD)."),
		ECVF_Default);

	TAutoConsoleVariable<int32> CVarShowAll(
		TEXT("tff.ShowAll"), 0,
		TEXT("Debug: 1 draws every proxy, even where the real building is active."),
		ECVF_Default);

	FAutoConsoleCommandWithWorldArgsAndOutputDevice CmdStats(
		TEXT("tff.Stats"),
		TEXT("Far field: groups by state, drawn instances, meshes held."),
		FConsoleCommandWithWorldArgsAndOutputDeviceDelegate::CreateLambda(
			[](const TArray<FString>&, UWorld* World, FOutputDevice& Ar)
			{
				const UTricityFarFieldSubsystem* Sub = World ? World->GetSubsystem<UTricityFarFieldSubsystem>() : nullptr;
				if (!Sub)
				{
					Ar.Log(TEXT("[TFF] no far-field subsystem in this world"));
					return;
				}
				Sub->DumpStats(Ar);
			}));

	float ScreenSize()
	{
		const float V = CVarScreenSize.GetValueOnGameThread();
		return V > 0.f ? V : GetDefault<UTricityFarFieldSettings>()->ScreenSize;
	}

	float ConfirmSeconds()
	{
		const float V = CVarConfirmSeconds.GetValueOnGameThread();
		return V >= 0.f ? V : GetDefault<UTricityFarFieldSettings>()->ConfirmSeconds;
	}

	const TCHAR* StateName(ETricityFarFieldState State)
	{
		switch (State)
		{
		case ETricityFarFieldState::Far: return TEXT("far");
		case ETricityFarFieldState::Confirming: return TEXT("confirming");
		default: return TEXT("detail");
		}
	}

	/** Last console values seen, so a change re-applies cut distances and visibility everywhere. */
	struct FSeenValues
	{
		float ScreenSize = -2.f;
		float MinDistance = -2.f;
		int32 Enable = -1;
		int32 ShowAll = -1;

		bool Update()
		{
			const FSeenValues Now{ TricityFarFieldPrivate::ScreenSize(), CVarMinDistance.GetValueOnGameThread(),
				CVarEnable.GetValueOnGameThread(), CVarShowAll.GetValueOnGameThread() };
			const bool bChanged = Now.ScreenSize != ScreenSize || Now.MinDistance != MinDistance || Now.Enable != Enable || Now.ShowAll != ShowAll;
			*this = Now;
			return bChanged;
		}
	};
	FSeenValues GSeen;
}

ATricityFarFieldActor::ATricityFarFieldActor()
{
	PrimaryActorTick.bCanEverTick = false;
	SetCanBeDamaged(false);
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Root->SetMobility(EComponentMobility::Static);
	SetRootComponent(Root);
}

bool UTricityFarFieldSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE) && Super::ShouldCreateSubsystem(Outer);
}

void UTricityFarFieldSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	using namespace TricityFarFieldPrivate;

	if (CVarEnable.GetValueOnGameThread() == 0)
	{
		Status = TEXT("TFF-OFF");
		return;
	}
	const FString WorldPackage = UWorld::RemovePIEPrefix(InWorld.GetOutermost()->GetName());
	const UTricityFarFieldSettings* Settings = GetDefault<UTricityFarFieldSettings>();
	const FTricityFarFieldMapEntry* Entry = Settings->Maps.FindByPredicate([&WorldPackage](const FTricityFarFieldMapEntry& E)
	{
		return E.Map.ToSoftObjectPath().GetLongPackageName() == WorldPackage;
	});
	if (!Entry || Entry->Data.IsNull())
	{
		Status = TEXT("TFF-NO-DATA");
		return;
	}

	Status = TEXT("TFF-LOADING");
	UE_LOG(LogTricityFarField, Log, TEXT("[TFF] %s: loading %s"), *WorldPackage, *Entry->Data.ToString());
	DataHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Entry->Data.ToSoftObjectPath(),
		FStreamableDelegate::CreateUObject(this, &UTricityFarFieldSubsystem::HandleDataLoaded));
}

void UTricityFarFieldSubsystem::HandleDataLoaded()
{
	Data = DataHandle.IsValid() ? Cast<UTricityFarFieldData>(DataHandle->GetLoadedAsset()) : nullptr;
	if (!Data || Data->Groups.Num() == 0)
	{
		Status = TEXT("TFF-BAD-DATA");
		UE_LOG(LogTricityFarField, Warning, TEXT("[TFF] far-field data missing or empty; nothing drawn"));
		return;
	}

	const int32 Budget = GetDefault<UTricityFarFieldSettings>()->MaxDistinctMeshes;
	TSet<FSoftObjectPath> Wanted;
	for (const FTricityFarFieldGroup& Group : Data->Groups)
	{
		for (const FTricityFarFieldMeshSet& Set : Group.Meshes)
		{
			if (!Set.Mesh.IsNull() && (Wanted.Num() < Budget || Wanted.Contains(Set.Mesh.ToSoftObjectPath())))
			{
				Wanted.Add(Set.Mesh.ToSoftObjectPath());
				for (const TSoftObjectPtr<UMaterialInterface>& Material : Set.Materials)
				{
					if (!Material.IsNull())
					{
						Wanted.Add(Material.ToSoftObjectPath());
					}
				}
			}
		}
	}
	Wanted.Add(FSoftObjectPath(TEXT("/Engine/BasicShapes/Cube.Cube")));
	const TSoftObjectPtr<UMaterialInterface>& BoxMaterial = GetDefault<UTricityFarFieldSettings>()->BoxMaterial;
	Wanted.Add(BoxMaterial.IsNull() ? FSoftObjectPath(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")) : BoxMaterial.ToSoftObjectPath());
	DistinctMeshes = 0;
	for (const FSoftObjectPath& Path : Wanted)
	{
		DistinctMeshes += Path.GetAssetPathString().Contains(TEXT("/Engine/BasicShapes/")) ? 0 : 1;
	}

	MeshHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Wanted.Array(),
		FStreamableDelegate::CreateUObject(this, &UTricityFarFieldSubsystem::HandleMeshesLoaded));
}

void UTricityFarFieldSubsystem::HandleMeshesLoaded()
{
	if (!GetWorld() || GetWorld()->bIsTearingDown)
	{
		return;
	}
	BuildComponents();
}

float UTricityFarFieldSubsystem::ComputeCutDistanceCm(const FBox& Bounds) const
{
	const UTricityFarFieldSettings* Settings = GetDefault<UTricityFarFieldSettings>();
	const double Radius = Bounds.IsValid ? Bounds.GetExtent().Size() : 1000.0;
	const double TanHalf = FMath::Tan(FMath::DegreesToRadians(Settings->AssumedFieldOfViewDegrees * 0.5));
	const double Cut = Radius / FMath::Max(1e-4, TricityFarFieldPrivate::ScreenSize() * TanHalf);
	return float(FMath::Clamp(Cut, double(Settings->MinCutDistanceM) * 100.0, double(Settings->MaxCutDistanceM) * 100.0));
}

void UTricityFarFieldSubsystem::BuildComponents()
{
	using namespace TricityFarFieldPrivate;
	UWorld* World = GetWorld();
	const UTricityFarFieldSettings* Settings = GetDefault<UTricityFarFieldSettings>();

	FActorSpawnParameters Params;
	Params.ObjectFlags |= RF_Transient;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Host = World->SpawnActor<ATricityFarFieldActor>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (!Host)
	{
		Status = TEXT("TFF-SPAWN-FAILED");
		return;
	}

	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInterface* BoxMaterial = Settings->BoxMaterial.IsNull()
		? LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"))
		: Settings->BoxMaterial.Get();
	const float MinDistanceCm = CVarMinDistance.GetValueOnGameThread() * 100.f;

	auto MakeComponent = [&](UStaticMesh* Mesh, int32 Lod, const TArray<FTransform>& Instances, float CutCm, UMaterialInterface* Material,
		const TArray<TSoftObjectPtr<UMaterialInterface>>* SlotMaterials = nullptr)
	{
		UInstancedStaticMeshComponent* C = NewObject<UInstancedStaticMeshComponent>(Host, NAME_None, RF_Transient);
		C->SetMobility(EComponentMobility::Static);
		C->SetStaticMesh(Mesh);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCanEverAffectNavigation(false);
		C->SetGenerateOverlapEvents(false);
		C->CastShadow = Settings->bCastShadows;
		C->bReceivesDecals = false;
		C->SetForcedLodModel(Lod + 1);
		C->SetCullDistance(CutCm);
		if (MinDistanceCm > 0.f)
		{
			C->SetCullDistances(int32(MinDistanceCm), int32(CutCm));
		}
		if (Material)
		{
			C->SetMaterial(0, Material);
		}
		if (SlotMaterials)
		{
			for (int32 Slot = 0; Slot < SlotMaterials->Num(); ++Slot)
			{
				if (UMaterialInterface* SlotMaterial = (*SlotMaterials)[Slot].Get())
				{
					C->SetMaterial(Slot, SlotMaterial);
				}
			}
		}
		C->SetupAttachment(Host->GetRootComponent());
		C->RegisterComponent();
		Host->AddInstanceComponent(C);
		C->AddInstances(Instances, /*bShouldReturnIndices*/ false, /*bWorldSpace*/ true);
		return C;
	};

	Groups.Reset(Data->Groups.Num());
	DrawnInstances = DrawnBoxes = DroppedMeshSets = 0;
	for (int32 Index = 0; Index < Data->Groups.Num(); ++Index)
	{
		const FTricityFarFieldGroup& Source = Data->Groups[Index];
		FGroupRuntime& Group = Groups.AddDefaulted_GetRef();
		Group.DataIndex = Index;
		Group.CutDistanceCm = ComputeCutDistanceCm(Source.Bounds);
		for (const FTricityFarFieldMeshSet& Set : Source.Meshes)
		{
			UStaticMesh* Mesh = Set.Mesh.Get();
			if (!Mesh || Set.Instances.Num() == 0)
			{
				++DroppedMeshSets;
				continue;
			}
			const int32 Lod = FMath::Clamp(Set.Lod, 0, FMath::Max(0, Mesh->GetNumLODs() - 1));
			Group.Components.Add(MakeComponent(Mesh, Lod, Set.Instances, Group.CutDistanceCm, nullptr, &Set.Materials));
			DrawnInstances += Set.Instances.Num();
		}
		if (Source.Boxes.Num() > 0 && Cube)
		{
			Group.Components.Add(MakeComponent(Cube, 0, Source.Boxes, Group.CutDistanceCm, BoxMaterial));
			DrawnBoxes += Source.Boxes.Num();
		}
	}

	GSeen.Update();
	bReady = true;
	Status = TEXT("TFF-READY");
	UE_LOG(LogTricityFarField, Log, TEXT("[TFF] ready: %d groups, %d instances, %d boxes, %d meshes, %d mesh sets dropped"),
		Groups.Num(), DrawnInstances, DrawnBoxes, DistinctMeshes, DroppedMeshSets);
}

bool UTricityFarFieldSubsystem::IsDetailActive(const FGroupRuntime& Group, bool& bOutHasCells) const
{
	bOutHasCells = false;
	const UWorldPartition* Partition = GetWorld() ? GetWorld()->GetWorldPartition() : nullptr;
	if (!Partition || !Partition->IsInitialized())
	{
		return false;
	}
	const FTricityFarFieldGroup& Source = Data->Groups[Group.DataIndex];
	FWorldPartitionStreamingQuerySource Query(Source.ProbeCentre);
	Query.Radius = Source.ProbeRadius;
	Query.bUseGridLoadingRange = false;
	Query.bSpatialQuery = true;
	Query.bDataLayersOnly = false;
	Query.TargetBehavior = EStreamingSourceTargetBehavior::Include;
	if (!Source.RuntimeGrid.IsNone())
	{
		Query.TargetGrids = { Source.RuntimeGrid };
	}
	TArray<const IWorldPartitionCell*> Cells;
	Partition->GetIntersectingCells({ Query }, Cells);
	bOutHasCells = Cells.Num() > 0;
	if (!bOutHasCells)
	{
		// No cell found means the probe is wrong, not that the building is loaded: keep the proxy.
		return false;
	}
	for (const IWorldPartitionCell* Cell : Cells)
	{
		const UWorldPartitionRuntimeCell* Runtime = Cast<const UWorldPartitionRuntimeCell>(Cell);
		if (!Runtime || Runtime->GetCurrentState() != EWorldPartitionRuntimeCellState::Activated)
		{
			return false;
		}
	}
	return true;
}

void UTricityFarFieldSubsystem::ApplyVisibility(FGroupRuntime& Group, bool bForce)
{
	using namespace TricityFarFieldPrivate;
	const bool bWant = GSeen.Enable != 0 && (GSeen.ShowAll != 0 || Group.State != ETricityFarFieldState::Detail);
	if (bWant == Group.bVisible && !bForce)
	{
		return;
	}
	Group.bVisible = bWant;
	for (const TWeakObjectPtr<UInstancedStaticMeshComponent>& C : Group.Components)
	{
		if (C.IsValid())
		{
			C->SetVisibility(bWant);
		}
	}
}

void UTricityFarFieldSubsystem::RefreshAll()
{
	const float MinDistanceCm = TricityFarFieldPrivate::CVarMinDistance.GetValueOnGameThread() * 100.f;
	for (FGroupRuntime& Group : Groups)
	{
		Group.CutDistanceCm = ComputeCutDistanceCm(Data->Groups[Group.DataIndex].Bounds);
		for (const TWeakObjectPtr<UInstancedStaticMeshComponent>& C : Group.Components)
		{
			if (C.IsValid())
			{
				C->SetCullDistance(Group.CutDistanceCm);
				C->SetCullDistances(int32(FMath::Max(0.f, MinDistanceCm)), MinDistanceCm > 0.f ? int32(Group.CutDistanceCm) : 0);
			}
		}
		ApplyVisibility(Group, /*bForce*/ true);
	}
}

void UTricityFarFieldSubsystem::Tick(float DeltaTime)
{
	using namespace TricityFarFieldPrivate;
	if (!bReady || Groups.Num() == 0 || !Data)
	{
		return;
	}
	if (GSeen.Update())
	{
		RefreshAll();
	}

	const double Now = GetWorld()->GetTimeSeconds();
	const double Confirm = ConfirmSeconds();
	const int32 Steps = FMath::Min(Groups.Num(), FMath::Max(1, CVarGroupsPerFrame.GetValueOnGameThread()));
	for (int32 Step = 0; Step < Steps; ++Step)
	{
		FGroupRuntime& Group = Groups[Cursor];
		Cursor = (Cursor + 1) % Groups.Num();

		bool bHasCells = false;
		const bool bActive = IsDetailActive(Group, bHasCells);
		Group.bHasCells = bHasCells;
		if (!bActive)
		{
			Group.State = ETricityFarFieldState::Far; // back at once: a hole is worse than a short double
		}
		else if (Group.State == ETricityFarFieldState::Far)
		{
			Group.State = ETricityFarFieldState::Confirming;
			Group.ConfirmStartSeconds = Now;
		}
		else if (Group.State == ETricityFarFieldState::Confirming && Now - Group.ConfirmStartSeconds >= Confirm)
		{
			Group.State = ETricityFarFieldState::Detail;
		}
		ApplyVisibility(Group, false);
	}
}

bool UTricityFarFieldSubsystem::IsCovered(const FBox& Box) const
{
	if (!bReady || !Data)
	{
		return false;
	}
	for (const FGroupRuntime& Group : Groups)
	{
		if (Group.bVisible && Group.Components.Num() > 0 && Data->Groups[Group.DataIndex].Bounds.Intersect(Box))
		{
			return true;
		}
	}
	return false;
}

void UTricityFarFieldSubsystem::DumpStats(FOutputDevice& Ar) const
{
	using namespace TricityFarFieldPrivate;
	int32 ByState[3] = { 0, 0, 0 };
	int32 NoCells = 0, Visible = 0, Components = 0;
	for (const FGroupRuntime& Group : Groups)
	{
		++ByState[int32(Group.State)];
		NoCells += Group.bHasCells ? 0 : 1;
		Visible += Group.bVisible ? 1 : 0;
		Components += Group.Components.Num();
	}
	Ar.Logf(TEXT("[TFF] status=%s groups=%d far=%d confirming=%d detail=%d visible=%d no_cells=%d components=%d"),
		*Status.ToString(), Groups.Num(), ByState[0], ByState[1], ByState[2], Visible, NoCells, Components);
	Ar.Logf(TEXT("[TFF] instances=%d boxes=%d distinct_meshes=%d dropped_mesh_sets=%d screen_size=%.4f confirm=%.2fs per_frame=%d"),
		DrawnInstances, DrawnBoxes, DistinctMeshes, DroppedMeshSets, ScreenSize(), ConfirmSeconds(), CVarGroupsPerFrame.GetValueOnGameThread());
	if (Data)
	{
		Ar.Logf(TEXT("[TFF] data built %s from %s (builder v%d)"), *Data->BuiltUtc, *Data->SourceWorld.ToString(), Data->BuilderVersion);
	}
	int32 Printed = 0;
	for (const FGroupRuntime& Group : Groups)
	{
		if (!Group.bHasCells && Printed++ < 10)
		{
			Ar.Logf(TEXT("[TFF]   no cells at probe: %s (grid %s)"), *Data->Groups[Group.DataIndex].SourceLabel.ToString(),
				*Data->Groups[Group.DataIndex].RuntimeGrid.ToString());
		}
	}
}

void UTricityFarFieldSubsystem::Shutdown()
{
	bReady = false;
	if (DataHandle.IsValid())
	{
		DataHandle->CancelHandle();
		DataHandle.Reset();
	}
	if (MeshHandle.IsValid())
	{
		MeshHandle->CancelHandle();
		MeshHandle.Reset();
	}
	if (IsValid(Host) && !Host->IsActorBeingDestroyed() && GetWorld() && !GetWorld()->bIsTearingDown)
	{
		Host->Destroy();
	}
	Host = nullptr;
	Groups.Reset();
}

void UTricityFarFieldSubsystem::Deinitialize()
{
	Shutdown();
	Super::Deinitialize();
}

TStatId UTricityFarFieldSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTricityFarFieldSubsystem, STATGROUP_Tickables);
}
