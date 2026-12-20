#pragma once

#include "CoreMinimal.h"
#include "TricityResidencyTypes.h"

/** In-memory stable-id registry. Instances do not share records. Cell indices and actor labels are rejected. */
class TRICITYWORLDRUNTIME_API FTricityFeatureRegistry
{
public:
	static bool IsAcceptableId(FName FeatureId, FName& OutRejection);

	bool Register(const FTricityFeatureRecord& Record, FName& OutRejection);
	bool Resolve(FName FeatureId, FTricityFeatureRecord& OutRecord) const;
	void Reset();
	int32 Num() const { return Records.Num(); }

private:
	TMap<FName, FTricityFeatureRecord> Records;
};
