#include "TricityTrafficAgentComponent.h"
#include "TricityTrafficSimulationSubsystem.h"
#include "TricityTrafficVehicleInterface.h"
#include "TricityTrafficVehicleProfile.h"
#include "TricityJunctionTrafficController.h"
#include "TricityMobilitySubsystem.h"
#include "TricityMobilityTypes.h"
#include "ChaosWheeledVehicleMovementComponent.h"

namespace
{
	FVector SampleCenterline(const TArray<FVector>& Points, float DistanceCm, FVector& OutTangent)
	{
		OutTangent = FVector::ForwardVector;
		if (Points.IsEmpty()) return FVector::ZeroVector;
		if (Points.Num() == 1) return Points[0];

		float Remaining = FMath::Max(0.0f, DistanceCm);
		for (int32 I = 1; I < Points.Num(); ++I)
		{
			const FVector Segment = Points[I] - Points[I - 1];
			const float Length = Segment.Size();
			if (Length <= KINDA_SMALL_NUMBER) continue;
			OutTangent = Segment / Length;
			if (Remaining <= Length) return FMath::Lerp(Points[I - 1], Points[I], Remaining / Length);
			Remaining -= Length;
		}
		OutTangent = (Points.Last() - Points[Points.Num() - 2]).GetSafeNormal();
		return Points.Last();
	}
}

UTricityTrafficAgentComponent::UTricityTrafficAgentComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

void UTricityTrafficAgentComponent::BeginPlay()
{
    Super::BeginPlay();
    if (bAutoRegister) ActivateAgent();
}

void UTricityTrafficAgentComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    DeactivateAgent();
    Super::EndPlay(Reason);
}

void UTricityTrafficAgentComponent::ActivateAgent()
{
    if (UWorld* World = GetWorld())
        if (UTricityTrafficSimulationSubsystem* Sim = World->GetSubsystem<UTricityTrafficSimulationSubsystem>()) Sim->RegisterAgent(this);
}

void UTricityTrafficAgentComponent::DeactivateAgent()
{
    if (UWorld* World = GetWorld())
        if (UTricityTrafficSimulationSubsystem* Sim = World->GetSubsystem<UTricityTrafficSimulationSubsystem>()) Sim->UnregisterAgent(this);
    AgentId = INDEX_NONE;
    State = ETricityTrafficAgentState::Disabled;
}

void UTricityTrafficAgentComponent::ConfigureBehavior(bool bInFollowLeader, bool bInRespectSignals, float SpeedLimitMultiplier, float HeadwayMultiplier)
{
	bFollowLeader = bInFollowLeader;
	bRespectSignals = bInRespectSignals;
	RuntimeSpeedLimitMultiplier = FMath::Clamp(SpeedLimitMultiplier, 0.1f, 1.5f);
	RuntimeHeadwayMultiplier = FMath::Clamp(HeadwayMultiplier, 0.25f, 3.0f);
}

void UTricityTrafficAgentComponent::SetTrafficPaused(bool bPaused)
{
	bRuntimePaused = bPaused;
	if (!bRuntimePaused) return;
	FTricityTrafficControlCommand Command;
	Command.TargetSpeedKmh = 0.0f;
	Command.Brake01 = 1.0f;
	ApplyCommand(Command);
}

bool UTricityTrafficAgentComponent::SetRoute(const TArray<FName>& Lanes, float InitialDistance)
{
    if (Lanes.IsEmpty()) return false;
    RouteProgress.LaneIds = Lanes;
    RouteProgress.LaneIndex = 0;
    RouteProgress.DistanceAlongLaneM = FMath::Max(0.0f, InitialDistance);
    RouteProgress.bRouteComplete = false;
    State = ETricityTrafficAgentState::Cruising;
    return true;
}

void UTricityTrafficAgentComponent::ClearRoute()
{
    RouteProgress = FTricityTrafficRouteProgress();
    State = ETricityTrafficAgentState::Disabled;
}

FName UTricityTrafficAgentComponent::GetCurrentLaneId() const
{
    return RouteProgress.LaneIds.IsValidIndex(RouteProgress.LaneIndex) ? RouteProgress.LaneIds[RouteProgress.LaneIndex] : NAME_None;
}

float UTricityTrafficAgentComponent::GetObservedSpeedKmh() const
{
    const AActor* Owner = GetOwner();
    if (Owner && Owner->GetClass()->ImplementsInterface(UTricityTrafficVehicleInterface::StaticClass()))
        return ITricityTrafficVehicleInterface::Execute_GetTrafficSpeedKmh(Owner);
    return Owner ? static_cast<float>(Owner->GetVelocity().Size2D() * 0.036) : EstimatedSpeedKmh;
}

float UTricityTrafficAgentComponent::ComputeDesiredAcceleration(const FTricityTrafficAgentSnapshot* Leader, float GapM, float LimitKmh) const
{
    const float Speed = GetObservedSpeedKmh() / 3.6f;
    const float Desired = FMath::Max(1.0f, LimitKmh / 3.6f);
    const float MaxAccel = Profile ? Profile->MaximumAccelerationMps2 : 2.5f;
    const float Brake = Profile ? Profile->ComfortableBrakingMps2 : 3.0f;
    const float MinGap = Profile ? Profile->MinimumGapM : 2.0f;
    const float Headway = (Profile ? Profile->DesiredTimeHeadwaySeconds : 1.4f) * RuntimeHeadwayMultiplier;
    const float FreeRoad = MaxAccel * (1.0f - FMath::Pow(Speed / Desired, 4.0f));
    if (!Leader || GapM >= TNumericLimits<float>::Max() * 0.5f) return FreeRoad;
    const float LeaderSpeed = Leader->SpeedKmh / 3.6f;
    const float Closing = Speed - LeaderSpeed;
    const float DynamicGap = MinGap + Speed * Headway + (Speed * Closing) / (2.0f * FMath::Sqrt(FMath::Max(0.01f, MaxAccel * Brake)));
    return FreeRoad - MaxAccel * FMath::Square(DynamicGap / FMath::Max(0.25f, GapM));
}

void UTricityTrafficAgentComponent::SimulateTrafficStep(float Dt, const FTricityTrafficAgentSnapshot* Leader, float GapM)
{
    if (bRuntimePaused || State == ETricityTrafficAgentState::Disabled || State == ETricityTrafficAgentState::Parked || RouteProgress.bRouteComplete) return;
    UWorld* World = GetWorld();
    UTricityMobilitySubsystem* Mobility = World ? World->GetSubsystem<UTricityMobilitySubsystem>() : nullptr;
    FTricityLaneRecord Lane;
    if (!Mobility || !Mobility->FindLane(GetCurrentLaneId(), Lane)) { State = ETricityTrafficAgentState::Recovering; return; }

    float SpeedLimit = Lane.SpeedLimitKmh * (Profile ? Profile->SpeedLimitMultiplier : 0.95f) * RuntimeSpeedLimitMultiplier;
    float DistanceToEndM = FMath::Max(0.0f, RouteProgress.LaneLengthM - RouteProgress.DistanceAlongLaneM);
    bool bSignalStop = false;
    if (bRespectSignals && SignalController && DistanceToEndM < 35.0f)
    {
        bSignalStop = !SignalController->IsLaneProceedAllowed(GetCurrentLaneId());
        if (bSignalStop)
        {
            FTricityTrafficAgentSnapshot StopLine;
            StopLine.SpeedKmh = 0.0f;
            StopLine.LengthM = 0.0f;
            Leader = &StopLine;
            GapM = FMath::Max(0.25f, DistanceToEndM - 1.5f);
            State = ETricityTrafficAgentState::WaitingAtSignal;
        }
    }
    if (!bSignalStop) State = Leader ? ETricityTrafficAgentState::Following : ETricityTrafficAgentState::Cruising;

    const float Accel = ComputeDesiredAcceleration(bFollowLeader ? Leader : nullptr, GapM, SpeedLimit);
    const float MaxAccel = Profile ? Profile->MaximumAccelerationMps2 : 2.5f;
    const float EmergencyBrake = Profile ? Profile->EmergencyBrakingMps2 : 7.0f;
    FTricityTrafficControlCommand Command;
    Command.TargetSpeedKmh = SpeedLimit;
    Command.Throttle01 = FMath::Clamp(Accel / FMath::Max(0.1f, MaxAccel), 0.0f, 1.0f);
    Command.Brake01 = FMath::Clamp(-Accel / FMath::Max(0.1f, EmergencyBrake), 0.0f, 1.0f);
    Command.bHandbrake = bSignalStop && GetObservedSpeedKmh() < 0.5f;

    if (Lane.CenterlineCm.Num() >= 2 && GetOwner())
    {
        const FVector Forward = GetOwner()->GetActorForwardVector();
        const float LookAheadCm = FMath::Clamp(350.0f + GetObservedSpeedKmh() * 18.0f, 350.0f, 1600.0f);
        FVector LaneTangent;
        const FVector Target = SampleCenterline(Lane.CenterlineCm, RouteProgress.DistanceAlongLaneM * 100.0f + LookAheadCm, LaneTangent);
        FVector DesiredDirection = (Target - GetOwner()->GetActorLocation()).GetSafeNormal2D();
        if (DesiredDirection.IsNearlyZero()) DesiredDirection = LaneTangent.GetSafeNormal2D();
        Command.Steering = FMath::Clamp(FVector::CrossProduct(Forward, DesiredDirection).Z * 2.0f, -1.0f, 1.0f);
    }
    ApplyCommand(Command);

    EstimatedSpeedKmh = FMath::Max(0.0f, EstimatedSpeedKmh + Accel * Dt * 3.6f);
    AdvanceRoute((GetObservedSpeedKmh() / 3.6f) * Dt);
    StoppedSeconds = GetObservedSpeedKmh() < 0.5f ? StoppedSeconds + Dt : 0.0f;
    if (StoppedSeconds > 20.0f && !bSignalStop) State = ETricityTrafficAgentState::Recovering;
}

void UTricityTrafficAgentComponent::ApplyCommand(const FTricityTrafficControlCommand& Command)
{
    LastCommand = Command;
    AActor* Owner = GetOwner();
    if (Owner && Owner->GetClass()->ImplementsInterface(UTricityTrafficVehicleInterface::StaticClass()))
        ITricityTrafficVehicleInterface::Execute_ApplyTrafficControl(Owner, Command);
    else if (Owner)
    {
        if (UChaosWheeledVehicleMovementComponent* Movement = Owner->FindComponentByClass<UChaosWheeledVehicleMovementComponent>())
        {
            Movement->SetThrottleInput(FMath::Clamp(Command.Throttle01, 0.0f, 1.0f));
            Movement->SetBrakeInput(FMath::Clamp(Command.Brake01, 0.0f, 1.0f));
            Movement->SetSteeringInput(FMath::Clamp(Command.Steering, -1.0f, 1.0f));
            Movement->SetHandbrakeInput(Command.bHandbrake);
        }
    }
}

void UTricityTrafficAgentComponent::AdvanceRoute(float DistanceM)
{
    RouteProgress.DistanceAlongLaneM += FMath::Max(0.0f, DistanceM);
    while (RouteProgress.LaneLengthM > 0.0f && RouteProgress.DistanceAlongLaneM >= RouteProgress.LaneLengthM)
    {
        RouteProgress.DistanceAlongLaneM -= RouteProgress.LaneLengthM;
        ++RouteProgress.LaneIndex;
        RouteProgress.LaneLengthM = 0.0f;
        if (!RouteProgress.LaneIds.IsValidIndex(RouteProgress.LaneIndex))
        {
            RouteProgress.bRouteComplete = true;
            State = ETricityTrafficAgentState::Despawning;
            break;
        }
    }
}

void UTricityTrafficAgentComponent::SetDetailTier(ETricityTrafficDetailTier NewTier)
{
    if (DetailTier == NewTier) return;
    DetailTier = NewTier;
    AActor* Owner = GetOwner();
    if (Owner && Owner->GetClass()->ImplementsInterface(UTricityTrafficVehicleInterface::StaticClass()))
        ITricityTrafficVehicleInterface::Execute_SetTrafficDetailTier(Owner, NewTier);
}
