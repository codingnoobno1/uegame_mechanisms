#include "TricityTaxiStopComponent.h"

FText UTricityTaxiStopComponent::GetResolvedDisplayName() const
{
	if (!DisplayName.IsEmpty()) return DisplayName;
	if (!StopId.IsNone()) return FText::FromName(StopId);
	const AActor* Owner = GetOwner();
	return Owner ? FText::FromString(Owner->GetName()) : FText::FromString(TEXT("Taxi stop"));
}
