#include "GMADASpatialIndex.h"

namespace
{
	int32 RoleRank(EGMADASectorRole Role)
	{
		switch (Role)
		{
		case EGMADASectorRole::Parcel: return 0;
		case EGMADASectorRole::GameZone: return 1;
		case EGMADASectorRole::Subsector: return 2;
		case EGMADASectorRole::Sector:
		case EGMADASectorRole::ExistingDevelopment:
		case EGMADASectorRole::ProposedDevelopment: return 3;
		case EGMADASectorRole::LandUse: return 4;
		case EGMADASectorRole::Corridor: return 5;
		default: return 6;
		}
	}

	bool RingContains(const TArray<FVector2D>& Ring, const FVector2D& P)
	{
		bool bInside = false;
		for (int32 I = 0, J = Ring.Num() - 1; I < Ring.Num(); J = I++)
		{
			const FVector2D& A = Ring[I];
			const FVector2D& B = Ring[J];
			if ((A.Y > P.Y) != (B.Y > P.Y) && P.X < (B.X - A.X) * (P.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	double SegmentDistance(const FVector2D& P, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D AB = B - A;
		const double L2 = AB.SizeSquared();
		const double T = L2 > 0.0 ? FMath::Clamp(FVector2D::DotProduct(P - A, AB) / L2, 0.0, 1.0) : 0.0;
		return FVector2D::Distance(P, A + AB * T);
	}

	double RingDistance(const FVector2D& P, const TArray<FVector2D>& Ring)
	{
		double Best = TNumericLimits<double>::Max();
		if (Ring.Num() < 2)
		{
			return Best;
		}
		for (int32 I = 0; I < Ring.Num(); ++I)
		{
			Best = FMath::Min(Best, SegmentDistance(P, Ring[I], Ring[(I + 1) % Ring.Num()]));
		}
		return Best;
	}

	double PolygonBoundaryDistance(const FVector2D& P, const FGMADAProjectedPolygon& Polygon)
	{
		double Best = RingDistance(P, Polygon.Outer.Points);
		for (const FGMADAProjectedRing& Hole : Polygon.Holes)
		{
			Best = FMath::Min(Best, RingDistance(P, Hole.Points));
		}
		return Best;
	}
}

bool FGMADASpatialIndex::PolygonContains(const FGMADAProjectedPolygon& Polygon, const FVector2D& Point)
{
	if (Polygon.Outer.Points.Num() < 4 || !RingContains(Polygon.Outer.Points, Point))
	{
		return false;
	}
	for (const FGMADAProjectedRing& Hole : Polygon.Holes)
	{
		if (Hole.Points.Num() >= 4 && RingContains(Hole.Points, Point))
		{
			return false;
		}
	}
	return true;
}

bool FGMADASpatialIndex::Build(const TArray<FGMADASectorDescriptor>& Sectors, double CellMetres)
{
	Entries.Reset();
	Cells.Reset();
	bReady = false;
	Cell = FMath::Max(CellMetres, 50.0);

	for (const FGMADASectorDescriptor& Sector : Sectors)
	{
		FEntry Entry;
		Entry.Id = Sector.Id;
		Entry.RoleRank = RoleRank(Sector.Role);
		Entry.Priority = Sector.GameplayPriority;
		Entry.Area = Sector.AreaSquareMetres;
		Entry.Box.Init();
		for (const FGMADAProjectedPolygon& Polygon : Sector.Polygons)
		{
			if (Polygon.Outer.Points.Num() < 4)
			{
				continue;
			}
			for (const FVector2D& P : Polygon.Outer.Points)
			{
				Entry.Box += P;
			}
			Entry.Polygons.Add(Polygon);
		}
		if (Entry.Polygons.Num() == 0 || Entry.Id.IsNone())
		{
			continue;
		}

		const int32 Index = Entries.Add(MoveTemp(Entry));
		const FBox2D& Box = Entries[Index].Box;
		const FIntPoint C0 = CellOf(Box.Min);
		const FIntPoint C1 = CellOf(Box.Max);
		for (int32 X = C0.X; X <= C1.X; ++X)
		{
			for (int32 Y = C0.Y; Y <= C1.Y; ++Y)
			{
				Cells.FindOrAdd(FIntPoint(X, Y)).Add(Index);
			}
		}
	}

	for (TPair<FIntPoint, TArray<int32>>& Pair : Cells)
	{
		Pair.Value.Sort([this](int32 A, int32 B)
		{
			const FEntry& EA = Entries[A];
			const FEntry& EB = Entries[B];
			if (EA.RoleRank != EB.RoleRank) return EA.RoleRank < EB.RoleRank;
			if (EA.Priority != EB.Priority) return EA.Priority > EB.Priority;
			return EA.Area < EB.Area;
		});
	}

	bReady = Entries.Num() > 0;
	return bReady;
}

FIntPoint FGMADASpatialIndex::CellOf(const FVector2D& Point) const
{
	return FIntPoint(FMath::FloorToInt32(Point.X / Cell), FMath::FloorToInt32(Point.Y / Cell));
}

bool FGMADASpatialIndex::Contains(const FEntry& Entry, const FVector2D& Point) const
{
	if (!Entry.Box.IsInside(Point))
	{
		return false;
	}
	for (const FGMADAProjectedPolygon& Polygon : Entry.Polygons)
	{
		if (PolygonContains(Polygon, Point))
		{
			return true;
		}
	}
	return false;
}

TArray<FName> FGMADASpatialIndex::QueryPoint(const FVector3d& ProjectedMetres) const
{
	TArray<FName> Hits;
	if (!bReady)
	{
		return Hits;
	}
	const FVector2D P(ProjectedMetres.X, ProjectedMetres.Y);
	if (const TArray<int32>* Candidates = Cells.Find(CellOf(P)))
	{
		for (const int32 Index : *Candidates)
		{
			if (Contains(Entries[Index], P))
			{
				Hits.Add(Entries[Index].Id);
			}
		}
	}
	return Hits;
}

TArray<FGMADASpatialInfluence> FGMADASpatialIndex::QueryInfluences(const FVector3d& ProjectedMetres, double BlendDistanceMetres) const
{
	TArray<FGMADASpatialInfluence> Influences;
	if (!bReady)
	{
		return Influences;
	}

	const FVector2D Point(ProjectedMetres.X, ProjectedMetres.Y);
	const double BlendDistance = FMath::Max(0.0, BlendDistanceMetres);
	const int32 CellRadius = FMath::CeilToInt32(BlendDistance / Cell) + (BlendDistance > 0.0 ? 1 : 0);
	TSet<int32> CandidateIndices;
	TMap<FName, int32> InfluenceEntryIndices;
	const FIntPoint CenterCell = CellOf(Point);
	for (int32 X = CenterCell.X - CellRadius; X <= CenterCell.X + CellRadius; ++X)
	{
		for (int32 Y = CenterCell.Y - CellRadius; Y <= CenterCell.Y + CellRadius; ++Y)
		{
			if (const TArray<int32>* Indices = Cells.Find(FIntPoint(X, Y)))
			{
				for (const int32 Index : *Indices)
				{
					CandidateIndices.Add(Index);
				}
			}
		}
	}

	for (const int32 Index : CandidateIndices)
	{
		if (!Entries.IsValidIndex(Index))
		{
			continue;
		}
		const FEntry& Entry = Entries[Index];
		if (Point.X < Entry.Box.Min.X - BlendDistance || Point.X > Entry.Box.Max.X + BlendDistance
			|| Point.Y < Entry.Box.Min.Y - BlendDistance || Point.Y > Entry.Box.Max.Y + BlendDistance)
		{
			continue;
		}

		bool bInside = false;
		double BoundaryDistance = TNumericLimits<double>::Max();
		for (const FGMADAProjectedPolygon& Polygon : Entry.Polygons)
		{
			bInside |= PolygonContains(Polygon, Point);
			BoundaryDistance = FMath::Min(BoundaryDistance, PolygonBoundaryDistance(Point, Polygon));
		}
		if (!FMath::IsFinite(BoundaryDistance))
		{
			continue;
		}

		const double SignedDistance = bInside ? BoundaryDistance : -BoundaryDistance;
		float Weight = 0.0f;
		if (BlendDistance <= 0.0)
		{
			Weight = bInside ? 1.0f : 0.0f;
		}
		else
		{
			const float T = static_cast<float>(FMath::Clamp((SignedDistance + BlendDistance) / (2.0 * BlendDistance), 0.0, 1.0));
			Weight = T * T * (3.0f - 2.0f * T);
		}
		if (Weight > 0.0f)
		{
			FGMADASpatialInfluence& Influence = Influences.AddDefaulted_GetRef();
			Influence.Id = Entry.Id;
			Influence.SignedBoundaryDistanceMetres = SignedDistance;
			Influence.Weight = Weight;
			InfluenceEntryIndices.Add(Entry.Id, Index);
		}
	}

	Influences.Sort([this, &InfluenceEntryIndices](const FGMADASpatialInfluence& A, const FGMADASpatialInfluence& B)
	{
		if (A.Weight != B.Weight) return A.Weight > B.Weight;
		const int32* IA = InfluenceEntryIndices.Find(A.Id);
		const int32* IB = InfluenceEntryIndices.Find(B.Id);
		const FEntry* EA = IA ? Entries.GetData() + *IA : nullptr;
		const FEntry* EB = IB ? Entries.GetData() + *IB : nullptr;
		if (EA && EB)
		{
			if (EA->RoleRank != EB->RoleRank) return EA->RoleRank < EB->RoleRank;
			if (EA->Priority != EB->Priority) return EA->Priority > EB->Priority;
			if (EA->Area != EB->Area) return EA->Area < EB->Area;
		}
		if (A.SignedBoundaryDistanceMetres != B.SignedBoundaryDistanceMetres)
		{
			return A.SignedBoundaryDistanceMetres > B.SignedBoundaryDistanceMetres;
		}
		return A.Id.LexicalLess(B.Id);
	});
	return Influences;
}

bool FGMADASpatialIndex::Nearest(const FVector3d& ProjectedMetres, FName& OutId, double& OutDistanceMetres) const
{
	OutId = NAME_None;
	OutDistanceMetres = 0.0;
	if (!bReady)
	{
		return false;
	}
	const FVector2D P(ProjectedMetres.X, ProjectedMetres.Y);
	const TArray<FName> Inside = QueryPoint(ProjectedMetres);
	if (Inside.Num() > 0)
	{
		OutId = Inside[0];
		return true;
	}

	double Best = TNumericLimits<double>::Max();
	for (const FEntry& Entry : Entries)
	{
		for (const FGMADAProjectedPolygon& Polygon : Entry.Polygons)
		{
			const double Distance = PolygonBoundaryDistance(P, Polygon);
			if (Distance < Best)
			{
				Best = Distance;
				OutId = Entry.Id;
			}
		}
	}
	OutDistanceMetres = Best;
	return !OutId.IsNone();
}

TArray<FName> FGMADASpatialIndex::QueryRoute(const TArray<FVector3d>& ProjectedMetres) const
{
	TArray<FName> Ordered;
	if (!bReady || ProjectedMetres.Num() == 0)
	{
		return Ordered;
	}
	constexpr double StepMetres = 20.0;
	auto Visit = [this, &Ordered](const FVector3d& P)
	{
		const TArray<FName> Hits = QueryPoint(P);
		for (const FName& Id : Hits)
		{
			Ordered.AddUnique(Id);
		}
	};
	Visit(ProjectedMetres[0]);
	for (int32 I = 1; I < ProjectedMetres.Num(); ++I)
	{
		const FVector3d A = ProjectedMetres[I - 1];
		const FVector3d B = ProjectedMetres[I];
		const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(FVector2D(A.X, A.Y), FVector2D(B.X, B.Y)) / StepMetres));
		for (int32 S = 1; S <= Steps; ++S)
		{
			Visit(FMath::Lerp(A, B, double(S) / Steps));
		}
	}
	return Ordered;
}
