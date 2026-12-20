#include "TricityPopulationDirectorSubsystem.h"
#include "TricityAmbientNpc.h"
#include "TricityAmbientCar.h"
#include "TricityWorldPopulationSettings.h"
#include "TricityMapDataSubsystem.h"
#include "GMADASpawnSafetySubsystem.h"
#include "Algo/Sort.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"

namespace
{
    constexpr float NpcHalfHeight = 88.f;
    constexpr float SidewalkOffsetCm = 450.f;   // outside the 1.5 m car lane on the same directed road
    constexpr float StationSpacingCm = 2000.f;
    constexpr float SpawnNearCm = 2000.f;       // do not appear in a ring around the player
    constexpr float SpawnFarCm = 7000.f;
    constexpr float RemoveBeyondCm = 14000.f;   // gone, not teleported back
    constexpr float TrafficThinBeyondCm = 12000.f; // a lower density removes surplus cars only this far out
    constexpr float MaxBudgetRaise = 1.5f;
    constexpr int32 MaxNpcBudget = 150;
    constexpr int32 MaxTrafficBudget = 60;

    // World positions in the shared Tricity frame (UE cm = east*100, -north*100): Amity 82A and the Sukhna Lake shore.
    const FVector2D AmityCampus(-1209.f, -341.f);
    const FVector2D SukhnaShore(690000.f, -1125000.f);

    // Voice plan. Only lines that fit the place are used; everything else stays quiet.
    const TCHAR* CampusLines[] = {
        TEXT("/Game/Tricity_UT/Audio/Characters/Dialogue/Uni/SW_VO_Uni_Students_DSA_Attendance.SW_VO_Uni_Students_DSA_Attendance"),
        TEXT("/Game/Tricity_UT/Audio/Characters/Dialogue/Uni/SW_VO_Uni_Students_Exam_ML_DBMS.SW_VO_Uni_Students_Exam_ML_DBMS"),
        TEXT("/Game/Tricity_UT/Audio/Characters/Dialogue/Uni/SW_VO_Uni_Students_Project_HostelPG.SW_VO_Uni_Students_Project_HostelPG") };
    const TCHAR* LakeVendorLines[] = {
        TEXT("/Game/Tricity_UT/Audio/Shops/SW_VO_Market_ChaiSamosa_Call.SW_VO_Market_ChaiSamosa_Call"),
        TEXT("/Game/Tricity_UT/Audio/Shops/SW_VO_Market_StreetFood_MomosChaat.SW_VO_Market_StreetFood_MomosChaat") };

    /** Automated drive and capture runs stay free of pedestrians unless they ask for them. */
    bool PedestriansAllowed()
    {
        if (FParse::Param(FCommandLine::Get(), TEXT("NoTricityPopulation"))) return false;
        if (FParse::Param(FCommandLine::Get(), TEXT("TricityPedestriansInTests"))) return true;
        FString Spec;
        return !FParse::Value(FCommandLine::Get(), TEXT("TricityDriveTest="), Spec);
    }
}

void UTricityPopulationDirectorSubsystem::OnWorldBeginPlay(UWorld& InWorld) { Super::OnWorldBeginPlay(InWorld); InWorld.GetTimerManager().SetTimer(StartupTimer, this, &UTricityPopulationDirectorSubsystem::TryBuildPopulation, 3.0f, false); }
void UTricityPopulationDirectorSubsystem::Deinitialize() { ClearPopulation(false); DensityProviders.Reset(); Super::Deinitialize(); }
void UTricityPopulationDirectorSubsystem::ClearPopulation(bool bKeepPlayerCars)
{
    if (UWorld* W = GetWorld()) { W->GetTimerManager().ClearTimer(CrowdTimer); W->GetTimerManager().ClearTimer(VoiceTimer); W->GetTimerManager().ClearTimer(TrafficTimer); W->GetTimerManager().ClearTimer(StartupTimer); }
    TArray<TObjectPtr<AActor>> Kept;
    for (AActor* A : SpawnedActors)
    {
        if (!IsValid(A)) continue;
        const ATricityAmbientCar* Car = Cast<ATricityAmbientCar>(A);
        if (bKeepPlayerCars && Car && Car->WasClaimedByPlayer()) { Kept.Add(A); continue; }
        A->Destroy();
    }
    for (ATricityAmbientNpc* N : Npcs) if (IsValid(N)) N->Destroy();
    SpawnedActors = MoveTemp(Kept); Npcs.Reset();
    NavSpawns = GroundSpawns = NextNpcSeed = Casualties = 0; bLoggedCrowd = false; StartupAttempts = 0;
}
void UTricityPopulationDirectorSubsystem::RebuildPopulation() { ClearPopulation(true); TryBuildPopulation(); }
void UTricityPopulationDirectorSubsystem::NotifyCasualty(ATricityAmbientNpc* Npc) { if (Npcs.Remove(Npc) > 0) { ++Casualties; SpawnedActors.Add(Npc); } }

APawn* UTricityPopulationDirectorSubsystem::PlayerPawn() const
{
    const UWorld* W = GetWorld();
    const APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
    return PC ? PC->GetPawn() : nullptr;
}

ETricityCrowdZone UTricityPopulationDirectorSubsystem::ZoneAt(const FVector& Location) const
{
    const UWorld* World = GetWorld();
    if (!World) return ETricityCrowdZone::Road;
    const FTricityPopulationDensitySample Density = QueryDensity(Location);
    if (Density.bValid && !Density.ZoneTag.IsNone())
    {
        if (Density.ZoneTag == TEXT("campus")) return ETricityCrowdZone::Campus;
        if (Density.ZoneTag == TEXT("lakeside")) return ETricityCrowdZone::SukhnaLake;
        if (Density.ZoneTag == TEXT("road")) return ETricityCrowdZone::Road;
    }
    const FString Map = World->GetOutermost()->GetName();
    // the drive maps and the master world share one coordinate frame, so position decides
    if (Map.Contains(TEXT("FreeRoam")) || Map.Contains(TEXT("M35")) || Map.Contains(TEXT("Tricity_Master")))
    {
        const FVector2D P(Location.X, Location.Y);
        if (FVector2D::Distance(P, SukhnaShore) < 120000.f) return ETricityCrowdZone::SukhnaLake;
        if (FVector2D::Distance(P, AmityCampus) < 30000.f) return ETricityCrowdZone::Campus;
        return ETricityCrowdZone::Road;
    }
    if (Map.Contains(TEXT("SukhnaLake"))) return ETricityCrowdZone::SukhnaLake;
    if (Map.Contains(TEXT("/newmaps/"))) return ETricityCrowdZone::Campus;       // the college interiors
    return ETricityCrowdZone::Road;
}

void UTricityPopulationDirectorSubsystem::MaintainCrowd()
{
    UWorld* W = GetWorld(); APawn* Player = PlayerPawn();
    UGameInstance* GI = W ? W->GetGameInstance() : nullptr; UTricityWorldPopulationSettings* S = GI ? GI->GetSubsystem<UTricityWorldPopulationSettings>() : nullptr;
    UTricityMapDataSubsystem* Map = GI ? GI->GetSubsystem<UTricityMapDataSubsystem>() : nullptr;
    const UGMADASpawnSafetySubsystem* SpawnSafety = W ? W->GetSubsystem<UGMADASpawnSafetySubsystem>() : nullptr;
    if (!W || !Player || !S || !Map || W->GetNetMode() == NM_Client) return;
    const FTricityWorldPopulationConfig C = S->GetConfig();
    if (!C.bNpcEnabled || !PedestriansAllowed()) return;
    const FVector Origin = Player->GetActorLocation();
    bool bHasVendor = false;
    for (int32 Index = Npcs.Num() - 1; Index >= 0; --Index)
    {
        ATricityAmbientNpc* N = Npcs[Index];
        if (!IsValid(N)) { Npcs.RemoveAt(Index); continue; }
        bHasVendor |= N->IsVendor();
        if (!N->IsVendor() && FVector::Dist2D(N->GetActorLocation(), Origin) > RemoveBeyondCm)
        {
            N->Destroy();
            Npcs.RemoveAt(Index);
        }
    }

    UpdateDensity(Origin);
    const int32 Budget = FMath::Max(0, ScaledNpcBudget(*S) - Casualties);
    TArray<FTricityNavRouteSegment> Roads = Npcs.Num() < Budget ? Map->GetNearbyVehicleRoads(Origin, SpawnFarCm / 100.f) : TArray<FTricityNavRouteSegment>();
    Roads.Sort([](const FTricityNavRouteSegment& Left, const FTricityNavRouteSegment& Right)
    {
        if (Left.RoadName != Right.RoadName) return Left.RoadName < Right.RoadName;
        if (Left.StartEnuM.X != Right.StartEnuM.X) return Left.StartEnuM.X < Right.StartEnuM.X;
        return Left.StartEnuM.Y < Right.StartEnuM.Y;
    });
    int32 Added = 0;
    for (const FTricityNavRouteSegment& Road : Roads)
    {
        if (Npcs.Num() >= Budget || Added >= 3) break;
        const FVector A = Map->EnuMToUnrealWorldCm(Road.StartEnuM, Origin.Z);
        const FVector B = Map->EnuMToUnrealWorldCm(Road.EndEnuM, Origin.Z);
        const FVector Direction = (B - A).GetSafeNormal2D();
        const double Length = FVector::Dist2D(A, B);
        if (Direction.IsNearlyZero() || Length < StationSpacingCm) continue;
        const FVector Sidewalk = FVector(Direction.Y, -Direction.X, 0.f) * SidewalkOffsetCm;
        for (double Distance = 0.0; Distance <= Length && Npcs.Num() < Budget && Added < 3; Distance += StationSpacingCm)
        {
            const FVector Station = A + Direction * Distance + Sidewalk;
            const float FromPlayer = FVector::Dist2D(Station, Origin);
            if (FromPlayer < SpawnNearCm || FromPlayer > SpawnFarCm) continue;
            bool bOccupied = false;
            for (ATricityAmbientNpc* N : Npcs)
            {
                if (IsValid(N) && FVector::Dist2D(Station, N->GetActorLocation()) < StationSpacingCm * 0.6f) { bOccupied = true; break; }
            }
            if (bOccupied) continue;
            TArray<FVector> Route;
            bool bRouteCrossesWater = false;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(AmbientSidewalk), false);
            Query.AddIgnoredActor(Player);
            for (double Step = Distance; Step <= FMath::Min(Length, Distance + 1200.0); Step += 400.0)
            {
                const FVector Sample = A + Direction * Step + Sidewalk;
                FHitResult Hit;
                if (!W->LineTraceSingleByObjectType(Hit, Sample + FVector(0, 0, 2000), Sample - FVector(0, 0, 4000), FCollisionObjectQueryParams(ECC_WorldStatic), Query)
                    || Hit.ImpactNormal.Z < 0.8f) break;
                if (SpawnSafety && SpawnSafety->IsPointBelowTaggedWaterSurface(Hit.ImpactPoint)) { bRouteCrossesWater = true; break; }
                const FVector Spot = Hit.ImpactPoint + FVector(0, 0, NpcHalfHeight + 4.f);
                if (W->OverlapBlockingTestByChannel(Spot, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(34.f, NpcHalfHeight))) break;
                Route.Add(Spot);
            }
            if (bRouteCrossesWater || Route.IsEmpty()) continue;
            FActorSpawnParameters Params;
            Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding;
            const FRotator Face = Route.Num() > 1 ? (Route[1] - Route[0]).Rotation() : Direction.Rotation();
            ATricityAmbientNpc* N = W->SpawnActor<ATricityAmbientNpc>(Route[0], Face, Params);
            if (!N) continue;
            N->InitializeAmbientNpc(NextNpcSeed++ * 7919 + 1337);
            N->SetSidewalkRoute(Route);
            ++GroundSpawns;
            Npcs.Add(N);
            ++Added;
        }
    }
    if (!bHasVendor && Npcs.Num() > 0 && ZoneAt(Origin) == ETricityCrowdZone::SukhnaLake) Npcs.Last()->SetVendor();
    if (!bLoggedCrowd)
    {
        bLoggedCrowd = true;
        UE_LOG(LogTemp, Log, TEXT("[TricityPopulation] sidewalk pedestrians %d of %d, placed %d, zone %d"),
            Npcs.Num(), Budget, GroundSpawns, static_cast<int32>(ZoneAt(Origin)));
        if (FParse::Param(FCommandLine::Get(), TEXT("TricityNpcHitTest")))        // test only: people standing in the car's path
        {
            const FVector Ahead = Player->GetActorForwardVector().GetSafeNormal2D();
            const float Distances[] = { 900.f, 2600.f, 4300.f };
            for (int32 I = 0; I < UE_ARRAY_COUNT(Distances) && I < Npcs.Num(); ++I)
            {
                const FVector P = Origin + Ahead * Distances[I];
                FHitResult Hit;
                if (!W->LineTraceSingleByObjectType(Hit, P + FVector(0, 0, 300), P - FVector(0, 0, 600), FCollisionObjectQueryParams(ECC_WorldStatic))) continue;
                Npcs[I]->HoldStill();
                Npcs[I]->SetActorLocation(Hit.ImpactPoint + FVector(0, 0, NpcHalfHeight + 2.f), false, nullptr, ETeleportType::TeleportPhysics);
                UE_LOG(LogTemp, Log, TEXT("[TricityPopulation] hit test: person placed %.0f m ahead"), Distances[I] / 100.f);
            }
        }
    }
}

void UTricityPopulationDirectorSubsystem::DirectVoices()
{
    UWorld* W = GetWorld(); APawn* Player = PlayerPawn();
    UGameInstance* GI = W ? W->GetGameInstance() : nullptr; UTricityWorldPopulationSettings* S = GI ? GI->GetSubsystem<UTricityWorldPopulationSettings>() : nullptr;
    if (!W || !Player || !S || !S->GetConfig().bNpcVoiceEnabled) return;
    const FVector Origin = Player->GetActorLocation();
    const ETricityCrowdZone Zone = ZoneAt(Origin);
    const float Now = W->GetTimeSeconds();

    ATricityAmbientNpc* Nearest = nullptr; ATricityAmbientNpc* Vendor = nullptr;
    float Best = FMath::Square(800.f);
    for (ATricityAmbientNpc* N : Npcs)
    {
        if (!IsValid(N) || !N->IsAlive()) continue;
        const float D = FVector::DistSquared(N->GetActorLocation(), Origin);
        if (N->IsVendor()) Vendor = N;
        else if (D < Best) { Best = D; Nearest = N; }
    }

    // campus: one student conversation now and then, from someone close by, in turn
    if (Zone == ETricityCrowdZone::Campus && Nearest && Now >= NextCampusLineTime)
    {
        Nearest->Say(CampusLines[CampusLine++ % UE_ARRAY_COUNT(CampusLines)]);
        NextCampusLineTime = Now + 35.f;
    }
    // lake: only the stall holder calls, and only when you are near the stall
    if (Zone == ETricityCrowdZone::SukhnaLake && Vendor && Now >= NextVendorCallTime && FVector::Dist(Vendor->GetActorLocation(), Origin) < 1200.f)
    {
        Vendor->Say(LakeVendorLines[VendorLine++ % UE_ARRAY_COUNT(LakeVendorLines)]);
        NextVendorCallTime = Now + 30.f;
    }
    // roads: quiet
}

void UTricityPopulationDirectorSubsystem::TryBuildPopulation()
{
    UWorld* W = GetWorld(); APawn* Player = PlayerPawn();
    UGameInstance* GI = W ? W->GetGameInstance() : nullptr; UTricityWorldPopulationSettings* S = GI ? GI->GetSubsystem<UTricityWorldPopulationSettings>() : nullptr;
    if (!W || !Player || !S)
    {
        // Keep waiting for a pawn (loading, menus, respawn), but slow down after the first minute.
        if (W) W->GetTimerManager().SetTimer(StartupTimer, this, &UTricityPopulationDirectorSubsystem::TryBuildPopulation, ++StartupAttempts < 30 ? 2.0f : 10.0f, false);
        return;
    }
    StartupAttempts = 0;
    const FTricityWorldPopulationConfig C = S->GetConfig(); const FVector Origin = Player->GetActorLocation();
    if (C.bNpcEnabled && PedestriansAllowed())
    {
        NextCampusLineTime = W->GetTimeSeconds() + 6.f;
        MaintainCrowd();
        W->GetTimerManager().SetTimer(CrowdTimer, this, &UTricityPopulationDirectorSubsystem::MaintainCrowd, 3.0f, true);
        W->GetTimerManager().SetTimer(VoiceTimer, this, &UTricityPopulationDirectorSubsystem::DirectVoices, 1.0f, true);
    }
    RebuildTrafficPopulation();
}

void UTricityPopulationDirectorSubsystem::RebuildTrafficPopulation()
{
    UWorld* W = GetWorld();
    if (!W || W->GetNetMode() == NM_Client) return;
    // The same collection also holds pedestrian casualties; leave those intact.
    SpawnedActors.RemoveAll([](const TObjectPtr<AActor>& Actor)
    {
        if (!IsValid(Actor)) return true;
        if (ATricityAmbientCar* Car = Cast<ATricityAmbientCar>(Actor))
        {
            if (Car->IsPlayerControlled() || Car->WasClaimedByPlayer()) return false;
            Car->Destroy();
            return true;
        }
        return false;
    });
    LastTrafficCount = -1;
    W->GetTimerManager().ClearTimer(TrafficTimer);
    MaintainTraffic();
    W->GetTimerManager().SetTimer(TrafficTimer, this, &UTricityPopulationDirectorSubsystem::MaintainTraffic, 1.0f, true);
}

int32 UTricityPopulationDirectorSubsystem::GetAmbientCarCount() const
{
    int32 Count = 0;
    for (AActor* Actor : SpawnedActors)
        if (IsValid(Actor) && Actor->IsA<ATricityAmbientCar>()) ++Count;
    return Count;
}

void UTricityPopulationDirectorSubsystem::MaintainTraffic()
{
    UWorld* W = GetWorld();
    APawn* Player = PlayerPawn();
    UGameInstance* GI = W ? W->GetGameInstance() : nullptr;
    UTricityWorldPopulationSettings* S = GI ? GI->GetSubsystem<UTricityWorldPopulationSettings>() : nullptr;
    UTricityMapDataSubsystem* Map = GI ? GI->GetSubsystem<UTricityMapDataSubsystem>() : nullptr;
    const UGMADASpawnSafetySubsystem* SpawnSafety = W ? W->GetSubsystem<UGMADASpawnSafetySubsystem>() : nullptr;
    if (!W || !Player || !S || !Map || W->GetNetMode() == NM_Client) return;
    const FVector Focus = Player->GetActorLocation();
    UpdateDensity(Focus);
    const bool bTrafficEnabled = S->GetConfig().bTrafficEnabled;
    const int32 Budget = bTrafficEnabled ? ScaledTrafficBudget(*S) : 0;
    TArray<ATricityAmbientCar*> Cars;
    SpawnedActors.RemoveAll([&](const TObjectPtr<AActor>& Actor)
    {
        if (!IsValid(Actor)) return true;
        if (ATricityAmbientCar* Car = Cast<ATricityAmbientCar>(Actor))
        {
            if (Car->WasClaimedByPlayer())
            {
                // The mesh rides on the Chaos car the player sat in. Keep it while driven or nearby;
                // once it is left far behind, remove both so parked cars do not pile up.
                AActor* Host = Car->GetAttachParentActor();
                const APawn* HostPawn = Cast<APawn>(Host);
                if (HostPawn && HostPawn->IsPlayerControlled()) return false;
                if (IsValid(Host) && FVector::Dist2D(Host->GetActorLocation(), Focus) <= 35000.0f) return false;
                if (IsValid(Host)) Host->Destroy();
                Car->Destroy();
                return true;
            }
            if (Car->IsPlayerControlled()) return false;
            if (FVector::Dist2D(Car->GetActorLocation(), Focus) > 35000.0f)
            {
                Car->Destroy();
                return true;
            }
            if (!bTrafficEnabled)
            {
                Car->Destroy();
                return true;
            }
            Cars.Add(Car);
        }
        return false;
    });
    if (Cars.Num() > Budget)
    {
        // Surplus after a density drop leaves out of sight, farthest first, instead of vanishing in view.
        Algo::Sort(Cars, [&Focus](const ATricityAmbientCar* Left, const ATricityAmbientCar* Right)
        {
            return FVector::DistSquared2D(Left->GetActorLocation(), Focus) > FVector::DistSquared2D(Right->GetActorLocation(), Focus);
        });
        while (Cars.Num() > Budget && FVector::Dist2D(Cars[0]->GetActorLocation(), Focus) >= TrafficThinBeyondCm)
        {
            ATricityAmbientCar* Surplus = Cars[0];
            Cars.RemoveAt(0);
            SpawnedActors.Remove(Surplus);
            Surplus->Destroy();
        }
    }
    const TArray<FTricityNavRouteSegment> Roads = Budget > Cars.Num() ? Map->GetNearbyVehicleRoads(Focus, 200.0f) : TArray<FTricityNavRouteSegment>();
    int32 Added = 0;
    for (int32 Attempt = 0; Attempt < 24 && Added < 4 && Cars.Num() < Budget && !Roads.IsEmpty(); ++Attempt)
    {
        FRandomStream Random(++TrafficSeed * 7919);
        const FTricityNavRouteSegment& Road = Roads[Random.RandRange(0, Roads.Num() - 1)];
        const FVector A = Map->EnuMToUnrealWorldCm(Road.StartEnuM, Focus.Z);
        const FVector B = Map->EnuMToUnrealWorldCm(Road.EndEnuM, Focus.Z);
        const FVector Direction = (B - A).GetSafeNormal2D();
        const double Length = FVector::Dist2D(A, B);
        const double NearDistance = FMath::Clamp(FVector::DotProduct(Focus - A, Direction), 0.0, Length);
        const double StartDistance = FMath::Clamp(NearDistance + Random.FRandRange(-10000.0f, 10000.0f), 0.0, FMath::Max(0.0, Length - 1500.0));
        // Indian left-hand travel; each directed edge supplies its own direction.
        const FVector LaneOffset = FVector(Direction.Y, -Direction.X, 0.0f) * 150.0f;
        const FVector First = A + Direction * StartDistance + LaneOffset;
        if (FVector::Dist2D(First, Focus) < 1800.0f || FVector::Dist2D(First, Focus) > 20000.0f) continue;
        bool bOccupied = false;
        for (ATricityAmbientCar* Car : Cars)
            if (FVector::Dist2D(First, Car->GetActorLocation()) < 1400.0f) { bOccupied = true; break; }
        if (bOccupied) continue;
        TArray<FVector> Points;
        bool bRouteCrossesWater = false;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(AmbientTrafficGround), false);
        Query.AddIgnoredActor(Player);
        const double EndDistance = FMath::Min(Length, StartDistance + 18000.0);
        for (double D = StartDistance; D <= EndDistance; D += 500.0)
        {
            const FVector P = A + Direction * D + LaneOffset;
            FHitResult Hit;
            if (!W->LineTraceSingleByObjectType(Hit, P + FVector(0, 0, 2000), P - FVector(0, 0, 4000), FCollisionObjectQueryParams(ECC_WorldStatic), Query)
                || Hit.ImpactNormal.Z < 0.8f || (Points.Num() && FMath::Abs(Hit.ImpactPoint.Z - Points.Last().Z) > 150.0f)) break;
            if (SpawnSafety && SpawnSafety->IsPointBelowTaggedWaterSurface(Hit.ImpactPoint)) { bRouteCrossesWater = true; break; }
            Points.Add(Hit.ImpactPoint);
        }
        if (bRouteCrossesWater || Points.Num() < 4) continue; // wait for road collision to stream in or reject submerged route
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        ATricityAmbientCar* Car = W->SpawnActor<ATricityAmbientCar>(Points[0], Direction.Rotation(), Params);
        if (!Car) continue;
        Car->ConfigureVisualVariant(TrafficSeed, S->GetConfig().bUseAutomotivePaint);
        if (!Car->HasVisibleVehicleMesh())
        {
            UE_LOG(LogTemp, Error, TEXT("[TricityTraffic] vehicle mesh missing for variant seed %d; trying another"), TrafficSeed);
            Car->Destroy(); continue;
        }
        Car->InitializePath(Points, FMath::Clamp(Road.SpeedMps * 3.6f, 15.0f, 40.0f) * S->GetConfig().TrafficSpeedMultiplier);
        FCollisionQueryParams SpawnQuery(SCENE_QUERY_STAT(TrafficSpawnClearance), false);
        SpawnQuery.AddIgnoredActor(Car);
        if (W->OverlapBlockingTestByChannel(Car->GetActorLocation(), Car->GetActorQuat(), ECC_Vehicle,
            FCollisionShape::MakeBox(Car->GetTrafficCollider()->GetScaledBoxExtent()), SpawnQuery))
        {
            Car->Destroy();
            continue;
        }
        SpawnedActors.Add(Car); Cars.Add(Car); ++Added;
    }
    if (LastTrafficCount != Cars.Num())
    {
        LastTrafficCount = Cars.Num();
        UE_LOG(LogTemp, Display, TEXT("[TricityTraffic] visible_mesh_cars=%d budget=%d nearby_road_segments=%d added=%d density=%.2f player=%s"),
            Cars.Num(), Budget, Roads.Num(), Added, CurrentDensity.bValid ? CurrentDensity.TrafficScale : 1.f, *Focus.ToString());
    }
}

void UTricityPopulationDirectorSubsystem::RegisterDensityProvider(FName ProviderId, int32 Priority, FTricityPopulationDensityQuery Query)
{
    UnregisterDensityProvider(ProviderId);
    if (ProviderId.IsNone() || !Query.IsBound()) return;
    DensityProviders.Add({ ProviderId, Priority, MoveTemp(Query) });
    DensityProviders.StableSort([](const FDensityProvider& Left, const FDensityProvider& Right) { return Left.Priority > Right.Priority; });
    UE_LOG(LogTemp, Log, TEXT("[TricityPopulation] density provider %s registered (priority %d)"), *ProviderId.ToString(), Priority);
}

void UTricityPopulationDirectorSubsystem::UnregisterDensityProvider(FName ProviderId)
{
    if (DensityProviders.RemoveAll([ProviderId](const FDensityProvider& Provider) { return Provider.Id == ProviderId; }) > 0)
    {
        UE_LOG(LogTemp, Log, TEXT("[TricityPopulation] density provider %s removed"), *ProviderId.ToString());
    }
}

FTricityPopulationDensitySample UTricityPopulationDirectorSubsystem::QueryDensity(const FVector& Location) const
{
    for (const FDensityProvider& Provider : DensityProviders)
    {
        if (!Provider.Query.IsBound()) continue;
        FTricityPopulationDensitySample Sample = Provider.Query.Execute(Location);
        if (!Sample.bValid) continue;
        Sample.PedestrianScale = FMath::IsFinite(Sample.PedestrianScale) ? FMath::Clamp(Sample.PedestrianScale, 0.f, 4.f) : 1.f;
        Sample.TrafficScale = FMath::IsFinite(Sample.TrafficScale) ? FMath::Clamp(Sample.TrafficScale, 0.f, 4.f) : 1.f;
        return Sample;
    }
    return FTricityPopulationDensitySample();
}

void UTricityPopulationDirectorSubsystem::UpdateDensity(const FVector& Origin)
{
    const FTricityPopulationDensitySample Sample = QueryDensity(Origin);
    const bool bChanged = Sample.bValid != CurrentDensity.bValid || Sample.AreaId != CurrentDensity.AreaId || Sample.ZoneTag != CurrentDensity.ZoneTag
        || FMath::Abs(Sample.PedestrianScale - CurrentDensity.PedestrianScale) > 0.05f
        || FMath::Abs(Sample.TrafficScale - CurrentDensity.TrafficScale) > 0.05f;
    CurrentDensity = Sample;
    if (!bChanged) return;
    const UWorld* W = GetWorld();
    const UGameInstance* GI = W ? W->GetGameInstance() : nullptr;
    const UTricityWorldPopulationSettings* S = GI ? GI->GetSubsystem<UTricityWorldPopulationSettings>() : nullptr;
    if (!Sample.bValid)
    {
        UE_LOG(LogTemp, Log, TEXT("[TricityPopulation] density: no provider data here; budgets follow the density setting"));
        return;
    }
    UE_LOG(LogTemp, Log, TEXT("[TricityPopulation] density %s: pedestrians x%.2f traffic x%.2f zone %s (budgets %d people, %d cars)"),
        *Sample.AreaId.ToString(), Sample.PedestrianScale, Sample.TrafficScale,
        Sample.ZoneTag.IsNone() ? TEXT("by position") : *Sample.ZoneTag.ToString(),
        S ? ScaledNpcBudget(*S) : -1, S ? ScaledTrafficBudget(*S) : -1);
}

int32 UTricityPopulationDirectorSubsystem::ScaledNpcBudget(const UTricityWorldPopulationSettings& Settings) const
{
    const int32 Base = Settings.GetNpcActorBudget();
    if (!CurrentDensity.bValid) return Base;
    const int32 Cap = FMath::Min(FMath::CeilToInt(Base * MaxBudgetRaise), MaxNpcBudget);
    const int32 Floor = (Base > 0 && CurrentDensity.PedestrianScale > 0.f) ? 1 : 0;
    return FMath::Clamp(FMath::RoundToInt(Base * CurrentDensity.PedestrianScale), Floor, FMath::Max(Floor, Cap));
}

int32 UTricityPopulationDirectorSubsystem::ScaledTrafficBudget(const UTricityWorldPopulationSettings& Settings) const
{
    const int32 Base = Settings.GetTrafficActorBudget();
    if (!CurrentDensity.bValid) return Base;
    const bool bExplicitLimit = Settings.GetConfig().TrafficVehicleLimit >= 0;
    const int32 Cap = bExplicitLimit ? Base : FMath::Min(FMath::CeilToInt(Base * MaxBudgetRaise), MaxTrafficBudget);
    const int32 Floor = (Base > 0 && CurrentDensity.TrafficScale > 0.f) ? 1 : 0;
    return FMath::Clamp(FMath::RoundToInt(Base * CurrentDensity.TrafficScale), Floor, FMath::Max(Floor, Cap));
}
