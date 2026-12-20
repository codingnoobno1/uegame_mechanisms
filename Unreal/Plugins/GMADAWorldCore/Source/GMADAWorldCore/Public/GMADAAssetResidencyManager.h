#pragma once

#include "CoreMinimal.h"
#include "GMADATypes.h"
#include "GMADAAssetResidencyManager.generated.h"

/** World-owned bundle leases. The skeleton does not call the asset manager. */
UCLASS()
class GMADAWORLDCORE_API UGMADAAssetResidencyManager : public UObject
{
	GENERATED_BODY()

public:
	bool AcquireBundle(const FGMADAAssetRequest& Request, FName& OutRejection);
	void Release(FName Key);
};
