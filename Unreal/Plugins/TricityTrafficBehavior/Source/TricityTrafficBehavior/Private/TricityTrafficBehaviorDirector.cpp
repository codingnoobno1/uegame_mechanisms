#include "TricityTrafficBehaviorDirector.h"
#include "TricityTrafficBehaviorSubsystem.h"

ATricityTrafficBehaviorDirector::ATricityTrafficBehaviorDirector()
{
    PrimaryActorTick.bCanEverTick = false;
    bReplicates = false;
}

void ATricityTrafficBehaviorDirector::BeginPlay()
{
    Super::BeginPlay();
    if (HasAuthority()) ApplyToSubsystem();
}

void ATricityTrafficBehaviorDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (UWorld* World = GetWorld())
        if (UTricityTrafficBehaviorSubsystem* Behavior = World->GetSubsystem<UTricityTrafficBehaviorSubsystem>())
            Behavior->UnregisterDirector(this);
    Super::EndPlay(EndPlayReason);
}

void ATricityTrafficBehaviorDirector::ApplyToSubsystem()
{
    if (UWorld* World = GetWorld())
        if (UTricityTrafficBehaviorSubsystem* Behavior = World->GetSubsystem<UTricityTrafficBehaviorSubsystem>())
        {
            Behavior->RegisterDirector(this);
            Behavior->ConfigureBehaviorZones(ZoneSettings);
            Behavior->SetVehicleProfiles(Profiles);
            if (!DefaultDestinationLaneId.IsNone()) Behavior->SetDefaultDestinationLaneId(DefaultDestinationLaneId);
            if (bAutoEnableOnBeginPlay) Behavior->SetBehaviorEnabled(true);
        }
}