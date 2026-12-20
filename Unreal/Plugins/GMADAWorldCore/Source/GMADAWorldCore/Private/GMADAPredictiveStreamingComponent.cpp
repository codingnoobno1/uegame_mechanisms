#include "GMADAPredictiveStreamingComponent.h"

#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GMADAGeoSubsystem.h"
#include "GMADASectorStreamingSubsystem.h"
#include "GMADAWorldCore.h"
#include "GMADAWorldSubsystem.h"
#include "HAL/IConsoleManager.h"

namespace
{
	TAutoConsoleVariable<int32> CVarPredictorEnable(
		TEXT("gmada.Predictor.Enable"), 1,
		TEXT("GMADA predictive streaming: 1 publishes the sectors ahead of the player, 0 releases them."),
		ECVF_Default);

	TAutoConsoleVariable<int32> CVarPredictorDebug(
		TEXT("gmada.Predictor.Debug"), 0,
		TEXT("Draws the predicted paths (orange arc, grey straight branch, cyan route) and sector entry points."),
		ECVF_Default);

	constexpr double TeleportCmPerSecond = 15000.0;
	constexpr double BranchFocusMoveCm = 2500.0;
	constexpr double RepublishSeconds = 1.0;
	const FName PredictionCategory(TEXT("prediction"));
	const FName PredictionProfileName(TEXT("default"));

	/** Closest point on a polyline in the horizontal plane. */
	void ClosestOnPolyline(const TArray<FVector>& Line, const FVector& Point, int32& OutSegment, double& OutAlpha, double& OutDistanceCm)
	{
		OutSegment = 0;
		OutAlpha = 0.0;
		OutDistanceCm = TNumericLimits<double>::Max();
		const FVector2D P(Point);
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			const FVector2D A(Line[Index]);
			const FVector2D B(Line[Index + 1]);
			const FVector2D AB = B - A;
			const double LengthSquared = AB.SizeSquared();
			const double Alpha = LengthSquared > KINDA_SMALL_NUMBER ? FMath::Clamp(FVector2D::DotProduct(P - A, AB) / LengthSquared, 0.0, 1.0) : 0.0;
			const double Distance = FVector2D::Distance(P, A + AB * Alpha);
			if (Distance < OutDistanceCm)
			{
				OutDistanceCm = Distance;
				OutSegment = Index;
				OutAlpha = Alpha;
			}
		}
	}

	/** The polyline from a point on segment Segment onward, LengthCm long. */
	TArray<FVector> WalkPolyline(const TArray<FVector>& Line, int32 Segment, double Alpha, double LengthCm)
	{
		TArray<FVector> Out;
		if (!Line.IsValidIndex(Segment + 1))
		{
			return Out;
		}
		FVector Cursor = FMath::Lerp(Line[Segment], Line[Segment + 1], Alpha);
		Out.Add(Cursor);
		double Remaining = LengthCm;
		for (int32 Next = Segment + 1; Next < Line.Num() && Remaining > 0.0; ++Next)
		{
			const double Step = FVector::Dist2D(Cursor, Line[Next]);
			if (Step >= Remaining)
			{
				Out.Add(Cursor + (Line[Next] - Cursor) * (Remaining / FMath::Max(Step, KINDA_SMALL_NUMBER)));
				break;
			}
			Remaining -= Step;
			Cursor = Line[Next];
			Out.Add(Cursor);
		}
		return Out;
	}

	bool FocusMoved(const TMap<FName, FVector>& Previous, const TMap<FName, FVector>& Current)
	{
		for (const TPair<FName, FVector>& Pair : Current)
		{
			const FVector* Old = Previous.Find(Pair.Key);
			if (!Old || FVector::DistSquared2D(*Old, Pair.Value) > FMath::Square(BranchFocusMoveCm))
			{
				return true;
			}
		}
		return false;
	}
}

double GMADALookaheadMetres(const FGMADAPredictionSettings& Settings, double SpeedMetresPerSecond)
{
	const double Speed = FMath::Max(0.0, SpeedMetresPerSecond);
	const double Cap = FMath::Max(Settings.BaseMetres, Settings.MaxMetres);
	return FMath::Clamp(Settings.BaseMetres + Speed * Settings.ColdP99Seconds * Settings.SafetyFactor, 0.0, Cap);
}

FGMADAPredictionResult EvaluateGMADAPrediction(const FGMADAPredictionSettings& Settings, const FGMADAPredictionInput& Input)
{
	FGMADAPredictionResult Result;
	const FVector Velocity2D(Input.VelocityCmPerSecond.X, Input.VelocityCmPerSecond.Y, 0.0);
	Result.SpeedMetresPerSecond = Velocity2D.Size() / 100.0;
	Result.bMoving = Result.SpeedMetresPerSecond >= Settings.MinSpeedMetresPerSecond;
	Result.LookaheadMetres = GMADALookaheadMetres(Settings, Result.bMoving ? Result.SpeedMetresPerSecond : 0.0);

	if (Result.bMoving)
	{
		Result.Forward = Velocity2D.GetSafeNormal();
		const FVector Previous = FVector(Input.PreviousForward.X, Input.PreviousForward.Y, 0.0).GetSafeNormal();
		Result.bUTurn = !Previous.IsNearlyZero() && FVector::DotProduct(Previous, Result.Forward) < Settings.UTurnDot;

		const double Spacing = FMath::Max(1.0, Settings.SampleSpacingMetres);
		const int32 Steps = FMath::Clamp(FMath::CeilToInt32(Result.LookaheadMetres / Spacing), 1, 512);
		const double StepMetres = Result.LookaheadMetres / Steps;
		const double YawRate = FMath::Clamp(Input.YawRateDegPerSecond, -Settings.MaxYawRateDegPerSecond, Settings.MaxYawRateDegPerSecond);
		const double StepYawDegrees = YawRate * (StepMetres / Result.SpeedMetresPerSecond);
		double Heading = FMath::Atan2(Result.Forward.Y, Result.Forward.X);
		double Turned = 0.0;
		FVector Cursor = Input.PositionCm;
		Result.KinematicPathCm.Reserve(Steps + 1);
		Result.KinematicPathCm.Add(Cursor);
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			if (FMath::Abs(Turned + StepYawDegrees) <= Settings.MaxArcDegrees)
			{
				Turned += StepYawDegrees;
				Heading += FMath::DegreesToRadians(StepYawDegrees);
			}
			Cursor += FVector(FMath::Cos(Heading), FMath::Sin(Heading), 0.0) * (StepMetres * 100.0);
			Result.KinematicPathCm.Add(Cursor);
		}

		if (Settings.MaxSpeculativeBranches >= 2 && FMath::Abs(YawRate) >= Settings.StraightBranchYawDegPerSecond)
		{
			Result.StraightPathCm = { Input.PositionCm, Input.PositionCm + Result.Forward * (Result.LookaheadMetres * 100.0) };
		}
	}

	if (Input.RouteCm.Num() >= 2)
	{
		int32 Segment = 0;
		double Alpha = 0.0;
		double DistanceCm = 0.0;
		ClosestOnPolyline(Input.RouteCm, Input.PositionCm, Segment, Alpha, DistanceCm);
		Result.RouteOffsetMetres = DistanceCm / 100.0;
		Result.bOnRoute = DistanceCm <= Settings.OffRouteMetres * 100.0;
		if (Result.bOnRoute)
		{
			Result.RoutePathCm = WalkPolyline(Input.RouteCm, Segment, Alpha, Result.LookaheadMetres * 100.0);
		}
	}
	return Result;
}

UGMADAPredictiveStreamingComponent::UGMADAPredictiveStreamingComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	Kinematic.Class = EGMADADemandClass::Speculative;
	Route.Class = EGMADADemandClass::Navigation;
}

void UGMADAPredictiveStreamingComponent::BeginPlay()
{
	Super::BeginPlay();
	ConsumerId = FName(*GetPathName());
	const FString Base = FString::Printf(TEXT("%s#%u"), *GetNameSafe(GetOwner()), GetUniqueID());
	Kinematic.DemandId = FName(*(Base + TEXT(".kinematic")));
	Route.DemandId = FName(*(Base + TEXT(".route")));
	if (UWorld* World = GetWorld())
	{
		if (UGMADAWorldSubsystem* WorldCore = World->GetSubsystem<UGMADAWorldSubsystem>())
		{
			PilotHandle = WorldCore->OnPilotStateChanged.AddUObject(this, &UGMADAPredictiveStreamingComponent::HandlePilotStateChanged);
		}
	}
	LoadSettings();
}

void UGMADAPredictiveStreamingComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ReleaseAll();
	if (UWorld* World = GetWorld())
	{
		if (UGMADAWorldSubsystem* WorldCore = World->GetSubsystem<UGMADAWorldSubsystem>())
		{
			WorldCore->OnPilotStateChanged.Remove(PilotHandle);
		}
	}
	PilotHandle.Reset();
	Super::EndPlay(EndPlayReason);
}

void UGMADAPredictiveStreamingComponent::HandlePilotStateChanged(bool bActive, uint32 Generation)
{
	if (bActive)
	{
		LoadSettings();
		return;
	}
	ResetBranch(Kinematic);
	ResetBranch(Route);
	RebuildSectorsAhead();
}

void UGMADAPredictiveStreamingComponent::LoadSettings()
{
	Settings = FGMADAPredictionSettings();
	const UWorld* World = GetWorld();
	const UGMADAWorldSubsystem* WorldCore = World ? World->GetSubsystem<UGMADAWorldSubsystem>() : nullptr;
	if (!WorldCore)
	{
		return;
	}
	const FGMADAProfileLibrary& Profiles = WorldCore->GetProfiles();
	auto Read = [&Profiles](const TCHAR* Key, double Default, double Min, double Max)
	{
		return FMath::Clamp(Profiles.GetNumber(PredictionCategory, PredictionProfileName, Key, Default), Min, Max);
	};
	Settings.BaseMetres = Read(TEXT("base_m"), Settings.BaseMetres, 0.0, 500.0);
	Settings.ColdP99Seconds = Read(TEXT("cold_p99_s"), Settings.ColdP99Seconds, 0.0, 30.0);
	Settings.SafetyFactor = Read(TEXT("safety"), Settings.SafetyFactor, 1.0, 5.0);
	Settings.MaxMetres = Read(TEXT("max_m"), Settings.MaxMetres, 50.0, 5000.0);
	Settings.MinSpeedMetresPerSecond = Read(TEXT("min_speed_mps"), Settings.MinSpeedMetresPerSecond, 0.1, 20.0);
	Settings.SampleSpacingMetres = Read(TEXT("spacing_m"), Settings.SampleSpacingMetres, 5.0, 200.0);
	Settings.MaxYawRateDegPerSecond = Read(TEXT("max_yaw_dps"), Settings.MaxYawRateDegPerSecond, 0.0, 180.0);
	Settings.MaxArcDegrees = Read(TEXT("max_arc_deg"), Settings.MaxArcDegrees, 0.0, 180.0);
	Settings.StraightBranchYawDegPerSecond = Read(TEXT("straight_branch_yaw_dps"), Settings.StraightBranchYawDegPerSecond, 0.0, 180.0);
	Settings.MaxSpeculativeBranches = FMath::RoundToInt32(Read(TEXT("max_speculative_branches"), Settings.MaxSpeculativeBranches, 1.0, 2.0));
	Settings.OffRouteMetres = Read(TEXT("off_route_m"), Settings.OffRouteMetres, 5.0, 500.0);
	Settings.GraceSeconds = Read(TEXT("grace_s"), Settings.GraceSeconds, 0.0, 30.0);
	Settings.UTurnDot = Read(TEXT("u_turn_dot"), Settings.UTurnDot, -1.0, 0.9);
	Settings.UpdateIntervalSeconds = Read(TEXT("update_interval_s"), Settings.UpdateIntervalSeconds, 0.05, 2.0);
}

UGMADASectorStreamingSubsystem* UGMADAPredictiveStreamingComponent::GetStreaming() const
{
	UWorld* World = GetWorld();
	return World ? World->GetSubsystem<UGMADASectorStreamingSubsystem>() : nullptr;
}

void UGMADAPredictiveStreamingComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	Accumulator += DeltaTime;
	if (Accumulator < Settings.UpdateIntervalSeconds)
	{
		return;
	}
	const float Elapsed = Accumulator;
	Accumulator = 0.f;
	Sample(Elapsed);
}

void UGMADAPredictiveStreamingComponent::Sample(float ElapsedSeconds)
{
	const AActor* Owner = GetOwner();
	if (!Owner)
	{
		return;
	}
	if (CVarPredictorEnable.GetValueOnGameThread() == 0)
	{
		if (Kinematic.bHeld || Route.bHeld || SectorsAhead.Num() > 0)
		{
			ReleaseAll();
		}
		bHasPosition = false;
		return;
	}

	const FVector Position = Owner->GetActorLocation();
	if (!bHasPosition)
	{
		LastPosition = Position;
		bHasPosition = true;
		return;
	}
	const double Dt = FMath::Max(double(ElapsedSeconds), 1e-3);
	FVector Velocity = (Position - LastPosition) / Dt;
	Velocity.Z = 0.0;
	LastPosition = Position;
	if (Velocity.Size() > TeleportCmPerSecond)
	{
		CancelBranch();
		SmoothedVelocity = FVector::ZeroVector;
		YawRateDegPerSecond = 0.0;
		bHasHeading = false;
		LastForward = FVector::ZeroVector;
		return;
	}
	SmoothedVelocity = FMath::Lerp(SmoothedVelocity, Velocity, 0.5);

	if (SmoothedVelocity.Size() / 100.0 >= Settings.MinSpeedMetresPerSecond)
	{
		const double Heading = FMath::Atan2(SmoothedVelocity.Y, SmoothedVelocity.X);
		if (bHasHeading)
		{
			const double Rate = FMath::RadiansToDegrees(FMath::FindDeltaAngleRadians(LastHeadingRadians, Heading)) / Dt;
			YawRateDegPerSecond = FMath::Lerp(YawRateDegPerSecond, Rate, 0.5);
		}
		LastHeadingRadians = Heading;
		bHasHeading = true;
	}
	else
	{
		bHasHeading = false;
		YawRateDegPerSecond = 0.0;
	}
	Publish(Position, SmoothedVelocity, YawRateDegPerSecond);
}

bool UGMADAPredictiveStreamingComponent::UpdateTrajectory(const FVector& Forward, float SpeedMetresPerSecond)
{
	const AActor* Owner = GetOwner();
	if (!Owner || CVarPredictorEnable.GetValueOnGameThread() == 0)
	{
		return false;
	}
	return Publish(Owner->GetActorLocation(), Forward.GetSafeNormal2D() * (double(SpeedMetresPerSecond) * 100.0), YawRateDegPerSecond);
}

bool UGMADAPredictiveStreamingComponent::Publish(const FVector& PositionCm, const FVector& VelocityCmPerSecond, double YawRate)
{
	UWorld* World = GetWorld();
	const UGMADAGeoSubsystem* Geo = World ? World->GetSubsystem<UGMADAGeoSubsystem>() : nullptr;
	UGMADASectorStreamingSubsystem* Streaming = GetStreaming();
	if (!Geo || !Geo->HasSnapshot() || !Streaming || !Streaming->IsActive())
	{
		return false;
	}

	FGMADAPredictionInput Input;
	Input.PositionCm = PositionCm;
	Input.VelocityCmPerSecond = VelocityCmPerSecond;
	Input.YawRateDegPerSecond = YawRate;
	Input.PreviousForward = LastForward;
	if (RouteSource && !RouteSource(Input.RouteCm))
	{
		Input.RouteCm.Reset();
	}
	LastResult = EvaluateGMADAPrediction(Settings, Input);
	if (LastResult.bMoving)
	{
		LastForward = LastResult.Forward;
	}
	if (LastResult.bUTurn)
	{
		UE_LOG(LogGMADAWorldCore, Verbose, TEXT("[GMADA] predictor %s: U-turn, speculative branch cancelled"), *GetNameSafe(GetOwner()));
		CancelBranch();
	}

	const double Now = World->GetRealTimeSeconds();
	TMap<FName, FGMADARouteCrossing> KinematicCrossings;
	if (LastResult.bMoving)
	{
		CollectCrossings(*Geo, *Streaming, LastResult.KinematicPathCm, KinematicCrossings);
		CollectCrossings(*Geo, *Streaming, LastResult.StraightPathCm, KinematicCrossings);
	}
	TMap<FName, FGMADARouteCrossing> RouteCrossings;
	CollectCrossings(*Geo, *Streaming, LastResult.RoutePathCm, RouteCrossings);

	const double Speed = FMath::Max(LastResult.SpeedMetresPerSecond, Settings.MinSpeedMetresPerSecond);
	bool bChanged = UpdateBranch(Kinematic, KinematicCrossings, Speed, Now);
	bChanged |= UpdateBranch(Route, RouteCrossings, Speed, Now);
	if (bChanged)
	{
		RebuildSectorsAhead();
	}

#if ENABLE_DRAW_DEBUG
	if (CVarPredictorDebug.GetValueOnGameThread() != 0)
	{
		const float Life = float(Settings.UpdateIntervalSeconds) + 0.05f;
		auto DrawPath = [World, Life](const TArray<FVector>& Path, const FColor& Color)
		{
			for (int32 Index = 0; Index + 1 < Path.Num(); ++Index)
			{
				DrawDebugLine(World, Path[Index] + FVector(0, 0, 150), Path[Index + 1] + FVector(0, 0, 150), Color, false, Life, 0, 12.f);
			}
		};
		DrawPath(LastResult.KinematicPathCm, FColor::Orange);
		DrawPath(LastResult.StraightPathCm, FColor(160, 160, 160));
		DrawPath(LastResult.RoutePathCm, FColor::Cyan);
		for (const FBranch* Branch : { &Kinematic, &Route })
		{
			for (const TPair<FName, FBranchEntry>& Entry : Branch->Entries)
			{
				DrawDebugSphere(World, Entry.Value.FocusCm + FVector(0, 0, 200), 250.f, 8, Branch == &Route ? FColor::Cyan : FColor::Orange, false, Life);
			}
		}
	}
#endif
	return bChanged;
}

void UGMADAPredictiveStreamingComponent::CollectCrossings(const UGMADAGeoSubsystem& Geo, const UGMADASectorStreamingSubsystem& Streaming, const TArray<FVector>& PathCm, TMap<FName, FGMADARouteCrossing>& InOut) const
{
	if (PathCm.Num() < 2)
	{
		return;
	}
	for (const FGMADARouteCrossing& Crossing : Geo.LocateAlong(PathCm, Settings.SampleSpacingMetres))
	{
		if (Crossing.bAtStart)
		{
			continue;
		}
		const FGMADASectorDescriptor* Sector = Geo.FindSector(Crossing.SectorId);
		if (!Sector || Sector->Role == EGMADASectorRole::Administrative || !Streaming.HasProviderFor(Crossing.SectorId))
		{
			continue;
		}
		FGMADARouteCrossing* Existing = InOut.Find(Crossing.SectorId);
		if (!Existing)
		{
			InOut.Add(Crossing.SectorId, Crossing);
		}
		else if (Crossing.DistanceMetres < Existing->DistanceMetres)
		{
			*Existing = Crossing;
		}
	}
}

bool UGMADAPredictiveStreamingComponent::UpdateBranch(FBranch& Branch, const TMap<FName, FGMADARouteCrossing>& Crossings, double SpeedMetresPerSecond, double Now)
{
	for (const TPair<FName, FGMADARouteCrossing>& Pair : Crossings)
	{
		FBranchEntry& Entry = Branch.Entries.FindOrAdd(Pair.Key);
		Entry.FocusCm = Pair.Value.EntryCm;
		Entry.DistanceMetres = Pair.Value.DistanceMetres;
		Entry.LastSeenSeconds = Now;
	}
	for (auto It = Branch.Entries.CreateIterator(); It; ++It)
	{
		if (Now - It.Value().LastSeenSeconds > Settings.GraceSeconds)
		{
			It.RemoveCurrent();
		}
	}

	UGMADASectorStreamingSubsystem* Streaming = GetStreaming();
	if (Branch.Entries.Num() == 0)
	{
		if (!Branch.bHeld && Branch.Published.Num() == 0)
		{
			return false;
		}
		if (Streaming && Branch.bHeld)
		{
			Streaming->ReleaseDemand(Branch.DemandId);
		}
		Branch.bHeld = false;
		Branch.Published.Reset();
		Branch.PublishedFocus.Reset();
		return true;
	}

	TArray<FName> Ids;
	Branch.Entries.GetKeys(Ids);
	Ids.Sort(FNameLexicalLess());
	TMap<FName, FVector> Focus;
	double Nearest = TNumericLimits<double>::Max();
	for (const FName& Id : Ids)
	{
		const FBranchEntry& Entry = Branch.Entries[Id];
		Focus.Add(Id, Entry.FocusCm);
		Nearest = FMath::Min(Nearest, Entry.DistanceMetres);
	}
	const bool bSetChanged = !Branch.bHeld || Ids != Branch.Published;
	if (!bSetChanged && !FocusMoved(Branch.PublishedFocus, Focus) && Now - Branch.PublishedAt < RepublishSeconds)
	{
		return false;
	}
	if (!Streaming)
	{
		return false;
	}

	FGMADADemandRequest Request;
	Request.DemandId = Branch.DemandId;
	Request.ConsumerId = ConsumerId;
	Request.Class = Branch.Class;
	Request.SectorIds = Ids;
	Request.FocusCm = Focus;
	Request.DeadlineSeconds = Now + Nearest / FMath::Max(SpeedMetresPerSecond, 0.1);
	FName Status;
	if (!Streaming->AcquireDemand(Request, Status))
	{
		if (Status != Branch.LastRefusal)
		{
			Branch.LastRefusal = Status;
			UE_LOG(LogGMADAWorldCore, Log, TEXT("[GMADA] predictor %s: %s demand refused (%s)"),
				*GetNameSafe(GetOwner()), GMADADemandClassName(Branch.Class), *Status.ToString());
		}
		const bool bHadPublished = Branch.Published.Num() > 0;
		Branch.bHeld = false;
		Branch.Published.Reset();
		Branch.PublishedFocus.Reset();
		return bHadPublished;
	}
	Branch.LastRefusal = NAME_None;
	Branch.bHeld = true;
	Branch.Published = MoveTemp(Ids);
	Branch.PublishedFocus = MoveTemp(Focus);
	Branch.PublishedAt = Now;
	return bSetChanged;
}

void UGMADAPredictiveStreamingComponent::ResetBranch(FBranch& Branch)
{
	Branch.Entries.Reset();
	Branch.Published.Reset();
	Branch.PublishedFocus.Reset();
	Branch.bHeld = false;
	Branch.PublishedAt = 0.0;
}

void UGMADAPredictiveStreamingComponent::CancelBranch()
{
	const bool bHad = Kinematic.bHeld || Kinematic.Entries.Num() > 0;
	if (Kinematic.bHeld)
	{
		if (UGMADASectorStreamingSubsystem* Streaming = GetStreaming())
		{
			Streaming->ReleaseDemand(Kinematic.DemandId);
		}
	}
	ResetBranch(Kinematic);
	if (bHad)
	{
		RebuildSectorsAhead();
	}
}

void UGMADAPredictiveStreamingComponent::ReleaseAll()
{
	if (Kinematic.bHeld || Route.bHeld)
	{
		if (UGMADASectorStreamingSubsystem* Streaming = GetStreaming())
		{
			Streaming->ReleaseConsumer(ConsumerId);
		}
	}
	ResetBranch(Kinematic);
	ResetBranch(Route);
	RebuildSectorsAhead();
}

void UGMADAPredictiveStreamingComponent::RebuildSectorsAhead()
{
	TMap<FName, double> Distance;
	for (const FBranch* Branch : { &Route, &Kinematic })
	{
		for (const FName& Id : Branch->Published)
		{
			const FBranchEntry* Entry = Branch->Entries.Find(Id);
			const double Metres = Entry ? Entry->DistanceMetres : TNumericLimits<double>::Max();
			double& Best = Distance.FindOrAdd(Id, TNumericLimits<double>::Max());
			Best = FMath::Min(Best, Metres);
		}
	}
	TArray<FName> Ahead;
	Distance.GetKeys(Ahead);
	Ahead.Sort([&Distance](const FName& A, const FName& B)
	{
		const double DA = Distance[A];
		const double DB = Distance[B];
		return DA != DB ? DA < DB : A.LexicalLess(B);
	});
	if (Ahead != SectorsAhead)
	{
		SectorsAhead = MoveTemp(Ahead);
		OnPredictionChanged.Broadcast(SectorsAhead);
	}
}
