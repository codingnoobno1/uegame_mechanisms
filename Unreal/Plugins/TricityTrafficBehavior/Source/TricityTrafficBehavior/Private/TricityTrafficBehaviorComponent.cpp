#include "TricityTrafficBehaviorComponent.h"
#include "TricityTrafficBehaviorSubsystem.h"
#include "TricityTrafficBehaviorPolicy.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"

UTricityTrafficBehaviorComponent::UTricityTrafficBehaviorComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

void UTricityTrafficBehaviorComponent::BeginPlay()
{
    Super::BeginPlay();
    if (UWorld* World = GetWorld())
        if (UTricityTrafficBehaviorSubsystem* Behavior = World->GetSubsystem<UTricityTrafficBehaviorSubsystem>())
            Behavior->RegisterViewComponent(this);
}

bool UTricityTrafficBehaviorComponent::GetViewOriginAndForward(FVector& OutOrigin, FVector& OutForward) const
{
    const APawn* Pawn = Cast<APawn>(GetOwner());
    if (!Pawn) return false;
    if (bUseCameraManagerView)
    {
        if (const APlayerController* PC = Cast<APlayerController>(Pawn->GetController()))
        {
            if (const APlayerCameraManager* CM = PC->PlayerCameraManager)
            {
                OutOrigin = CM->GetCameraLocation();
                OutForward = CM->GetCameraRotation().Vector();
                return true;
            }
        }
    }
    OutOrigin = Pawn->GetActorLocation() + FVector(0.0f, 0.0f, 80.0f);
    OutForward = Pawn->GetActorForwardVector();
    return true;
}

bool UTricityTrafficBehaviorComponent::IsVehicleInPlayerView(AActor* Vehicle) const
{
    if (!IsValid(Vehicle)) return false;
    FVector Origin, Forward;
    if (!GetViewOriginAndForward(Origin, Forward)) return false;
    return TricityTrafficBehaviorIsActorInView(Origin, Forward, Vehicle->GetActorLocation(), ViewMaxDistanceM, ViewHalfAngleDegrees);
}