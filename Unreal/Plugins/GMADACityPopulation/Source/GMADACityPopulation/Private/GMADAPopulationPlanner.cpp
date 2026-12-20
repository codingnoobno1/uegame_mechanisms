#include "GMADAPopulationPlanner.h"

namespace
{
	const FGMADAPopulationSchedule* FindSchedule(
		FName ZoneId,
		int32 HourSlot,
		bool bWeekend,
		const TArray<FGMADAPopulationSchedule>& Schedules,
		bool& bDuplicate)
	{
		const FGMADAPopulationSchedule* Match = nullptr;
		bDuplicate = false;
		for (const FGMADAPopulationSchedule& Schedule : Schedules)
		{
			if (Schedule.ZoneId != ZoneId || Schedule.HourSlot != HourSlot || Schedule.bWeekend != bWeekend)
			{
				continue;
			}
			if (Match)
			{
				bDuplicate = true;
				return nullptr;
			}
			Match = &Schedule;
		}
		return Match;
	}

	FName PickGroup(const TArray<FGMADAPopulationGroupWeight>& Groups, FRandomStream& Random)
	{
		int32 Roll = Random.RandRange(0, 99);
		for (const FGMADAPopulationGroupWeight& Group : Groups)
		{
			Roll -= Group.Percent;
			if (Roll < 0)
			{
				return Group.GroupId;
			}
		}
		return Groups.Last().GroupId;
	}

	bool PointIsAhead(const FGMADAScenarioPoint& Point, const FGMADAPopulationFocus& Focus)
	{
		const FVector Delta = Point.PositionCm - Focus.PositionCm;
		if (Delta.Size2D() <= FGMADAPopulationPlanner::NearCullCm)
		{
			return false;
		}
		if (Focus.VelocityCmPerSecond.SizeSquared2D() <= FMath::Square(FGMADAPopulationPlanner::ForwardSpeedCm))
		{
			return true;
		}
		return FVector::DotProduct(Delta.GetSafeNormal2D(), Focus.VelocityCmPerSecond.GetSafeNormal2D()) > 0.f;
	}
}

bool FGMADAPopulationPlanner::HourOpen(int32 Hour, int32 HourStart, int32 HourEnd)
{
	const int32 ClampedHour = FMath::Clamp(Hour, 0, 23);
	const int32 Start = FMath::Clamp(HourStart, 0, 23);
	const int32 End = FMath::Clamp(HourEnd, 0, 24);
	if (Start == End)
	{
		return false;
	}
	if (Start < End)
	{
		return ClampedHour >= Start && ClampedHour < End;
	}
	return ClampedHour >= Start || ClampedHour < End;
}

bool FGMADAPopulationPlanner::TryAdmit(
	FName ZoneId,
	const TArray<FGMADAPopulationSchedule>& Schedules,
	const TArray<FGMADAScenarioPoint>& Points,
	const FGMADAPopulationFocus& Focus,
	int32 ActiveAmbient,
	int32 ActiveScenario,
	FRandomStream& Random,
	FGMADAPopulationAdmission& Out)
{
	Out = FGMADAPopulationAdmission();
	if (ZoneId.IsNone())
	{
		Out.Rejection = TEXT("GMADA-POPULATION-UNBOUND");
		return false;
	}

	bool bDuplicate = false;
	const int32 HourSlot = FMath::Clamp(Focus.Hour, 0, 23) / 2;
	const FGMADAPopulationSchedule* Schedule = FindSchedule(ZoneId, HourSlot, Focus.bWeekend, Schedules, bDuplicate);
	if (bDuplicate)
	{
		Out.Rejection = TEXT("GMADA-POPULATION-DUPLICATE");
		return false;
	}
	if (!Schedule)
	{
		Out.Rejection = TEXT("GMADA-POPULATION-NO-SCHEDULE");
		return false;
	}

	int32 WeightSum = 0;
	for (const FGMADAPopulationGroupWeight& Group : Schedule->PedGroups)
	{
		WeightSum += Group.Percent;
	}
	if (WeightSum != 100 || Schedule->PedGroups.IsEmpty())
	{
		Out.Rejection = TEXT("GMADA-POPULATION-WEIGHTS");
		return false;
	}

	Out.AmbientCap = Schedule->MaxAmbient;
	Out.ScenarioCap = Schedule->MaxScenario;
	Out.DrivingCap = Schedule->MaxDriving;
	Out.ParkedCap = Schedule->MaxParked;

	if (ActiveScenario < Schedule->MaxScenario)
	{
		TArray<int32> Legal;
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			const FGMADAScenarioPoint& Point = Points[Index];
			if (Point.ZoneId != ZoneId || Point.PointId.IsNone() || Point.Probability <= 0 || Point.Probability > 255)
			{
				continue;
			}
			if (!HourOpen(Focus.Hour, Point.HourStart, Point.HourEnd) || !PointIsAhead(Point, Focus))
			{
				continue;
			}
			Legal.Add(Index);
		}
		Legal.Sort([&Points](int32 Left, int32 Right)
		{
			return Points[Left].PointId.LexicalLess(Points[Right].PointId);
		});
		for (const int32 Index : Legal)
		{
			if (Random.RandRange(0, 254) < Points[Index].Probability)
			{
				Out.bAdmitted = true;
				Out.bPlacementReady = true;
				Out.Kind = EGMADAPopulationKind::Scenario;
				Out.ScenarioPointIndex = Index;
				Out.GroupId = Points[Index].GroupId.IsNone() ? PickGroup(Schedule->PedGroups, Random) : Points[Index].GroupId;
				return true;
			}
		}
	}

	if (ActiveAmbient < Schedule->MaxAmbient)
	{
		Out.bAdmitted = true;
		Out.bPlacementReady = false;
		Out.Kind = EGMADAPopulationKind::AmbientWalker;
		Out.GroupId = PickGroup(Schedule->PedGroups, Random);
		Out.Rejection = TEXT("GMADA-POPULATION-NO-PLACEMENT");
		return true;
	}

	Out.Rejection = TEXT("GMADA-POPULATION-FULL");
	return false;
}

void FGMADAPopulationPlanner::CollectDefects(
	const TArray<FGMADAPopulationSchedule>& Schedules,
	const TArray<FGMADAScenarioPoint>& Points,
	TArray<FName>& OutDefects)
{
	OutDefects.Reset();
	TSet<FString> ScheduleKeys;
	for (const FGMADAPopulationSchedule& Schedule : Schedules)
	{
		const FString Key = FString::Printf(TEXT("%s|%d|%d"), *Schedule.ZoneId.ToString(), Schedule.HourSlot, Schedule.bWeekend ? 1 : 0);
		if (ScheduleKeys.Contains(Key))
		{
			OutDefects.AddUnique(TEXT("GMADA-POPULATION-DUPLICATE"));
		}
		ScheduleKeys.Add(Key);
		int32 WeightSum = 0;
		for (const FGMADAPopulationGroupWeight& Group : Schedule.PedGroups)
		{
			WeightSum += Group.Percent;
		}
		if (WeightSum != 100)
		{
			OutDefects.AddUnique(TEXT("GMADA-POPULATION-WEIGHTS"));
		}
	}

	TSet<FName> PointIds;
	for (const FGMADAScenarioPoint& Point : Points)
	{
		if (Point.PointId.IsNone() || PointIds.Contains(Point.PointId))
		{
			OutDefects.AddUnique(TEXT("GMADA-POPULATION-DUPLICATE-POINT"));
		}
		PointIds.Add(Point.PointId);
		if (Point.Probability < 0 || Point.Probability > 255)
		{
			OutDefects.AddUnique(TEXT("GMADA-POPULATION-PROBABILITY"));
		}
	}
}
