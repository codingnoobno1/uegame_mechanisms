#include "TricityPredictiveStreamingSourceComponent.h"

#include "GameFramework/Actor.h"
#include "TricityPredictiveDemand.h"

UTricityPredictiveStreamingSourceComponent::UTricityPredictiveStreamingSourceComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
	TargetBehavior = EStreamingSourceTargetBehavior::Include;
	Priority = EStreamingSourcePriority::High;
	DisableStreamingSource();
}

void UTricityPredictiveStreamingSourceComponent::BeginPlay()
{
	Super::BeginPlay();
	TargetBehavior = EStreamingSourceTargetBehavior::Include;
	Priority = EStreamingSourcePriority::High;
	DisableSupplementalSource();
}

void UTricityPredictiveStreamingSourceComponent::DisableSupplementalSource()
{
	DisableStreamingSource();
	Shapes.Reset();
	bHadActiveDemand = false;
}

void UTricityPredictiveStreamingSourceComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	AActor* Owner = GetOwner();
	FTricityPredictiveDemandInput DemandInput;
	DemandInput.Velocity = IsValid(Owner) ? Owner->GetVelocity() : FVector::ZeroVector;
	DemandInput.PreviousForward = PreviousFlatForward;
	DemandInput.bHadActiveDemand = bHadActiveDemand;
	DemandInput.bHasTargetGrids = IsValid(Owner) && !TargetGrids.IsEmpty();
	DemandInput.MinSpeedMps = MinimumSpeedMps;
	DemandInput.LookAheadSeconds = LookAheadSeconds;
	DemandInput.MaxLeadDistanceM = MaxLeadDistanceM;
	const FTricityPredictiveDemandResult Demand = EvaluateTricityPredictiveDemand(DemandInput);
	if (!Demand.bActive)
	{
		if (bHadActiveDemand || Demand.bReleasedObsolete)
		{
			DisableSupplementalSource();
		}
		return;
	}

	if (!IsValid(Owner))
	{
		DisableSupplementalSource();
		return;
	}

	bHadActiveDemand = true;
	PreviousFlatForward = Demand.Forward;
	const FVector Forward = Demand.Forward;
	const float LeadCm = Demand.LeadCm;
	const FTransform OwnerTransform = Owner->GetActorTransform();

	FStreamingSourceShape Shape;
	Shape.bUseGridLoadingRange = false;
	Shape.Radius = FMath::Max(100.0f, LookAheadRadiusM * 100.0f);
	Shape.bIsSector = true;
	Shape.SectorAngle = FMath::Clamp(ForwardSectorAngleDegrees, 30.0f, 360.0f);
	Shape.Location = OwnerTransform.InverseTransformVectorNoScale(Forward * LeadCm);
	Shape.Rotation = (Forward.Rotation() - Owner->GetActorRotation()).GetNormalized();
	Shapes = { Shape };
	EnableStreamingSource();
}

void UTricityPredictiveStreamingSourceComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	DisableSupplementalSource();
	Super::EndPlay(EndPlayReason);
}
