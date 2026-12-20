#include "TricityWorldRegistrySubsystem.h"

#include "Engine/World.h"

bool UTricityWorldRegistrySubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

bool UTricityWorldRegistrySubsystem::RegisterFeature(FName FeatureId, ETricityFeatureKind Kind, FName OwnerId, FName& OutRejection)
{
	FTricityFeatureRecord Record;
	Record.FeatureId = FeatureId;
	Record.Kind = Kind;
	Record.OwnerId = OwnerId;
	return Registry.Register(Record, OutRejection);
}

bool UTricityWorldRegistrySubsystem::ResolveFeature(FName FeatureId, FTricityFeatureRecord& OutRecord) const
{
	return Registry.Resolve(FeatureId, OutRecord);
}
