#include "TricityMapDataSubsystem.h"
#include "Algo/Reverse.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GMADAGeoSubsystem.h"
#include "HAL/PlatformTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

TArray<FTricityNavRouteSegment> UTricityMapDataSubsystem::GetNearbyVehicleRoads(const FVector& FocusCm, float RadiusM) const
{
	TArray<FTricityNavRouteSegment> Result;
	const FVector2D Focus = UnrealWorldCmToEnuM(FocusCm);
	for (const auto& Pair : Adj)
	{
		const int32* From = NodeIndexById.Find(Pair.Key);
		if (!From) continue;
		const FVector2D A(Nodes[*From].X, Nodes[*From].Y);
		for (const FGraphEdge& Edge : Pair.Value)
		{
			const int32* To = NodeIndexById.Find(Edge.V);
			if (!Edge.bVehOk || !To) continue;
			const FVector2D B(Nodes[*To].X, Nodes[*To].Y);
			const FVector2D AB = B - A;
			if (AB.SizeSquared() < 400.0) continue;
			const double T = FMath::Clamp(FVector2D::DotProduct(Focus - A, AB) / AB.SizeSquared(), 0.0, 1.0);
			if (FVector2D::DistSquared(Focus, A + AB * T) > FMath::Square(RadiusM)) continue;
			FTricityNavRouteSegment& S = Result.AddDefaulted_GetRef();
			S.StartEnuM = A; S.EndEnuM = B; S.LengthM = AB.Size(); S.SpeedMps = Edge.SpeedMps;
			S.LaneCount = Edge.Lanes; S.RoadClass = Edge.RoadClass; S.RoadName = Edge.RoadName;
		}
	}
	return Result;
}

void UTricityMapDataSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	EnsureDefaultMapDataLoaded();
}

bool UTricityMapDataSubsystem::EnsureDefaultMapDataLoaded()
{
	if ((bDataLoaded && bCorridorGraphLoaded) || bDefaultLoadAttempted)
	{
		return bDataLoaded || bCorridorGraphLoaded;
	}
	bDefaultLoadAttempted = true;
	const FString DefaultDir = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Tricity_UT/UI/MapTiles"));
	LoadCompiledMapData(DefaultDir);

	// Auto-load verified M3.6 corridor lane-aware road graph when compiled on disk.
	const FString CorridorGraphPath = FPaths::Combine(
		FPaths::ProjectDir(),
		TEXT("WorldCompiler/WorldData/Compiled_v3_corridor/corridor_82a_sukhna/corridor_nav_graph_v3.json"));
	if (FPaths::FileExists(CorridorGraphPath))
	{
		LoadCorridorNavGraph(CorridorGraphPath);
	}
	if (!bDataLoaded && !bCorridorGraphLoaded)
	{
		UE_LOG(LogTemp, Warning, TEXT("[TricityMap] no road graph loaded from %s or %s; traffic, pedestrians and GPS have no roads"),
			*DefaultDir, *CorridorGraphPath);
	}
	return bDataLoaded || bCorridorGraphLoaded;
}

bool UTricityMapDataSubsystem::LoadCompiledMapData(const FString& MapTilesRootDir)
{
	Regions.Reset();
	Tiles.Reset();
	Pois.Reset();
	Nodes.Reset();
	NodeIndexById.Reset();
	Adj.Reset();
	TotalPlayableEdges = 0;
	bDataLoaded = false;
	LoadedRootDir = MapTilesRootDir;

	FString BoundsStr;
	if (FFileHelper::LoadFileToString(BoundsStr, *FPaths::Combine(MapTilesRootDir, TEXT("playable_bounds.json"))))
	{
		TSharedPtr<FJsonObject> Root;
		if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(BoundsStr), Root) && Root.IsValid())
		{
			const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
			if (Root->TryGetArrayField(TEXT("playable_regions"), Arr) && Arr)
			{
				for (const auto& V : *Arr)
				{
					const auto Obj = V->AsObject();
					if (!Obj.IsValid()) continue;
					FTricityMapRegionInfo Info;
					Info.RegionId = FName(*Obj->GetStringField(TEXT("region_id")));
					Info.DisplayName = Obj->GetStringField(TEXT("display_name"));
					Info.bPlayable = Obj->GetBoolField(TEXT("playable"));
					Info.BoundsMinEnuM = FVector2D(Obj->GetNumberField(TEXT("x_min")), Obj->GetNumberField(TEXT("y_min")));
					Info.BoundsMaxEnuM = FVector2D(Obj->GetNumberField(TEXT("x_max")), Obj->GetNumberField(TEXT("y_max")));
					Regions.Add(Info);
				}
			}
		}
	}

	FString ManifestStr;
	if (FFileHelper::LoadFileToString(ManifestStr, *FPaths::Combine(MapTilesRootDir, TEXT("map_manifest.json"))))
	{
		TSharedPtr<FJsonObject> Root;
		if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(ManifestStr), Root) && Root.IsValid())
		{
			const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
			if (Root->TryGetArrayField(TEXT("tiles"), Arr) && Arr)
			{
				for (const auto& V : *Arr)
				{
					const auto Obj = V->AsObject();
					if (!Obj.IsValid()) continue;
					FTricityMapTileInfo T;
					T.ZoomLevel = Obj->GetIntegerField(TEXT("zoom"));
					T.TileId = FName(*Obj->GetStringField(TEXT("id")));
					T.RelativeFile = Obj->GetStringField(TEXT("file"));
					T.FullDiskPath = FPaths::ConvertRelativePathToFull(FPaths::Combine(MapTilesRootDir, T.RelativeFile));
					const TArray<TSharedPtr<FJsonValue>>* BArr = nullptr;
					if (Obj->TryGetArrayField(TEXT("bounds_enu_m"), BArr) && BArr && BArr->Num() == 4)
					{
						T.BoundsMinEnuM = FVector2D((*BArr)[0]->AsNumber(), (*BArr)[1]->AsNumber());
						T.BoundsMaxEnuM = FVector2D((*BArr)[2]->AsNumber(), (*BArr)[3]->AsNumber());
					}
					Tiles.Add(T);
				}
			}
		}
	}

	FString PoisStr;
	if (FFileHelper::LoadFileToString(PoisStr, *FPaths::Combine(MapTilesRootDir, TEXT("pois.json"))))
	{
		TSharedPtr<FJsonObject> Root;
		if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(PoisStr), Root) && Root.IsValid())
		{
			const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
			if (Root->TryGetArrayField(TEXT("pois"), Arr) && Arr)
			{
				for (const auto& V : *Arr)
				{
					const auto Obj = V->AsObject();
					if (!Obj.IsValid()) continue;
					FTricityMapPoiInfo P;
					P.PoiId = FName(*Obj->GetStringField(TEXT("id")));
					P.DisplayName = Obj->GetStringField(TEXT("name"));
					P.Category = Obj->GetStringField(TEXT("category"));
					P.bPlayable = Obj->GetBoolField(TEXT("playable"));
					const TArray<TSharedPtr<FJsonValue>>* EArr = nullptr;
					if (Obj->TryGetArrayField(TEXT("enu_m"), EArr) && EArr && EArr->Num() >= 2)
					{
						P.PositionEnuM = FVector2D((*EArr)[0]->AsNumber(), (*EArr)[1]->AsNumber());
					}
					Pois.Add(P);
				}
			}
		}
	}

	FString GraphStr;
	if (!FFileHelper::LoadFileToString(GraphStr, *FPaths::Combine(MapTilesRootDir, TEXT("navigation_graph.json"))))
	{
		return false;
	}
	TSharedPtr<FJsonObject> GRoot;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(GraphStr), GRoot) || !GRoot.IsValid())
	{
		return false;
	}
	const TArray<TSharedPtr<FJsonValue>>* NodesArr = nullptr;
	if (GRoot->TryGetArrayField(TEXT("nodes"), NodesArr) && NodesArr)
	{
		Nodes.Reserve(NodesArr->Num());
		for (const auto& NV : *NodesArr)
		{
			const auto O = NV->AsObject();
			if (!O.IsValid()) continue;
			const int32 Id = O->GetIntegerField(TEXT("id"));
			const int32 ArrIdx = Nodes.Add({ Id, O->GetNumberField(TEXT("x")), O->GetNumberField(TEXT("y")) });
			NodeIndexById.Add(Id, ArrIdx);
		}
	}
	const TArray<TSharedPtr<FJsonValue>>* EdgesArr = nullptr;
	if (GRoot->TryGetArrayField(TEXT("edges"), EdgesArr) && EdgesArr)
	{
		for (const auto& EV : *EdgesArr)
		{
			const auto O = EV->AsObject();
			if (!O.IsValid() || !O->GetBoolField(TEXT("playable"))) continue;
			const int32 U = O->GetIntegerField(TEXT("u"));
			const int32 V = O->GetIntegerField(TEXT("v"));
			if (!NodeIndexById.Contains(U) || !NodeIndexById.Contains(V)) continue;
			FGraphEdge E;
			E.V = V;
			E.DistM = static_cast<float>(O->GetNumberField(TEXT("dist_m")));
			E.SpeedMps = static_cast<float>(O->GetNumberField(TEXT("speed_mps")));
			E.bVehOk = O->GetBoolField(TEXT("veh_ok"));
			E.bWalkOk = O->GetBoolField(TEXT("walk_ok"));
			Adj.FindOrAdd(U).Add(MoveTemp(E));
			TotalPlayableEdges++;
		}
	}
	bDataLoaded = (Nodes.Num() > 0);
	SnapshotBaseGraph();
	if (CorridorOverlays.Num() > 0)
	{
		RebuildMergedGraph();
	}
	else
	{
		OnNavGraphChanged.Broadcast();
	}
	return bDataLoaded;
}

bool UTricityMapDataSubsystem::LoadCorridorNavGraph(const FString& NavGraphJsonPath)
{
	FString JsonStr;
	if (!FFileHelper::LoadFileToString(JsonStr, *NavGraphJsonPath))
	{
		return false;
	}
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(JsonStr), Root) || !Root.IsValid())
	{
		return false;
	}

	// Replace active graph with verified continuous Amity 82A -> Sukhna Lake lane-aware corridor graph.
	// Keep the tile graph aside: a corridor file with no usable edges must not leave traffic and GPS with no roads.
	auto PrevNodes = MoveTemp(Nodes);
	auto PrevNodeIndexById = MoveTemp(NodeIndexById);
	auto PrevAdj = MoveTemp(Adj);
	auto PrevDestinations = MoveTemp(Destinations);
	const int32 PrevTotalPlayableEdges = TotalPlayableEdges;
	Nodes.Reset();
	NodeIndexById.Reset();
	Adj.Reset();
	Destinations.Reset();
	TotalPlayableEdges = 0;

	const TArray<TSharedPtr<FJsonValue>>* NodesArr = nullptr;
	if (Root->TryGetArrayField(TEXT("nodes"), NodesArr) && NodesArr)
	{
		Nodes.Reserve(NodesArr->Num());
		for (const auto& NV : *NodesArr)
		{
			const auto O = NV->AsObject();
			if (!O.IsValid()) continue;
			const int32 Id = O->GetIntegerField(TEXT("id"));
			const int32 ArrIdx = Nodes.Add({ Id, O->GetNumberField(TEXT("x")), O->GetNumberField(TEXT("y")) });
			NodeIndexById.Add(Id, ArrIdx);
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* EdgesArr = nullptr;
	if (Root->TryGetArrayField(TEXT("edges"), EdgesArr) && EdgesArr)
	{
		for (const auto& EV : *EdgesArr)
		{
			const auto O = EV->AsObject();
			if (!O.IsValid()) continue;
			const int32 U = O->GetIntegerField(TEXT("u"));
			const int32 V = O->GetIntegerField(TEXT("v"));
			if (!NodeIndexById.Contains(U) || !NodeIndexById.Contains(V)) continue;

			const float LenM = FMath::Max(0.5f, static_cast<float>(O->GetNumberField(TEXT("length_m"))));
			const float SpeedKph = FMath::Clamp(static_cast<float>(O->GetNumberField(TEXT("speed_kph"))), 15.0f, 120.0f);
			const float SpeedMps = SpeedKph / 3.6f;
			const int32 Lanes = FMath::Max(1, O->GetIntegerField(TEXT("lanes")));
			const bool bOneWay = O->GetBoolField(TEXT("oneway"));
			const bool bRoundabout = O->GetBoolField(TEXT("roundabout"));
			const FString RoadName = O->GetStringField(TEXT("name"));
			const FString RoadClass = O->GetStringField(TEXT("road_class"));
			TArray<FString> Cells;
			const TArray<TSharedPtr<FJsonValue>>* CellsArr = nullptr;
			if (O->TryGetArrayField(TEXT("collision_cells"), CellsArr) && CellsArr)
			{
				for (const auto& CV : *CellsArr)
				{
					Cells.Add(CV->AsString());
				}
			}

			auto AddDir = [&](int32 FromId, int32 ToId)
			{
				FGraphEdge E;
				E.V = ToId;
				E.DistM = LenM;
				E.SpeedMps = SpeedMps;
				E.bVehOk = true;
				E.bWalkOk = true;
				E.Lanes = Lanes;
				E.bRoundabout = bRoundabout;
				E.RoadName = RoadName;
				E.RoadClass = RoadClass;
				E.CollisionCells = Cells;
				Adj.FindOrAdd(FromId).Add(MoveTemp(E));
				TotalPlayableEdges++;
			};

			AddDir(U, V);
			if (!bOneWay)
			{
				AddDir(V, U);
			}
		}
	}

	if (Nodes.Num() == 0 || TotalPlayableEdges == 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("[TricityMap] corridor graph %s has no usable roads; keeping the tile graph (%d nodes)"),
			*NavGraphJsonPath, PrevNodes.Num());
		Nodes = MoveTemp(PrevNodes);
		NodeIndexById = MoveTemp(PrevNodeIndexById);
		Adj = MoveTemp(PrevAdj);
		Destinations = MoveTemp(PrevDestinations);
		TotalPlayableEdges = PrevTotalPlayableEdges;
		return false;
	}

	const TArray<TSharedPtr<FJsonValue>>* DestArr = nullptr;
	if (Root->TryGetArrayField(TEXT("destinations"), DestArr) && DestArr)
	{
		for (const auto& DV : *DestArr)
		{
			const auto O = DV->AsObject();
			if (!O.IsValid()) continue;
			FTricityDestinationInfo D;
			D.DestId = FName(*O->GetStringField(TEXT("dest_id")));
			D.DisplayName = O->GetStringField(TEXT("display_name"));
			D.Category = O->GetStringField(TEXT("category"));
			D.ApproachHint = O->GetStringField(TEXT("approach_hint"));
			const TArray<TSharedPtr<FJsonValue>>* EArr = nullptr;
			if (O->TryGetArrayField(TEXT("enu_m"), EArr) && EArr && EArr->Num() >= 2)
			{
				D.PositionEnuM = FVector2D((*EArr)[0]->AsNumber(), (*EArr)[1]->AsNumber());
			}
			const TArray<TSharedPtr<FJsonValue>>* BArr = nullptr;
			if (O->TryGetArrayField(TEXT("parking_bays_enu"), BArr) && BArr)
			{
				for (const auto& BV : *BArr)
				{
					const TArray<TSharedPtr<FJsonValue>>* Pt = nullptr;
					if (BV->TryGetArray(Pt) && Pt && Pt->Num() >= 2)
					{
						D.ParkingBaysEnuM.Add(FVector2D((*Pt)[0]->AsNumber(), (*Pt)[1]->AsNumber()));
					}
				}
			}
			Destinations.Add(MoveTemp(D));
		}
	}

	// Ensure the full continuous corridor bounding box is marked playable
	bool bHasCorridorRegion = false;
	for (FTricityMapRegionInfo& R : Regions)
	{
		if (R.RegionId == TEXT("corridor_82a_sukhna"))
		{
			R.bPlayable = true;
			bHasCorridorRegion = true;
		}
	}
	if (!bHasCorridorRegion)
	{
		FTricityMapRegionInfo Corr;
		Corr.RegionId = TEXT("corridor_82a_sukhna");
		Corr.DisplayName = TEXT("Mohali Sector 82A -> Chandigarh -> Sukhna Lake Corridor");
		Corr.bPlayable = true;
		Corr.BoundsMinEnuM = FVector2D(-3024.0, -3024.0);
		Corr.BoundsMaxEnuM = FVector2D(10080.0, 14112.0);
		Regions.Add(Corr);
	}

	bCorridorGraphLoaded = (Nodes.Num() > 0 && TotalPlayableEdges > 0);
	bDataLoaded = bDataLoaded || bCorridorGraphLoaded;
	SnapshotBaseGraph();
	if (CorridorOverlays.Num() > 0)
	{
		RebuildMergedGraph();
	}
	else
	{
		OnNavGraphChanged.Broadcast();
	}
	return bCorridorGraphLoaded;
}

void UTricityMapDataSubsystem::SnapshotBaseGraph()
{
	BaseNodes = Nodes;
	BaseAdj = Adj;
	BaseDestinations = Destinations;
	BaseRegions = Regions;
}

int32 UTricityMapDataSubsystem::RegisterCorridorOverlay(const FTricityCorridorGraphOverlay& Overlay)
{
	if (Overlay.OverlayId.IsNone())
	{
		return 0;
	}
	if (BaseNodes.IsEmpty() && !Nodes.IsEmpty() && CorridorOverlays.IsEmpty())
	{
		SnapshotBaseGraph();
	}
	const int32 EdgesBefore = TotalPlayableEdges;
	CorridorOverlays.Add(Overlay.OverlayId, Overlay);
	RebuildMergedGraph();
	return FMath::Max(0, TotalPlayableEdges - EdgesBefore);
}

bool UTricityMapDataSubsystem::UnregisterCorridorOverlay(FName OverlayId)
{
	if (CorridorOverlays.Remove(OverlayId) <= 0)
	{
		return false;
	}
	RebuildMergedGraph();
	return true;
}

void UTricityMapDataSubsystem::RebuildMergedGraph()
{
	Nodes = BaseNodes;
	Adj = BaseAdj;
	Destinations = BaseDestinations;
	Regions = BaseRegions;

	NodeIndexById.Reset();
	int32 MaxNodeId = 1000000;
	for (int32 i = 0; i < Nodes.Num(); ++i)
	{
		NodeIndexById.Add(Nodes[i].Id, i);
		MaxNodeId = FMath::Max(MaxNodeId, Nodes[i].Id);
	}

	TotalPlayableEdges = 0;
	for (const auto& Pair : Adj)
	{
		TotalPlayableEdges += Pair.Value.Num();
	}

	TArray<FName> SortedOverlayIds;
	CorridorOverlays.GetKeys(SortedOverlayIds);
	SortedOverlayIds.Sort(FNameLexicalLess());

	int32 NextGlobalNodeId = MaxNodeId + 1000;
	constexpr double SpliceSearchRadiusM = 45.0;
	constexpr double SpliceSearchRadiusSq = SpliceSearchRadiusM * SpliceSearchRadiusM;

	for (const FName& Id : SortedOverlayIds)
	{
		const FTricityCorridorGraphOverlay& Ov = CorridorOverlays[Id];
		const int32 PreOverlayNodeCount = Nodes.Num();

		if (Ov.bExtendPlayableBounds)
		{
			FTricityMapRegionInfo Reg;
			Reg.RegionId = Ov.OverlayId;
			Reg.DisplayName = Ov.DisplayName.IsEmpty() ? Ov.OverlayId.ToString() : Ov.DisplayName;
			Reg.bPlayable = true;
			Reg.BoundsMinEnuM = Ov.PlayableBoundsMinEnuM;
			Reg.BoundsMaxEnuM = Ov.PlayableBoundsMaxEnuM;
			Regions.Add(Reg);
		}

		TMap<int32, int32> LocalToGlobal;
		LocalToGlobal.Reserve(Ov.Nodes.Num());
		for (const FTricityNavOverlayNode& N : Ov.Nodes)
		{
			const int32 GlobalId = ++NextGlobalNodeId;
			const int32 ArrIdx = Nodes.Add({ GlobalId, N.PositionEnuM.X, N.PositionEnuM.Y });
			NodeIndexById.Add(GlobalId, ArrIdx);
			LocalToGlobal.Add(N.LocalId, GlobalId);

			if (N.bSpliceToExisting && PreOverlayNodeCount > 0)
			{
				int32 BestExistingId = INDEX_NONE;
				double BestD2 = SpliceSearchRadiusSq;
				for (int32 k = 0; k < PreOverlayNodeCount; ++k)
				{
					const double DX = Nodes[k].X - N.PositionEnuM.X;
					const double DY = Nodes[k].Y - N.PositionEnuM.Y;
					const double D2 = DX * DX + DY * DY;
					if (D2 < BestD2)
					{
						BestD2 = D2;
						BestExistingId = Nodes[k].Id;
					}
				}
				if (BestExistingId != INDEX_NONE)
				{
					const float SpliceDist = FMath::Max(1.0f, static_cast<float>(FMath::Sqrt(BestD2)));
					auto AddSplice = [&](int32 FromId, int32 ToId)
					{
						FGraphEdge SE;
						SE.V = ToId;
						SE.DistM = SpliceDist;
						SE.SpeedMps = 40.0f / 3.6f;
						SE.bVehOk = true;
						SE.bWalkOk = true;
						SE.Lanes = 2;
						SE.bRoundabout = false;
						SE.RoadName = Ov.DisplayName.IsEmpty() ? Ov.OverlayId.ToString() : Ov.DisplayName;
						SE.RoadClass = TEXT("RC_CORRIDOR_SPLICE");
						SE.CollisionCells.AddUnique(ComputeCell252Id(N.PositionEnuM.X, N.PositionEnuM.Y));
						Adj.FindOrAdd(FromId).Add(MoveTemp(SE));
						TotalPlayableEdges++;
					};
					AddSplice(BestExistingId, GlobalId);
					AddSplice(GlobalId, BestExistingId);
				}
			}
		}

		for (const FTricityNavOverlayEdge& E : Ov.Edges)
		{
			const int32* GU = LocalToGlobal.Find(E.FromLocalId);
			const int32* GV = LocalToGlobal.Find(E.ToLocalId);
			if (!GU || !GV) continue;
			const int32* UIdx = NodeIndexById.Find(*GU);
			const int32* VIdx = NodeIndexById.Find(*GV);
			if (!UIdx || !VIdx) continue;

			const FVector2D PA(Nodes[*UIdx].X, Nodes[*UIdx].Y);
			const FVector2D PB(Nodes[*VIdx].X, Nodes[*VIdx].Y);
			const float LenM = E.LengthM > 0.5f ? E.LengthM : FMath::Max(0.5f, static_cast<float>(FVector2D::Distance(PA, PB)));
			const float SpeedMps = FMath::Clamp(E.SpeedKph, 15.0f, 140.0f) / 3.6f;

			TArray<FString> Cells;
			Cells.AddUnique(ComputeCell252Id(PA.X, PA.Y));
			Cells.AddUnique(ComputeCell252Id(PB.X, PB.Y));
			Cells.AddUnique(ComputeCell252Id((PA.X + PB.X) * 0.5, (PA.Y + PB.Y) * 0.5));

			auto AddDir = [&](int32 FromId, int32 ToId)
			{
				FGraphEdge GE;
				GE.V = ToId;
				GE.DistM = LenM;
				GE.SpeedMps = SpeedMps;
				GE.bVehOk = true;
				GE.bWalkOk = true;
				GE.Lanes = FMath::Max(1, E.Lanes);
				GE.bRoundabout = E.bRoundabout;
				GE.RoadName = E.RoadName;
				GE.RoadClass = E.RoadClass;
				GE.CollisionCells = Cells;
				Adj.FindOrAdd(FromId).Add(MoveTemp(GE));
				TotalPlayableEdges++;
			};
			AddDir(*GU, *GV);
			if (!E.bOneWay)
			{
				AddDir(*GV, *GU);
			}
		}

		for (const FTricityDestinationInfo& Dest : Ov.Destinations)
		{
			const bool bExists = Destinations.ContainsByPredicate([&](const FTricityDestinationInfo& Existing)
			{
				return Existing.DestId == Dest.DestId;
			});
			if (!bExists)
			{
				Destinations.Add(Dest);
			}
		}
	}

	bCorridorGraphLoaded = bCorridorGraphLoaded || (Nodes.Num() > 0 && TotalPlayableEdges > 0);
	bDataLoaded = bDataLoaded || bCorridorGraphLoaded;
	LastBestSegIdx = -1;
	OnNavGraphChanged.Broadcast();
}

bool UTricityMapDataSubsystem::IsPointInPlayableArea(FVector2D EnuM) const
{
	if (bCorridorGraphLoaded)
	{
		if (EnuM.X >= -3024.0 && EnuM.X <= 10080.0 && EnuM.Y >= -3024.0 && EnuM.Y <= 14112.0)
		{
			return true;
		}
	}
	for (const auto& R : Regions)
	{
		if (!R.bPlayable) continue;
		if (EnuM.X >= R.BoundsMinEnuM.X && EnuM.X <= R.BoundsMaxEnuM.X &&
			EnuM.Y >= R.BoundsMinEnuM.Y && EnuM.Y <= R.BoundsMaxEnuM.Y)
		{
			return true;
		}
	}
	return false;
}

FString UTricityMapDataSubsystem::GetRegionNameAtEnu(FVector2D EnuM) const
{
	const UWorld* World = GetGameInstance() ? GetGameInstance()->GetWorld() : nullptr;
	if (const UGMADAGeoSubsystem* Geo = World ? World->GetSubsystem<UGMADAGeoSubsystem>() : nullptr)
	{
		const FGMADAPlayerLocation Hit = Geo->LocateAreaAndParcel(EnuMToUnrealWorldCm(EnuM));
		const FGMADASectorDescriptor* Area = Geo->FindSector(Hit.AreaId);
		const FGMADASectorDescriptor* Parcel = Geo->FindSector(Hit.ParcelId);
		if (Area && Parcel)
		{
			return FString::Printf(TEXT("%s \u00B7 %s"), *Parcel->OfficialName, *Area->OfficialName);
		}
		if (Area || Parcel)
		{
			return (Area ? Area : Parcel)->OfficialName;
		}
	}

	if (EnuM.X >= -1008.0 && EnuM.X <= 1008.0 && EnuM.Y >= -1008.0 && EnuM.Y <= 1008.0)
	{
		return TEXT("Sector 82A, Mohali (Amity University)");
	}
	if (EnuM.Y > 10200.0 && EnuM.X > 5200.0)
	{
		return TEXT("Sukhna Lake & Sector 1, Chandigarh");
	}
	if (EnuM.Y >= 1200.0 && EnuM.Y <= 4400.0)
	{
		return TEXT("PR-7 Airport Road Corridor, Mohali");
	}
	if (EnuM.Y > 4400.0 && EnuM.Y <= 10200.0)
	{
		return TEXT("Purv Marg / Sector Grid, Chandigarh");
	}
	for (const auto& R : Regions)
	{
		if (EnuM.X >= R.BoundsMinEnuM.X && EnuM.X <= R.BoundsMaxEnuM.X &&
			EnuM.Y >= R.BoundsMinEnuM.Y && EnuM.Y <= R.BoundsMaxEnuM.Y)
		{
			return R.DisplayName;
		}
	}
	return TEXT("Tricity Region");
}

FString UTricityMapDataSubsystem::GetCorridorNoticeText() const
{
	if (bCorridorGraphLoaded)
	{
		return TEXT("AMITY-TO-SUKHNA CORRIDOR ACTIVE: Continuous 17.98 km verified OSM route enabled.");
	}
	return TEXT("AMITY-TO-SUKHNA CORRIDOR UNAVAILABLE: Corridor navigation graph not loaded.");
}

bool UTricityMapDataSubsystem::SetCustomWaypoint(FVector2D GoalEnuM)
{
	if (!IsPointInPlayableArea(GoalEnuM))
	{
		return false;
	}
	CustomWaypointEnuM = GoalEnuM;
	bHasWaypoint = true;
	ActiveDestinationId = TEXT("CUSTOM_WAYPOINT");
	ActiveDestinationName = TEXT("Custom Waypoint");
	return true;
}

void UTricityMapDataSubsystem::ClearCustomWaypoint()
{
	bHasWaypoint = false;
	ActiveDestinationId = NAME_None;
	ActiveDestinationName.Empty();
	ActiveRoute = FTricityNavRouteResult{};
	LiveGpsState = FTricityGpsLiveState{};
}

FTricityNavRouteResult UTricityMapDataSubsystem::UpdateActiveRouteFrom(FVector2D StartEnuM, ETricityNavMode Mode)
{
	if (!bHasWaypoint)
	{
		ActiveRoute = FTricityNavRouteResult{};
		return ActiveRoute;
	}
	ActiveRoute = ComputeRoute(StartEnuM, CustomWaypointEnuM, Mode);
	LastBestSegIdx = -1;
	return ActiveRoute;
}

bool UTricityMapDataSubsystem::SelectDestinationById(FName DestId, FVector CurrentWorldLocCm, ETricityNavMode Mode)
{
	EnsureDefaultMapDataLoaded();
	for (const FTricityDestinationInfo& D : Destinations)
	{
		if (D.DestId == DestId)
		{
			CustomWaypointEnuM = D.PositionEnuM;
			bHasWaypoint = true;
			ActiveDestinationId = D.DestId;
			ActiveDestinationName = D.DisplayName;
			const FVector2D StartEnu = UnrealWorldCmToEnuM(CurrentWorldLocCm);
			ActiveRoute = ComputeRoute(StartEnu, CustomWaypointEnuM, Mode);
			LastBestSegIdx = -1;
			LiveGpsState = FTricityGpsLiveState{};
			LiveGpsState.bRouteActive = (ActiveRoute.Status == ETricityRouteStatus::Ok);
			LiveGpsState.ActiveDestinationId = ActiveDestinationId;
			LiveGpsState.ActiveDestinationName = ActiveDestinationName;
			LiveGpsState.TotalRouteDistanceM = ActiveRoute.TotalDistanceM;
			LiveGpsState.RemainingDistanceM = ActiveRoute.TotalDistanceM;
			LiveGpsState.EstimatedTravelTimeSec = ActiveRoute.EstimatedTravelTimeSec;
			if (D.ParkingBaysEnuM.Num() > 0)
			{
				LiveGpsState.NearestParkingBayEnuM = D.ParkingBaysEnuM[0];
			}
			else
			{
				LiveGpsState.NearestParkingBayEnuM = D.PositionEnuM;
			}
			UpdateGpsTelemetry(CurrentWorldLocCm, FVector::ZeroVector, Mode);
			return LiveGpsState.bRouteActive;
		}
	}
	return false;
}

FString UTricityMapDataSubsystem::ComputeCell252Id(double EnuX, double EnuY)
{
	const int32 Ix = FMath::FloorToInt(EnuX / 252.0);
	const int32 Iy = FMath::FloorToInt(EnuY / 252.0);
	return FString::Printf(TEXT("C252_%c%03d_%c%03d"),
		Ix >= 0 ? TEXT('p') : TEXT('m'), FMath::Abs(Ix),
		Iy >= 0 ? TEXT('p') : TEXT('m'), FMath::Abs(Iy));
}

ETricityGpsTurnDirection UTricityMapDataSubsystem::ClassifyTurnAngleDeg(float SignedDeltaDeg, bool bNextRoundabout)
{
	if (bNextRoundabout)
	{
		return ETricityGpsTurnDirection::EnterRoundabout;
	}
	if (SignedDeltaDeg > 42.0f) return ETricityGpsTurnDirection::TurnLeft;
	if (SignedDeltaDeg > 18.0f) return ETricityGpsTurnDirection::SlightLeft;
	if (SignedDeltaDeg < -42.0f) return ETricityGpsTurnDirection::TurnRight;
	if (SignedDeltaDeg < -18.0f) return ETricityGpsTurnDirection::SlightRight;
	return ETricityGpsTurnDirection::ContinueStraight;
}

FTricityGpsLiveState UTricityMapDataSubsystem::UpdateGpsTelemetry(FVector CurrentWorldLocCm, FVector VelocityCmPerSec, ETricityNavMode Mode)
{
	if (!bHasWaypoint || ActiveRoute.Status != ETricityRouteStatus::Ok || ActiveRoute.WaypointsEnuM.Num() < 2)
	{
		LiveGpsState.bRouteActive = false;
		return LiveGpsState;
	}

	const FVector2D PosEnu = UnrealWorldCmToEnuM(CurrentWorldLocCm);
	// Find closest point along route segments. Search forward from the last snapped segment first (routes that loop back past
	// themselves, e.g. the Amity campus lanes, otherwise snap to the wrong lap); fall back to the whole route when that is off-route.
	int32 BestSegIdx = 0;
	double BestDistSq = 1e18;
	double BestT = 0.0;
	const int32 NumPts = ActiveRoute.WaypointsEnuM.Num();
	const bool bWindowed = LastBestSegIdx >= 0 && LastBestSegIdx < NumPts - 1;
	const int32 WinLo = bWindowed ? FMath::Max(0, LastBestSegIdx - 2) : 0;
	const int32 WinHi = bWindowed ? FMath::Min(NumPts - 1, LastBestSegIdx + 40) : NumPts - 1;
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
	const int32 Lo = Pass == 0 ? WinLo : 0;
	const int32 Hi = Pass == 0 ? WinHi : NumPts - 1;
	if (Pass == 1 && (!bWindowed || BestDistSq <= FMath::Square(static_cast<double>(OffRouteThresholdM))))
	{
		break;
	}
	for (int32 i = Lo; i < Hi; ++i)
	{
		const FVector2D A = ActiveRoute.WaypointsEnuM[i];
		const FVector2D B = ActiveRoute.WaypointsEnuM[i + 1];
		const FVector2D AB = B - A;
		const double LenSq = FMath::Max(1e-6, AB.SizeSquared());
		const double T = FMath::Clamp(FVector2D::DotProduct(PosEnu - A, AB) / LenSq, 0.0, 1.0);
		const FVector2D Proj = A + AB * T;
		const double DSq = (PosEnu - Proj).SizeSquared();
		if (DSq < BestDistSq)
		{
			BestDistSq = DSq;
			BestSegIdx = i;
			BestT = T;
		}
	}
	}

	const float OffRouteM = static_cast<float>(FMath::Sqrt(BestDistSq));
	LiveGpsState.bRouteActive = true;
	LiveGpsState.ActiveDestinationId = ActiveDestinationId;
	LiveGpsState.ActiveDestinationName = ActiveDestinationName;
	LiveGpsState.OffRouteDistanceM = OffRouteM;
	LiveGpsState.bIsOffRoute = (OffRouteM > OffRouteThresholdM);

	// Automatic off-route recalculation (throttled to >= 2.0 s between recomputes)
	const double NowWall = FPlatformTime::Seconds();
	if (LiveGpsState.bIsOffRoute && (NowWall - LastRecalcWallSec) > 2.0)
	{
		LastRecalcWallSec = NowWall;
		FTricityNavRouteResult Recomputed = ComputeRoute(PosEnu, CustomWaypointEnuM, Mode);
		if (Recomputed.Status == ETricityRouteStatus::Ok && Recomputed.WaypointsEnuM.Num() >= 2)
		{
			ActiveRoute = MoveTemp(Recomputed);
			LiveGpsState.RecalculationCount++;
			LiveGpsState.TotalRouteDistanceM = FMath::Max(LiveGpsState.TotalRouteDistanceM, ActiveRoute.TotalDistanceM);
			BestSegIdx = 0;
			BestT = 0.0;
			LiveGpsState.bIsOffRoute = false;
			LastBestSegIdx = -1;
		}
	}

	LastBestSegIdx = BestSegIdx;

	// Compute remaining distance & travel time from (BestSegIdx, BestT) to goal
	float RemDistM = 0.0f;
	float RemTimeSec = 0.0f;
	const int32 SegCount = ActiveRoute.LaneSegments.Num();
	for (int32 i = BestSegIdx; i < ActiveRoute.WaypointsEnuM.Num() - 1; ++i)
	{
		const float SegLen = (i < SegCount && ActiveRoute.LaneSegments[i].LengthM > 0.1f)
			? ActiveRoute.LaneSegments[i].LengthM
			: static_cast<float>((ActiveRoute.WaypointsEnuM[i + 1] - ActiveRoute.WaypointsEnuM[i]).Size());
		const float Frac = (i == BestSegIdx) ? static_cast<float>(1.0 - BestT) : 1.0f;
		const float PartLen = SegLen * Frac;
		const float Spd = (i < SegCount) ? FMath::Max(3.0f, ActiveRoute.LaneSegments[i].SpeedMps) : 12.5f;
		RemDistM += PartLen;
		RemTimeSec += PartLen / Spd;
	}

	LiveGpsState.TotalRouteDistanceM = FMath::Max(1.0f, ActiveRoute.TotalDistanceM);
	LiveGpsState.RemainingDistanceM = RemDistM;
	LiveGpsState.EstimatedTravelTimeSec = RemTimeSec;
	LiveGpsState.RouteProgress01 = FMath::Clamp(1.0f - (RemDistM / LiveGpsState.TotalRouteDistanceM), 0.0f, 1.0f);

	if (BestSegIdx < SegCount)
	{
		LiveGpsState.CurrentRoadName = ActiveRoute.LaneSegments[BestSegIdx].RoadName;
		LiveGpsState.CurrentRoadClass = ActiveRoute.LaneSegments[BestSegIdx].RoadClass;
	}

	// Next junction guidance: look forward for significant turn or road-name / roundabout change
	FTricityNextJunctionGuidance Guid;
	Guid.TurnDirection = ETricityGpsTurnDirection::ContinueStraight;
	Guid.DistanceToJunctionM = RemDistM;
	Guid.NextRoadName = ActiveDestinationName;
	Guid.RecommendedLaneText = TEXT("Keep Left (LHT)");

	float DistAccum = 0.0f;
	bool bFoundTurn = false;
	for (int32 i = BestSegIdx; i < ActiveRoute.WaypointsEnuM.Num() - 2; ++i)
	{
		const FVector2D V0 = (ActiveRoute.WaypointsEnuM[i + 1] - ActiveRoute.WaypointsEnuM[i]).GetSafeNormal();
		const FVector2D V1 = (ActiveRoute.WaypointsEnuM[i + 2] - ActiveRoute.WaypointsEnuM[i + 1]).GetSafeNormal();
		const float SegLen = static_cast<float>((ActiveRoute.WaypointsEnuM[i + 1] - ActiveRoute.WaypointsEnuM[i]).Size());
		DistAccum += (i == BestSegIdx) ? SegLen * static_cast<float>(1.0 - BestT) : SegLen;

		const float Cross = static_cast<float>(V0.X * V1.Y - V0.Y * V1.X); // >0 = CCW = Left in ENU
		const float Dot = FMath::Clamp(static_cast<float>(FVector2D::DotProduct(V0, V1)), -1.0f, 1.0f);
		const float SignedAngleDeg = FMath::RadiansToDegrees(FMath::Atan2(Cross, Dot));
		const bool bNextRb = ((i + 1) < SegCount) && ActiveRoute.LaneSegments[i + 1].bRoundabout;

		if (FMath::Abs(SignedAngleDeg) >= 24.0f || bNextRb)
		{
			Guid.TurnDirection = ClassifyTurnAngleDeg(SignedAngleDeg, bNextRb);
			Guid.DistanceToJunctionM = DistAccum;
			Guid.NextRoadName = ((i + 1) < SegCount && !ActiveRoute.LaneSegments[i + 1].RoadName.IsEmpty()
				&& !ActiveRoute.LaneSegments[i + 1].RoadName.Equals(TEXT("None"), ESearchCase::IgnoreCase))
				? ActiveRoute.LaneSegments[i + 1].RoadName
				: TEXT("Ahead");
			switch (Guid.TurnDirection)
			{
			case ETricityGpsTurnDirection::TurnLeft:
				Guid.InstructionText = FString::Printf(TEXT("In %.0f m: Turn Left onto %s"), DistAccum, *Guid.NextRoadName);
				Guid.RecommendedLaneText = TEXT("Left Lane");
				break;
			case ETricityGpsTurnDirection::SlightLeft:
				Guid.InstructionText = FString::Printf(TEXT("In %.0f m: Keep Left toward %s"), DistAccum, *Guid.NextRoadName);
				Guid.RecommendedLaneText = TEXT("Left Lane");
				break;
			case ETricityGpsTurnDirection::TurnRight:
				Guid.InstructionText = FString::Printf(TEXT("In %.0f m: Turn Right onto %s"), DistAccum, *Guid.NextRoadName);
				Guid.RecommendedLaneText = TEXT("Right Turning Lane");
				break;
			case ETricityGpsTurnDirection::SlightRight:
				Guid.InstructionText = FString::Printf(TEXT("In %.0f m: Bear Right toward %s"), DistAccum, *Guid.NextRoadName);
				Guid.RecommendedLaneText = TEXT("Center/Right Lane");
				break;
			case ETricityGpsTurnDirection::EnterRoundabout:
				Guid.InstructionText = FString::Printf(TEXT("In %.0f m: Enter Roundabout (Clockwise LHT)"), DistAccum);
				Guid.RecommendedLaneText = TEXT("Yield Right / Outer-Inner Rotary Lane");
				break;
			default:
				Guid.InstructionText = FString::Printf(TEXT("Continue %.0f m on %s"), DistAccum, *LiveGpsState.CurrentRoadName);
				break;
			}
			bFoundTurn = true;
			break;
		}
	}

	// Destination parking guidance when within 250 m
	LiveGpsState.bInParkingApproachZone = (RemDistM <= ParkingGuidanceRadiusM);
	if (LiveGpsState.bInParkingApproachZone)
	{
		Guid.TurnDirection = ETricityGpsTurnDirection::ArriveParking;
		Guid.DistanceToJunctionM = RemDistM;
		Guid.InstructionText = FString::Printf(TEXT("Destination Parking %.0f m ahead — %s"), RemDistM, *ActiveDestinationName);
		LiveGpsState.ParkingGuidanceText = FString::Printf(TEXT("PARKING BAY: %.0f m — Pull into marked bay & stop"), RemDistM);
		if (RemDistM < 18.0f)
		{
			LiveGpsState.ParkingGuidanceText = TEXT("ARRIVED AT DESTINATION PARKING — Safe to Park & Exit");
		}
	}
	else
	{
		LiveGpsState.ParkingGuidanceText.Empty();
		if (!bFoundTurn)
		{
			Guid.InstructionText = FString::Printf(TEXT("Continue straight %.1f km toward %s"), RemDistM * 0.001f, *ActiveDestinationName);
		}
	}
	LiveGpsState.NextJunction = Guid;

	// Predictive collision streaming lookahead (route-informed 252 m CollisionGrid cells!)
	LiveGpsState.PredictedCollisionCells252m = GetPredictedCollisionCellsAhead(CurrentWorldLocCm, VelocityCmPerSec, 6.0f);
	const float SpeedMps = FMath::Max(15.0f, static_cast<float>(VelocityCmPerSec.Size2D() * 0.01));
	const float LookaheadM = FMath::Clamp(SpeedMps * 4.5f, 120.0f, 650.0f);
	FVector2D FocusEnu = PosEnu;
	float WalkM = 0.0f;
	for (int32 i = BestSegIdx; i < ActiveRoute.WaypointsEnuM.Num() - 1; ++i)
	{
		const FVector2D A = (i == BestSegIdx) ? FMath::Lerp(ActiveRoute.WaypointsEnuM[i], ActiveRoute.WaypointsEnuM[i + 1], BestT) : ActiveRoute.WaypointsEnuM[i];
		const FVector2D B = ActiveRoute.WaypointsEnuM[i + 1];
		const float SegL = static_cast<float>((B - A).Size());
		if (WalkM + SegL >= LookaheadM)
		{
			const float Alpha = (SegL > 1e-3f) ? ((LookaheadM - WalkM) / SegL) : 0.0f;
			FocusEnu = FMath::Lerp(A, B, FMath::Clamp(Alpha, 0.0f, 1.0f));
			break;
		}
		WalkM += SegL;
		FocusEnu = B;
	}
	LiveGpsState.PredictedStreamingFocusWorldCm = EnuMToUnrealWorldCm(FocusEnu, CurrentWorldLocCm.Z);
	return LiveGpsState;
}

TArray<FString> UTricityMapDataSubsystem::GetPredictedCollisionCellsAhead(FVector CurrentWorldLocCm, FVector VelocityCmPerSec, float LookaheadSec) const
{
	TArray<FString> Out;
	TSet<FString> Seen;
	auto AddCell = [&](const FString& C)
	{
		if (!C.IsEmpty() && !Seen.Contains(C))
		{
			Seen.Add(C);
			Out.Add(C);
		}
	};

	const FVector2D PosEnu = UnrealWorldCmToEnuM(CurrentWorldLocCm);
	AddCell(ComputeCell252Id(PosEnu.X, PosEnu.Y));

	const float SpeedMps = FMath::Max(18.0f, static_cast<float>(VelocityCmPerSec.Size2D() * 0.01));
	const float LookaheadDistM = FMath::Clamp(SpeedMps * FMath::Max(1.0f, LookaheadSec), 252.0f, 1008.0f);

	if (ActiveRoute.Status == ETricityRouteStatus::Ok && ActiveRoute.WaypointsEnuM.Num() >= 2)
	{
		int32 ClosestIdx = 0;
		double BestD2 = 1e18;
		for (int32 i = 0; i < ActiveRoute.WaypointsEnuM.Num(); ++i)
		{
			const double D2 = (ActiveRoute.WaypointsEnuM[i] - PosEnu).SizeSquared();
			if (D2 < BestD2) { BestD2 = D2; ClosestIdx = i; }
		}
		float Accum = 0.0f;
		for (int32 i = ClosestIdx; i < ActiveRoute.WaypointsEnuM.Num() - 1 && Accum < LookaheadDistM; ++i)
		{
			const FVector2D A = ActiveRoute.WaypointsEnuM[i];
			const FVector2D B = ActiveRoute.WaypointsEnuM[i + 1];
			AddCell(ComputeCell252Id(A.X, A.Y));
			AddCell(ComputeCell252Id(B.X, B.Y));
			if (i < ActiveRoute.LaneSegments.Num())
			{
				for (const FString& C : ActiveRoute.LaneSegments[i].CollisionCells252m)
				{
					AddCell(C);
				}
			}
			Accum += static_cast<float>((B - A).Size());
		}
	}
	else if (!VelocityCmPerSec.IsNearlyZero(10.0f))
	{
		const FVector2D VelEnu(VelocityCmPerSec.X * 0.01, -VelocityCmPerSec.Y * 0.01);
		const FVector2D Dir = VelEnu.GetSafeNormal();
		for (float d = 126.0f; d <= LookaheadDistM; d += 126.0f)
		{
			const FVector2D P = PosEnu + Dir * d;
			AddCell(ComputeCell252Id(P.X, P.Y));
		}
	}
	return Out;
}

FTricityNavRouteResult UTricityMapDataSubsystem::ComputeRoute(FVector2D StartEnuM, FVector2D GoalEnuM, ETricityNavMode Mode) const
{
	FTricityNavRouteResult Out;
	if (!IsPointInPlayableArea(StartEnuM) || !IsPointInPlayableArea(GoalEnuM))
	{
		Out.Status = ETricityRouteStatus::OutsidePlayableArea;
		return Out;
	}
	TSet<int32> IncomingNodeIds;
	IncomingNodeIds.Reserve(Nodes.Num());
	for (const auto& Pair : Adj)
	{
		for (const FGraphEdge& E : Pair.Value)
		{
			IncomingNodeIds.Add(E.V);
		}
	}
	auto Nearest = [&](FVector2D P, bool bRequireOutgoing, double& OutDist) -> int32 {
		int32 Best = -1;
		OutDist = 1e18;
		for (const auto& N : Nodes)
		{
			const bool bHasOut = Adj.Contains(N.Id);
			if (bRequireOutgoing ? !bHasOut : (!bHasOut && !IncomingNodeIds.Contains(N.Id)))
			{
				continue;
			}
			const double D = FMath::Sqrt(FMath::Square(N.X - P.X) + FMath::Square(N.Y - P.Y));
			if (D < OutDist) { OutDist = D; Best = N.Id; }
		}
		return Best;
	};
	double SD = 0, GD = 0;
	const int32 S = Nearest(StartEnuM, true, SD);
	const int32 G = Nearest(GoalEnuM, false, GD);
	if (S < 0 || G < 0 || SD > 350.0 || GD > 350.0)
	{
		Out.Status = ETricityRouteStatus::NoNearbyRoad;
		return Out;
	}

	const int32* GoalIdxPtr = NodeIndexById.Find(G);
	if (!GoalIdxPtr) { Out.Status = ETricityRouteStatus::NoNearbyRoad; return Out; }
	const FGraphNode& GoalNode = Nodes[*GoalIdxPtr];

	TMap<int32, double> BestG, DistM;
	TMap<int32, int32> Parent;
	TMap<int32, const FGraphEdge*> ParentEdge;
	TArray<TPair<double, int32>> Open;
	BestG.Add(S, 0.0);
	DistM.Add(S, 0.0);
	Open.HeapPush({ 0.0, S }, [](const auto& A, const auto& B) { return A.Key < B.Key; });
	const double MaxSpd = (Mode == ETricityNavMode::Vehicle) ? 28.0 : 1.4;

	while (Open.Num() > 0)
	{
		TPair<double, int32> Top;
		Open.HeapPop(Top, [](const auto& A, const auto& B) { return A.Key < B.Key; });
		const int32 U = Top.Value;
		if (U == G)
		{
			Out.Status = ETricityRouteStatus::Ok;
			Out.TotalDistanceM = static_cast<float>(DistM[U]);
			Out.EstimatedTravelTimeSec = static_cast<float>(BestG[U]);
			TArray<int32> PathIds;
			for (int32 Cur = U; ; )
			{
				PathIds.Add(Cur);
				if (const int32* P = Parent.Find(Cur)) Cur = *P; else break;
			}
			Algo::Reverse(PathIds);
			for (int32 i = 0; i < PathIds.Num(); ++i)
			{
				const int32* CurIdx = NodeIndexById.Find(PathIds[i]);
				if (CurIdx)
				{
					Out.WaypointsEnuM.Add(FVector2D(Nodes[*CurIdx].X, Nodes[*CurIdx].Y));
				}
				if (i > 0)
				{
					FTricityNavRouteSegment Seg;
					const int32* PrevIdx = NodeIndexById.Find(PathIds[i - 1]);
					if (PrevIdx) Seg.StartEnuM = FVector2D(Nodes[*PrevIdx].X, Nodes[*PrevIdx].Y);
					if (CurIdx) Seg.EndEnuM = FVector2D(Nodes[*CurIdx].X, Nodes[*CurIdx].Y);
					if (const FGraphEdge* const* EPtr = ParentEdge.Find(PathIds[i]))
					{
						if (*EPtr)
						{
							Seg.LengthM = (*EPtr)->DistM;
							Seg.SpeedMps = (*EPtr)->SpeedMps;
							Seg.LaneCount = (*EPtr)->Lanes;
							Seg.RecommendedLaneIndex = 0; // Indian LHT leftmost cruising lane
							Seg.bRoundabout = (*EPtr)->bRoundabout;
							Seg.RoadName = (*EPtr)->RoadName;
							Seg.RoadClass = (*EPtr)->RoadClass;
							Seg.CollisionCells252m = (*EPtr)->CollisionCells;
						}
					}
					Out.LaneSegments.Add(MoveTemp(Seg));
				}
			}
			return Out;
		}
		if (const auto* Edges = Adj.Find(U))
		{
			for (const auto& E : *Edges)
			{
				if ((Mode == ETricityNavMode::Vehicle && !E.bVehOk) || (Mode == ETricityNavMode::Walking && !E.bWalkOk)) continue;
				const double NG = BestG[U] + E.DistM / (Mode == ETricityNavMode::Vehicle ? FMath::Max(1.0f, E.SpeedMps) : 1.4f);
				if (!BestG.Contains(E.V) || NG < BestG[E.V])
				{
					BestG.Add(E.V, NG);
					DistM.Add(E.V, DistM[U] + E.DistM);
					Parent.Add(E.V, U);
					ParentEdge.Add(E.V, &E);
					const int32* VIdx = NodeIndexById.Find(E.V);
					const double H = VIdx ? (FMath::Sqrt(FMath::Square(Nodes[*VIdx].X - GoalNode.X) + FMath::Square(Nodes[*VIdx].Y - GoalNode.Y)) / MaxSpd) : 0.0;
					Open.HeapPush({ NG + H, E.V }, [](const auto& A, const auto& B) { return A.Key < B.Key; });
				}
			}
		}
	}
	Out.Status = ETricityRouteStatus::DisconnectedRegions;
	return Out;
}
