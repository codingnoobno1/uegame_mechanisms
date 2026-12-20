#include "GMADARegionalState.h"

#include "Net/UnrealNetwork.h"

AGMADARegionalState::AGMADARegionalState()
{
	bReplicates = true;
	bAlwaysRelevant = false;
}

void AGMADARegionalState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AGMADARegionalState, Environment);
}

bool AGMADARegionalState::PublishBaseline(const FGMADAWeatherState& State)
{
	if (!HasAuthority() || !State.bValid)
	{
		return false;
	}
	Environment = State;
	return true;
}

void AGMADARegionalState::OnRep_Environment()
{
}
