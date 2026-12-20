#include "TricityHighwayPackageFactory.h"
#include "TricityCorridorPackage.h"
#include "TricityHighwaysEditor.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "PhysicsEngine/BodySetup.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "StaticMeshAttributes.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace
{
	FVector ReadVec3(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Field, const FVector& Default = FVector::ZeroVector)
	{
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (Obj.IsValid() && Obj->TryGetArrayField(Field, Arr) && Arr && Arr->Num() >= 3)
		{
			return FVector((*Arr)[0]->AsNumber(), (*Arr)[1]->AsNumber(), (*Arr)[2]->AsNumber());
		}
		return Default;
	}

	FVector2D ReadVec2(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Field, const FVector2D& Default = FVector2D::ZeroVector)
	{
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (Obj.IsValid() && Obj->TryGetArrayField(Field, Arr) && Arr && Arr->Num() >= 2)
		{
			return FVector2D((*Arr)[0]->AsNumber(), (*Arr)[1]->AsNumber());
		}
		return Default;
	}

	FBox ReadBox(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Field)
	{
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (Obj.IsValid() && Obj->TryGetArrayField(Field, Arr) && Arr && Arr->Num() >= 6)
		{
			return FBox(
				FVector((*Arr)[0]->AsNumber(), (*Arr)[1]->AsNumber(), (*Arr)[2]->AsNumber()),
				FVector((*Arr)[3]->AsNumber(), (*Arr)[4]->AsNumber(), (*Arr)[5]->AsNumber()));
		}
		return FBox(ForceInit);
	}

	ETricityHighwayPartKind ParsePartKind(const FString& S)
	{
		if (S == TEXT("ServiceRoad")) return ETricityHighwayPartKind::ServiceRoad;
		if (S == TEXT("FlyoverDeck")) return ETricityHighwayPartKind::FlyoverDeck;
		if (S == TEXT("RampSlip")) return ETricityHighwayPartKind::RampSlip;
		if (S == TEXT("BridgeSpan")) return ETricityHighwayPartKind::BridgeSpan;
		if (S == TEXT("JunctionPad")) return ETricityHighwayPartKind::JunctionPad;
		if (S == TEXT("HorizonRibbon")) return ETricityHighwayPartKind::HorizonRibbon;
		return ETricityHighwayPartKind::MainCarriageway;
	}

	ETricityRoadLOD ParseRLOD(int32 Tier)
	{
		switch (Tier)
		{
		case 0: return ETricityRoadLOD::RLOD0;
		case 1: return ETricityRoadLOD::RLOD1;
		case 2: return ETricityRoadLOD::RLOD2;
		case 3: return ETricityRoadLOD::RLOD3;
		case 4: return ETricityRoadLOD::RLOD4;
		default: return ETricityRoadLOD::None;
		}
	}

	ETricityHighwayJunctionType ParseJunctionType(const FString& S)
	{
		if (S == TEXT("GradeSeparatedInterchange")) return ETricityHighwayJunctionType::GradeSeparatedInterchange;
		if (S == TEXT("Roundabout")) return ETricityHighwayJunctionType::Roundabout;
		if (S == TEXT("AccessSlip")) return ETricityHighwayJunctionType::AccessSlip;
		if (S == TEXT("CorridorSplice")) return ETricityHighwayJunctionType::CorridorSplice;
		return ETricityHighwayJunctionType::TJunction;
	}

	TSoftObjectPtr<UStaticMesh> SoftMeshFromField(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Field)
	{
		FString Path;
		if (Obj.IsValid() && Obj->TryGetStringField(Field, Path) && !Path.IsEmpty())
		{
			return TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(Path));
		}
		return TSoftObjectPtr<UStaticMesh>();
	}
}

UTricityCorridorPackage* UTricityHighwayPackageFactory::BuildOrUpdateCorridorPackageFromJson(
	const FString& CorridorJsonPath,
	const FString& AssetPackagePath,
	FString& OutReport)
{
	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *CorridorJsonPath)
		|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root)
		|| !Root.IsValid())
	{
		OutReport = FString::Printf(TEXT("Failed to read/parse JSON: %s"), *CorridorJsonPath);
		return nullptr;
	}

	const FString AssetName = FPackageName::GetShortName(AssetPackagePath);
	UPackage* Pkg = CreatePackage(*AssetPackagePath);
	if (!Pkg)
	{
		OutReport = FString::Printf(TEXT("Failed to create UPackage: %s"), *AssetPackagePath);
		return nullptr;
	}
	Pkg->FullyLoad();

	UTricityCorridorPackage* Asset = FindObject<UTricityCorridorPackage>(Pkg, *AssetName);
	const bool bNewAsset = (Asset == nullptr);
	if (!Asset)
	{
		Asset = NewObject<UTricityCorridorPackage>(Pkg, *AssetName, RF_Public | RF_Standalone);
	}

	Asset->CorridorId = FName(*Root->GetStringField(TEXT("corridor_id")));
	Asset->DisplayName = Root->GetStringField(TEXT("display_name"));
	Root->TryGetStringField(TEXT("package_version"), Asset->PackageVersion);
	Root->TryGetStringField(TEXT("content_sha256"), Asset->ContentSha256);
	Asset->CorridorBounds = ReadBox(Root, TEXT("corridor_bounds_cm"));
	Root->TryGetBoolField(TEXT("extend_playable_bounds"), Asset->bExtendPlayableBounds);
	Asset->PlayableBoundsMinEnuM = ReadVec2(Root, TEXT("playable_bounds_min_enu_m"));
	Asset->PlayableBoundsMaxEnuM = ReadVec2(Root, TEXT("playable_bounds_max_enu_m"));
	Root->TryGetStringField(TEXT("terrain_delta_patch_relative_path"), Asset->TerrainDeltaPatchRelativePath);

	// Carriageways
	Asset->Carriageways.Reset();
	const TArray<TSharedPtr<FJsonValue>>* CwArr = nullptr;
	if (Root->TryGetArrayField(TEXT("carriageways"), CwArr) && CwArr)
	{
		for (const auto& V : *CwArr)
		{
			const auto O = V->AsObject();
			if (!O.IsValid()) continue;
			FTricityCarriagewayTrack Track;
			Track.CarriagewayId = FName(*O->GetStringField(TEXT("carriageway_id")));
			O->TryGetStringField(TEXT("display_name"), Track.DisplayName);
			Track.PartKind = ParsePartKind(O->GetStringField(TEXT("part_kind")));
			O->TryGetBoolField(TEXT("oneway"), Track.bOneWay);
			O->TryGetBoolField(TEXT("drivable"), Track.bDrivable);
			Track.LaneCount = O->GetIntegerField(TEXT("lane_count"));
			Track.SpeedLimitKph = static_cast<float>(O->GetNumberField(TEXT("speed_limit_kph")));
			Track.LengthM = static_cast<float>(O->GetNumberField(TEXT("length_m")));
			Track.Bounds = ReadBox(O, TEXT("bounds_cm"));

			const TArray<TSharedPtr<FJsonValue>>* StArr = nullptr;
			if (O->TryGetArrayField(TEXT("stations"), StArr) && StArr)
			{
				Track.Stations.Reserve(StArr->Num());
				for (const auto& SV : *StArr)
				{
					const auto SO = SV->AsObject();
					if (!SO.IsValid()) continue;
					FTricityCarriagewayStation St;
					St.ChainageM = static_cast<float>(SO->GetNumberField(TEXT("s_m")));
					St.PositionWorldCm = ReadVec3(SO, TEXT("pos_cm"));
					St.Tangent = ReadVec3(SO, TEXT("tangent"), FVector::ForwardVector).GetSafeNormal();
					St.SpeedLimitKph = static_cast<float>(SO->GetNumberField(TEXT("speed_kph")));
					St.HalfWidthM = static_cast<float>(SO->GetNumberField(TEXT("half_width_m")));
					SO->TryGetBoolField(TEXT("bridge"), St.bIsBridge);
					SO->TryGetBoolField(TEXT("flyover"), St.bIsFlyover);
					Track.Stations.Add(St);
				}
			}
			Asset->Carriageways.Add(MoveTemp(Track));
		}
	}

	// Cross-section bands
	Asset->CrossSections.Reset();
	const TArray<TSharedPtr<FJsonValue>>* CsArr = nullptr;
	if (Root->TryGetArrayField(TEXT("cross_sections"), CsArr) && CsArr)
	{
		for (const auto& V : *CsArr)
		{
			const auto O = V->AsObject();
			if (!O.IsValid()) continue;
			FTricityCrossSectionBand B;
			B.BandId = FName(*O->GetStringField(TEXT("band_id")));
			B.CarriagewayId = FName(*O->GetStringField(TEXT("carriageway_id")));
			B.StartChainageM = static_cast<float>(O->GetNumberField(TEXT("start_m")));
			B.EndChainageM = static_cast<float>(O->GetNumberField(TEXT("end_m")));
			B.LaneCount = O->GetIntegerField(TEXT("lanes"));
			B.LaneWidthM = static_cast<float>(O->GetNumberField(TEXT("lane_width_m")));
			B.ShoulderWidthM = static_cast<float>(O->GetNumberField(TEXT("shoulder_width_m")));
			B.MedianWidthM = static_cast<float>(O->GetNumberField(TEXT("median_width_m")));
			B.CrossSlopePct = static_cast<float>(O->GetNumberField(TEXT("cross_slope_pct")));
			O->TryGetBoolField(TEXT("has_service_road"), B.bHasServiceRoad);
			O->TryGetBoolField(TEXT("has_crash_barrier"), B.bHasCrashBarrier);
			O->TryGetBoolField(TEXT("elevated"), B.bElevatedStructure);
			Asset->CrossSections.Add(B);
		}
	}

	// Junctions
	Asset->Junctions.Reset();
	const TArray<TSharedPtr<FJsonValue>>* JArr = nullptr;
	if (Root->TryGetArrayField(TEXT("junctions"), JArr) && JArr)
	{
		for (const auto& V : *JArr)
		{
			const auto O = V->AsObject();
			if (!O.IsValid()) continue;
			FTricityHighwayJunctionRecord J;
			J.JunctionId = FName(*O->GetStringField(TEXT("junction_id")));
			O->TryGetStringField(TEXT("display_name"), J.DisplayName);
			J.JunctionType = ParseJunctionType(O->GetStringField(TEXT("junction_type")));
			J.CenterWorldCm = ReadVec3(O, TEXT("center_cm"));
			J.RadiusCm = static_cast<float>(O->GetNumberField(TEXT("radius_cm")));
			J.OwnerCorridorId = Asset->CorridorId;
			const TArray<TSharedPtr<FJsonValue>>* CArr = nullptr;
			if (O->TryGetArrayField(TEXT("connected_carriageways"), CArr) && CArr)
			{
				for (const auto& CV : *CArr) J.ConnectedCarriageways.Add(FName(*CV->AsString()));
			}
			Asset->Junctions.Add(MoveTemp(J));
		}
	}

	// Bridges
	Asset->Bridges.Reset();
	const TArray<TSharedPtr<FJsonValue>>* BArr = nullptr;
	if (Root->TryGetArrayField(TEXT("bridges"), BArr) && BArr)
	{
		for (const auto& V : *BArr)
		{
			const auto O = V->AsObject();
			if (!O.IsValid()) continue;
			FTricityBridgeSpanRecord B;
			B.BridgeId = FName(*O->GetStringField(TEXT("bridge_id")));
			B.CarriagewayId = FName(*O->GetStringField(TEXT("carriageway_id")));
			B.StartChainageM = static_cast<float>(O->GetNumberField(TEXT("start_m")));
			B.EndChainageM = static_cast<float>(O->GetNumberField(TEXT("end_m")));
			B.DeckLengthM = static_cast<float>(O->GetNumberField(TEXT("length_m")));
			B.ClearanceM = static_cast<float>(O->GetNumberField(TEXT("clearance_m")));
			O->TryGetBoolField(TEXT("has_parapets"), B.bHasParapets);
			O->TryGetBoolField(TEXT("has_piers"), B.bHasPiers);
			B.Bounds = ReadBox(O, TEXT("bounds_cm"));
			Asset->Bridges.Add(B);
		}
	}

	// Chunks
	Asset->Chunks.Reset();
	const TArray<TSharedPtr<FJsonValue>>* ChArr = nullptr;
	if (Root->TryGetArrayField(TEXT("chunks"), ChArr) && ChArr)
	{
		Asset->Chunks.Reserve(ChArr->Num());
		for (const auto& V : *ChArr)
		{
			const auto O = V->AsObject();
			if (!O.IsValid()) continue;
			FTricityCorridorChunkRecord C;
			C.ChunkId = FName(*O->GetStringField(TEXT("chunk_id")));
			C.CarriagewayId = FName(*O->GetStringField(TEXT("carriageway_id")));
			C.PartKind = ParsePartKind(O->GetStringField(TEXT("part_kind")));
			C.ChunkTier = ParseRLOD(O->GetIntegerField(TEXT("chunk_tier")));
			C.StartChainageM = static_cast<float>(O->GetNumberField(TEXT("start_m")));
			C.EndChainageM = static_cast<float>(O->GetNumberField(TEXT("end_m")));
			C.WorldOriginCm = ReadVec3(O, TEXT("origin_cm"));
			C.ForwardTangent = ReadVec3(O, TEXT("tangent"), FVector::ForwardVector).GetSafeNormal();
			C.Bounds = ReadBox(O, TEXT("bounds_cm"));
			C.CollisionMesh = SoftMeshFromField(O, TEXT("collision_mesh"));
			C.VisualMeshRLOD0 = SoftMeshFromField(O, TEXT("visual_rlod0"));
			C.VisualMeshRLOD1 = SoftMeshFromField(O, TEXT("visual_rlod1"));
			C.MergedDistanceVisualMesh = SoftMeshFromField(O, TEXT("merged_visual_mesh"));

			const TArray<TSharedPtr<FJsonValue>>* SecArr = nullptr;
			if (O->TryGetArrayField(TEXT("gmada_sectors"), SecArr) && SecArr)
			{
				for (const auto& SV : *SecArr) C.OverlappedGmadSectors.Add(FName(*SV->AsString()));
			}

			const TArray<TSharedPtr<FJsonValue>>* HArr = nullptr;
			if (O->TryGetArrayField(TEXT("hism_batches"), HArr) && HArr)
			{
				for (const auto& HV : *HArr)
				{
					const auto HO = HV->AsObject();
					if (!HO.IsValid()) continue;
					FTricityHismPropBatch Batch;
					Batch.LayerName = FName(*HO->GetStringField(TEXT("layer")));
					Batch.StaticMesh = SoftMeshFromField(HO, TEXT("mesh"));
					Batch.MaxActiveRLOD = ParseRLOD(HO->GetIntegerField(TEXT("max_rlod")));
					Batch.StartCullDistanceCm = HO->GetIntegerField(TEXT("start_cull_cm"));
					Batch.EndCullDistanceCm = HO->GetIntegerField(TEXT("end_cull_cm"));
					HO->TryGetBoolField(TEXT("collision"), Batch.bEnableCollision);
					HO->TryGetBoolField(TEXT("cast_shadow"), Batch.bCastShadow);

					const TArray<TSharedPtr<FJsonValue>>* TArr = nullptr;
					if (HO->TryGetArrayField(TEXT("transforms"), TArr) && TArr)
					{
						Batch.WorldTransforms.Reserve(TArr->Num());
						for (const auto& TV : *TArr)
						{
							const auto TO = TV->AsObject();
							if (!TO.IsValid()) continue;
							const FVector Pos = ReadVec3(TO, TEXT("pos_cm"));
							const FVector Rot = ReadVec3(TO, TEXT("rot_deg")); // [pitch, yaw, roll]
							const FVector Sc = ReadVec3(TO, TEXT("scale"), FVector::OneVector);
							Batch.WorldTransforms.Add(FTransform(FRotator(Rot.X, Rot.Y, Rot.Z), Pos, Sc));
						}
					}
					C.HismBatches.Add(MoveTemp(Batch));
				}
			}
			Asset->Chunks.Add(MoveTemp(C));
		}
	}

	// Nav nodes & edges & destinations
	Asset->NavNodes.Reset();
	const TArray<TSharedPtr<FJsonValue>>* NArr = nullptr;
	if (Root->TryGetArrayField(TEXT("nav_nodes"), NArr) && NArr)
	{
		Asset->NavNodes.Reserve(NArr->Num());
		for (const auto& V : *NArr)
		{
			const auto O = V->AsObject();
			if (!O.IsValid()) continue;
			FTricityHighwayNavNode N;
			N.LocalNodeId = O->GetIntegerField(TEXT("id"));
			N.PositionEnuM = FVector2D(O->GetNumberField(TEXT("x")), O->GetNumberField(TEXT("y")));
			N.ElevationM = static_cast<float>(O->GetNumberField(TEXT("z")));
			O->TryGetBoolField(TEXT("splice"), N.bSpliceToExistingGraph);
			Asset->NavNodes.Add(N);
		}
	}

	Asset->NavEdges.Reset();
	const TArray<TSharedPtr<FJsonValue>>* EArr = nullptr;
	if (Root->TryGetArrayField(TEXT("nav_edges"), EArr) && EArr)
	{
		Asset->NavEdges.Reserve(EArr->Num());
		for (const auto& V : *EArr)
		{
			const auto O = V->AsObject();
			if (!O.IsValid()) continue;
			FTricityHighwayNavEdge E;
			E.FromLocalNodeId = O->GetIntegerField(TEXT("u"));
			E.ToLocalNodeId = O->GetIntegerField(TEXT("v"));
			E.LengthM = static_cast<float>(O->GetNumberField(TEXT("length_m")));
			E.SpeedKph = static_cast<float>(O->GetNumberField(TEXT("speed_kph")));
			E.LaneCount = O->GetIntegerField(TEXT("lanes"));
			O->TryGetBoolField(TEXT("oneway"), E.bOneWay);
			O->TryGetBoolField(TEXT("roundabout"), E.bRoundabout);
			O->TryGetStringField(TEXT("name"), E.RoadName);
			O->TryGetStringField(TEXT("road_class"), E.RoadClass);
			Asset->NavEdges.Add(MoveTemp(E));
		}
	}

	Asset->Destinations.Reset();
	const TArray<TSharedPtr<FJsonValue>>* DArr = nullptr;
	if (Root->TryGetArrayField(TEXT("destinations"), DArr) && DArr)
	{
		for (const auto& V : *DArr)
		{
			const auto O = V->AsObject();
			if (!O.IsValid()) continue;
			FTricityHighwayDestination D;
			D.DestId = FName(*O->GetStringField(TEXT("dest_id")));
			O->TryGetStringField(TEXT("display_name"), D.DisplayName);
			O->TryGetStringField(TEXT("category"), D.Category);
			O->TryGetStringField(TEXT("approach_hint"), D.ApproachHint);
			D.PositionEnuM = ReadVec2(O, TEXT("enu_m"));
			const TArray<TSharedPtr<FJsonValue>>* PArr = nullptr;
			if (O->TryGetArrayField(TEXT("parking_bays_enu"), PArr) && PArr)
			{
				for (const auto& PV : *PArr)
				{
					const TArray<TSharedPtr<FJsonValue>>* Pt = nullptr;
					if (PV->TryGetArray(Pt) && Pt && Pt->Num() >= 2)
					{
						D.ParkingBaysEnuM.Add(FVector2D((*Pt)[0]->AsNumber(), (*Pt)[1]->AsNumber()));
					}
				}
			}
			Asset->Destinations.Add(MoveTemp(D));
		}
	}

	TArray<FString> ValidationErrors;
	if (!Asset->ValidatePackage(ValidationErrors))
	{
		OutReport = TEXT("Validation failed: ") + FString::Join(ValidationErrors, TEXT("; "));
		return nullptr;
	}

	if (bNewAsset)
	{
		FAssetRegistryModule::AssetCreated(Asset);
	}
	Asset->MarkPackageDirty();

	const FString Filename = FPackageName::LongPackageNameToFilename(AssetPackagePath, FPackageName::GetAssetPackageExtension());
	FSavePackageArgs SaveArgs;
	SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
	SaveArgs.SaveFlags = SAVE_NoError;
	if (!UPackage::SavePackage(Pkg, Asset, *Filename, SaveArgs))
	{
		OutReport = FString::Printf(TEXT("SavePackage failed for %s"), *Filename);
		return nullptr;
	}

	OutReport = FString::Printf(
		TEXT("Saved %s (%s): carriageways=%d chunks=%d junctions=%d bridges=%d nav_nodes=%d nav_edges=%d"),
		*AssetPackagePath, *Asset->CorridorId.ToString(),
		Asset->Carriageways.Num(), Asset->Chunks.Num(), Asset->Junctions.Num(),
		Asset->Bridges.Num(), Asset->NavNodes.Num(), Asset->NavEdges.Num());
	UE_LOG(LogTricityHighwaysEditor, Display, TEXT("[TricityHwyEditor] %s"), *OutReport);
	return Asset;
}

int32 UTricityHighwayPackageFactory::ImportStaticMeshesFastFromManifest(
	const FString& ManifestJsonPath,
	const TMap<FString, UMaterialInterface*>& MaterialMap,
	bool bForceOverwrite,
	FString& OutReport)
{
	FString ManifestStr;
	TArray<TSharedPtr<FJsonValue>> Entries;
	if (!FFileHelper::LoadFileToString(ManifestStr, *ManifestJsonPath)
		|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(ManifestStr), Entries))
	{
		OutReport = FString::Printf(TEXT("Failed to read manifest JSON: %s"), *ManifestJsonPath);
		return -1;
	}

	int32 Cooked = 0;
	int32 Reused = 0;
	const double T0 = FPlatformTime::Seconds();

	for (int32 EntryIdx = 0; EntryIdx < Entries.Num(); ++EntryIdx)
	{
		const TSharedPtr<FJsonObject> EO = Entries[EntryIdx].IsValid() ? Entries[EntryIdx]->AsObject() : nullptr;
		if (!EO.IsValid()) continue;

		const FString MeshJsonPath = EO->GetStringField(TEXT("json"));
		const FString AssetPkgPath = EO->GetStringField(TEXT("ue_asset"));
		const FString AssetName = FPackageName::GetShortName(AssetPkgPath);

		if (!bForceOverwrite && FPackageName::DoesPackageExist(AssetPkgPath))
		{
			++Reused;
			continue;
		}

		FString MeshStr;
		TSharedPtr<FJsonObject> MeshRoot;
		if (!FFileHelper::LoadFileToString(MeshStr, *MeshJsonPath)
			|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(MeshStr), MeshRoot)
			|| !MeshRoot.IsValid())
		{
			OutReport = FString::Printf(TEXT("Failed to parse mesh JSON: %s"), *MeshJsonPath);
			return -1;
		}

		const bool bIsCollision = MeshRoot->GetBoolField(TEXT("collision"));
		const TSharedPtr<FJsonObject>* SecsObjPtr = nullptr;
		if (!MeshRoot->TryGetObjectField(TEXT("sections"), SecsObjPtr) || !SecsObjPtr || !(*SecsObjPtr).IsValid())
		{
			continue;
		}

		UPackage* Pkg = CreatePackage(*AssetPkgPath);
		if (!Pkg)
		{
			OutReport = FString::Printf(TEXT("Failed to create package %s"), *AssetPkgPath);
			return -1;
		}
		Pkg->FullyLoad();

		UStaticMesh* SM = FindObject<UStaticMesh>(Pkg, *AssetName);
		const bool bNewAsset = (SM == nullptr);
		if (!SM)
		{
			SM = NewObject<UStaticMesh>(Pkg, *AssetName, RF_Public | RF_Standalone);
		}
		SM->GetStaticMaterials().Reset();
		SM->SetNumSourceModels(1);

		FStaticMeshSourceModel& SrcModel = SM->GetSourceModel(0);
		SrcModel.BuildSettings.bRecomputeNormals = false;
		SrcModel.BuildSettings.bRecomputeTangents = !bIsCollision;
		SrcModel.BuildSettings.bUseFullPrecisionUVs = true;
		SrcModel.BuildSettings.bGenerateLightmapUVs = false;
		SrcModel.BuildSettings.bBuildReversedIndexBuffer = false;
		SrcModel.BuildSettings.DistanceFieldResolutionScale = 0.0f; // ZERO sparse DF build overhead!
		SM->bGenerateMeshDistanceField = false;

		FMeshDescription* MD = SM->CreateMeshDescription(0);
		FStaticMeshAttributes Attrs(*MD);
		Attrs.Register();

		TVertexAttributesRef<FVector3f> VertPos = Attrs.GetVertexPositions();
		TVertexInstanceAttributesRef<FVector3f> InstNorm = Attrs.GetVertexInstanceNormals();
		TVertexInstanceAttributesRef<FVector2f> InstUV = Attrs.GetVertexInstanceUVs();
		TPolygonGroupAttributesRef<FName> PolyMat = Attrs.GetPolygonGroupMaterialSlotNames();
		InstUV.SetNumChannels(2);

		int32 SlotIdx = 0;
		for (const auto& Pair : (*SecsObjPtr)->Values)
		{
			const FString SlotStr = Pair.Key;
			const TSharedPtr<FJsonObject> SO = Pair.Value.IsValid() ? Pair.Value->AsObject() : nullptr;
			if (!SO.IsValid()) continue;

			const TArray<TSharedPtr<FJsonValue>>* VArr = nullptr;
			const TArray<TSharedPtr<FJsonValue>>* NArr = nullptr;
			const TArray<TSharedPtr<FJsonValue>>* UV0Arr = nullptr;
			const TArray<TSharedPtr<FJsonValue>>* UV1Arr = nullptr;
			const TArray<TSharedPtr<FJsonValue>>* TArr = nullptr;
			if (!SO->TryGetArrayField(TEXT("v"), VArr) || !SO->TryGetArrayField(TEXT("t"), TArr) || !VArr || !TArr || TArr->IsEmpty())
			{
				continue;
			}
			SO->TryGetArrayField(TEXT("n"), NArr);
			SO->TryGetArrayField(TEXT("uv"), UV0Arr);
			SO->TryGetArrayField(TEXT("uv1"), UV1Arr);

			const FName SlotName(*SlotStr);
			UMaterialInterface* const* FoundMat = MaterialMap.Find(SlotStr);
			SM->GetStaticMaterials().Add(FStaticMaterial(FoundMat ? *FoundMat : nullptr, SlotName, SlotName));

			const FPolygonGroupID PG = MD->CreatePolygonGroup();
			PolyMat[PG] = SlotName;

			TArray<FVertexID> VIds;
			VIds.Reserve(VArr->Num());
			TArray<FVector3f> Normals;
			Normals.Reserve(VArr->Num());
			TArray<FVector2f> UV0s;
			UV0s.Reserve(VArr->Num());
			TArray<FVector2f> UV1s;
			UV1s.Reserve(VArr->Num());

			for (int32 vi = 0; vi < VArr->Num(); ++vi)
			{
				const TArray<TSharedPtr<FJsonValue>>& P = (*VArr)[vi]->AsArray();
				const FVertexID VID = MD->CreateVertex();
				VertPos[VID] = FVector3f(
					static_cast<float>(P[0]->AsNumber() * 100.0),
					static_cast<float>(-P[1]->AsNumber() * 100.0),
					static_cast<float>(P[2]->AsNumber() * 100.0));
				VIds.Add(VID);

				if (NArr && vi < NArr->Num())
				{
					const TArray<TSharedPtr<FJsonValue>>& N = (*NArr)[vi]->AsArray();
					Normals.Add(FVector3f(static_cast<float>(N[0]->AsNumber()), static_cast<float>(-N[1]->AsNumber()), static_cast<float>(N[2]->AsNumber())).GetSafeNormal());
				}
				else
				{
					Normals.Add(FVector3f(0.0f, 0.0f, 1.0f));
				}

				if (UV0Arr && vi < UV0Arr->Num())
				{
					const TArray<TSharedPtr<FJsonValue>>& U0 = (*UV0Arr)[vi]->AsArray();
					UV0s.Add(FVector2f(static_cast<float>(U0[0]->AsNumber()), static_cast<float>(U0[1]->AsNumber())));
				}
				else
				{
					UV0s.Add(FVector2f::ZeroVector);
				}

				if (UV1Arr && vi < UV1Arr->Num())
				{
					const TArray<TSharedPtr<FJsonValue>>& U1 = (*UV1Arr)[vi]->AsArray();
					UV1s.Add(FVector2f(static_cast<float>(U1[0]->AsNumber()), static_cast<float>(U1[1]->AsNumber())));
				}
				else
				{
					UV1s.Add(FVector2f::ZeroVector);
				}
			}

			for (const TSharedPtr<FJsonValue>& TV : *TArr)
			{
				const TArray<TSharedPtr<FJsonValue>>& T = TV->AsArray();
				const int32 I0 = static_cast<int32>(T[0]->AsNumber());
				const int32 I1 = static_cast<int32>(T[1]->AsNumber());
				const int32 I2 = static_cast<int32>(T[2]->AsNumber());
				if (I0 == I1 || I1 == I2 || I0 == I2) continue;
				if (!VIds.IsValidIndex(I0) || !VIds.IsValidIndex(I1) || !VIds.IsValidIndex(I2)) continue;

				// Flipping Y from ENU (RH CCW=+Z) to UE (LH CW=+Z) already produces exact UE front-face winding!
				const int32 TriIdx[3] = { I0, I1, I2 };
				TArray<FVertexInstanceID> VIIds;
				VIIds.Reserve(3);
				for (int32 k = 0; k < 3; ++k)
				{
					const int32 vi = TriIdx[k];
					const FVertexInstanceID VI = MD->CreateVertexInstance(VIds[vi]);
					InstNorm[VI] = Normals[vi];
					InstUV.Set(VI, 0, UV0s[vi]);
					InstUV.Set(VI, 1, UV1s[vi]);
					VIIds.Add(VI);
				}
				MD->CreateTriangle(PG, VIIds);
			}

			FMeshSectionInfo Info = SM->GetSectionInfoMap().Get(0, SlotIdx);
			Info.MaterialIndex = SlotIdx;
			Info.bEnableCollision = bIsCollision;
			Info.bCastShadow = !bIsCollision;
			SM->GetSectionInfoMap().Set(0, SlotIdx, Info);
			++SlotIdx;
		}

		SM->CommitMeshDescription(0);

		if (bIsCollision)
		{
			SM->CreateBodySetup();
			if (UBodySetup* Body = SM->GetBodySetup())
			{
				Body->CollisionTraceFlag = CTF_UseComplexAsSimple;
				Body->bDoubleSidedGeometry = false;
			}
		}

		SM->Build(true);
		SM->PostEditChange();

		if (bNewAsset)
		{
			FAssetRegistryModule::AssetCreated(SM);
		}
		SM->MarkPackageDirty();

		const FString Filename = FPackageName::LongPackageNameToFilename(AssetPkgPath, FPackageName::GetAssetPackageExtension());
		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		SaveArgs.SaveFlags = SAVE_NoError;
		if (!UPackage::SavePackage(Pkg, SM, *Filename, SaveArgs))
		{
			OutReport = FString::Printf(TEXT("SavePackage failed for %s"), *Filename);
			return -1;
		}
		++Cooked;
		if (Cooked % 100 == 0 || EntryIdx + 1 == Entries.Num())
		{
			UE_LOG(LogTricityHighwaysEditor, Display, TEXT("[TricityHwyEditor] Fast-cooked %d/%d meshes (%.1fs)"),
				Cooked + Reused, Entries.Num(), FPlatformTime::Seconds() - T0);
		}
	}

	OutReport = FString::Printf(TEXT("Fast-cooked %d meshes (reused %d) in %.2fs"), Cooked, Reused, FPlatformTime::Seconds() - T0);
	UE_LOG(LogTricityHighwaysEditor, Display, TEXT("[TricityHwyEditor] %s"), *OutReport);
	return Cooked;
}
