#include "GMADASectorRegistry.h"

#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/SecureHash.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	constexpr double MaxDistanceFromOriginMetres = 150000.0;

	bool ParseRole(const FString& S, EGMADASectorRole& Out)
	{
		static const TMap<FString, EGMADASectorRole> Roles = {
			{TEXT("administrative"), EGMADASectorRole::Administrative},
			{TEXT("proposed_development"), EGMADASectorRole::ProposedDevelopment},
			{TEXT("existing_development"), EGMADASectorRole::ExistingDevelopment},
			{TEXT("sector"), EGMADASectorRole::Sector},
			{TEXT("land_use"), EGMADASectorRole::LandUse},
			{TEXT("corridor"), EGMADASectorRole::Corridor},
			{TEXT("game_zone"), EGMADASectorRole::GameZone},
			{TEXT("subsector"), EGMADASectorRole::Subsector},
			{TEXT("parcel"), EGMADASectorRole::Parcel},
		};
		if (const EGMADASectorRole* Found = Roles.Find(S))
		{
			Out = *Found;
			return true;
		}
		return false;
	}

	bool ParseStatus(const FString& S, EGMADAEvidenceStatus& Out)
	{
		if (S == TEXT("VERIFIED")) { Out = EGMADAEvidenceStatus::Verified; return true; }
		if (S == TEXT("INFERRED")) { Out = EGMADAEvidenceStatus::Inferred; return true; }
		if (S == TEXT("PROPOSED")) { Out = EGMADAEvidenceStatus::Proposed; return true; }
		return false;
	}

	bool IsSha256(const FString& S)
	{
		if (S.Len() != 64)
		{
			return false;
		}
		for (const TCHAR C : S)
		{
			if (!FChar::IsHexDigit(C))
			{
				return false;
			}
		}
		return true;
	}

	bool ParseRing(const TArray<TSharedPtr<FJsonValue>>& Coords, const FGMADAProjectedFrame& Frame, FGMADAProjectedRing& Out, FString& OutError)
	{
		if (Coords.Num() < 4)
		{
			OutError = TEXT("ring has fewer than 4 positions");
			return false;
		}
		Out.Points.Reset(Coords.Num());
		for (const TSharedPtr<FJsonValue>& V : Coords)
		{
			const TArray<TSharedPtr<FJsonValue>>* Pair = nullptr;
			if (!V.IsValid() || !V->TryGetArray(Pair) || Pair->Num() != 2)
			{
				OutError = TEXT("position is not [easting, northing]");
				return false;
			}
			double E = 0.0, N = 0.0;
			if (!(*Pair)[0]->TryGetNumber(E) || !(*Pair)[1]->TryGetNumber(N) || !FMath::IsFinite(E) || !FMath::IsFinite(N))
			{
				OutError = TEXT("position is not finite");
				return false;
			}
			const FVector2D P(E, N);
			if (FVector2D::Distance(P, FVector2D(Frame.OriginMetres.X, Frame.OriginMetres.Y)) > MaxDistanceFromOriginMetres)
			{
				OutError = FString::Printf(TEXT("position (%.1f, %.1f) is more than %.0f km from the frame origin"), E, N, MaxDistanceFromOriginMetres / 1000.0);
				return false;
			}
			Out.Points.Add(P);
		}
		if (!Out.Points[0].Equals(Out.Points.Last(), 1e-6))
		{
			OutError = TEXT("ring is not closed");
			return false;
		}
		return true;
	}

	bool ParsePolygon(const TArray<TSharedPtr<FJsonValue>>& Rings, const FGMADAProjectedFrame& Frame, FGMADAProjectedPolygon& Out, FString& OutError)
	{
		if (Rings.Num() < 1)
		{
			OutError = TEXT("polygon has no rings");
			return false;
		}
		for (int32 I = 0; I < Rings.Num(); ++I)
		{
			const TArray<TSharedPtr<FJsonValue>>* Coords = nullptr;
			if (!Rings[I].IsValid() || !Rings[I]->TryGetArray(Coords))
			{
				OutError = TEXT("ring is not an array");
				return false;
			}
			FGMADAProjectedRing Ring;
			if (!ParseRing(*Coords, Frame, Ring, OutError))
			{
				return false;
			}
			if (I == 0)
			{
				Out.Outer = MoveTemp(Ring);
			}
			else
			{
				Out.Holes.Add(MoveTemp(Ring));
			}
		}
		return true;
	}

	float OptionalFraction(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Field)
	{
		double V = -1.0;
		if (Obj.IsValid() && Obj->TryGetNumberField(Field, V) && V >= 0.0 && V <= 1.0)
		{
			return static_cast<float>(V);
		}
		return -1.f;
	}

	TArray<FName> NameArray(const TSharedPtr<FJsonObject>& Obj, const TCHAR* Field)
	{
		TArray<FName> Out;
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (Obj->TryGetArrayField(Field, Arr))
		{
			for (const TSharedPtr<FJsonValue>& V : *Arr)
			{
				FString S;
				if (V.IsValid() && V->TryGetString(S) && !S.IsEmpty())
				{
					Out.Add(FName(*S));
				}
			}
		}
		return Out;
	}
}

bool UGMADASectorRegistry::ResolveSector(FName SectorId, FGMADASectorDescriptor& OutDescriptor) const
{
	if (Revision.IsEmpty() || SectorId.IsNone())
	{
		return false;
	}

	const FGMADASectorDescriptor* Found = nullptr;
	int32 Matches = 0;
	for (const FGMADASectorDescriptor& Sector : Sectors)
	{
		if (Sector.Id == SectorId)
		{
			Found = &Sector;
			++Matches;
		}
	}
	if (Matches != 1 || Found == nullptr)
	{
		return false;
	}
	OutDescriptor = *Found;
	return true;
}

void UGMADASectorRegistry::Reset()
{
	Revision.Reset();
	Sectors.Reset();
	ContentHash.Reset();
}

bool UGMADASectorRegistry::LoadFromJsonFile(const FString& Path, const FGMADAProjectedFrame& Frame, FString& OutError)
{
	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *Path))
	{
		Reset();
		OutError = FString::Printf(TEXT("cannot read %s"), *Path);
		return false;
	}
	return LoadFromJsonString(Json, Frame, OutError);
}

bool UGMADASectorRegistry::LoadFromJsonString(const FString& Json, const FGMADAProjectedFrame& Frame, FString& OutError)
{
	Reset();
	auto Fail = [this, &OutError](const FString& Why)
	{
		Reset();
		OutError = Why;
		return false;
	};

	if (!Frame.IsValid())
	{
		return Fail(TEXT("projected frame is not valid"));
	}

	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root.IsValid())
	{
		return Fail(TEXT("document is not a JSON object"));
	}

	double SchemaVersion = 0.0;
	if (!Root->TryGetNumberField(TEXT("schema_version"), SchemaVersion) || SchemaVersion != 1.0)
	{
		return Fail(TEXT("schema_version must be 1"));
	}
	const FString ExpectedFrame = FString::Printf(TEXT("EPSG:%d"), (Frame.bNorthernHemisphere ? 32600 : 32700) + Frame.UtmZone);
	FString FrameName;
	if (!Root->TryGetStringField(TEXT("frame"), FrameName) || FrameName != ExpectedFrame)
	{
		return Fail(FString::Printf(TEXT("frame '%s' does not match %s"), *FrameName, *ExpectedFrame));
	}
	FString NewRevision;
	if (!Root->TryGetStringField(TEXT("revision"), NewRevision) || NewRevision.IsEmpty())
	{
		return Fail(TEXT("revision is missing"));
	}

	TSet<FName> SourceIds;
	const TArray<TSharedPtr<FJsonValue>>* SourcesJson = nullptr;
	if (!Root->TryGetArrayField(TEXT("sources"), SourcesJson) || SourcesJson->Num() == 0)
	{
		return Fail(TEXT("sources must list at least one record"));
	}
	for (const TSharedPtr<FJsonValue>& V : *SourcesJson)
	{
		const TSharedPtr<FJsonObject>* Src = nullptr;
		FString Id, Sha, Publisher, Artifact;
		if (!V.IsValid() || !V->TryGetObject(Src) || !(*Src)->TryGetStringField(TEXT("id"), Id) || Id.IsEmpty()
			|| !(*Src)->TryGetStringField(TEXT("publisher"), Publisher) || Publisher.IsEmpty()
			|| !(*Src)->TryGetStringField(TEXT("artifact"), Artifact) || Artifact.IsEmpty()
			|| !(*Src)->TryGetStringField(TEXT("sha256"), Sha) || !IsSha256(Sha))
		{
			return Fail(TEXT("a source record lacks id, publisher, artifact or a 64-hex sha256"));
		}
		SourceIds.Add(FName(*Id));
	}

	const TArray<TSharedPtr<FJsonValue>>* SectorsJson = nullptr;
	if (!Root->TryGetArrayField(TEXT("sectors"), SectorsJson) || SectorsJson->Num() == 0)
	{
		return Fail(TEXT("sectors must list at least one record"));
	}

	TSet<FName> SeenIds;
	TArray<FGMADASectorDescriptor> Parsed;
	Parsed.Reserve(SectorsJson->Num());
	for (const TSharedPtr<FJsonValue>& V : *SectorsJson)
	{
		const TSharedPtr<FJsonObject>* ObjPtr = nullptr;
		if (!V.IsValid() || !V->TryGetObject(ObjPtr))
		{
			return Fail(TEXT("a sector record is not an object"));
		}
		const TSharedPtr<FJsonObject>& Obj = *ObjPtr;
		FGMADASectorDescriptor D;

		FString Id, Name, Authority, Planning, Role, Status;
		if (!Obj->TryGetStringField(TEXT("id"), Id) || Id.IsEmpty())
		{
			return Fail(TEXT("a sector has no id"));
		}
		D.Id = FName(*Id);
		if (SeenIds.Contains(D.Id))
		{
			return Fail(FString::Printf(TEXT("duplicate sector id %s"), *Id));
		}
		SeenIds.Add(D.Id);
		if (!Obj->TryGetStringField(TEXT("official_name"), Name) || Name.IsEmpty()
			|| !Obj->TryGetStringField(TEXT("authority_id"), Authority) || Authority.IsEmpty()
			|| !Obj->TryGetStringField(TEXT("planning_area_id"), Planning) || Planning.IsEmpty())
		{
			return Fail(FString::Printf(TEXT("%s lacks official_name, authority_id or planning_area_id"), *Id));
		}
		if (!Obj->TryGetStringField(TEXT("role"), Role) || !ParseRole(Role, D.Role))
		{
			return Fail(FString::Printf(TEXT("%s has unknown role '%s'"), *Id, *Role));
		}
		if (!Obj->TryGetStringField(TEXT("status"), Status) || !ParseStatus(Status, D.Evidence))
		{
			return Fail(FString::Printf(TEXT("%s has unknown status '%s'"), *Id, *Status));
		}
		D.OfficialName = Name;
		D.AuthorityId = FName(*Authority);
		D.PlanningAreaId = FName(*Planning);

		D.SourceIds = NameArray(Obj, TEXT("source_ids"));
		if (D.SourceIds.Num() == 0)
		{
			return Fail(FString::Printf(TEXT("%s cites no source"), *Id));
		}
		for (const FName& S : D.SourceIds)
		{
			if (!SourceIds.Contains(S))
			{
				return Fail(FString::Printf(TEXT("%s cites unknown source %s"), *Id, *S.ToString()));
			}
		}

		const TSharedPtr<FJsonObject>* Geometry = nullptr;
		if (Obj->TryGetObjectField(TEXT("geometry"), Geometry) && Geometry && Geometry->IsValid())
		{
			FString Type;
			const TArray<TSharedPtr<FJsonValue>>* Coords = nullptr;
			if (!(*Geometry)->TryGetStringField(TEXT("type"), Type) || !(*Geometry)->TryGetArrayField(TEXT("coordinates"), Coords))
			{
				return Fail(FString::Printf(TEXT("%s geometry lacks type or coordinates"), *Id));
			}
			FString Why;
			if (Type == TEXT("Polygon"))
			{
				FGMADAProjectedPolygon Polygon;
				if (!ParsePolygon(*Coords, Frame, Polygon, Why))
				{
					return Fail(FString::Printf(TEXT("%s: %s"), *Id, *Why));
				}
				D.Polygons.Add(MoveTemp(Polygon));
			}
			else if (Type == TEXT("MultiPolygon"))
			{
				for (const TSharedPtr<FJsonValue>& PV : *Coords)
				{
					const TArray<TSharedPtr<FJsonValue>>* Rings = nullptr;
					FGMADAProjectedPolygon Polygon;
					if (!PV.IsValid() || !PV->TryGetArray(Rings) || !ParsePolygon(*Rings, Frame, Polygon, Why))
					{
						return Fail(FString::Printf(TEXT("%s: %s"), *Id, Why.IsEmpty() ? TEXT("bad polygon") : *Why));
					}
					D.Polygons.Add(MoveTemp(Polygon));
				}
			}
			else
			{
				return Fail(FString::Printf(TEXT("%s geometry type '%s' is not Polygon or MultiPolygon"), *Id, *Type));
			}
		}
		if (D.Evidence == EGMADAEvidenceStatus::Verified && D.Polygons.Num() == 0)
		{
			return Fail(FString::Printf(TEXT("%s is VERIFIED but has no geometry"), *Id));
		}

		FBox2D Box(ForceInit);
		for (const FGMADAProjectedPolygon& P : D.Polygons)
		{
			for (const FVector2D& Pt : P.Outer.Points)
			{
				Box += Pt;
			}
		}
		if (Box.bIsValid)
		{
			D.ProjectedMin = Box.Min;
			D.ProjectedMax = Box.Max;
			double Lat0, Lon0, Lat1, Lon1;
			if (FGMADAProjectedFrame::UtmToGeodetic(Box.Min.X, Box.Min.Y, Frame.UtmZone, Frame.bNorthernHemisphere, Lat0, Lon0)
				&& FGMADAProjectedFrame::UtmToGeodetic(Box.Max.X, Box.Max.Y, Frame.UtmZone, Frame.bNorthernHemisphere, Lat1, Lon1))
			{
				D.Bounds.MinLatitude = FMath::Min(Lat0, Lat1);
				D.Bounds.MaxLatitude = FMath::Max(Lat0, Lat1);
				D.Bounds.MinLongitude = FMath::Min(Lon0, Lon1);
				D.Bounds.MaxLongitude = FMath::Max(Lon0, Lon1);
			}
		}

		const TArray<TSharedPtr<FJsonValue>>* Centroid = nullptr;
		if (Obj->TryGetArrayField(TEXT("centroid_m"), Centroid) && Centroid->Num() == 2)
		{
			double CX = 0.0, CY = 0.0;
			if ((*Centroid)[0]->TryGetNumber(CX) && (*Centroid)[1]->TryGetNumber(CY) && FMath::IsFinite(CX) && FMath::IsFinite(CY))
			{
				D.ProjectedCentroid = FVector2D(CX, CY);
				D.bHasCentroid = true;
			}
		}
		double Area = 0.0;
		if (Obj->TryGetNumberField(TEXT("area_m2"), Area) && Area >= 0.0)
		{
			D.AreaSquareMetres = Area;
		}
		double Priority = 0.0;
		if (Obj->TryGetNumberField(TEXT("gameplay_priority"), Priority))
		{
			D.GameplayPriority = FMath::Max(0, static_cast<int32>(Priority));
		}
		D.Neighbors = NameArray(Obj, TEXT("neighbors"));
		const TArray<TSharedPtr<FJsonValue>>* Landmarks = nullptr;
		if (Obj->TryGetArrayField(TEXT("landmarks"), Landmarks))
		{
			for (const TSharedPtr<FJsonValue>& L : *Landmarks)
			{
				FString S;
				if (L.IsValid() && L->TryGetString(S) && !S.IsEmpty())
				{
					D.Landmarks.Add(S);
				}
			}
		}
		const TSharedPtr<FJsonObject>* DensityObj = nullptr;
		if (Obj->TryGetObjectField(TEXT("density_fraction"), DensityObj))
		{
			D.Density.Residential = OptionalFraction(*DensityObj, TEXT("residential"));
			D.Density.Commercial = OptionalFraction(*DensityObj, TEXT("commercial"));
			D.Density.Industrial = OptionalFraction(*DensityObj, TEXT("industrial"));
			D.Density.Vegetation = OptionalFraction(*DensityObj, TEXT("vegetation"));
		}
		FString Profile;
		if (Obj->TryGetStringField(TEXT("stream_profile"), Profile)) { D.StreamProfile = FName(*Profile); }
		if (Obj->TryGetStringField(TEXT("environment_profile"), Profile)) { D.EnvironmentProfile = FName(*Profile); }
		if (Obj->TryGetStringField(TEXT("audio_profile"), Profile)) { D.AudioProfile = FName(*Profile); }

		Parsed.Add(MoveTemp(D));
	}

	for (const FGMADASectorDescriptor& D : Parsed)
	{
		for (const FName& N : D.Neighbors)
		{
			if (!SeenIds.Contains(N))
			{
				return Fail(FString::Printf(TEXT("%s lists unknown neighbour %s"), *D.Id.ToString(), *N.ToString()));
			}
		}
	}

	FTCHARToUTF8 Utf8(*Json);
	ContentHash = FSHA1::HashBuffer(Utf8.Get(), Utf8.Length()).ToString();
	Sectors = MoveTemp(Parsed);
	Revision = NewRevision;
	OutError.Reset();
	return true;
}
