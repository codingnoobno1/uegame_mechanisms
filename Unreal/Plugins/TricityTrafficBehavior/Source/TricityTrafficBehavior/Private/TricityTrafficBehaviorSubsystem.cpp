#include "TricityTrafficBehaviorSubsystem.h"
#include "TricityTrafficBehaviorComponent.h"
#include "TricityTrafficBehaviorDirector.h"
#include "TricityTrafficBehaviorPolicy.h"
#include "TricityTrafficAgentComponent.h"
#include "TricityTrafficSimulationSubsystem.h"
#include "TricityTrafficVehicleInterface.h"
#include "TricityTrafficVehicleProfile.h"
#include "TricityMobilitySubsystem.h"
#include "TricityMobilityTypes.h"
#include "TricityJunctionTrafficController.h"
#include "TricitySignalPlan.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameStateBase.h"
#include "Kismet/GameplayStatics.h"

namespace
{
    float LaneLengthM(const FTricityLaneRecord& Lane)
    {
        float LengthCm = 0.0f;
        for (int32 I = 1; I < Lane.CenterlineCm.Num(); ++I)
            LengthCm += FVector::Distance(Lane.CenterlineCm[I - 1], Lane.CenterlineCm[I]);
        return LengthCm / 100.0f;
    }

    bool ProjectOntoLane(const FTricityLaneRecord& Lane, const FVector& WorldCm, float& OutDistanceAlongM, FVector& OutLocation, FVector& OutTangent)
    {
        OutTangent = FVector::ForwardVector;
        if (Lane.CenterlineCm.Num() < 2) return false;
        float BestSq = TNumericLimits<float>::Max();
        float BestAlongCm = 0.0f;
        float AccCm = 0.0f;
        for (int32 I = 1; I < Lane.CenterlineCm.Num(); ++I)
        {
            const FVector A = Lane.CenterlineCm[I - 1];
            const FVector B = Lane.CenterlineCm[I];
            const FVector Closest = FMath::ClosestPointOnSegment(WorldCm, A, B);
            const float D2 = FVector::DistSquared(WorldCm, Closest);
            const float SegLen = FVector::Distance(A, B);
            if (D2 < BestSq)
            {
                BestSq = D2;
                const float T = SegLen > KINDA_SMALL_NUMBER ? FVector::Distance(A, Closest) / SegLen : 0.0f;
                BestAlongCm = AccCm + T * SegLen;
                OutLocation = Closest;
                OutTangent = (B - A).GetSafeNormal();
            }
            AccCm += SegLen;
        }
        OutDistanceAlongM = BestAlongCm / 100.0f;
        return BestSq < FMath::Square(8000.0f);
    }

    TArray<FName> BuildWanderingRoute(UTricityMobilitySubsystem* Mobility, FName StartLane, int32 MaxHops)
    {
        TArray<FName> Route;
        if (!Mobility || StartLane.IsNone() || MaxHops <= 0) return Route;
        FName Current = StartLane;
        TSet<FName> Visited;
        for (int32 Hop = 0; Hop < MaxHops; ++Hop)
        {
            Route.Add(Current);
            Visited.Add(Current);
            FTricityLaneRecord Lane;
            if (!Mobility->FindLane(Current, Lane) || Lane.Successors.IsEmpty()) break;
            TArray<FTricityLaneLink> Candidates;
            for (const FTricityLaneLink& Link : Lane.Successors)
                if (!Visited.Contains(Link.TargetLaneId)) Candidates.Add(Link);
            if (Candidates.IsEmpty()) break;
            Current = Candidates[FMath::RandHelper(Candidates.Num())].TargetLaneId;
        }
        return Route;
    }
}

void UTricityTrafficBehaviorSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    NextEphemeralId = 1;
}

void UTricityTrafficBehaviorSubsystem::Deinitialize()
{
    for (const FInternalRecord& Record : Records)
        if (AActor* Vehicle = Record.Vehicle.Get())
            if (UTricityTrafficAgentComponent* Agent = Record.Agent.Get())
                Agent->DeactivateAgent();
    Records.Reset();
    VehicleToEphemeralId.Reset();
    for (TPair<UClass*, TArray<TObjectPtr<AActor>>>& Entry : VehiclePool)
        for (AActor* Pooled : Entry.Value)
            if (IsValid(Pooled)) Pooled->Destroy();
    VehiclePool.Reset();
    Super::Deinitialize();
}

TStatId UTricityTrafficBehaviorSubsystem::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(UTricityTrafficBehaviorSubsystem, STATGROUP_Tickables);
}

bool UTricityTrafficBehaviorSubsystem::IsTickable() const
{
    return bBehaviorEnabled && GetWorld() && !GetWorld()->IsNetMode(NM_Client);
}

float UTricityTrafficBehaviorSubsystem::GetWorldTimeSeconds() const
{
    const UWorld* World = GetWorld();
    if (!World) return 0.0f;
    if (const AGameStateBase* GS = World->GetGameState()) return GS->GetServerWorldTimeSeconds();
    return World->GetTimeSeconds();
}

AActor* UTricityTrafficBehaviorSubsystem::ResolveFocusActor() const
{
    if (SimulationFocus.IsValid()) return SimulationFocus.Get();
    if (const UWorld* World = GetWorld())
        if (const APlayerController* PC = World->GetFirstPlayerController()) return PC->GetPawn();
    return nullptr;
}

void UTricityTrafficBehaviorSubsystem::SetBehaviorEnabled(bool bEnabled)
{
    bBehaviorEnabled = bEnabled;
    if (UTricityTrafficSimulationSubsystem* Sim = GetWorld() ? GetWorld()->GetSubsystem<UTricityTrafficSimulationSubsystem>() : nullptr)
        if (!bEnabled) Sim->SetTrafficEnabled(false);
        else Sim->SetTrafficEnabled(true);
}

void UTricityTrafficBehaviorSubsystem::ConfigureBehaviorZones(const FTricityTrafficBehaviorZoneSettings& NewSettings)
{
    ZoneSettings = NewSettings;
    ZoneSettings.SpawnMinRadiusM = FMath::Max(10.0f, ZoneSettings.SpawnMinRadiusM);
    ZoneSettings.SpawnMaxRadiusM = FMath::Max(ZoneSettings.SpawnMinRadiusM + 10.0f, ZoneSettings.SpawnMaxRadiusM);
    ZoneSettings.RetentionRadiusM = FMath::Max(ZoneSettings.SpawnMaxRadiusM, ZoneSettings.RetentionRadiusM);
    ZoneSettings.DespawnRadiusM = FMath::Max(ZoneSettings.RetentionRadiusM + 10.0f, ZoneSettings.DespawnRadiusM);
}

void UTricityTrafficBehaviorSubsystem::SetVehicleProfiles(const TArray<UTricityTrafficVehicleProfile*>& Profiles)
{
    VehicleProfiles.Reset();
    for (UTricityTrafficVehicleProfile* Profile : Profiles)
        if (IsValid(Profile)) VehicleProfiles.Add(Profile);
}

void UTricityTrafficBehaviorSubsystem::SetDefaultDestinationLaneId(FName LaneId)
{
    DefaultDestinationLaneId = LaneId;
}

void UTricityTrafficBehaviorSubsystem::SetSimulationFocusActor(AActor* FocusActor)
{
    SimulationFocus = FocusActor;
    if (UTricityTrafficSimulationSubsystem* Sim = GetWorld() ? GetWorld()->GetSubsystem<UTricityTrafficSimulationSubsystem>() : nullptr)
        Sim->SetSimulationFocus(FocusActor);
}

void UTricityTrafficBehaviorSubsystem::RegisterViewComponent(UTricityTrafficBehaviorComponent* Component)
{
    ViewComponent = Component;
}

void UTricityTrafficBehaviorSubsystem::RegisterDirector(ATricityTrafficBehaviorDirector* Director)
{
    ActiveDirector = Director;
}

void UTricityTrafficBehaviorSubsystem::UnregisterDirector(ATricityTrafficBehaviorDirector* Director)
{
    if (ActiveDirector.Get() == Director) ActiveDirector = nullptr;
}

int32 UTricityTrafficBehaviorSubsystem::GetActiveEphemeralCount() const
{
    return Records.Num();
}

TArray<FTricityTrafficEphemeralVehicleRecord> UTricityTrafficBehaviorSubsystem::GetTrackedVehicles() const
{
    TArray<FTricityTrafficEphemeralVehicleRecord> Out;
    const float WorldTime = GetWorldTimeSeconds();
    for (const FInternalRecord& Record : Records)
    {
        if (!Record.Vehicle.IsValid()) continue;
        FTricityTrafficEphemeralVehicleRecord Public;
        Public.EphemeralId = Record.EphemeralId;
        Public.Vehicle = Record.Vehicle.Get();
        Public.Agent = Record.Agent.Get();
        Public.SpawnWorldTime = Record.SpawnWorldTime;
        Public.LastSeenWorldTime = Record.LastSeenWorldTime;
        Public.bPinned = Record.bPinned;
        Public.DistanceToFocusM = ResolveFocusActor() ? FVector::Dist(ResolveFocusActor()->GetActorLocation(), Record.Vehicle->GetActorLocation()) / 100.0f : 0.0f;
        Public.DistanceTier = TricityTrafficBehaviorClassifyDistanceTier(Public.DistanceToFocusM, ZoneSettings.RetentionRadiusM, ZoneSettings.DespawnRadiusM);
        FVector Origin, Forward;
        bool bView = false;
        if (ViewComponent.IsValid()) bView = ViewComponent->IsVehicleInPlayerView(Record.Vehicle.Get());
        else if (AActor* Focus = ResolveFocusActor())
        {
            Origin = Focus->GetActorLocation() + FVector(0.0f, 0.0f, 80.0f);
            Forward = Focus->GetActorForwardVector();
            bView = TricityTrafficBehaviorIsActorInView(Origin, Forward, Record.Vehicle->GetActorLocation(), ZoneSettings.ViewMaxDistanceM, ZoneSettings.ViewHalfAngleDegrees);
        }
        Public.bInPlayerView = bView;
        (void)WorldTime;
        Out.Add(Public);
    }
    return Out;
}

bool UTricityTrafficBehaviorSubsystem::IsEphemeralActor(AActor* Vehicle) const
{
    return Vehicle && VehicleToEphemeralId.Contains(Vehicle);
}

int32 UTricityTrafficBehaviorSubsystem::FindRecordIndexByVehicle(AActor* Vehicle) const
{
    const int32* Id = VehicleToEphemeralId.Find(Vehicle);
    if (!Id) return INDEX_NONE;
    for (int32 I = 0; I < Records.Num(); ++I)
        if (Records[I].EphemeralId == *Id) return I;
    return INDEX_NONE;
}

bool UTricityTrafficBehaviorSubsystem::PinVehicle(AActor* Vehicle)
{
    const int32 Index = FindRecordIndexByVehicle(Vehicle);
    if (Index == INDEX_NONE) return false;
    Records[Index].bPinned = true;
    return true;
}

bool UTricityTrafficBehaviorSubsystem::UnpinVehicle(AActor* Vehicle)
{
    const int32 Index = FindRecordIndexByVehicle(Vehicle);
    if (Index == INDEX_NONE) return false;
    Records[Index].bPinned = false;
    return true;
}

void UTricityTrafficBehaviorSubsystem::RebuildSignalIndex()
{
    LaneSignalControllers.Reset();
    UWorld* World = GetWorld();
    if (!World) return;
    TArray<AActor*> Controllers;
    UGameplayStatics::GetAllActorsOfClass(World, ATricityJunctionTrafficController::StaticClass(), Controllers);
    for (AActor* Actor : Controllers)
    {
        ATricityJunctionTrafficController* Controller = Cast<ATricityJunctionTrafficController>(Actor);
        if (!IsValid(Controller) || !Controller->SignalPlan) continue;
        for (const FTricitySignalPhase& Phase : Controller->SignalPlan->Phases)
            for (FName LaneId : Phase.ServedIncomingLaneIds)
                if (!LaneId.IsNone()) LaneSignalControllers.Add(LaneId, Controller);
    }
    bSignalIndexBuilt = true;
}

void UTricityTrafficBehaviorSubsystem::BindSignalController(UTricityTrafficAgentComponent* Agent, FName IncomingLaneId)
{
    if (!Agent || IncomingLaneId.IsNone()) return;
    if (!bSignalIndexBuilt) RebuildSignalIndex();
    if (const TWeakObjectPtr<ATricityJunctionTrafficController>* Found = LaneSignalControllers.Find(IncomingLaneId))
        if (Found->IsValid()) Agent->SignalController = Found->Get();
}

void UTricityTrafficBehaviorSubsystem::ApplyBehaviorToAgent(UTricityTrafficAgentComponent* Agent) const
{
    if (!Agent) return;
    Agent->ConfigureBehavior(ZoneSettings.bFollowLeader, ZoneSettings.bRespectSignals, ZoneSettings.SpeedLimitMultiplier, ZoneSettings.HeadwayMultiplier);
}

void UTricityTrafficBehaviorSubsystem::UpdateRetentionAndView(float WorldTime)
{
    AActor* Focus = ResolveFocusActor();
    FVector ViewOrigin = FVector::ZeroVector;
    FVector ViewForward = FVector::ForwardVector;
    bool bHasView = false;
    if (ViewComponent.IsValid()) bHasView = ViewComponent->GetViewOriginAndForward(ViewOrigin, ViewForward);
    else if (Focus)
    {
        ViewOrigin = Focus->GetActorLocation() + FVector(0.0f, 0.0f, 80.0f);
        ViewForward = Focus->GetActorForwardVector();
        bHasView = true;
    }

    for (FInternalRecord& Record : Records)
    {
        if (!Record.Vehicle.IsValid()) continue;
        const FVector Loc = Record.Vehicle->GetActorLocation();
        const float DistM = Focus ? FVector::Dist(Focus->GetActorLocation(), Loc) / 100.0f : 0.0f;
        bool bInView = false;
        if (bHasView)
        {
            const float ViewDist = ViewComponent.IsValid() ? ViewComponent->ViewMaxDistanceM : ZoneSettings.ViewMaxDistanceM;
            const float ViewAngle = ViewComponent.IsValid() ? ViewComponent->ViewHalfAngleDegrees : ZoneSettings.ViewHalfAngleDegrees;
            bInView = TricityTrafficBehaviorIsActorInView(ViewOrigin, ViewForward, Loc, ViewDist, ViewAngle);
        }
        if (bInView || DistM <= ZoneSettings.RetentionRadiusM) Record.LastSeenWorldTime = WorldTime;
        (void)DistM;
    }
}

void UTricityTrafficBehaviorSubsystem::ReleasePooledVehicle(AActor* Vehicle)
{
    if (!IsValid(Vehicle)) return;
    if (UTricityTrafficAgentComponent* Agent = Vehicle->FindComponentByClass<UTricityTrafficAgentComponent>())
        Agent->DeactivateAgent();
    if (Vehicle->GetClass()->ImplementsInterface(UTricityTrafficVehicleInterface::StaticClass()))
        ITricityTrafficVehicleInterface::Execute_PrepareForTrafficPool(Vehicle, true);
    Vehicle->SetActorHiddenInGame(true);
    Vehicle->SetActorEnableCollision(false);
    Vehicle->SetActorTickEnabled(false);
    VehiclePool.FindOrAdd(Vehicle->GetClass()).Add(Vehicle);
}

void UTricityTrafficBehaviorSubsystem::ProcessDespawns(float WorldTime)
{
    TArray<int32> ToRemove;
    for (int32 I = 0; I < Records.Num(); ++I)
    {
        FInternalRecord& Record = Records[I];
        if (!Record.Vehicle.IsValid()) { ToRemove.Add(I); continue; }
        AActor* Vehicle = Record.Vehicle.Get();
        AActor* Focus = ResolveFocusActor();
        const float DistM = Focus ? FVector::Dist(Focus->GetActorLocation(), Vehicle->GetActorLocation()) / 100.0f : TNumericLimits<float>::Max();

        bool bInView = false;
        if (ViewComponent.IsValid()) bInView = ViewComponent->IsVehicleInPlayerView(Vehicle);
        else if (Focus)
        {
            const FVector Origin = Focus->GetActorLocation() + FVector(0.0f, 0.0f, 80.0f);
            bInView = TricityTrafficBehaviorIsActorInView(Origin, Focus->GetActorForwardVector(), Vehicle->GetActorLocation(), ZoneSettings.ViewMaxDistanceM, ZoneSettings.ViewHalfAngleDegrees);
        }

        FTricityTrafficEphemeralDespawnInput Input;
        Input.bPinned = Record.bPinned;
        Input.bInPlayerView = bInView;
        Input.DistanceToFocusM = DistM;
        Input.RetentionRadiusM = ZoneSettings.RetentionRadiusM;
        Input.DespawnRadiusM = ZoneSettings.DespawnRadiusM;
        Input.WorldTime = WorldTime;
        Input.LastSeenWorldTime = Record.LastSeenWorldTime;
        Input.ViewGraceSeconds = ZoneSettings.ViewGraceSeconds;

        if (!TricityTrafficBehaviorShouldDespawnEphemeral(Input)) continue;

        const int32 EphemeralId = Record.EphemeralId;
        ReleasePooledVehicle(Vehicle);
        VehicleToEphemeralId.Remove(Vehicle);
        OnEphemeralDespawned.Broadcast(EphemeralId, Vehicle);
        ToRemove.Add(I);
    }

    for (int32 R = ToRemove.Num() - 1; R >= 0; --R)
        Records.RemoveAt(ToRemove[R]);
}

UTricityTrafficVehicleProfile* UTricityTrafficBehaviorSubsystem::SelectProfile() const
{
    float Total = 0.0f;
    for (const UTricityTrafficVehicleProfile* P : VehicleProfiles)
        if (IsValid(P) && P->ValidateProfile().IsEmpty()) Total += P->SpawnWeight;
    if (Total <= 0.0f) return nullptr;
    float Pick = FMath::FRandRange(0.0f, Total);
    for (UTricityTrafficVehicleProfile* P : VehicleProfiles)
    {
        if (!IsValid(P) || !P->ValidateProfile().IsEmpty()) continue;
        Pick -= P->SpawnWeight;
        if (Pick <= 0.0f) return P;
    }
    return nullptr;
}

bool UTricityTrafficBehaviorSubsystem::IsLaneSpawnClear(FName LaneId, float DistanceAlongLaneM, float ClearanceM) const
{
    const UTricityTrafficSimulationSubsystem* Sim = GetWorld() ? GetWorld()->GetSubsystem<UTricityTrafficSimulationSubsystem>() : nullptr;
    if (!Sim) return true;
    const TArray<FTricityTrafficAgentSnapshot> Agents = Sim->GetLaneAgents(LaneId);
    for (const FTricityTrafficAgentSnapshot& S : Agents)
        if (FMath::Abs(S.DistanceAlongLaneM - DistanceAlongLaneM) < ClearanceM) return false;
    return true;
}

AActor* UTricityTrafficBehaviorSubsystem::AcquirePooledVehicle(UTricityTrafficVehicleProfile* Profile, const FTransform& Transform)
{
    UClass* Class = Profile ? Profile->ActorClass.LoadSynchronous() : nullptr;
    if (!Class) return nullptr;
    TArray<TObjectPtr<AActor>>& ClassPool = VehiclePool.FindOrAdd(Class);
    while (!ClassPool.IsEmpty())
    {
        AActor* Reused = ClassPool.Pop();
        if (!IsValid(Reused)) continue;
        Reused->SetActorTransform(Transform, false, nullptr, ETeleportType::TeleportPhysics);
        Reused->SetActorHiddenInGame(false);
        Reused->SetActorEnableCollision(true);
        Reused->SetActorTickEnabled(true);
        if (Reused->GetClass()->ImplementsInterface(UTricityTrafficVehicleInterface::StaticClass()))
            ITricityTrafficVehicleInterface::Execute_PrepareForTrafficPool(Reused, false);
        return Reused;
    }
    UWorld* World = GetWorld();
    if (!World) return nullptr;
    return World->SpawnActorDeferred<AActor>(Class, Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding);
}

bool UTricityTrafficBehaviorSubsystem::TrySpawnEphemeralVehicle()
{
    UWorld* World = GetWorld();
    UTricityMobilitySubsystem* Mobility = World ? World->GetSubsystem<UTricityMobilitySubsystem>() : nullptr;
    UTricityTrafficSimulationSubsystem* Sim = World ? World->GetSubsystem<UTricityTrafficSimulationSubsystem>() : nullptr;
    AActor* Focus = ResolveFocusActor();
    if (!Mobility || !Sim || !Focus || VehicleProfiles.IsEmpty()) return false;
    if (Records.Num() >= ZoneSettings.TargetVehicleCount) return false;
    if (Sim->GetActiveAgentCount() >= Sim->GetDensitySettings().MaximumActiveVehicles) return false;

    const FVector FocusLoc = Focus->GetActorLocation();
    FTricityLaneRecord Lane;
    float DistanceAlongM = 0.0f;
    FVector LaneLoc, Tangent;
    bool bFoundLane = false;

    for (int32 Attempt = 0; Attempt < ZoneSettings.MaxSpawnAttemptsPerTick && !bFoundLane; ++Attempt)
    {
        const float Angle = FMath::FRandRange(0.0f, 2.0f * PI);
        const float RadiusM = FMath::FRandRange(ZoneSettings.SpawnMinRadiusM, ZoneSettings.SpawnMaxRadiusM);
        const FVector Sample = FocusLoc + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.0f) * RadiusM * 100.0f;
        float NearestDistM = 0.0f;
        FTricityLaneRecord Candidate;
        if (!Mobility->FindNearestLane(Sample, ETricityLaneUse::GeneralTraffic, 45.0f, Candidate, NearestDistM)) continue;
        const float DistToFocusM = FVector::Dist2D(FocusLoc, Sample) / 100.0f;
        if (!TricityTrafficBehaviorIsInAnnulus(DistToFocusM, ZoneSettings.SpawnMinRadiusM, ZoneSettings.SpawnMaxRadiusM)) continue;
        float AlongM = 0.0f;
        FVector OnLane, Tan;
        if (!ProjectOntoLane(Candidate, Sample, AlongM, OnLane, Tan)) continue;
        if (!IsLaneSpawnClear(Candidate.LaneId, AlongM, ZoneSettings.MinimumSpawnClearanceM)) continue;
        Lane = Candidate;
        DistanceAlongM = AlongM;
        LaneLoc = OnLane;
        Tangent = Tan;
        bFoundLane = true;
    }
    if (!bFoundLane) return false;

    UTricityTrafficVehicleProfile* Profile = SelectProfile();
    if (!Profile) return false;

    TArray<FName> Route;
    if (!DefaultDestinationLaneId.IsNone())
    {
        Route = Mobility->FindRoute(Lane.LaneId, DefaultDestinationLaneId, ETricityLaneUse::GeneralTraffic).LaneIds;
        if (Route.IsEmpty()) return false;
    }
    else Route = BuildWanderingRoute(Mobility, Lane.LaneId, 10);
    if (Route.IsEmpty()) return false;

    const FRotator SpawnRot = Tangent.Rotation();
    const FTransform SpawnTransform(SpawnRot, LaneLoc);
    AActor* Vehicle = AcquirePooledVehicle(Profile, SpawnTransform);
    if (!Vehicle) return false;
    if (!Vehicle->HasActorBegunPlay()) Vehicle->FinishSpawning(SpawnTransform);

    if (!Vehicle->GetClass()->ImplementsInterface(UTricityTrafficVehicleInterface::StaticClass()) &&
        !Vehicle->FindComponentByClass<UChaosWheeledVehicleMovementComponent>())
    {
        Vehicle->Destroy();
        return false;
    }

    UTricityTrafficAgentComponent* Agent = Vehicle->FindComponentByClass<UTricityTrafficAgentComponent>();
    if (!Agent)
    {
        Agent = NewObject<UTricityTrafficAgentComponent>(Vehicle);
        Vehicle->AddInstanceComponent(Agent);
        Agent->RegisterComponent();
    }
    Agent->Profile = Profile;
    ApplyBehaviorToAgent(Agent);
    Agent->SetRoute(Route, DistanceAlongM);
    BindSignalController(Agent, Lane.LaneId);
    Agent->ActivateAgent();

    const float WorldTime = GetWorldTimeSeconds();
    FInternalRecord Record;
    Record.EphemeralId = NextEphemeralId++;
    Record.Vehicle = Vehicle;
    Record.Agent = Agent;
    Record.SpawnWorldTime = WorldTime;
    Record.LastSeenWorldTime = WorldTime;
    Record.bPinned = false;
    Records.Add(Record);
    VehicleToEphemeralId.Add(Vehicle, Record.EphemeralId);
    OnEphemeralSpawned.Broadcast(Record.EphemeralId, Vehicle);
    return true;
}

void UTricityTrafficBehaviorSubsystem::TryMaintainPopulation(float DeltaTime)
{
    const float Interval = FMath::Max(0.2f, ZoneSettings.SpawnIntervalSeconds);
    // A long hitch or a stretch with no lanes would otherwise release a burst of cars at once.
    SpawnAccumulator = FMath::Min(SpawnAccumulator + DeltaTime, Interval * 2.0f);
    while (SpawnAccumulator >= Interval && Records.Num() < ZoneSettings.TargetVehicleCount)
    {
        SpawnAccumulator -= Interval;
        if (!TrySpawnEphemeralVehicle()) break;
    }
}

void UTricityTrafficBehaviorSubsystem::Tick(float DeltaTime)
{
    UWorld* World = GetWorld();
    if (!bBehaviorEnabled || !World) return;

    AActor* Focus = ResolveFocusActor();
    if (Focus)
    {
        SetSimulationFocusActor(Focus);
        if (UTricityTrafficSimulationSubsystem* Sim = World->GetSubsystem<UTricityTrafficSimulationSubsystem>())
            Sim->SetTrafficEnabled(true);
    }

    if (!bSignalIndexBuilt) RebuildSignalIndex();

    const float WorldTime = GetWorldTimeSeconds();
    Records.RemoveAll([](const FInternalRecord& R) { return !R.Vehicle.IsValid(); });
    UpdateRetentionAndView(WorldTime);
    ProcessDespawns(WorldTime);
    TryMaintainPopulation(DeltaTime);
}