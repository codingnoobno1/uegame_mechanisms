#pragma once

#include "CoreMinimal.h"
#include "GMADATypes.h"
#include "UObject/Interface.h"
#include "GMADATraversalProbe.generated.h"

UINTERFACE(MinimalAPI)
class UGMADATraversalProbe : public UInterface
{
	GENERATED_BODY()
};

/** Game-side road and floor adapters implement this. The default admits nothing. */
class GMADAWORLDCORE_API IGMADATraversalProbe
{
	GENERATED_BODY()

public:
	virtual FGMADATraversalQuery QuerySurface(FName FeatureId, const FTransform& Pose) const;
};
