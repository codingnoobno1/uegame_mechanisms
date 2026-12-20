#include "TricityInteriorV3Settings.h"

#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarTIV3Enable(
	TEXT("tiv3.Enable"),
	-1,
	TEXT("Tricity Interior V3: -1 = project setting, 0 = off, 1 = on. Read when a world begins play and every subsystem tick."),
	ECVF_Default);

UTricityInteriorV3Settings::UTricityInteriorV3Settings()
{
	DefaultTowerGrids = { FName(TEXT("BuildingMainGrid")), FName(TEXT("CollisionGrid")), FName(TEXT("TerrainRoadGrid")) };

	FTricityInteriorV3QualityBudget Low;    Low.MaxPreparedUnits = 1;  Low.NearbyDetailedFloors = 1;  Low.TowerRadiusScale = 0.67f;
	FTricityInteriorV3QualityBudget Medium; Medium.MaxPreparedUnits = 2; Medium.NearbyDetailedFloors = 1; Medium.TowerRadiusScale = 0.83f;
	FTricityInteriorV3QualityBudget High;   High.MaxPreparedUnits = 3; High.NearbyDetailedFloors = 2; High.TowerRadiusScale = 1.f;
	FTricityInteriorV3QualityBudget Ultra;  Ultra.MaxPreparedUnits = 3; Ultra.NearbyDetailedFloors = 3; Ultra.TowerRadiusScale = 1.25f;
	QualityBudgets = { Low, Medium, High, Ultra };
}

bool UTricityInteriorV3Settings::IsFeatureEnabled()
{
	const int32 Override = CVarTIV3Enable.GetValueOnGameThread();
	if (Override >= 0)
	{
		return Override > 0;
	}
	return Get()->bEnabled;
}

const FTricityInteriorV3MapBinding* UTricityInteriorV3Settings::FindBinding(const FString& ShortMapName) const
{
	for (const FTricityInteriorV3MapBinding& Binding : MapBindings)
	{
		if (Binding.MapName.Equals(ShortMapName, ESearchCase::IgnoreCase))
		{
			return &Binding;
		}
	}
	return nullptr;
}

FTricityInteriorV3QualityBudget UTricityInteriorV3Settings::GetQualityBudget(int32 ViewDistanceQuality) const
{
	if (QualityBudgets.Num() == 0)
	{
		return FTricityInteriorV3QualityBudget();
	}
	FTricityInteriorV3QualityBudget Budget = QualityBudgets[FMath::Clamp(ViewDistanceQuality, 0, QualityBudgets.Num() - 1)];
	Budget.TowerRadiusScale = FMath::Clamp(Budget.TowerRadiusScale, 0.6f, 1.25f);
	Budget.MaxPreparedUnits = FMath::Max(0, Budget.MaxPreparedUnits);
	Budget.NearbyDetailedFloors = FMath::Max(0, Budget.NearbyDetailedFloors);
	return Budget;
}

TArray<FName> UTricityInteriorV3Settings::ResolveTowerGrids(const TArray<FName>& BuildingGrids) const
{
	return BuildingGrids.Num() > 0 ? BuildingGrids : DefaultTowerGrids;
}
