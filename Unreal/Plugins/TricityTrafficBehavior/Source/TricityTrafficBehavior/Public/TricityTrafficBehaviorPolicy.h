#pragma once

#include "TricityTrafficBehaviorTypes.h"

/** Camera cone view test (world space). */
TRICITYTRAFFICBEHAVIOR_API bool TricityTrafficBehaviorIsActorInView(
    const FVector& CameraLocation,
    const FVector& CameraForward,
    const FVector& TargetLocation,
    float MaxDistanceM,
    float HalfAngleDegrees);