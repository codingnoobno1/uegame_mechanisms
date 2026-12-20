#include "TricityInteriorV3Types.h"

namespace TricityInteriorV3
{
	const TCHAR* ToString(ETricityTransitionState State)
	{
		switch (State)
		{
		case ETricityTransitionState::Exterior: return TEXT("Exterior");
		case ETricityTransitionState::RemoteInterior: return TEXT("RemoteInterior");
		case ETricityTransitionState::Preparing: return TEXT("Preparing");
		case ETricityTransitionState::AwaitingDestination: return TEXT("AwaitingDestination");
		case ETricityTransitionState::Validating: return TEXT("Validating");
		case ETricityTransitionState::Transferring: return TEXT("Transferring");
		case ETricityTransitionState::PhysicalInterior: return TEXT("PhysicalInterior");
		case ETricityTransitionState::Balcony: return TEXT("Balcony");
		case ETricityTransitionState::Airborne: return TEXT("Airborne");
		case ETricityTransitionState::Recovering: return TEXT("Recovering");
		}
		return TEXT("?");
	}

	const TCHAR* ToString(ETricityUnitState State)
	{
		switch (State)
		{
		case ETricityUnitState::Unloaded: return TEXT("Unloaded");
		case ETricityUnitState::Loading: return TEXT("Loading");
		case ETricityUnitState::Loaded: return TEXT("Loaded");
		case ETricityUnitState::Ready: return TEXT("Ready");
		case ETricityUnitState::Releasing: return TEXT("Releasing");
		case ETricityUnitState::Failed: return TEXT("Failed");
		}
		return TEXT("?");
	}

	const TCHAR* ToString(ETricityUnitPlacement Placement)
	{
		return Placement == ETricityUnitPlacement::Physical ? TEXT("P") : TEXT("R");
	}

	const TCHAR* ToString(ETricityOpeningType Type)
	{
		switch (Type)
		{
		case ETricityOpeningType::ClosedWindow: return TEXT("ClosedWindow");
		case ETricityOpeningType::GlassWall: return TEXT("GlassWall");
		case ETricityOpeningType::OpenableWindow: return TEXT("OpenableWindow");
		case ETricityOpeningType::Balcony: return TEXT("Balcony");
		case ETricityOpeningType::Terrace: return TEXT("Terrace");
		case ETricityOpeningType::Rooftop: return TEXT("Rooftop");
		case ETricityOpeningType::LiftDoor: return TEXT("LiftDoor");
		case ETricityOpeningType::Entrance: return TEXT("Entrance");
		}
		return TEXT("?");
	}

	bool ParseOpeningType(const FString& Text, ETricityOpeningType& Out)
	{
		static const ETricityOpeningType All[] = {
			ETricityOpeningType::ClosedWindow, ETricityOpeningType::GlassWall, ETricityOpeningType::OpenableWindow,
			ETricityOpeningType::Balcony, ETricityOpeningType::Terrace, ETricityOpeningType::Rooftop,
			ETricityOpeningType::LiftDoor, ETricityOpeningType::Entrance };
		for (ETricityOpeningType Type : All)
		{
			if (Text.Equals(ToString(Type), ESearchCase::IgnoreCase))
			{
				Out = Type;
				return true;
			}
		}
		return false;
	}

	bool ParseInteriorMode(const FString& Text, ETricityInteriorMode& Out)
	{
		if (Text.Equals(TEXT("Physical"), ESearchCase::IgnoreCase) || Text.Equals(TEXT("A"), ESearchCase::IgnoreCase)) { Out = ETricityInteriorMode::Physical; return true; }
		if (Text.Equals(TEXT("Remote"), ESearchCase::IgnoreCase) || Text.Equals(TEXT("B"), ESearchCase::IgnoreCase)) { Out = ETricityInteriorMode::Remote; return true; }
		if (Text.Equals(TEXT("Hybrid"), ESearchCase::IgnoreCase) || Text.Equals(TEXT("C"), ESearchCase::IgnoreCase)) { Out = ETricityInteriorMode::Hybrid; return true; }
		return false;
	}

	bool ParseShellKind(const FString& Text, ETricityShellKind& Out)
	{
		if (Text.Equals(TEXT("Open"), ESearchCase::IgnoreCase)) { Out = ETricityShellKind::Open; return true; }
		if (Text.Equals(TEXT("ProxyFill"), ESearchCase::IgnoreCase)) { Out = ETricityShellKind::ProxyFill; return true; }
		if (Text.Equals(TEXT("Closed"), ESearchCase::IgnoreCase)) { Out = ETricityShellKind::Closed; return true; }
		return false;
	}

	bool IsTraversableExterior(const FTricityOpeningSpec& Opening)
	{
		switch (Opening.Type)
		{
		case ETricityOpeningType::Balcony:
		case ETricityOpeningType::Terrace:
		case ETricityOpeningType::Rooftop:
			return true;
		case ETricityOpeningType::OpenableWindow:
			return Opening.bTraversable;
		default:
			return false;
		}
	}

	bool IsSeam(ETricityOpeningType Type)
	{
		return Type == ETricityOpeningType::LiftDoor || Type == ETricityOpeningType::Entrance;
	}

	bool IsInsideOpening(const FTricityOpeningSpec& Opening, const FVector& UnitLocalCm)
	{
		const FVector P = Opening.GetLocalTransform().InverseTransformPosition(UnitLocalCm);
		return FMath::Abs(P.X) <= Opening.ExtentCm.X && FMath::Abs(P.Y) <= Opening.ExtentCm.Y && FMath::Abs(P.Z) <= Opening.ExtentCm.Z;
	}

	bool IsTransferInFlight(ETricityTransitionState State)
	{
		return State == ETricityTransitionState::Preparing
			|| State == ETricityTransitionState::AwaitingDestination
			|| State == ETricityTransitionState::Validating
			|| State == ETricityTransitionState::Transferring;
	}

	bool IsTransitionAllowed(ETricityTransitionState From, ETricityTransitionState To)
	{
		using S = ETricityTransitionState;
		if (From == To)
		{
			return true;
		}
		// Recovery may interrupt anything except an atomic transfer frame; it returns to any stable state.
		if (To == S::Recovering)
		{
			return From != S::Transferring;
		}
		if (From == S::Recovering)
		{
			return To == S::Exterior || To == S::PhysicalInterior || To == S::RemoteInterior || To == S::Balcony;
		}
		// A cancelled or rolled-back request returns to the stable state it started from.
		if (IsTransferInFlight(From) && (To == S::RemoteInterior || To == S::PhysicalInterior || To == S::Exterior || To == S::Balcony))
		{
			return true;
		}
		switch (From)
		{
		case S::Exterior: return To == S::PhysicalInterior || To == S::RemoteInterior || To == S::Airborne || To == S::Preparing;
		case S::RemoteInterior: return To == S::Preparing || To == S::Exterior;
		case S::Preparing: return To == S::AwaitingDestination;
		case S::AwaitingDestination: return To == S::Validating;
		case S::Validating: return To == S::Transferring || To == S::AwaitingDestination;
		case S::Transferring: return false; // only the stable states above
		case S::PhysicalInterior: return To == S::Balcony || To == S::Exterior || To == S::Airborne || To == S::Preparing;
		case S::Balcony: return To == S::PhysicalInterior || To == S::Airborne || To == S::Exterior || To == S::Preparing;
		case S::Airborne: return To == S::Exterior || To == S::Balcony || To == S::PhysicalInterior;
		default: return false;
		}
	}

	FName MakeUnitId(FName SlotId, int32 Floor)
	{
		return FName(*FString::Printf(TEXT("%s_F%02d"), *SlotId.ToString(), Floor));
	}

	FName MakeInstanceKey(FName BuildingId, FName UnitId, ETricityUnitPlacement Placement)
	{
		return FName(*FString::Printf(TEXT("%s/%s/%s"), *BuildingId.ToString(), *UnitId.ToString(), ToString(Placement)));
	}
}

// ---------------------------------------------------------------------------------------------------------------------

float FTricityFloorMath::FloorBaseZ(const FTricityBuildingSpec& Spec, int32 Floor)
{
	for (const FTricityFloorOverride& Override : Spec.FloorZOverrides)
	{
		if (Override.Floor == Floor)
		{
			return Override.ZCm;
		}
	}
	return Spec.GroundFloorZCm + Floor * Spec.FloorHeightCm;
}

int32 FTricityFloorMath::FloorAt(const FTricityBuildingSpec& Spec, float LocalZ)
{
	if (Spec.Floors <= 0)
	{
		return -1;
	}
	if (LocalZ < FloorBaseZ(Spec, 0) - Spec.FloorHeightCm)
	{
		return -1;
	}
	// Overrides may make floors uneven, so walk from the top.
	for (int32 Floor = Spec.Floors - 1; Floor > 0; --Floor)
	{
		if (LocalZ >= FloorBaseZ(Spec, Floor))
		{
			return Floor;
		}
	}
	return 0;
}

int32 FTricityFloorMath::FloorAtWithHysteresis(const FTricityBuildingSpec& Spec, float LocalZ, int32 PreviousFloor, float HysteresisCm)
{
	const int32 Raw = FloorAt(Spec, LocalZ);
	if (PreviousFloor < 0 || PreviousFloor >= Spec.Floors || Raw == PreviousFloor || Raw < 0)
	{
		return Raw;
	}
	const float Base = FloorBaseZ(Spec, PreviousFloor);
	const float Top = PreviousFloor + 1 < Spec.Floors ? FloorBaseZ(Spec, PreviousFloor + 1) : Base + Spec.FloorHeightCm;
	if (LocalZ >= Base - HysteresisCm && LocalZ < Top + HysteresisCm)
	{
		return PreviousFloor;
	}
	return Raw;
}

// ---------------------------------------------------------------------------------------------------------------------

bool FTricitySpatialMapping::IsUnitScale(const FTransform& T, double Tolerance)
{
	return T.GetScale3D().Equals(FVector::OneVector, Tolerance);
}

bool FTricitySpatialMapping::IsUpright(const FTransform& T, double ToleranceDeg)
{
	const FRotator R = T.GetRotation().Rotator();
	return FMath::Abs(FRotator::NormalizeAxis(R.Pitch)) <= ToleranceDeg && FMath::Abs(FRotator::NormalizeAxis(R.Roll)) <= ToleranceDeg;
}

FTricityMappingCheck FTricitySpatialMapping::Validate(const FTransform& Source, const FTransform& Dest, FName SourceTemplate, FName DestTemplate, int32 SourceRevision, int32 DestRevision)
{
	FTricityMappingCheck Check;
	if (Source.ContainsNaN() || Dest.ContainsNaN())
	{
		Check.Reason = TEXT("nan_transform");
		return Check;
	}
	if (SourceTemplate.IsNone() || SourceTemplate != DestTemplate)
	{
		Check.Reason = FString::Printf(TEXT("template_mismatch %s != %s"), *SourceTemplate.ToString(), *DestTemplate.ToString());
		return Check;
	}
	if (SourceRevision != DestRevision)
	{
		Check.Reason = FString::Printf(TEXT("template_revision_mismatch %d != %d"), SourceRevision, DestRevision);
		return Check;
	}
	if (!IsUnitScale(Source) || !IsUnitScale(Dest))
	{
		Check.Reason = TEXT("non_unit_scale");
		return Check;
	}
	if (!IsUpright(Source) || !IsUpright(Dest))
	{
		Check.Reason = TEXT("not_upright");
		return Check;
	}
	Check.bValid = true;
	Check.Reason = TEXT("ok");
	return Check;
}

FTransform FTricitySpatialMapping::MapPose(const FTransform& Pose, const FTransform& Source, const FTransform& Dest)
{
	return Pose.GetRelativeTransform(Source) * Dest;
}

FVector FTricitySpatialMapping::MapPosition(const FVector& Position, const FTransform& Source, const FTransform& Dest)
{
	return Dest.TransformPosition(Source.InverseTransformPosition(Position));
}

FVector FTricitySpatialMapping::MapDirection(const FVector& Direction, const FTransform& Source, const FTransform& Dest)
{
	return (Dest.GetRotation() * Source.GetRotation().Inverse()).RotateVector(Direction);
}

FRotator FTricitySpatialMapping::MapRotation(const FRotator& Rotation, const FTransform& Source, const FTransform& Dest)
{
	return ((Dest.GetRotation() * Source.GetRotation().Inverse()) * Rotation.Quaternion()).Rotator();
}

// ---------------------------------------------------------------------------------------------------------------------

bool FTricityHoldLedger::Add(FName Key, FName Reason)
{
	TSet<FName>& Reasons = Holds.FindOrAdd(Key);
	const bool bWasFree = Reasons.Num() == 0;
	Reasons.Add(Reason);
	return bWasFree;
}

bool FTricityHoldLedger::Remove(FName Key, FName Reason)
{
	TSet<FName>* Reasons = Holds.Find(Key);
	if (!Reasons)
	{
		return false;
	}
	Reasons->Remove(Reason);
	if (Reasons->Num() == 0)
	{
		Holds.Remove(Key);
		return true;
	}
	return false;
}

int32 FTricityHoldLedger::RemoveReason(FName Reason)
{
	int32 Freed = 0;
	for (auto It = Holds.CreateIterator(); It; ++It)
	{
		if (It.Value().Remove(Reason) > 0 && It.Value().Num() == 0)
		{
			It.RemoveCurrent();
			++Freed;
		}
	}
	return Freed;
}

bool FTricityHoldLedger::IsHeld(FName Key) const
{
	const TSet<FName>* Reasons = Holds.Find(Key);
	return Reasons && Reasons->Num() > 0;
}

bool FTricityHoldLedger::HasReason(FName Key, FName Reason) const
{
	const TSet<FName>* Reasons = Holds.Find(Key);
	return Reasons && Reasons->Contains(Reason);
}

// ---------------------------------------------------------------------------------------------------------------------

float FTricityFallMath::TimeToFall(float HeightCm, float VzCmPerS, float GravityZ)
{
	const float G = FMath::Max(1.f, FMath::Abs(GravityZ));
	const float H = FMath::Max(0.f, HeightCm);
	// H = Vz t + 0.5 g t^2 with downward positive: 0.5 g t^2 - Vz t - H = 0
	const float Disc = VzCmPerS * VzCmPerS + 2.f * G * H;
	return (VzCmPerS + FMath::Sqrt(FMath::Max(0.f, Disc))) / G;
}

void FTricityFallMath::LandingReservation(const FVector& PositionCm, const FVector& VelocityCmPerS, float GroundZ, float GravityZ, float BaseRadiusCm, FVector& OutCentre, float& OutRadiusCm)
{
	const float T = TimeToFall(PositionCm.Z - GroundZ, VelocityCmPerS.Z, GravityZ);
	const FVector2D Horizontal(VelocityCmPerS.X, VelocityCmPerS.Y);
	const FVector2D Drift = Horizontal * T;
	// Centre halfway along the drift so the circle covers start and end; air control adds a 25 % margin.
	OutCentre = FVector(PositionCm.X + Drift.X * 0.5f, PositionCm.Y + Drift.Y * 0.5f, GroundZ);
	OutRadiusCm = BaseRadiusCm + Drift.Size() * 0.5f * 1.25f;
}
