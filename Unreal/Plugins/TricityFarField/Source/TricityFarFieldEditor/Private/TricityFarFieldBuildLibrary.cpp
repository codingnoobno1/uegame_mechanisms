#include "TricityFarFieldBuildLibrary.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "UObject/UObjectHash.h"
#include "LevelInstance/LevelInstanceInterface.h"
#include "LevelInstance/LevelInstanceSubsystem.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "StaticMeshResources.h"
#include "TricityFarFieldTypes.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionActorDesc.h"
#include "WorldPartition/WorldPartitionHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogTricityFarFieldBuild, Log, All);

namespace TricityFarFieldBuildPrivate
{
	constexpr int32 BuilderVersion = 2;

	/** One source actor while it is being harvested: its far-field group plus audit counters. */
	struct FHarvest
	{
		FTricityFarFieldGroup Group;
		TMap<FString, int32> SetIndex;
		TSet<const UStaticMesh*> Meshes;
		int32 StaticMeshComponents = 0;
		int32 IsmComponents = 0;
		int32 HismComponents = 0;
		int32 Instances = 0;
		int32 SmallSkipped = 0;
		int32 MinLodCount = MAX_int32;
		int64 Lod0Triangles = 0;
		int64 ProxyTriangles = 0;
		int32 NonMonotonicMeshes = 0;
		int32 MeshesWithoutDistanceField = 0;
		bool bLevelInstanceNotCovered = false;
		bool bIsLevelInstance = false;
		int32 SourceActorPackages = 0;
	};

	bool IsMonotonic(const FStaticMeshRenderData& RenderData)
	{
		for (int32 Lod = 1; Lod < RenderData.LODResources.Num(); ++Lod)
		{
			if (RenderData.ScreenSize[Lod].Default >= RenderData.ScreenSize[Lod - 1].Default)
			{
				return false;
			}
		}
		return true;
	}

	/** Component -> actor-level space for components that were never registered (actors loaded from their package only). */
	FTransform UnregisteredToLevelSpace(const USceneComponent* Component)
	{
		FTransform T = Component->GetRelativeTransform();
		for (const USceneComponent* Parent = Component->GetAttachParent(); Parent; Parent = Parent->GetAttachParent())
		{
			T = T * Parent->GetRelativeTransform();
		}
		return T;
	}

	/** ParentToWorld set: the component is not registered; its transform is rebuilt from relative transforms and placed by ParentToWorld. */
	void HarvestComponent(UStaticMeshComponent* Component, FHarvest& H, const FTricityFarFieldBuildOptions& Options, const FTransform* ParentToWorld = nullptr)
	{
		const UStaticMesh* Mesh = Component ? Component->GetStaticMesh() : nullptr;
		if (!Mesh || !Component->IsVisible() || Component->bHiddenInGame || Component->IsEditorOnly())
		{
			return;
		}
		const FStaticMeshRenderData* RenderData = Mesh->GetRenderData();
		if (!RenderData || RenderData->LODResources.Num() == 0)
		{
			return;
		}

		TArray<FTransform> Transforms;
		if (const UInstancedStaticMeshComponent* Instanced = Cast<UInstancedStaticMeshComponent>(Component))
		{
			Instanced->IsA<UHierarchicalInstancedStaticMeshComponent>() ? ++H.HismComponents : ++H.IsmComponents;
			const FTransform ComponentToWorld = ParentToWorld ? UnregisteredToLevelSpace(Instanced) * *ParentToWorld : FTransform::Identity;
			for (int32 Index = 0; Index < Instanced->GetInstanceCount(); ++Index)
			{
				FTransform T;
				if (Instanced->GetInstanceTransform(Index, T, /*bWorldSpace*/ ParentToWorld == nullptr))
				{
					Transforms.Add(ParentToWorld ? T * ComponentToWorld : T);
				}
			}
		}
		else
		{
			++H.StaticMeshComponents;
			Transforms.Add(ParentToWorld ? UnregisteredToLevelSpace(Component) * *ParentToWorld : Component->GetComponentTransform());
		}

		const int32 LastLod = RenderData->LODResources.Num() - 1;
		const int32 LastTriangles = RenderData->LODResources[LastLod].GetNumTriangles();
		const int32 Lod0Triangles = RenderData->LODResources[0].GetNumTriangles();
		const bool bAsBox = LastTriangles > Options.MaxProxyTriangles;
		const FBoxSphereBounds MeshBounds = Mesh->GetBounds();

		// Materials as this component draws them: builder scripts often override the mesh's own (e.g. plaster on the engine cube).
		TArray<TSoftObjectPtr<UMaterialInterface>> SlotMaterials;
		FString SetKey = Mesh->GetPathName() + FString::Printf(TEXT("|%d"), LastLod);
		for (int32 Slot = 0; Slot < Component->GetNumMaterials(); ++Slot)
		{
			UMaterialInterface* Material = Component->GetMaterial(Slot);
			SlotMaterials.Add(Material);
			SetKey += TEXT("|") + (Material ? Material->GetPathName() : FString(TEXT("none")));
		}

		if (!H.Meshes.Contains(Mesh))
		{
			H.Meshes.Add(Mesh);
			H.MinLodCount = FMath::Min(H.MinLodCount, RenderData->LODResources.Num());
			H.NonMonotonicMeshes += IsMonotonic(*RenderData) ? 0 : 1;
			H.MeshesWithoutDistanceField += RenderData->LODResources[0].DistanceFieldData ? 0 : 1;
		}

		for (const FTransform& T : Transforms)
		{
			if (MeshBounds.SphereRadius * T.GetMaximumAxisScale() < Options.MinPartRadiusCm)
			{
				++H.SmallSkipped;
				continue;
			}
			++H.Instances;
			H.Lod0Triangles += Lod0Triangles;
			H.Group.Bounds += MeshBounds.GetBox().TransformBy(T);
			if (bAsBox)
			{
				// The engine cube is 100 cm and centred, so scale it to the mesh's local bounds first.
				const FTransform Local(FQuat::Identity, MeshBounds.Origin, MeshBounds.BoxExtent / 50.0);
				H.Group.Boxes.Add(Local * T);
				H.ProxyTriangles += 12;
			}
			else
			{
				int32* Found = H.SetIndex.Find(SetKey);
				if (!Found)
				{
					FTricityFarFieldMeshSet& Set = H.Group.Meshes.AddDefaulted_GetRef();
					Set.Mesh = const_cast<UStaticMesh*>(Mesh);
					Set.Lod = LastLod;
					Set.Materials = SlotMaterials;
					Found = &H.SetIndex.Add(SetKey, H.Group.Meshes.Num() - 1);
				}
				H.Group.Meshes[*Found].Instances.Add(T);
				H.ProxyTriangles += LastTriangles;
			}
		}
	}

	void HarvestActor(AActor* Actor, UWorld* World, FHarvest& H, const FTricityFarFieldBuildOptions& Options)
	{
		TArray<UStaticMeshComponent*> Components;
		Actor->GetComponents(Components);
		for (UStaticMeshComponent* C : Components)
		{
			HarvestComponent(C, H, Options);
		}

		if (ILevelInstanceInterface* LevelInstance = Cast<ILevelInstanceInterface>(Actor))
		{
			ULevelInstanceSubsystem* Subsystem = World->GetSubsystem<ULevelInstanceSubsystem>();
			const int32 Before = H.Instances + H.SmallSkipped;
			H.bIsLevelInstance = true;

			// A partitioned source level keeps its actors in external packages that the parent world never walks:
			// load each actor package (no world, nothing registered) and place it with the instance's transform.
			const FString SourcePackage = LevelInstance->GetWorldAsset().ToSoftObjectPath().GetLongPackageName();
			if (!SourcePackage.IsEmpty())
			{
				const FTransform InstanceToWorld = Actor->GetActorTransform();
				const FString ExternalPath = ULevel::GetExternalActorsPath(SourcePackage);
				FString ExternalDir;
				if (FPackageName::TryConvertLongPackageNameToFilename(ExternalPath, ExternalDir))
				{
					TArray<FString> Files;
					IFileManager::Get().FindFilesRecursive(Files, *ExternalDir, TEXT("*.uasset"), /*Files*/ true, /*Dirs*/ false);
					for (const FString& File : Files)
					{
						FString PackageName;
						if (!FPackageName::TryConvertFilenameToLongPackageName(File, PackageName))
						{
							continue;
						}
						UPackage* Package = LoadPackage(nullptr, *PackageName, LOAD_NoWarn | LOAD_Quiet);
						if (!Package)
						{
							continue;
						}
						++H.SourceActorPackages;
						ForEachObjectWithPackage(Package, [&H, &Options, &InstanceToWorld](UObject* Object)
						{
							AActor* Inner = Cast<AActor>(Object);
							if (Inner && !Inner->IsEditorOnly())
							{
								TArray<UStaticMeshComponent*> InnerComponents;
								Inner->GetComponents(InnerComponents);
								for (UStaticMeshComponent* C : InnerComponents)
								{
									HarvestComponent(C, H, Options, &InstanceToWorld);
								}
							}
							return true;
						}, /*bIncludeNestedObjects*/ false);
					}
				}
			}
			if ((H.Instances + H.SmallSkipped) != Before)
			{
				H.bLevelInstanceNotCovered = false;
				return;
			}

			// Plain (non-partitioned) source level: its actors live in the loaded level.
			if (Subsystem && !Subsystem->IsLoaded(LevelInstance))
			{
				Subsystem->BlockLoadLevelInstance(LevelInstance);
			}
			if (Subsystem && Subsystem->IsLoaded(LevelInstance))
			{
				Subsystem->ForEachActorInLevelInstance(LevelInstance, [&H, &Options](AActor* Inner)
				{
					TArray<UStaticMeshComponent*> InnerComponents;
					Inner->GetComponents(InnerComponents);
					for (UStaticMeshComponent* C : InnerComponents)
					{
						HarvestComponent(C, H, Options);
					}
					return true;
				});
			}
			// Not loaded, or a partitioned level whose actors are not in memory: say so instead of guessing.
			H.bLevelInstanceNotCovered = (H.Instances + H.SmallSkipped) == Before;
		}
	}

	FString Csv(const FString& S)
	{
		return S.Contains(TEXT(",")) || S.Contains(TEXT("\"")) ? TEXT("\"") + S.Replace(TEXT("\""), TEXT("\"\"")) + TEXT("\"") : S;
	}

	FString Decision(const FHarvest& H)
	{
		TArray<FString> Parts;
		if (H.bLevelInstanceNotCovered) Parts.Add(TEXT("level_instance_not_covered"));
		if (H.Group.Meshes.Num() > 0 && H.Group.Boxes.Num() > 0) Parts.Add(TEXT("mixed"));
		else if (H.Group.Meshes.Num() > 0) Parts.Add(TEXT("mesh"));
		else if (H.Group.Boxes.Num() > 0) Parts.Add(TEXT("box"));
		else Parts.Add(TEXT("empty"));
		if (H.HismComponents > 0) Parts.Add(TEXT("hism_no_lumen_bounce"));
		if (H.MinLodCount == 1) Parts.Add(TEXT("single_lod"));
		if (H.NonMonotonicMeshes > 0) Parts.Add(TEXT("lod_screen_sizes_not_decreasing"));
		if (H.MeshesWithoutDistanceField > 0) Parts.Add(TEXT("no_distance_field"));
		return FString::Join(Parts, TEXT(";"));
	}
}

FTricityFarFieldBuildResult UTricityFarFieldBuildLibrary::BuildFarField(UWorld* World, const FTricityFarFieldBuildOptions& Options)
{
	using namespace TricityFarFieldBuildPrivate;
	FTricityFarFieldBuildResult Result;
	UWorldPartition* Partition = World ? World->GetWorldPartition() : nullptr;
	if (!Partition)
	{
		Result.Message = TEXT("not a World Partition world");
		return Result;
	}

	const FString MapPackage = World->GetOutermost()->GetName();
	const FString MapName = FPackageName::GetShortName(MapPackage);
	const TSet<FName> Grids(Options.Grids);

	TArray<FHarvest> Harvests;
	TArray<FString> Rows;
	Rows.Add(TEXT("actor,class,grid,static_mesh_components,ism_components,hism_components,instances,distinct_meshes,min_lod_count,lod0_triangles,proxy_triangles,box_parts,small_parts_skipped,meshes_lod_sizes_not_decreasing,meshes_without_distance_field,decision"));

	FWorldPartitionHelpers::FForEachActorWithLoadingParams Params;
	TMap<FString, int32> Census;
	Params.FilterActorDesc = [&Grids, &Options, &Census, &Result](const FWorldPartitionActorDesc* Desc)
	{
		if (!Desc)
		{
			return false;
		}
		++Result.DescriptorsSeen;
		const bool bContainer = !Desc->GetContainerPackage().IsNone();
		if (Options.bWriteCensus)
		{
			TArray<FString> Parts;
			Desc->GetActorPackage().ToString().ParseIntoArray(Parts, TEXT("/"));
			const FString Source = Parts.Num() > 2 ? Parts[0] + TEXT("/") + Parts[1] + TEXT("/") + Parts[2] : Desc->GetActorPackage().ToString();
			const FString Key = FString::Printf(TEXT("%s,%s,%s,%d,%d,%d"), *Desc->GetRuntimeGrid().ToString(),
				Desc->GetActorNativeClass() ? *Desc->GetActorNativeClass()->GetName() : TEXT("?"), *Source,
				Desc->GetIsSpatiallyLoaded() ? 1 : 0, Desc->GetActorIsEditorOnly() ? 1 : 0, bContainer ? 1 : 0);
			++Census.FindOrAdd(Key);
		}
		if (Desc->GetActorIsEditorOnly())
		{
			return false;
		}
		if (bContainer && Options.bIncludeLevelInstances)
		{
			return true;
		}
		if (!Desc->GetIsSpatiallyLoaded())
		{
			return false;
		}
		const FName Grid = Desc->GetRuntimeGrid();
		return Grid.IsNone() ? Options.bIncludeDefaultGrid : Grids.Contains(Grid);
	};

	FWorldPartitionHelpers::ForEachActorWithLoading(Partition, [&](const FWorldPartitionActorDesc* Desc)
	{
		AActor* Actor = Desc ? Desc->GetActor() : nullptr;
		if (!Actor)
		{
			return true;
		}
		++Result.ActorsVisited;
		FHarvest& H = Harvests.AddDefaulted_GetRef();
		H.Group.SourceLabel = Desc->GetActorLabelOrName();
		H.Group.RuntimeGrid = Desc->GetRuntimeGrid();
		H.Group.ProbeCentre = Desc->GetRuntimeBounds().GetCenter();
		H.Group.ProbeRadius = 100.f;
		HarvestActor(Actor, World, H, Options);
		if (H.bIsLevelInstance)
		{
			// Its content sits on the level's own grids: ask every grid at the probe.
			H.Group.RuntimeGrid = NAME_None;
			if (H.Group.Bounds.IsValid)
			{
				H.Group.ProbeCentre = H.Group.Bounds.GetCenter();
			}
			Result.LevelInstancesHarvested += H.bLevelInstanceNotCovered ? 0 : 1;
		}

		Rows.Add(FString::Printf(TEXT("%s,%s,%s,%d,%d,%d,%d,%d,%d,%lld,%lld,%d,%d,%d,%d,%s"),
			*Csv(H.Group.SourceLabel.ToString()), *Csv(Actor->GetClass()->GetName()), *H.Group.RuntimeGrid.ToString(),
			H.StaticMeshComponents, H.IsmComponents, H.HismComponents, H.Instances, H.Meshes.Num(),
			H.MinLodCount == MAX_int32 ? 0 : H.MinLodCount, H.Lod0Triangles, H.ProxyTriangles, H.Group.Boxes.Num(), H.SmallSkipped,
			H.NonMonotonicMeshes, H.MeshesWithoutDistanceField, *Decision(H)));

		Result.SmallPartsSkipped += H.SmallSkipped;
		Result.LevelInstancesNotCovered += H.bLevelInstanceNotCovered ? 1 : 0;
		// Keep only what the asset needs once the actor is released.
		H.SetIndex.Reset();
		H.Meshes.Reset();
		return true;
	}, Params);

	if (Options.bWriteCensus)
	{
		TArray<FString> CensusRows;
		CensusRows.Add(TEXT("grid,native_class,source_package_prefix,spatially_loaded,editor_only,is_container,count"));
		Census.KeySort(TLess<FString>());
		for (const TPair<FString, int32>& Pair : Census)
		{
			CensusRows.Add(FString::Printf(TEXT("%s,%d"), *Pair.Key, Pair.Value));
		}
		FFileHelper::SaveStringArrayToFile(CensusRows, *(FPaths::ProjectSavedDir() / TEXT("TricityFarField") / (MapName + TEXT("_farfield_census.csv"))),
			FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	}

	// Data asset
	TSet<FSoftObjectPath> DistinctMeshes;
	TArray<FTricityFarFieldGroup> Groups;
	for (FHarvest& H : Harvests)
	{
		if (H.Group.Meshes.Num() == 0 && H.Group.Boxes.Num() == 0)
		{
			continue;
		}
		for (const FTricityFarFieldMeshSet& Set : H.Group.Meshes)
		{
			DistinctMeshes.Add(Set.Mesh.ToSoftObjectPath());
			Result.Instances += Set.Instances.Num();
		}
		Result.MeshSets += H.Group.Meshes.Num();
		Result.Boxes += H.Group.Boxes.Num();
		Groups.Add(MoveTemp(H.Group));
	}
	Result.Groups = Groups.Num();
	Result.DistinctMeshes = DistinctMeshes.Num();

	Result.AuditCsvPath = Options.AuditCsvPath.IsEmpty()
		? FPaths::ProjectSavedDir() / TEXT("TricityFarField") / (MapName + TEXT("_farfield_audit.csv"))
		: Options.AuditCsvPath;
	FFileHelper::SaveStringArrayToFile(Rows, *Result.AuditCsvPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);

	if (Options.bSaveAsset && Groups.Num() > 0)
	{
		const FString AssetName = MapName + TEXT("_FarField");
		const FString PackageName = Options.OutputFolder / AssetName;
		UPackage* Package = FPackageName::DoesPackageExist(PackageName) ? LoadPackage(nullptr, *PackageName, LOAD_None) : nullptr;
		if (!Package)
		{
			Package = CreatePackage(*PackageName);
		}
		Package->FullyLoad();
		UTricityFarFieldData* Asset = FindObject<UTricityFarFieldData>(Package, *AssetName);
		const bool bNew = Asset == nullptr;
		if (bNew)
		{
			Asset = NewObject<UTricityFarFieldData>(Package, *AssetName, RF_Public | RF_Standalone);
		}
		Asset->Modify();
		Asset->SourceWorld = FSoftObjectPath(World);
		Asset->BuiltUtc = FDateTime::UtcNow().ToIso8601();
		Asset->BuilderVersion = BuilderVersion;
		Asset->Groups = MoveTemp(Groups);
		Asset->NumInstances = Result.Instances;
		Asset->NumBoxes = Result.Boxes;
		Asset->NumDistinctMeshes = Result.DistinctMeshes;
		Asset->MarkPackageDirty();
		if (bNew)
		{
			FAssetRegistryModule::AssetCreated(Asset);
		}
		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		SaveArgs.SaveFlags = SAVE_None;
		SaveArgs.Error = GWarn;
		const FString File = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());
		if (!UPackage::SavePackage(Package, Asset, *File, SaveArgs))
		{
			Result.Message = TEXT("audit written, saving the data asset failed: ") + File;
			return Result;
		}
		Result.AssetPath = PackageName + TEXT(".") + AssetName;
	}

	Result.bOk = true;
	Result.Message = FString::Printf(TEXT("%d descriptors seen, %d level instances harvested; %d actors, %d groups, %d mesh sets (%d instances, %d meshes), %d boxes, %d small parts skipped, %d level instances not covered"),
		Result.DescriptorsSeen, Result.LevelInstancesHarvested, Result.ActorsVisited, Result.Groups, Result.MeshSets, Result.Instances, Result.DistinctMeshes, Result.Boxes,
		Result.SmallPartsSkipped, Result.LevelInstancesNotCovered);
	UE_LOG(LogTricityFarFieldBuild, Log, TEXT("[TFF-BUILD] %s: %s"), *MapName, *Result.Message);
	return Result;
}
