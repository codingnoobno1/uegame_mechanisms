#include "GMADATraversalProbe.h"

FGMADATraversalQuery IGMADATraversalProbe::QuerySurface(FName FeatureId, const FTransform& Pose) const
{
	(void)FeatureId;
	(void)Pose;
	return FGMADATraversalQuery();
}
