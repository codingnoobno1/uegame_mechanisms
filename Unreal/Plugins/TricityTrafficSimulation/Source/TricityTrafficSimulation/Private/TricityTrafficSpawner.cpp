#include "TricityTrafficSpawner.h"
#include "TricityTrafficAgentComponent.h"
#include "TricityTrafficSimulationSubsystem.h"
#include "TricityTrafficVehicleInterface.h"
#include "TricityTrafficVehicleProfile.h"
#include "TricityMobilitySubsystem.h"
#include "TricityMobilityTypes.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "GMADASpawnSafetySubsystem.h"
#include "TimerManager.h"

ATricityTrafficSpawner::ATricityTrafficSpawner()
{
    PrimaryActorTick.bCanEverTick = false;
}

void ATricityTrafficSpawner::BeginPlay()
{
    Super::BeginPlay();
    if (HasAuthority() && bAutoStart) StartSpawning();
}

void ATricityTrafficSpawner::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    StopSpawning();
    for (AActor* Vehicle : ActiveVehicles)
    {
        if (UTricityTrafficAgentComponent* Agent = IsValid(Vehicle) ? Vehicle->FindComponentByClass<UTricityTrafficAgentComponent>() : nullptr)
            Agent->DeactivateAgent();
    }
    ActiveVehicles.Reset();
    for (TPair<UClass*, TArray<TObjectPtr<AActor>>>& Entry : Pool)
        for (AActor* Pooled : Entry.Value)
            if (IsValid(Pooled)) Pooled->Destroy();
    Pool.Reset();
    Super::EndPlay(EndPlayReason);
}

void ATricityTrafficSpawner::StartSpawning()
{
    if (!HasAuthority() || !GetWorld()) return;
    bRuntimeSpawningEnabled = true;
    GetWorldTimerManager().ClearTimer(SpawnTimer);
    GetWorldTimerManager().SetTimer(SpawnTimer, this, &ATricityTrafficSpawner::HandleSpawnTimer, FMath::Max(0.1f, SpawnIntervalSeconds), true);
}

void ATricityTrafficSpawner::HandleSpawnTimer()
{
    if (bRecycleCompletedRoutes)
    {
        TArray<TObjectPtr<AActor>> ToRecycle;
        for (AActor* Vehicle : ActiveVehicles)
        {
            if (UTricityTrafficAgentComponent* Agent = IsValid(Vehicle) ? Vehicle->FindComponentByClass<UTricityTrafficAgentComponent>() : nullptr)
                if (Agent->State == ETricityTrafficAgentState::Despawning || Agent->State == ETricityTrafficAgentState::Recovering)
                    ToRecycle.Add(Vehicle);
        }
        for (AActor* Vehicle : ToRecycle) ReturnVehicleToPool(Vehicle);
    }
    TrySpawnOne();
}

void ATricityTrafficSpawner::StopSpawning()
{
    bRuntimeSpawningEnabled = false;
    if (GetWorld()) GetWorldTimerManager().ClearTimer(SpawnTimer);
}

void ATricityTrafficSpawner::ConfigureRuntimeSpawning(bool bEnabled, float NewSpawnIntervalSeconds, int32 NewLocalVehicleLimit)
{
    SpawnIntervalSeconds = FMath::Max(0.1f, NewSpawnIntervalSeconds);
    LocalVehicleLimit = FMath::Max(0, NewLocalVehicleLimit);
    if (bEnabled) StartSpawning(); else StopSpawning();
}

void ATricityTrafficSpawner::ConfigureRuntimeBehavior(bool bInFollowLeader, bool bInRespectSignals, float SpeedLimitMultiplier, float HeadwayMultiplier)
{
    bFollowLeader = bInFollowLeader;
    bRespectSignals = bInRespectSignals;
    RuntimeSpeedLimitMultiplier = FMath::Clamp(SpeedLimitMultiplier, 0.1f, 1.5f);
    RuntimeHeadwayMultiplier = FMath::Clamp(HeadwayMultiplier, 0.25f, 3.0f);
    for (AActor* Vehicle : ActiveVehicles)
        if (IsValid(Vehicle))
            if (UTricityTrafficAgentComponent* Agent = Vehicle->FindComponentByClass<UTricityTrafficAgentComponent>())
                Agent->ConfigureBehavior(bFollowLeader, bRespectSignals, RuntimeSpeedLimitMultiplier, RuntimeHeadwayMultiplier);
}

UTricityTrafficVehicleProfile* ATricityTrafficSpawner::SelectProfile() const
{
    float Total = 0.0f;
    for (const UTricityTrafficVehicleProfile* P : Profiles) if (IsValid(P) && P->ValidateProfile().IsEmpty()) Total += P->SpawnWeight;
    if (Total <= 0.0f) return nullptr;
    float Pick = FMath::FRandRange(0.0f, Total);
    for (UTricityTrafficVehicleProfile* P : Profiles)
    {
        if (!IsValid(P) || !P->ValidateProfile().IsEmpty()) continue;
        Pick -= P->SpawnWeight;
        if (Pick <= 0.0f) return P;
    }
    return nullptr;
}

bool ATricityTrafficSpawner::IsSpawnPointClear(const FTricityTrafficSpawnPoint& Point) const
{
    const float RadiusSq = FMath::Square(Point.MinimumClearanceM * 100.0f);
    for (const AActor* Vehicle : ActiveVehicles)
        if (IsValid(Vehicle) && FVector::DistSquared(Vehicle->GetActorLocation(), Point.Transform.GetLocation()) < RadiusSq) return false;
    return true;
}

AActor* ATricityTrafficSpawner::AcquireVehicle(UTricityTrafficVehicleProfile* Profile, const FTransform& Transform)
{
    UClass* Class = Profile ? Profile->ActorClass.LoadSynchronous() : nullptr;
    if (!Class) return nullptr;
    TArray<TObjectPtr<AActor>>& ClassPool = Pool.FindOrAdd(Class);
    while (!ClassPool.IsEmpty())
    {
        AActor* Reused = ClassPool.Pop();
        if (!IsValid(Reused)) continue;
        Reused->SetActorTransform(Transform, false, nullptr, ETeleportType::TeleportPhysics);
        Reused->SetActorHiddenInGame(false); Reused->SetActorEnableCollision(true); Reused->SetActorTickEnabled(true);
        if (Reused->GetClass()->ImplementsInterface(UTricityTrafficVehicleInterface::StaticClass())) ITricityTrafficVehicleInterface::Execute_PrepareForTrafficPool(Reused, false);
        return Reused;
    }
    UWorld* World = GetWorld();
    return World ? World->SpawnActorDeferred<AActor>(Class, Transform, this, nullptr, ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding) : nullptr;
}

AActor* ATricityTrafficSpawner::TrySpawnOne()
{
    ActiveVehicles.RemoveAll([](const TObjectPtr<AActor>& A) { return !IsValid(A); });
    UTricityTrafficSimulationSubsystem* Sim = GetWorld() ? GetWorld()->GetSubsystem<UTricityTrafficSimulationSubsystem>() : nullptr;
    if (!HasAuthority() || !bRuntimeSpawningEnabled || !Sim || !Sim->IsTrafficEnabled() || ActiveVehicles.Num() >= LocalVehicleLimit || SpawnPoints.IsEmpty()) return nullptr;
    const FTricityTrafficDensitySettings Density = Sim->GetDensitySettings();
    if (Sim->GetActiveAgentCount() >= Density.MaximumActiveVehicles) return nullptr;
    UTricityTrafficVehicleProfile* Profile = SelectProfile();
    if (!Profile) return nullptr;
    TArray<int32> Candidates;
    UWorld* World = GetWorld();
    UTricityMobilitySubsystem* Mobility = World ? World->GetSubsystem<UTricityMobilitySubsystem>() : nullptr;
    const UGMADASpawnSafetySubsystem* SpawnSafety = World ? World->GetSubsystem<UGMADASpawnSafetySubsystem>() : nullptr;
    if (!Mobility) return nullptr;
    for (int32 I = 0; I < SpawnPoints.Num(); ++I)
    {
        FTricityLaneRecord EntryLane;
        const FTricityTrafficSpawnPoint& Candidate = SpawnPoints[I];
        const bool bSubmergedSpawn = SpawnSafety && SpawnSafety->IsPointBelowTaggedWaterSurface(Candidate.Transform.GetLocation());
        if (Candidate.bEnabled && !Candidate.EntryLaneId.IsNone() && Mobility->FindLane(Candidate.EntryLaneId, EntryLane) && IsSpawnPointClear(Candidate) && !bSubmergedSpawn)
            Candidates.Add(I);
    }
    if (Candidates.IsEmpty()) return nullptr;
    const FTricityTrafficSpawnPoint& Point = SpawnPoints[Candidates[FMath::RandHelper(Candidates.Num())]];
    TArray<FName> Route;
    if (!Point.DestinationLaneId.IsNone())
    {
        Route = Mobility->FindRoute(Point.EntryLaneId, Point.DestinationLaneId, ETricityLaneUse::GeneralTraffic).LaneIds;
        if (Route.IsEmpty()) return nullptr;
    }
    else Route.Add(Point.EntryLaneId);

    // Validate the complete routed centerline at 5 m intervals so a spawn on land cannot
    // immediately follow a lane whose geometry cuts through the lake surface.
    if (SpawnSafety)
    {
        for (const FName LaneId : Route)
        {
            FTricityLaneRecord Lane;
            if (!Mobility->FindLane(LaneId, Lane)) continue;
            for (int32 PointIndex = 0; PointIndex < Lane.CenterlineCm.Num(); ++PointIndex)
            {
                const FVector& Current = Lane.CenterlineCm[PointIndex];
                if (SpawnSafety->IsPointBelowTaggedWaterSurface(Current)) return nullptr;
                if (PointIndex == 0) continue;
                const FVector& Previous = Lane.CenterlineCm[PointIndex - 1];
                const int32 Substeps = FMath::Max(1, FMath::CeilToInt(FVector::Dist2D(Previous, Current) / 500.0f));
                for (int32 Step = 1; Step < Substeps; ++Step)
                {
                    const FVector Sample = FMath::Lerp(Previous, Current, static_cast<float>(Step) / Substeps);
                    if (SpawnSafety->IsPointBelowTaggedWaterSurface(Sample)) return nullptr;
                }
            }
        }
    }

    AActor* Vehicle = AcquireVehicle(Profile, Point.Transform);
    if (!Vehicle) return nullptr;
    if (!Vehicle->HasActorBegunPlay()) Vehicle->FinishSpawning(Point.Transform);
    if (!IsValid(Vehicle)) return nullptr;
    if (!Vehicle->GetClass()->ImplementsInterface(UTricityTrafficVehicleInterface::StaticClass()) &&
        !Vehicle->FindComponentByClass<UChaosWheeledVehicleMovementComponent>())
    {
        Vehicle->Destroy();
        return nullptr;
    }
    UTricityTrafficAgentComponent* Agent = Vehicle->FindComponentByClass<UTricityTrafficAgentComponent>();
    if (!Agent) { Agent = NewObject<UTricityTrafficAgentComponent>(Vehicle); Vehicle->AddInstanceComponent(Agent); Agent->RegisterComponent(); }
    Agent->Profile = Profile;
    Agent->ConfigureBehavior(bFollowLeader, bRespectSignals, RuntimeSpeedLimitMultiplier, RuntimeHeadwayMultiplier);
    Agent->SetRoute(Route);
    Agent->ActivateAgent();
    ActiveVehicles.Add(Vehicle);
    return Vehicle;
}

void ATricityTrafficSpawner::ReturnVehicleToPool(AActor* Vehicle)
{
    if (!IsValid(Vehicle)) return;
    if (UTricityTrafficAgentComponent* Agent = Vehicle->FindComponentByClass<UTricityTrafficAgentComponent>()) Agent->DeactivateAgent();
    if (Vehicle->GetClass()->ImplementsInterface(UTricityTrafficVehicleInterface::StaticClass())) ITricityTrafficVehicleInterface::Execute_PrepareForTrafficPool(Vehicle, true);
    Vehicle->SetActorHiddenInGame(true); Vehicle->SetActorEnableCollision(false); Vehicle->SetActorTickEnabled(false);
    ActiveVehicles.Remove(Vehicle);
    Pool.FindOrAdd(Vehicle->GetClass()).Add(Vehicle);
}
