#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricityFeatureRegistry.h"
#include "TricityWorldRegistrySubsystem.generated.h"

/** Resolves stable feature identity for one world. Actor labels and cell indices are not records. */
UCLASS()
class TRICITYWORLDRUNTIME_API UTricityWorldRegistrySubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;

	bool RegisterFeature(FName FeatureId, ETricityFeatureKind Kind, FName OwnerId, FName& OutRejection);
	bool ResolveFeature(FName FeatureId, FTricityFeatureRecord& OutRecord) const;
	const FTricityFeatureRegistry& GetRegistry() const { return Registry; }

private:
	FTricityFeatureRegistry Registry;
};
