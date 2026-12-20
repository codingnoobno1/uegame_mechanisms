#include "TricityTaxiMissionSubsystem.h"

#include "TricityMobilitySubsystem.h"
#include "TricityRoadGraphAsset.h"
#include "TricityTaxiStopComponent.h"
#include "TricityTaxiVehicleInterface.h"
#include "Engine/World.h"

namespace TricityTaxiPrivate
{
	static bool IsDrivingState(ETricityTaxiMissionState State)
	{
		return State == ETricityTaxiMissionState::DrivingToPickup || State == ETricityTaxiMissionState::DrivingToDestination ||
			State == ETricityTaxiMissionState::ReadyForPickup || State == ETricityTaxiMissionState::ReadyForDropoff;
	}

	static void AppendPoint(TArray<FVector>& Points, const FVector& Point)
	{
		if (Points.IsEmpty() || !Points.Last().Equals(Point, 1.0f)) Points.Add(Point);
	}
}

bool UTricityTaxiMissionSubsystem::StartMission(AActor* InTaxiVehicle, UTricityTaxiStopComponent* InPickup, UTricityTaxiStopComponent* InDestination, FString& OutError)
{
	OutError.Reset();
	if (IsMissionActive()) { OutError = TEXT("mission_already_active"); return false; }
	if (!IsValid(InTaxiVehicle) || !InTaxiVehicle->GetClass()->ImplementsInterface(UTricityTaxiVehicleInterface::StaticClass()))
		{ OutError = TEXT("vehicle_missing_taxi_interface"); return false; }
	if (!ITricityTaxiVehicleInterface::Execute_IsTaxiServiceAvailable(InTaxiVehicle))
		{ OutError = TEXT("vehicle_unavailable"); return false; }
	if (!IsValid(InPickup) || !IsValid(InDestination) || !IsValid(InPickup->GetOwner()) || !IsValid(InDestination->GetOwner()))
		{ OutError = TEXT("invalid_stop"); return false; }
	if (!InPickup->bCanPickup || !InDestination->bCanDropoff || InPickup == InDestination)
		{ OutError = TEXT("invalid_stop_pair"); return false; }
	if (InTaxiVehicle->GetWorld() != GetWorld() || InPickup->GetWorld() != GetWorld() || InDestination->GetWorld() != GetWorld())
		{ OutError = TEXT("actors_not_in_mission_world"); return false; }
	if (!InTaxiVehicle->HasAuthority()) { OutError = TEXT("mission_must_start_on_authority"); return false; }

	FTricityTaxiRoute ToPickup;
	FTricityTaxiRoute PassengerTrip;
	if (!BuildRoute(InTaxiVehicle->GetActorLocation(), InPickup->GetComponentLocation(), ToPickup, OutError)) return false;
	if (!BuildRoute(InPickup->GetComponentLocation(), InDestination->GetComponentLocation(), PassengerTrip, OutError)) return false;

	TaxiVehicle = InTaxiVehicle;
	PickupStop = InPickup;
	DestinationStop = InDestination;
	ActiveRoute = MoveTemp(ToPickup);
	PassengerRoute = MoveTemp(PassengerTrip);
	MissionElapsedSeconds = 0.0;
	PassengerElapsedSeconds = 0.0;
	LastPublishedElapsedSecond = -1;
	bPassengerOnboard = false;

	Snapshot = FTricityTaxiMissionSnapshot();
	Snapshot.MissionId = FGuid::NewGuid();
	Snapshot.PickupName = PickupStop->GetResolvedDisplayName();
	Snapshot.DestinationName = DestinationStop->GetResolvedDisplayName();
	Snapshot.RouteDistanceMetres = PassengerRoute.DistanceMetres;
	Snapshot.EstimatedFare = CalculateFare(false);
	SetState(ETricityTaxiMissionState::DrivingToPickup, TEXT("mission_started"));
	NotifyVehicleRoute();
	return true;
}

bool UTricityTaxiMissionSubsystem::ConfirmStop(FString& OutError)
{
	OutError.Reset();
	if (Snapshot.State == ETricityTaxiMissionState::ReadyForPickup)
	{
		if (!IsValid(TaxiVehicle.Get()) || !IsValid(PickupStop.Get())) { OutError = TEXT("pickup_invalid"); return false; }
		bPassengerOnboard = true;
		NotifyPassenger(true);
		ActiveRoute = PassengerRoute;
		SetState(ETricityTaxiMissionState::DrivingToDestination, TEXT("passenger_picked_up"));
		NotifyVehicleRoute();
		return true;
	}
	if (Snapshot.State == ETricityTaxiMissionState::ReadyForDropoff)
	{
		bPassengerOnboard = false;
		NotifyPassenger(false);
		Snapshot.FinalFare = CalculateFare(true);
		SetState(ETricityTaxiMissionState::Completed, TEXT("trip_completed"));
		TaxiVehicle = nullptr;
		PickupStop = nullptr;
		DestinationStop = nullptr;
		ActiveRoute = FTricityTaxiRoute();
		PassengerRoute = FTricityTaxiRoute();
		return true;
	}
	OutError = TEXT("vehicle_not_stopped_at_active_stop");
	return false;
}

void UTricityTaxiMissionSubsystem::CancelMission(FName Reason)
{
	if (!IsMissionActive()) return;
	if (bPassengerOnboard) NotifyPassenger(false);
	bPassengerOnboard = false;
	SetState(ETricityTaxiMissionState::Cancelled, Reason.IsNone() ? TEXT("cancelled") : Reason.ToString());
	TaxiVehicle = nullptr;
	PickupStop = nullptr;
	DestinationStop = nullptr;
	ActiveRoute = FTricityTaxiRoute();
	PassengerRoute = FTricityTaxiRoute();
}

bool UTricityTaxiMissionSubsystem::IsMissionActive() const
{
	return TricityTaxiPrivate::IsDrivingState(Snapshot.State);
}

void UTricityTaxiMissionSubsystem::Tick(float DeltaSeconds)
{
	if (!IsMissionActive()) return;
	const float SafeDelta = FMath::Clamp(DeltaSeconds, 0.0f, 0.25f);
	MissionElapsedSeconds += SafeDelta;
	if (bPassengerOnboard) PassengerElapsedSeconds += SafeDelta;

	if (!IsValid(TaxiVehicle.Get()) || !IsValid(PickupStop.Get()) || !IsValid(DestinationStop.Get()))
	{
		SetState(ETricityTaxiMissionState::Failed, TEXT("mission_actor_lost"));
		return;
	}
	if (!TaxiVehicle->GetClass()->ImplementsInterface(UTricityTaxiVehicleInterface::StaticClass()) ||
		!ITricityTaxiVehicleInterface::Execute_IsTaxiServiceAvailable(TaxiVehicle))
	{
		SetState(ETricityTaxiMissionState::Failed, TEXT("vehicle_unavailable"));
		return;
	}

	UTricityTaxiStopComponent* Target = bPassengerOnboard ? DestinationStop.Get() : PickupStop.Get();
	const float RadiusCm = FMath::Max(1.0f, Target->ArrivalRadiusMetres) * 100.0f;
	const float SpeedKmh = FMath::Max(0.0f, ITricityTaxiVehicleInterface::Execute_GetTaxiVehicleSpeedKmh(TaxiVehicle));
	const bool bAtStop = FVector::DistSquared2D(TaxiVehicle->GetActorLocation(), Target->GetComponentLocation()) <= FMath::Square(RadiusCm) &&
		FMath::Abs(TaxiVehicle->GetActorLocation().Z - Target->GetComponentLocation().Z) <= RadiusCm;
	const ETricityTaxiMissionState ReadyState = bPassengerOnboard ? ETricityTaxiMissionState::ReadyForDropoff : ETricityTaxiMissionState::ReadyForPickup;
	const ETricityTaxiMissionState DrivingState = bPassengerOnboard ? ETricityTaxiMissionState::DrivingToDestination : ETricityTaxiMissionState::DrivingToPickup;
	const bool bCanArrive = SpeedKmh <= FMath::Max(0.0f, Target->MaximumArrivalSpeedKmh);
	const ETricityTaxiMissionState NewState = bAtStop && bCanArrive ? ReadyState : DrivingState;
	if (Snapshot.State != NewState) SetState(NewState, NewState == ReadyState ? TEXT("arrived_and_stopped") : TEXT("en_route"));
	else
	{
		const int32 ElapsedSecond = FMath::FloorToInt(static_cast<float>(MissionElapsedSeconds));
		if (ElapsedSecond != LastPublishedElapsedSecond)
		{
			LastPublishedElapsedSecond = ElapsedSecond;
			Publish();
		}
	}
}

TStatId UTricityTaxiMissionSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTricityTaxiMissionSubsystem, STATGROUP_Tickables);
}

bool UTricityTaxiMissionSubsystem::IsTickable() const
{
	return !IsTemplate() && IsMissionActive();
}

void UTricityTaxiMissionSubsystem::Deinitialize()
{
	if (bPassengerOnboard && IsValid(TaxiVehicle.Get())) NotifyPassenger(false);
	TaxiVehicle = nullptr;
	PickupStop = nullptr;
	DestinationStop = nullptr;
	Super::Deinitialize();
}

bool UTricityTaxiMissionSubsystem::BuildRoute(const FVector& From, const FVector& To, FTricityTaxiRoute& OutRoute, FString& OutError) const
{
	OutError.Reset();
	OutRoute = FTricityTaxiRoute();
	UWorld* World = GetWorld();
	UTricityMobilitySubsystem* Mobility = World ? World->GetSubsystem<UTricityMobilitySubsystem>() : nullptr;
	if (!Mobility) { OutError = TEXT("mobility_subsystem_unavailable"); return false; }

	FTricityLaneRecord StartLane;
	FTricityLaneRecord GoalLane;
	float StartOffsetM = 0.0f;
	float GoalOffsetM = 0.0f;
	const float SearchRadius = FMath::Max(1.0f, MaximumStopToRoadDistanceMetres);
	auto FindMotorLane = [Mobility, SearchRadius](const FVector& Point, FTricityLaneRecord& Out, float& OutDistance) -> bool
	{
		for (ETricityLaneUse Use : { ETricityLaneUse::GeneralTraffic, ETricityLaneUse::Service })
		{
			FTricityLaneRecord Candidate;
			float CandidateDistance = 0.0f;
			if (Mobility->FindNearestLane(Point, Use, SearchRadius, Candidate, CandidateDistance) && Candidate.bMotorVehiclesAllowed && Candidate.CenterlineCm.Num() >= 2)
			{
				Out = MoveTemp(Candidate);
				OutDistance = CandidateDistance;
				return true;
			}
		}
		return false;
	};
	if (!FindMotorLane(From, StartLane, StartOffsetM) || !FindMotorLane(To, GoalLane, GoalOffsetM))
		{ OutError = TEXT("stop_not_near_legal_motor_lane"); return false; }

	const FTricityRoute RoadRoute = Mobility->FindRoute(StartLane.LaneId, GoalLane.LaneId, StartLane.Use, FMath::Max(1, MaximumVisitedLanes));
	if (!RoadRoute.bFound || RoadRoute.LaneIds.IsEmpty()) { OutError = TEXT("no_connected_road_route"); return false; }
	OutRoute.LaneIds = RoadRoute.LaneIds;
	TricityTaxiPrivate::AppendPoint(OutRoute.WaypointsCm, From);
	for (FName LaneId : RoadRoute.LaneIds)
	{
		FTricityLaneRecord Lane;
		if (!Mobility->FindLane(LaneId, Lane) || !Lane.bMotorVehiclesAllowed || Lane.CenterlineCm.Num() < 2)
			{ OutError = FString::Printf(TEXT("route_contains_invalid_lane:%s"), *LaneId.ToString()); OutRoute = FTricityTaxiRoute(); return false; }
		for (const FVector& Point : Lane.CenterlineCm) TricityTaxiPrivate::AppendPoint(OutRoute.WaypointsCm, Point);
	}
	TricityTaxiPrivate::AppendPoint(OutRoute.WaypointsCm, To);

	double LengthCm = 0.0;
	for (int32 Index = 1; Index < OutRoute.WaypointsCm.Num(); ++Index) LengthCm += FVector::Distance(OutRoute.WaypointsCm[Index - 1], OutRoute.WaypointsCm[Index]);
	OutRoute.DistanceMetres = static_cast<float>(LengthCm / 100.0);
	OutRoute.EstimatedSeconds = RoadRoute.EstimatedSeconds;
	OutRoute.bFound = OutRoute.WaypointsCm.Num() >= 2 && FMath::IsFinite(OutRoute.DistanceMetres);
	if (!OutRoute.bFound) { OutError = TEXT("route_geometry_invalid"); return false; }
	return true;
}

void UTricityTaxiMissionSubsystem::SetState(ETricityTaxiMissionState NewState, const FString& ResultCode)
{
	Snapshot.State = NewState;
	if (!ResultCode.IsEmpty()) Snapshot.ResultCode = ResultCode;
	Snapshot.ElapsedSeconds = static_cast<float>(MissionElapsedSeconds);
	if (NewState == ETricityTaxiMissionState::Completed) Snapshot.FinalFare = CalculateFare(true);
	Publish();
}

void UTricityTaxiMissionSubsystem::Publish()
{
	Snapshot.ElapsedSeconds = static_cast<float>(MissionElapsedSeconds);
	LastPublishedElapsedSecond = FMath::FloorToInt(static_cast<float>(MissionElapsedSeconds));
	OnMissionChanged.Broadcast(Snapshot, ActiveRoute);
}

float UTricityTaxiMissionSubsystem::CalculateFare(bool bFinal) const
{
	const float Km = FMath::Max(0.0f, PassengerRoute.DistanceMetres / 1000.0f);
	const float Minutes = static_cast<float>((bFinal ? PassengerElapsedSeconds : PassengerRoute.EstimatedSeconds) / 60.0);
	return FMath::Max(FareSettings.MinimumFare, FareSettings.BaseFare + Km * FareSettings.FarePerKilometre + Minutes * FareSettings.FarePerMinute);
}

void UTricityTaxiMissionSubsystem::NotifyVehicleRoute()
{
	if (IsValid(TaxiVehicle.Get()) && TaxiVehicle->GetClass()->ImplementsInterface(UTricityTaxiVehicleInterface::StaticClass()))
		ITricityTaxiVehicleInterface::Execute_OnTaxiRouteUpdated(TaxiVehicle, ActiveRoute);
}

void UTricityTaxiMissionSubsystem::NotifyPassenger(bool bOnboard)
{
	if (IsValid(TaxiVehicle.Get()) && TaxiVehicle->GetClass()->ImplementsInterface(UTricityTaxiVehicleInterface::StaticClass()))
		ITricityTaxiVehicleInterface::Execute_OnTaxiPassengerStateChanged(TaxiVehicle, bOnboard);
}
