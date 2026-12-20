// Tricity TerrainCompiler Editor Helper Library (WITH_EDITOR only).

#include "TricityTerrainEditorLibrary.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "CollisionQueryParams.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Dom/JsonObject.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "FileHelpers.h"
#include "Landscape.h"
#include "LandscapeComponent.h"
#include "LandscapeInfo.h"
#include "LandscapeLayerInfoObject.h"
#include "LandscapeProxy.h"
#include "LandscapeSubsystem.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionLandscapeLayerBlend.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogTricityTerrainEditor, Log, All);

ULandscapeLayerInfoObject* UTricityTerrainEditorLibrary::CreateOrLoadLayerInfo(
	const FString& PackageDir,
	const FString& LayerName,
	bool bNoWeightBlend,
	UPhysicalMaterial* PhysMaterial)
{
#if WITH_EDITOR
	const FString AssetName = FString::Printf(TEXT("LI_%s"), *LayerName);
	const FString PackagePath = PackageDir.EndsWith(TEXT("/"))
		? (PackageDir + AssetName)
		: (PackageDir + TEXT("/") + AssetName);
	const FString ObjectPath = PackagePath + TEXT(".") + AssetName;

	ULandscapeLayerInfoObject* LayerInfo = LoadObject<ULandscapeLayerInfoObject>(nullptr, *ObjectPath);
	if (!LayerInfo)
	{
		UPackage* Pkg = CreatePackage(*PackagePath);
		if (!Pkg)
		{
			UE_LOG(LogTricityTerrainEditor, Error, TEXT("Failed to create package %s"), *PackagePath);
			return nullptr;
		}
		LayerInfo = NewObject<ULandscapeLayerInfoObject>(Pkg, FName(*AssetName), RF_Public | RF_Standalone | RF_Transactional);
		FAssetRegistryModule::AssetCreated(LayerInfo);
	}

	LayerInfo->Modify();
	LayerInfo->LayerName = FName(*LayerName);
	LayerInfo->bNoWeightBlend = bNoWeightBlend ? 1 : 0;
	LayerInfo->PhysMaterial = PhysMaterial;
	LayerInfo->MinimumCollisionRelevanceWeight = 0.35f;
	LayerInfo->LayerUsageDebugColor = LayerInfo->GenerateLayerUsageDebugColor();
	LayerInfo->MarkPackageDirty();

	UPackage* Pkg = LayerInfo->GetOutermost();
	const FString Filename = FPackageName::LongPackageNameToFilename(Pkg->GetName(), FPackageName::GetAssetPackageExtension());
	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	UPackage::SavePackage(Pkg, LayerInfo, *Filename, SaveArgs);
	return LayerInfo;
#else
	return nullptr;
#endif
}

ALandscape* UTricityTerrainEditorLibrary::ImportLandscapeFromManifest(
	UObject* WorldContextObject,
	const FString& ManifestJsonPath,
	UMaterialInterface* LandscapeMaterial,
	const TArray<ULandscapeLayerInfoObject*>& LayerInfos,
	const FString& ActorLabel,
	bool bEnableEditLayers)
{
#if WITH_EDITOR
	UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (!World && GEditor)
	{
		World = GEditor->GetEditorWorldContext().World();
	}
	if (!World)
	{
		UE_LOG(LogTricityTerrainEditor, Error, TEXT("ImportLandscapeFromManifest: no valid editor UWorld"));
		return nullptr;
	}

	FString JsonText;
	if (!FFileHelper::LoadFileToString(JsonText, *ManifestJsonPath))
	{
		UE_LOG(LogTricityTerrainEditor, Error, TEXT("Failed to read manifest %s"), *ManifestJsonPath);
		return nullptr;
	}

	TSharedPtr<FJsonObject> Root;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonText);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		UE_LOG(LogTricityTerrainEditor, Error, TEXT("Failed to parse JSON manifest %s"), *ManifestJsonPath);
		return nullptr;
	}

	const TSharedPtr<FJsonObject> LsObj = Root->GetObjectField(TEXT("landscape"));
	const TSharedPtr<FJsonObject> FilesObj = Root->GetObjectField(TEXT("files"));
	if (!LsObj.IsValid() || !FilesObj.IsValid())
	{
		UE_LOG(LogTricityTerrainEditor, Error, TEXT("Manifest missing landscape or files section"));
		return nullptr;
	}

	const int32 VertsX = LsObj->GetIntegerField(TEXT("vertices_x"));
	const int32 VertsY = LsObj->GetIntegerField(TEXT("vertices_y"));
	const int32 SubQuads = LsObj->GetIntegerField(TEXT("subsection_size_quads"));
	const int32 SecPerComp = LsObj->GetIntegerField(TEXT("sections_per_component"));
	const int32 CollMip = LsObj->GetIntegerField(TEXT("collision_mip_level"));

	const TArray<TSharedPtr<FJsonValue>>& ScaleArr = LsObj->GetArrayField(TEXT("scale_cm"));
	const TArray<TSharedPtr<FJsonValue>>& OrigArr = LsObj->GetArrayField(TEXT("actor_origin_unreal_cm"));
	const FVector ScaleCm(ScaleArr[0]->AsNumber(), ScaleArr[1]->AsNumber(), ScaleArr[2]->AsNumber());
	const FVector OriginCm(OrigArr[0]->AsNumber(), OrigArr[1]->AsNumber(), OrigArr[2]->AsNumber());

	const FString BaseDir = FPaths::GetPath(ManifestJsonPath);
	const FString HeightmapRel = FilesObj->GetStringField(TEXT("heightmap_r16"));
	const FString HeightmapPath = FPaths::Combine(BaseDir, HeightmapRel);

	TArray<uint8> RawHeightBytes;
	if (!FFileHelper::LoadFileToArray(RawHeightBytes, *HeightmapPath))
	{
		UE_LOG(LogTricityTerrainEditor, Error, TEXT("Failed to load heightmap %s"), *HeightmapPath);
		return nullptr;
	}
	const int64 ExpectedVerts = static_cast<int64>(VertsX) * static_cast<int64>(VertsY);
	if (RawHeightBytes.Num() != ExpectedVerts * 2)
	{
		UE_LOG(LogTricityTerrainEditor, Error, TEXT("Heightmap size mismatch: got %d bytes, expected %lld"), RawHeightBytes.Num(), ExpectedVerts * 2);
		return nullptr;
	}

	TArray<uint16> HeightData;
	HeightData.SetNumUninitialized(static_cast<int32>(ExpectedVerts));
	FMemory::Memcpy(HeightData.GetData(), RawHeightBytes.GetData(), RawHeightBytes.Num());

	// Load matching weightmaps for every provided LayerInfo
	TArray<FLandscapeImportLayerInfo> MaterialImportLayers;
	const TSharedPtr<FJsonObject> WeightmapsObj = FilesObj->GetObjectField(TEXT("weightmaps"));
	for (ULandscapeLayerInfoObject* LI : LayerInfos)
	{
		if (!LI)
		{
			continue;
		}
		const FString LName = LI->LayerName.ToString();
		FLandscapeImportLayerInfo ImportInfo;
		ImportInfo.LayerName = LI->LayerName;
		ImportInfo.LayerInfo = LI;
		ImportInfo.LayerData.SetNumZeroed(static_cast<int32>(ExpectedVerts));

		if (WeightmapsObj.IsValid() && WeightmapsObj->HasField(LName))
		{
			const TSharedPtr<FJsonObject> WmEntry = WeightmapsObj->GetObjectField(LName);
			const FString WmPath = FPaths::Combine(BaseDir, WmEntry->GetStringField(TEXT("file")));
			TArray<uint8> WmBytes;
			if (FFileHelper::LoadFileToArray(WmBytes, *WmPath) && WmBytes.Num() == ExpectedVerts)
			{
				ImportInfo.LayerData = MoveTemp(WmBytes);
				ImportInfo.SourceFilePath = WmPath;
			}
			else
			{
				UE_LOG(LogTricityTerrainEditor, Warning, TEXT("Weightmap missing or wrong size for layer %s (%s)"), *LName, *WmPath);
			}
		}
		MaterialImportLayers.Add(MoveTemp(ImportInfo));
	}

	TMap<FGuid, TArray<uint16>> HeightDataPerLayers;
	TMap<FGuid, TArray<FLandscapeImportLayerInfo>> MaterialLayerDataPerLayers;
	HeightDataPerLayers.Add(FGuid(), MoveTemp(HeightData));
	MaterialLayerDataPerLayers.Add(FGuid(), MoveTemp(MaterialImportLayers));

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ALandscape* Landscape = World->SpawnActor<ALandscape>(OriginCm, FRotator::ZeroRotator, SpawnParams);
	if (!Landscape)
	{
		UE_LOG(LogTricityTerrainEditor, Error, TEXT("Failed to spawn ALandscape actor"));
		return nullptr;
	}

	Landscape->bCanHaveLayersContent = bEnableEditLayers;
	Landscape->LandscapeMaterial = LandscapeMaterial;
	Landscape->CollisionMipLevel = CollMip;
	Landscape->SimpleCollisionMipLevel = CollMip;
	Landscape->SetActorRelativeScale3D(ScaleCm);
	Landscape->StaticLightingLOD = FMath::DivideAndRoundUp(FMath::CeilLogTwo((VertsX * VertsY) / (2048 * 2048) + 1), 2u);

	Landscape->Import(
		FGuid::NewGuid(),
		0, 0,
		VertsX - 1, VertsY - 1,
		SecPerComp,
		SubQuads,
		HeightDataPerLayers,
		*HeightmapPath,
		MaterialLayerDataPerLayers,
		ELandscapeImportAlphamapType::Additive);

	ULandscapeInfo* LandscapeInfo = Landscape->GetLandscapeInfo();
	if (LandscapeInfo)
	{
		LandscapeInfo->UpdateLayerInfoMap(Landscape);
		for (ULandscapeLayerInfoObject* LI : LayerInfos)
		{
			if (!LI)
			{
				continue;
			}
			Landscape->EditorLayerSettings.Add(FLandscapeEditorLayerSettings(LI));
			const int32 LayerIdx = LandscapeInfo->GetLayerInfoIndex(LI->LayerName);
			if (LayerIdx != INDEX_NONE && LandscapeInfo->Layers.IsValidIndex(LayerIdx))
			{
				LandscapeInfo->Layers[LayerIdx].LayerInfoObj = LI;
			}
		}
	}

	// Set up the 5 deterministic Edit Layers (Layer 0 already holds imported height + weights)
	if (bEnableEditLayers)
	{
		const TArray<TSharedPtr<FJsonValue>>* EditLayersArr = nullptr;
		if (Root->TryGetArrayField(TEXT("edit_layers"), EditLayersArr) && EditLayersArr && EditLayersArr->Num() > 0)
		{
			for (int32 i = 0; i < EditLayersArr->Num(); ++i)
			{
				const FName EditName(*(*EditLayersArr)[i]->AsObject()->GetStringField(TEXT("name")));
				if (i == 0 && Landscape->GetLayerCount() > 0)
				{
					Landscape->SetLayerName(0, EditName);
				}
				else if (Landscape->GetLayerIndex(EditName) == INDEX_NONE)
				{
					Landscape->CreateLayer(EditName);
				}
			}
		}
	}

	if (!ActorLabel.IsEmpty())
	{
		Landscape->SetActorLabel(ActorLabel);
	}
	Landscape->MarkPackageDirty();

	UE_LOG(LogTricityTerrainEditor, Display,
		TEXT("Imported ALandscape '%s' (%dx%d verts, scale=%.1f,%.1f,%.1f, origin=%.1f,%.1f,%.1f, comps=%d, editLayers=%d)"),
		*Landscape->GetActorLabel(), VertsX, VertsY,
		ScaleCm.X, ScaleCm.Y, ScaleCm.Z,
		OriginCm.X, OriginCm.Y, OriginCm.Z,
		Landscape->LandscapeComponents.Num(),
		bEnableEditLayers ? static_cast<int32>(Landscape->GetLayerCount()) : 0);

	return Landscape;
#else
	return nullptr;
#endif
}

bool UTricityTerrainEditorLibrary::ConfigureLandscapeLayerBlend(
	UMaterialExpression* BlendExpression,
	const TArray<FName>& LayerNames,
	bool bHeightBlend)
{
#if WITH_EDITOR
	UMaterialExpressionLandscapeLayerBlend* Blend = Cast<UMaterialExpressionLandscapeLayerBlend>(BlendExpression);
	if (!Blend)
	{
		return false;
	}
	Blend->Modify();
	Blend->Layers.Empty(LayerNames.Num());
	for (int32 i = 0; i < LayerNames.Num(); ++i)
	{
		FLayerBlendInput Input;
		Input.LayerName = LayerNames[i];
		Input.BlendType = bHeightBlend ? LB_HeightBlend : LB_WeightBlend;
		Input.PreviewWeight = (i == 0) ? 1.0f : 0.0f;
		Input.ConstLayerInput = FVector::ZeroVector;
		Input.ConstHeightInput = 0.5f;
		Blend->Layers.Add(Input);
	}
	Blend->MarkPackageDirty();
	return true;
#else
	return false;
#endif
}

int32 UTricityTerrainEditorLibrary::SetMaterialSamplerSourceSharedWrap(UMaterial* Material)
{
#if WITH_EDITOR
	if (!Material)
	{
		return 0;
	}
	int32 Count = 0;
	for (UMaterialExpression* Expr : Material->GetExpressions())
	{
		if (UMaterialExpressionTextureSample* TexSample = Cast<UMaterialExpressionTextureSample>(Expr))
		{
			TexSample->SamplerSource = SSM_Wrap_WorldGroupSettings;
			++Count;
		}
	}
	Material->MarkPackageDirty();
	return Count;
#else
	return 0;
#endif
}

int32 UTricityTerrainEditorLibrary::BindMaterialMPCParameterGuids(UMaterial* Material)
{
#if WITH_EDITOR
	if (!Material)
	{
		return 0;
	}
	int32 Bound = 0;
	for (UMaterialExpression* Expr : Material->GetExpressions())
	{
		UMaterialExpressionCollectionParameter* CP = Cast<UMaterialExpressionCollectionParameter>(Expr);
		if (!CP || !CP->Collection)
		{
			continue;
		}
		const FGuid Id = CP->Collection->GetParameterId(CP->ParameterName);
		if (Id.IsValid())
		{
			CP->ParameterId = Id;
			++Bound;
		}
		else
		{
			UE_LOG(LogTricityTerrainEditor, Warning, TEXT("MPC parameter '%s' not found in collection '%s'"),
				*CP->ParameterName.ToString(), *CP->Collection->GetName());
		}
	}
	Material->MarkPackageDirty();
	return Bound;
#else
	return 0;
#endif
}

bool UTricityTerrainEditorLibrary::SetMaterialSingleLayerWater(UMaterial* Material, bool bSingleLayerWater)
{
#if WITH_EDITOR
	if (!Material)
	{
		return false;
	}
	Material->Modify();
	Material->SetShadingModel(bSingleLayerWater ? MSM_SingleLayerWater : MSM_DefaultLit);
	Material->MarkPackageDirty();
	return true;
#else
	return false;
#endif
}

bool UTricityTerrainEditorLibrary::SaveLandscapeAndProxies(ALandscape* Landscape)
{
#if WITH_EDITOR
	if (!Landscape)
	{
		return false;
	}
	TArray<UPackage*> Packages;
	if (UPackage* Pkg = Landscape->GetPackage())
	{
		Packages.AddUnique(Pkg);
	}
	return UEditorLoadingAndSavingUtils::SavePackages(Packages, /* bOnlyDirty = */ false);
#else
	return false;
#endif
}

AActor* UTricityTerrainEditorLibrary::SpawnTileVegetationActor(
	UObject* WorldContextObject,
	const FString& ActorLabel,
	FName FolderPath)
{
#if WITH_EDITOR
	UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (!World && GEditor)
	{
		World = GEditor->GetEditorWorldContext().World();
	}
	if (!World)
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Actor = World->SpawnActor<AActor>(AActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (!Actor)
	{
		return nullptr;
	}
	USceneComponent* Root = NewObject<USceneComponent>(Actor, TEXT("VegTileRoot"), RF_Transactional);
	Actor->SetRootComponent(Root);
	Actor->AddInstanceComponent(Root);
	Root->RegisterComponent();
	if (!ActorLabel.IsEmpty())
	{
		Actor->SetActorLabel(ActorLabel);
	}
	if (!FolderPath.IsNone())
	{
		Actor->SetFolderPath(FolderPath);
	}
	Actor->MarkPackageDirty();
	return Actor;
#else
	return nullptr;
#endif
}

int32 UTricityTerrainEditorLibrary::AddHISMComponentToActor(
	AActor* OwnerActor,
	const FString& ComponentName,
	UStaticMesh* Mesh,
	const TArray<FTransform>& WorldTransforms,
	bool bEnableCollision,
	bool bCastShadow,
	int32 StartCullDistanceCm,
	int32 EndCullDistanceCm)
{
#if WITH_EDITOR
	if (!OwnerActor || !Mesh || WorldTransforms.Num() == 0)
	{
		return 0;
	}
	USceneComponent* Root = OwnerActor->GetRootComponent();
	UHierarchicalInstancedStaticMeshComponent* HISM = NewObject<UHierarchicalInstancedStaticMeshComponent>(
		OwnerActor, FName(*ComponentName), RF_Transactional);
	if (!HISM)
	{
		return 0;
	}
	HISM->SetMobility(EComponentMobility::Static);
	HISM->SetStaticMesh(Mesh);
	HISM->SetCastShadow(bCastShadow);
	HISM->SetCullDistances(StartCullDistanceCm, EndCullDistanceCm);
	if (bEnableCollision)
	{
		HISM->SetCollisionProfileName(TEXT("BlockAll"));
		HISM->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	}
	else
	{
		HISM->SetCollisionProfileName(TEXT("NoCollision"));
		HISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		HISM->SetCanEverAffectNavigation(false);
	}
	if (Root)
	{
		HISM->AttachToComponent(Root, FAttachmentTransformRules::KeepRelativeTransform);
	}
	OwnerActor->AddInstanceComponent(HISM);
	HISM->RegisterComponent();
	HISM->AddInstances(WorldTransforms, /* bShouldReturnIndices = */ false, /* bWorldSpace = */ true);
	HISM->BuildTreeIfOutdated(false, true);
	OwnerActor->MarkPackageDirty();
	return HISM->GetInstanceCount();
#else
	return 0;
#endif
}

bool UTricityTerrainEditorLibrary::TraceVerticalDown(
	UObject* WorldContextObject,
	double XCm,
	double YCm,
	double StartZCm,
	double EndZCm,
	double& OutHitZCm,
	FString& OutActorLabel,
	FString& OutComponentClass,
	FString& OutPhysMatName)
{
#if WITH_EDITOR
	OutHitZCm = 0.0;
	OutActorLabel.Empty();
	OutComponentClass.Empty();
	OutPhysMatName.Empty();

	UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	if (!World && GEditor)
	{
		World = GEditor->GetEditorWorldContext().World();
	}
	if (!World)
	{
		return false;
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(TricityTerrainTrace), true);
	Params.bReturnPhysicalMaterial = true;
	FHitResult Hit;
	const FVector Start(XCm, YCm, StartZCm);
	const FVector End(XCm, YCm, EndZCm);
	if (World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
	{
		OutHitZCm = Hit.ImpactPoint.Z;
		if (AActor* Actor = Hit.GetActor())
		{
			OutActorLabel = Actor->GetActorLabel();
		}
		if (UPrimitiveComponent* Comp = Hit.GetComponent())
		{
			OutComponentClass = Comp->GetClass()->GetName();
		}
		if (Hit.PhysMaterial.IsValid())
		{
			OutPhysMatName = Hit.PhysMaterial->GetName();
		}
		return true;
	}
	return false;
#else
	return false;
#endif
}

bool UTricityTerrainEditorLibrary::BuildLandscapeGrassMaps(UObject* WorldContextObject)
{
#if WITH_EDITOR
	UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : (GEditor ? GEditor->GetEditorWorldContext().World() : nullptr);
	ULandscapeSubsystem* Subsystem = World ? World->GetSubsystem<ULandscapeSubsystem>() : nullptr;
	if (!Subsystem)
	{
		UE_LOG(LogTricityTerrainEditor, Error, TEXT("BuildLandscapeGrassMaps: no world or landscape subsystem"));
		return false;
	}
	Subsystem->BuildGrassMaps();
	UE_LOG(LogTricityTerrainEditor, Display, TEXT("BuildLandscapeGrassMaps: built grass maps in %s"), *World->GetName());
	return true;
#else
	return false;
#endif
}
