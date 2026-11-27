#include "LiftCabin.h"

ALiftCabin::ALiftCabin()
{
    PrimaryActorTick.bCanEverTick = true;

    CabinMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CabinMesh"));
    RootComponent = CabinMesh;

    PassengerVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("PassengerVolume"));
    PassengerVolume->SetupAttachment(CabinMesh);
    PassengerVolume->SetBoxExtent(FVector(120.0f, 120.0f, 150.0f));

    TravelAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("TravelAudio"));
    TravelAudio->SetupAttachment(CabinMesh);
    TravelAudio->bAutoActivate = false;

    MusicAudio = CreateDefaultSubobject<UAudioComponent>(TEXT("MusicAudio"));
    MusicAudio->SetupAttachment(CabinMesh);
    MusicAudio->bAutoActivate = false;
}

void ALiftCabin::BeginPlay()
{
    Super::BeginPlay();

    FloorQueue.SetNum(FMath::Max(FloorHeights.Num(), 1));
    for (bool& b : FloorQueue) b = false;

    if (CabinDoor)
        CabinDoor->OnDoorFullyClosed.AddDynamic(this, &ALiftCabin::OnCabinDoorClosed);

    // Snap to floor 0 on start
    if (FloorHeights.IsValidIndex(0))
    {
        FVector L = GetActorLocation();
        L.Z = FloorHeights[0];
        SetActorLocation(L);
    }

    MusicAudio->Play();
}

void ALiftCabin::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);

    switch (State)
    {
    case ELiftState::Moving:
    {
        float TargetZ = FloorHeights[TargetFloor];
        FVector Loc   = GetActorLocation();
        float Dist    = FMath::Abs(TargetZ - Loc.Z);

        // Simple soft ease: slow down in the last AccelZone cm
        float SpeedMult = (Dist < AccelZone) ? (Dist / AccelZone) : 1.0f;
        SpeedMult = FMath::Max(SpeedMult, 0.15f);

        float Dir  = (TargetZ > Loc.Z) ? 1.0f : -1.0f;
        Loc.Z     += Dir * TravelSpeed * SpeedMult * DeltaTime;

        // Overshoot guard
        if ((Dir > 0 && Loc.Z >= TargetZ) || (Dir < 0 && Loc.Z <= TargetZ))
        {
            Loc.Z = TargetZ;
            SetActorLocation(Loc);
            ArriveAtFloor();
        }
        else
        {
            SetActorLocation(Loc);
        }
        break;
    }

    case ELiftState::WaitingAtFloor:
    {
        DwellTimer -= DeltaTime;
        if (DwellTimer <= 0.0f)
            CloseDoors();
        break;
    }

    default:
        break;
    }
}

void ALiftCabin::RequestFloor(int32 Floor)
{
    if (!FloorHeights.IsValidIndex(Floor)) return;

    // Already here: (re)open the doors and restart the dwell timer
    if (Floor == CurrentFloor &&
        (State == ELiftState::Idle || State == ELiftState::WaitingAtFloor))
    {
        OpenDoors();
        return;
    }

    if (FloorQueue.IsValidIndex(Floor))
        FloorQueue[Floor] = true;

    // If idle, close up and go. Leave the floor queued: OnCabinDoorClosed
    // reads the queue to pick the next target, so clearing it here meant the
    // lift found nothing to do and went straight back to Idle.
    if (State == ELiftState::Idle)
    {
        CloseDoors();
    }
}

void ALiftCabin::BeginTravel()
{
    State = ELiftState::Moving;
    TravelAudio->Play();
}

void ALiftCabin::ArriveAtFloor()
{
    CurrentFloor = TargetFloor;
    TravelAudio->Stop();
    State = ELiftState::DoorsOpening;
    OpenDoors();
}

void ALiftCabin::OpenDoors()
{
    State = ELiftState::DoorsOpening;

    if (CabinDoor)
        CabinDoor->OpenDoor();

    if (ShaftDoors.IsValidIndex(CurrentFloor) && ShaftDoors[CurrentFloor])
        ShaftDoors[CurrentFloor]->OpenDoor();

    // After a small delay assume doors open (or bind OnDoorFullyOpen delegate)
    DwellTimer = DoorOpenDwell;
    State = ELiftState::WaitingAtFloor;
}

void ALiftCabin::CloseDoors()
{
    State = ELiftState::DoorsClosing;

    if (ShaftDoors.IsValidIndex(CurrentFloor) && ShaftDoors[CurrentFloor])
        ShaftDoors[CurrentFloor]->CloseDoor();

    // OnCabinDoorClosed will trigger BeginTravel if queue has a target.
    // With no cabin door assigned nothing would ever fire it, so call it directly.
    if (CabinDoor)
        CabinDoor->CloseDoor();
    else
        OnCabinDoorClosed();
}

void ALiftCabin::OnCabinDoorClosed()
{
    // The door also broadcasts when something else closes it; only act
    // when the cabin itself asked for the doors to close.
    if (State != ELiftState::DoorsClosing) return;

    // Find next queued floor (skipping the one we're already at)
    int32 Next = -1;
    for (int32 i = 0; i < FloorQueue.Num(); i++)
    {
        if (!FloorQueue[i]) continue;
        if (i == CurrentFloor)
        {
            FloorQueue[i] = false;
            continue;
        }
        Next = i;
        break;
    }

    if (Next >= 0)
    {
        TargetFloor = Next;
        FloorQueue[Next] = false;
        BeginTravel();
    }
    else
    {
        State = ELiftState::Idle;
    }
}
