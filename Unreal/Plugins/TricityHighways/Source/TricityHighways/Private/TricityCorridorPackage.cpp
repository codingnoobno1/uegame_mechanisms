#include "TricityCorridorPackage.h"

FPrimaryAssetId UTricityCorridorPackage::GetPrimaryAssetId() const
{
	const FName Id = !CorridorId.IsNone() ? CorridorId : GetFName();
	return FPrimaryAssetId(FPrimaryAssetType(TEXT("TricityCorridorPackage")), Id);
}

const FTricityCorridorChunkRecord* UTricityCorridorPackage::FindChunk(FName ChunkId) const
{
	for (const FTricityCorridorChunkRecord& Chunk : Chunks)
	{
		if (Chunk.ChunkId == ChunkId)
		{
			return &Chunk;
		}
	}
	return nullptr;
}

const FTricityCarriagewayTrack* UTricityCorridorPackage::FindCarriageway(FName CarriagewayId) const
{
	for (const FTricityCarriagewayTrack& Track : Carriageways)
	{
		if (Track.CarriagewayId == CarriagewayId)
		{
			return &Track;
		}
	}
	return nullptr;
}

bool UTricityCorridorPackage::ValidatePackage(TArray<FString>& OutErrors) const
{
	OutErrors.Reset();
	if (CorridorId.IsNone())
	{
		OutErrors.Add(TEXT("CorridorId is None."));
	}
	if (Carriageways.IsEmpty())
	{
		OutErrors.Add(TEXT("Package has no carriageways."));
	}
	if (Chunks.IsEmpty())
	{
		OutErrors.Add(TEXT("Package has no streamable chunks."));
	}
	TSet<FName> SeenChunks;
	for (int32 Idx = 0; Idx < Chunks.Num(); ++Idx)
	{
		const FTricityCorridorChunkRecord& C = Chunks[Idx];
		if (C.ChunkId.IsNone())
		{
			OutErrors.Add(FString::Printf(TEXT("Chunk[%d] has None ChunkId."), Idx));
		}
		else if (SeenChunks.Contains(C.ChunkId))
		{
			OutErrors.Add(FString::Printf(TEXT("Duplicate ChunkId '%s'."), *C.ChunkId.ToString()));
		}
		SeenChunks.Add(C.ChunkId);

		if (!C.Bounds.IsValid)
		{
			OutErrors.Add(FString::Printf(TEXT("Chunk '%s' has invalid Bounds."), *C.ChunkId.ToString()));
		}
		if (C.ChunkTier == ETricityRoadLOD::RLOD0 && C.CollisionMesh.IsNull() && C.PartKind != ETricityHighwayPartKind::HorizonRibbon)
		{
			OutErrors.Add(FString::Printf(TEXT("Gameplay chunk '%s' is missing CollisionMesh."), *C.ChunkId.ToString()));
		}
	}
	TSet<int32> NodeIds;
	for (const FTricityHighwayNavNode& N : NavNodes)
	{
		NodeIds.Add(N.LocalNodeId);
	}
	for (int32 Idx = 0; Idx < NavEdges.Num(); ++Idx)
	{
		const FTricityHighwayNavEdge& E = NavEdges[Idx];
		if (!NodeIds.Contains(E.FromLocalNodeId) || !NodeIds.Contains(E.ToLocalNodeId))
		{
			OutErrors.Add(FString::Printf(TEXT("NavEdge[%d] references missing local node (%d -> %d)."), Idx, E.FromLocalNodeId, E.ToLocalNodeId));
		}
	}
	return OutErrors.IsEmpty();
}
