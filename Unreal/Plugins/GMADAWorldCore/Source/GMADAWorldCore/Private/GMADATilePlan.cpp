#include "GMADATilePlan.h"

const TCHAR* LexToString(EGMADATileRole Value)
{
	switch (Value)
	{
	case EGMADATileRole::Current: return TEXT("current");
	case EGMADATileRole::Near: return TEXT("near");
	case EGMADATileRole::Edge: return TEXT("edge");
	default: return TEXT("ahead");
	}
}

TArray<FGMADAPlannedTile> FGMADATilePlan::Build(const FVector& PositionCm, const FVector& VelocityCmPerSecond, double RangeMetres, double LookAheadSeconds)
{
	TArray<FGMADAPlannedTile> Plan;
	const FGMADATileId Current = FGMADATileId::FromWorldCm(PositionCm);
	if (!Current.IsValid())
	{
		return Plan;
	}
	const double Range = FMath::IsFinite(RangeMetres) ? FMath::Clamp(RangeMetres, 0.0, MaxRangeMetres) : 0.0;
	const FVector2D Position(PositionCm.X / 100.0, -PositionCm.Y / 100.0);

	const int32 Rings = FMath::CeilToInt32(Range / FGMADATileId::SizeMetres);
	for (int32 X = Current.X - Rings; X <= Current.X + Rings; ++X)
	{
		for (int32 Y = Current.Y - Rings; Y <= Current.Y + Rings; ++Y)
		{
			const FGMADATileId Id(X, Y);
			const double Distance = Id.IsValid() ? FMath::Sqrt(Id.GetBoundsMetres().ComputeSquaredDistanceToPoint(Position)) : MAX_dbl;
			if (Id == Current || Distance <= Range)
			{
				Plan.Add({ Id, Id == Current ? EGMADATileRole::Current : EGMADATileRole::Edge, Distance });
			}
		}
	}
	Plan.Sort([](const FGMADAPlannedTile& A, const FGMADAPlannedTile& B)
	{
		// On a border two tiles are at distance 0, and the player's own tile still comes first.
		const bool bCurrentA = A.Role == EGMADATileRole::Current, bCurrentB = B.Role == EGMADATileRole::Current;
		if (bCurrentA != bCurrentB)
		{
			return bCurrentA;
		}
		if (A.DistanceMetres != B.DistanceMetres)
		{
			return A.DistanceMetres < B.DistanceMetres;
		}
		return A.Id.X != B.Id.X ? A.Id.X < B.Id.X : A.Id.Y < B.Id.Y;
	});
	for (int32 Index = 1; Index < Plan.Num() && Index <= NearTiles; ++Index)
	{
		Plan[Index].Role = EGMADATileRole::Near;
	}

	const FVector2D Velocity(VelocityCmPerSecond.X / 100.0, -VelocityCmPerSecond.Y / 100.0);
	const double Ahead = FMath::Min(Velocity.Size() * LookAheadSeconds, MaxRangeMetres);
	if (!FMath::IsFinite(Ahead) || Ahead <= 0.0)
	{
		return Plan;
	}
	constexpr double StepMetres = 50.0;
	const FVector2D Direction = Velocity.GetSafeNormal();
	for (double Travelled = StepMetres; Travelled <= Ahead; Travelled += StepMetres)
	{
		const FVector2D Point = Position + Direction * Travelled;
		const FGMADATileId Id = FGMADATileId::FromLocalMetres(Point.X, Point.Y);
		if (Id.IsValid() && !Plan.ContainsByPredicate([&Id](const FGMADAPlannedTile& Tile) { return Tile.Id == Id; }))
		{
			Plan.Add({ Id, EGMADATileRole::Ahead, FMath::Sqrt(Id.GetBoundsMetres().ComputeSquaredDistanceToPoint(Position)) });
		}
	}
	return Plan;
}

double FGMADATileRangePolicy::GetScale(int32 ViewDistanceQuality, bool bMemoryPressure) const
{
	const double Authored = ScaleByQuality[FMath::Clamp(ViewDistanceQuality, 0, Levels - 1)];
	const double Scale = FMath::IsFinite(Authored) ? Authored : 1.0;
	return FMath::Clamp(bMemoryPressure ? Scale * PressureFactor : Scale, MinScale, 1.0);
}
