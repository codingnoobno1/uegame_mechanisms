#include "GMADAPopulationSubsystem.h"

#include "Engine/World.h"
#include "GMADAWorldSubsystem.h"

bool UGMADAPopulationSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

bool UGMADAPopulationSubsystem::Maintain(
	const UGMADAPopulationProfile* Profile,
	FName ZoneId,
	const FGMADAPopulationFocus& Focus,
	int32 ActiveAmbient,
	int32 ActiveScenario,
	FGMADAPopulationAdmission& OutAdmission)
{
	const UGMADAWorldSubsystem* WorldCore = GetWorld() ? GetWorld()->GetSubsystem<UGMADAWorldSubsystem>() : nullptr;
	if (!Profile || !Profile->HasSchedules() || !WorldCore || !WorldCore->IsPilotActive())
	{
		OutAdmission = FGMADAPopulationAdmission();
		OutAdmission.Rejection = TEXT("GMADA-POPULATION-UNBOUND");
		return false;
	}

	FRandomStream Random(WorldCore->GetGeneration());
	FGMADAPopulationPlanner::TryAdmit(
		ZoneId,
		Profile->Schedules,
		Profile->ScenarioPoints,
		Focus,
		ActiveAmbient,
		ActiveScenario,
		Random,
		OutAdmission);

	// A ready scenario point is still held. Actor ownership stays with the existing crowd.
	OutAdmission.bPlacementReady = false;
	if (OutAdmission.bAdmitted)
	{
		OutAdmission.Rejection = TEXT("GMADA-POPULATION-HELD");
	}
	return false;
}
