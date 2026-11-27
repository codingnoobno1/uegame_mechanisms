#include "LiftDoor.h"

ALiftDoor::ALiftDoor()
{
    PrimaryActorTick.bCanEverTick = true;

    LeftPanel = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LeftPanel"));
    RootComponent = LeftPanel;

    RightPanel = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RightPanel"));
    RightPanel->SetupAttachment(LeftPanel);

    DoorAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("DoorAudio"));
    DoorAudio->SetupAttachment(LeftPanel);
    DoorAudio->bAutoActivate = false;
}

void ALiftDoor::BeginPlay()
{
    Super::BeginPlay();
    LeftClosed  = LeftPanel->GetRelativeLocation();
    RightClosed = RightPanel->GetRelativeLocation();

    // Door's own X axis, expressed in the space LeftPanel's relative location
    // lives in (its parent's space, or world space if unattached). Sliding
    // along this instead of world X keeps rotated doors working.
    LeftSlideAxis = LeftPanel->GetRelativeRotation().RotateVector(FVector::XAxisVector);

    // RightPanel's offset is in LeftPanel's local space, which is scaled.
    const float ScaleX = LeftPanel->GetRelativeScale3D().X;
    RootScaleX = FMath::IsNearlyZero(ScaleX) ? 1.0f : ScaleX;
}

void ALiftDoor::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);

    if (!bMoving) return;

    float Dir = (TargetAlpha > Alpha) ? 1.0f : -1.0f;
    Alpha = FMath::Clamp(Alpha + Dir * DeltaTime / SlideTime, 0.0f, 1.0f);
    UpdatePanels(Alpha);

    if (FMath::IsNearlyEqual(Alpha, TargetAlpha, 0.01f))
    {
        Alpha = TargetAlpha;
        bMoving = false;
        if (Alpha >= 1.0f) OnDoorFullyOpen.Broadcast();
        else               OnDoorFullyClosed.Broadcast();
    }
}

void ALiftDoor::OpenDoor()
{
    // Already open: still report it, so callers waiting on the event don't stall
    if (Alpha >= 1.0f && !bMoving)
    {
        OnDoorFullyOpen.Broadcast();
        return;
    }
    TargetAlpha = 1.0f;
    bMoving = true;
    DoorAudio->Play();
}

void ALiftDoor::CloseDoor()
{
    // Already shut: still report it. ALiftCabin waits for this event before it
    // starts travelling, so returning silently left the lift stuck forever.
    if (Alpha <= 0.0f && !bMoving)
    {
        OnDoorFullyClosed.Broadcast();
        return;
    }
    TargetAlpha = 0.0f;
    bMoving = true;
    DoorAudio->Play();
}

void ALiftDoor::UpdatePanels(float A)
{
    // Left panel slides -X, right panel slides +X (in the door's own space).
    //
    // LeftPanel is the root and RightPanel is attached to it, so moving the
    // left panel drags the right one along. RightPanel must therefore move
    // twice the distance relative to LeftPanel to end up +SlideDistance in
    // the world. (Previously the two cancelled out and it never moved.)
    const float D = SlideDistance * A;
    LeftPanel->SetRelativeLocation(LeftClosed - LeftSlideAxis * D);
    RightPanel->SetRelativeLocation(RightClosed + FVector(2.0f * D / RootScaleX, 0.0f, 0.0f));
}
