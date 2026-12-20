#include "GMADAPopulationDensitySubsystem.h"

#include "Engine/World.h"
#include "GMADAGeoSubsystem.h"
#include "GMADAWorldSubsystem.h"
#include "HAL/IConsoleManager.h"

namespace
{
	TAutoConsoleVariable<int32> CVarDensityEnable(
		TEXT("gmada.Density.Enable"), 1,
		TEXT("GMADA land-use population density: 1 offers registry scales to the spawners, 0 leaves them on their own budgets."),
		ECVF_Default);
}

bool UGMADAPopulationDensitySubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

bool UGMADAPopulationDensitySubsystem::SampleAt(const FVector& PositionCm, double Hour, FGMADADensitySample& OutSample) const
{
	OutSample = FGMADADensitySample();
	if (CVarDensityEnable.GetValueOnGameThread() == 0)
	{
		return false;
	}
	const UWorld* World = GetWorld();
	const UGMADAWorldSubsystem* WorldCore = World ? World->GetSubsystem<UGMADAWorldSubsystem>() : nullptr;
	const UGMADAGeoSubsystem* Geo = World ? World->GetSubsystem<UGMADAGeoSubsystem>() : nullptr;
	if (!WorldCore || !WorldCore->IsPilotActive() || !Geo || !Geo->HasSnapshot())
	{
		return false;
	}
	const FGMADAPlayerLocation Location = Geo->LocateAreaAndParcel(PositionCm);
	OutSample = FGMADADensityModel::Evaluate(Geo->FindSector(Location.AreaId), Geo->FindSector(Location.ParcelId), WorldCore->GetProfiles(), Hour);
	return OutSample.bValid;
}
