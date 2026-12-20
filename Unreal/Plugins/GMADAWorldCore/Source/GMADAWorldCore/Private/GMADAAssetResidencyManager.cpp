#include "GMADAAssetResidencyManager.h"

bool UGMADAAssetResidencyManager::AcquireBundle(const FGMADAAssetRequest& Request, FName& OutRejection)
{
	(void)Request;
	OutRejection = TEXT("GMADA-RESIDENCY-UNBOUND");
	return false;
}

void UGMADAAssetResidencyManager::Release(FName Key)
{
	(void)Key;
}
