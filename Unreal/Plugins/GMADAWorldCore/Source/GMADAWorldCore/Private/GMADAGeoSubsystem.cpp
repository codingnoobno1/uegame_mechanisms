#include "GMADAGeoSubsystem.h"

#include "Engine/World.h"
#include "GMADASectorRegistry.h"

bool UGMADAGeoSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UGMADAGeoSubsystem::Deinitialize()
{
	ClearSnapshot();
	Super::Deinitialize();
}

bool UGMADAGeoSubsystem::InstallSnapshot(UGMADASectorRegistry* InRegistry, const FGMADAProjectedFrame& InFrame)
{
	ClearSnapshot();
	if (!InRegistry || InRegistry->GetRevision().IsEmpty() || !InFrame.IsValid())
	{
		return false;
	}

	TSharedPtr<FGMADASpatialIndex, ESPMode::ThreadSafe> Index = MakeShared<FGMADASpatialIndex, ESPMode::ThreadSafe>();
	if (!Index->Build(InRegistry->Sectors))
	{
		return false;
	}

	TMap<FName, int32> ById;
	for (int32 I = 0; I < InRegistry->Sectors.Num(); ++I)
	{
		ById.Add(InRegistry->Sectors[I].Id, I);
	}

	Registry = InRegistry;
	SectorIndexById = MoveTemp(ById);
	Frame = InFrame;
	Snapshot = Index;
	return true;
}

void UGMADAGeoSubsystem::ClearSnapshot()
{
	Snapshot.Reset();
	Registry = nullptr;
	SectorIndexById.Reset();
	Frame = FGMADAProjectedFrame();
}

FString UGMADAGeoSubsystem::GetRevision() const
{
	return (Snapshot.IsValid() && Registry) ? Registry->GetRevision() : FString();
}

TArray<FName> UGMADAGeoSubsystem::LocateAll(const FVector& PositionCm) const
{
	if (!Snapshot.IsValid())
	{
		return {};
	}
	return Snapshot->QueryPoint(Frame.ToProjectedMetres(FVector3d(PositionCm)));
}

bool UGMADAGeoSubsystem::Locate(const FVector& PositionCm, FName& OutSector) const
{
	const TArray<FName> Hits = LocateAll(PositionCm);
	OutSector = Hits.Num() > 0 ? Hits[0] : NAME_None;
	return !OutSector.IsNone();
}

FGMADAPlayerLocation UGMADAGeoSubsystem::LocateAreaAndParcel(const FVector& PositionCm) const
{
	FGMADAPlayerLocation Location;
	for (const FName& Id : LocateAll(PositionCm))
	{
		const FGMADASectorDescriptor* Sector = FindSector(Id);
		if (!Sector)
		{
			continue;
		}
		if (Sector->Role == EGMADASectorRole::Parcel)
		{
			if (Location.ParcelId.IsNone())
			{
				Location.ParcelId = Id;
			}
		}
		else if (Location.AreaId.IsNone())
		{
			Location.AreaId = Id;
		}
	}
	return Location;
}

TArray<FGMADARouteCrossing> UGMADAGeoSubsystem::LocateAlong(const TArray<FVector>& PolylineCm, double StepMetres) const
{
	TArray<FGMADARouteCrossing> Crossings;
	if (!Snapshot.IsValid() || PolylineCm.Num() == 0)
	{
		return Crossings;
	}
	const double StepCm = FMath::Max(StepMetres, 1.0) * 100.0;
	TSet<FName> Seen;
	auto Visit = [&](const FVector& PointCm, double TravelledCm, bool bStart)
	{
		for (const FName& Id : Snapshot->QueryPoint(Frame.ToProjectedMetres(FVector3d(PointCm))))
		{
			if (Seen.Contains(Id))
			{
				continue;
			}
			Seen.Add(Id);
			FGMADARouteCrossing& Crossing = Crossings.AddDefaulted_GetRef();
			Crossing.SectorId = Id;
			Crossing.EntryCm = PointCm;
			Crossing.DistanceMetres = TravelledCm / 100.0;
			Crossing.bAtStart = bStart;
		}
	};

	double TravelledCm = 0.0;
	Visit(PolylineCm[0], 0.0, true);
	for (int32 I = 1; I < PolylineCm.Num(); ++I)
	{
		const FVector A = PolylineCm[I - 1];
		const FVector B = PolylineCm[I];
		const double LengthCm = FVector::Dist2D(A, B);
		const int32 Steps = FMath::Max(1, FMath::CeilToInt32(LengthCm / StepCm));
		for (int32 S = 1; S <= Steps; ++S)
		{
			const double Alpha = double(S) / Steps;
			Visit(FMath::Lerp(A, B, Alpha), TravelledCm + LengthCm * Alpha, false);
		}
		TravelledCm += LengthCm;
	}
	return Crossings;
}

bool UGMADAGeoSubsystem::ToGeo(const FVector& PositionCm, FGMADAGeoCoordinate& OutCoordinate) const
{
	OutCoordinate = FGMADAGeoCoordinate();
	if (!Snapshot.IsValid())
	{
		return false;
	}
	const FVector3d P = Frame.ToProjectedMetres(FVector3d(PositionCm));
	double Lat = 0.0, Lon = 0.0;
	if (!FGMADAProjectedFrame::UtmToGeodetic(P.X, P.Y, Frame.UtmZone, Frame.bNorthernHemisphere, Lat, Lon))
	{
		return false;
	}
	OutCoordinate.Latitude = Lat;
	OutCoordinate.Longitude = Lon;
	OutCoordinate.HeightMetres = P.Z;
	OutCoordinate.bHasHeight = false;
	OutCoordinate.Datum = TEXT("WGS84");
	return true;
}

bool UGMADAGeoSubsystem::ToWorld(const FGMADAGeoCoordinate& Coordinate, FVector& OutPositionCm) const
{
	OutPositionCm = FVector::ZeroVector;
	if (!Snapshot.IsValid())
	{
		return false;
	}
	double E = 0.0, N = 0.0;
	if (!FGMADAProjectedFrame::GeodeticToUtm(Coordinate.Latitude, Coordinate.Longitude, Frame.UtmZone, Frame.bNorthernHemisphere, E, N))
	{
		return false;
	}
	const double Height = Coordinate.bHasHeight ? Coordinate.HeightMetres : Frame.OriginMetres.Z;
	OutPositionCm = FVector(Frame.ToWorldCm(FVector3d(E, N, Height)));
	return true;
}

const FGMADASectorDescriptor* UGMADAGeoSubsystem::FindSector(FName SectorId) const
{
	if (!Snapshot.IsValid() || !Registry)
	{
		return nullptr;
	}
	const int32* Index = SectorIndexById.Find(SectorId);
	return (Index && Registry->Sectors.IsValidIndex(*Index)) ? &Registry->Sectors[*Index] : nullptr;
}
