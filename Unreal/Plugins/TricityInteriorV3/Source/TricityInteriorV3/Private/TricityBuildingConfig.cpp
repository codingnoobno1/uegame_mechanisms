#include "TricityBuildingConfig.h"

#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	using FJsonObj = TSharedPtr<FJsonObject>;

	bool ReadVector(const FJsonObj& Obj, const TCHAR* Key, FVector& Out, FTricityConfigIssues& Issues, const FString& Where, bool bRequired)
	{
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		if (!Obj->TryGetArrayField(Key, Arr))
		{
			if (bRequired)
			{
				Issues.Error(FString::Printf(TEXT("%s: missing %s"), *Where, Key));
			}
			return false;
		}
		if (Arr->Num() != 3)
		{
			Issues.Error(FString::Printf(TEXT("%s: %s must have 3 numbers"), *Where, Key));
			return false;
		}
		double V[3];
		for (int32 i = 0; i < 3; ++i)
		{
			if (!(*Arr)[i].IsValid() || !(*Arr)[i]->TryGetNumber(V[i]))
			{
				Issues.Error(FString::Printf(TEXT("%s: %s[%d] is not a number"), *Where, Key, i));
				return false;
			}
		}
		Out = FVector(V[0], V[1], V[2]);
		return true;
	}

	bool ReadBox(const FJsonObj& Obj, const TCHAR* Key, FBox& Out, FTricityConfigIssues& Issues, const FString& Where, bool bRequired)
	{
		const TSharedPtr<FJsonObject>* BoxObj = nullptr;
		if (!Obj->TryGetObjectField(Key, BoxObj))
		{
			if (bRequired)
			{
				Issues.Error(FString::Printf(TEXT("%s: missing %s"), *Where, Key));
			}
			return false;
		}
		FVector Min, Max;
		const FString Inner = Where + TEXT(".") + Key;
		if (!ReadVector(*BoxObj, TEXT("min"), Min, Issues, Inner, true) || !ReadVector(*BoxObj, TEXT("max"), Max, Issues, Inner, true))
		{
			return false;
		}
		if (Min.X >= Max.X || Min.Y >= Max.Y || Min.Z >= Max.Z)
		{
			Issues.Error(FString::Printf(TEXT("%s: min must be below max on every axis"), *Inner));
			return false;
		}
		Out = FBox(Min, Max);
		return true;
	}

	FName ReadName(const FJsonObj& Obj, const TCHAR* Key, FTricityConfigIssues& Issues, const FString& Where, bool bRequired)
	{
		FString S;
		if (!Obj->TryGetStringField(Key, S) || S.IsEmpty())
		{
			if (bRequired)
			{
				Issues.Error(FString::Printf(TEXT("%s: missing %s"), *Where, Key));
			}
			return NAME_None;
		}
		return FName(*S);
	}

	template <typename T>
	void ReadNumber(const FJsonObj& Obj, const TCHAR* Key, T& InOut)
	{
		double D = 0.0;
		if (Obj->TryGetNumberField(Key, D))
		{
			InOut = static_cast<T>(D);
		}
	}

	void ReadBool(const FJsonObj& Obj, const TCHAR* Key, bool& InOut)
	{
		bool B = false;
		if (Obj->TryGetBoolField(Key, B))
		{
			InOut = B;
		}
	}

	void WarnUnknownKeys(const FJsonObj& Obj, std::initializer_list<const TCHAR*> Known, FTricityConfigIssues& Issues, const FString& Where)
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : Obj->Values)
		{
			bool bKnown = false;
			for (const TCHAR* K : Known)
			{
				if (Pair.Key.Equals(K, ESearchCase::CaseSensitive))
				{
					bKnown = true;
					break;
				}
			}
			if (!bKnown)
			{
				Issues.Warning(FString::Printf(TEXT("%s: unknown key '%s' ignored"), *Where, *Pair.Key));
			}
		}
	}

	bool ParseTemplateObject(const FJsonObj& Obj, FTricityUnitTemplateSpec& Out, FTricityConfigIssues& Issues, const FString& Where)
	{
		WarnUnknownKeys(Obj, { TEXT("templateId"), TEXT("revision"), TEXT("level"), TEXT("boundsLocalCm"), TEXT("entryPointLocalCm"), TEXT("openings"), TEXT("notes") }, Issues, Where);
		Out.TemplateId = ReadName(Obj, TEXT("templateId"), Issues, Where, true);
		const FString W = Where + TEXT("[") + Out.TemplateId.ToString() + TEXT("]");
		ReadNumber(Obj, TEXT("revision"), Out.Revision);
		FString LevelPath;
		if (Obj->TryGetStringField(TEXT("level"), LevelPath) && !LevelPath.IsEmpty())
		{
			Out.Level = TSoftObjectPtr<UWorld>(FSoftObjectPath(LevelPath));
		}
		else
		{
			Issues.Error(FString::Printf(TEXT("%s: missing level"), *W));
		}
		ReadBox(Obj, TEXT("boundsLocalCm"), Out.BoundsLocalCm, Issues, W, true);
		ReadVector(Obj, TEXT("entryPointLocalCm"), Out.EntryPointLocalCm, Issues, W, true);

		const TArray<TSharedPtr<FJsonValue>>* Openings = nullptr;
		if (Obj->TryGetArrayField(TEXT("openings"), Openings))
		{
			for (int32 i = 0; i < Openings->Num(); ++i)
			{
				const FJsonObj O = (*Openings)[i].IsValid() ? (*Openings)[i]->AsObject() : nullptr;
				const FString OW = FString::Printf(TEXT("%s.openings[%d]"), *W, i);
				if (!O.IsValid())
				{
					Issues.Error(OW + TEXT(": not an object"));
					continue;
				}
				WarnUnknownKeys(O, { TEXT("openingId"), TEXT("type"), TEXT("centerLocalCm"), TEXT("extentCm"), TEXT("yawDeg"), TEXT("traversable"), TEXT("notes") }, Issues, OW);
				FTricityOpeningSpec Opening;
				Opening.OpeningId = ReadName(O, TEXT("openingId"), Issues, OW, true);
				FString TypeText;
				if (!O->TryGetStringField(TEXT("type"), TypeText) || !TricityInteriorV3::ParseOpeningType(TypeText, Opening.Type))
				{
					Issues.Error(FString::Printf(TEXT("%s: unknown or missing type '%s'"), *OW, *TypeText));
					continue;
				}
				ReadVector(O, TEXT("centerLocalCm"), Opening.CenterLocalCm, Issues, OW, true);
				ReadVector(O, TEXT("extentCm"), Opening.ExtentCm, Issues, OW, true);
				ReadNumber(O, TEXT("yawDeg"), Opening.YawDeg);
				ReadBool(O, TEXT("traversable"), Opening.bTraversable);
				Out.Openings.Add(Opening);
			}
		}
		return !Out.TemplateId.IsNone();
	}
}

FString FTricityConfigIssues::ToString() const
{
	FString S;
	for (const FString& E : Errors) { S += TEXT("ERROR ") + E + TEXT("\n"); }
	for (const FString& W : Warnings) { S += TEXT("WARN  ") + W + TEXT("\n"); }
	return S;
}

bool FTricityBuildingConfigIO::LoadFile(const FString& Path, FString& OutText, FTricityConfigIssues& Issues)
{
	const FString Full = FPaths::IsRelative(Path) ? FPaths::Combine(FPaths::ProjectDir(), Path) : Path;
	if (!FFileHelper::LoadFileToString(OutText, *Full))
	{
		Issues.Error(FString::Printf(TEXT("cannot read %s"), *Full));
		return false;
	}
	return true;
}

bool FTricityBuildingConfigIO::ParseTemplateLibrary(const FString& JsonText, TArray<FTricityUnitTemplateSpec>& OutTemplates, FTricityConfigIssues& Issues)
{
	FJsonObj Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonText);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		Issues.Error(TEXT("template library: invalid JSON"));
		return false;
	}
	FString Schema;
	if (!Root->TryGetStringField(TEXT("schema"), Schema) || Schema != TemplateLibrarySchema)
	{
		Issues.Error(FString::Printf(TEXT("template library: schema must be %s"), TemplateLibrarySchema));
		return false;
	}
	const TArray<TSharedPtr<FJsonValue>>* Templates = nullptr;
	if (!Root->TryGetArrayField(TEXT("templates"), Templates))
	{
		Issues.Error(TEXT("template library: missing templates"));
		return false;
	}
	for (int32 i = 0; i < Templates->Num(); ++i)
	{
		const FJsonObj T = (*Templates)[i].IsValid() ? (*Templates)[i]->AsObject() : nullptr;
		FTricityUnitTemplateSpec Spec;
		if (T.IsValid() && ParseTemplateObject(T, Spec, Issues, FString::Printf(TEXT("templates[%d]"), i)))
		{
			OutTemplates.Add(Spec);
		}
	}
	return !Issues.HasErrors();
}

bool FTricityBuildingConfigIO::ParseBuilding(const FString& JsonText, FTricityBuildingSpec& Out, FTricityConfigIssues& Issues)
{
	FJsonObj Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonText);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		Issues.Error(TEXT("building: invalid JSON"));
		return false;
	}
	FString Schema;
	if (!Root->TryGetStringField(TEXT("schema"), Schema) || Schema != BuildingSchema)
	{
		Issues.Error(FString::Printf(TEXT("building: schema must be %s"), BuildingSchema));
		return false;
	}
	WarnUnknownKeys(Root, { TEXT("schema"), TEXT("buildingId"), TEXT("revision"), TEXT("enabled"), TEXT("interiorMode"), TEXT("shellKind"),
		TEXT("legacyBuildingId"), TEXT("world"), TEXT("floors"), TEXT("floorHeightCm"), TEXT("groundFloorZCm"), TEXT("floorZOverridesCm"),
		TEXT("footprintLocalCm"), TEXT("balconyGeometryInShell"), TEXT("proxyTagPrefix"), TEXT("features"), TEXT("templates"), TEXT("units"),
		TEXT("streaming"), TEXT("notes"), TEXT("provenance") }, Issues, TEXT("building"));

	Out.BuildingId = ReadName(Root, TEXT("buildingId"), Issues, TEXT("building"), true);
	const FString W = FString::Printf(TEXT("building[%s]"), *Out.BuildingId.ToString());
	ReadNumber(Root, TEXT("revision"), Out.Revision);
	ReadBool(Root, TEXT("enabled"), Out.bEnabled);

	FString Text;
	if (Root->TryGetStringField(TEXT("interiorMode"), Text) && !TricityInteriorV3::ParseInteriorMode(Text, Out.Mode))
	{
		Issues.Error(FString::Printf(TEXT("%s: unknown interiorMode '%s'"), *W, *Text));
	}
	if (Root->TryGetStringField(TEXT("shellKind"), Text) && !TricityInteriorV3::ParseShellKind(Text, Out.ShellKind))
	{
		Issues.Error(FString::Printf(TEXT("%s: unknown shellKind '%s'"), *W, *Text));
	}
	Root->TryGetStringField(TEXT("legacyBuildingId"), Out.LegacyBuildingId);
	Root->TryGetStringField(TEXT("proxyTagPrefix"), Out.ProxyTagPrefix);

	const TSharedPtr<FJsonObject>* WorldObj = nullptr;
	if (Root->TryGetObjectField(TEXT("world"), WorldObj))
	{
		Out.bHasWorldPlacement = ReadVector(*WorldObj, TEXT("locationCm"), Out.WorldLocationCm, Issues, W + TEXT(".world"), true);
		ReadNumber(*WorldObj, TEXT("yawDeg"), Out.WorldYawDeg);
	}

	if (!Root->HasField(TEXT("floors"))) { Issues.Error(W + TEXT(": missing floors")); }
	if (!Root->HasField(TEXT("floorHeightCm"))) { Issues.Error(W + TEXT(": missing floorHeightCm")); }
	ReadNumber(Root, TEXT("floors"), Out.Floors);
	ReadNumber(Root, TEXT("floorHeightCm"), Out.FloorHeightCm);
	ReadNumber(Root, TEXT("groundFloorZCm"), Out.GroundFloorZCm);
	ReadBool(Root, TEXT("balconyGeometryInShell"), Out.bBalconyGeometryInShell);
	ReadBox(Root, TEXT("footprintLocalCm"), Out.FootprintLocalCm, Issues, W, true);

	const TArray<TSharedPtr<FJsonValue>>* Overrides = nullptr;
	if (Root->TryGetArrayField(TEXT("floorZOverridesCm"), Overrides))
	{
		for (const TSharedPtr<FJsonValue>& V : *Overrides)
		{
			const FJsonObj O = V.IsValid() ? V->AsObject() : nullptr;
			if (!O.IsValid()) { continue; }
			FTricityFloorOverride F;
			ReadNumber(O, TEXT("floor"), F.Floor);
			ReadNumber(O, TEXT("zCm"), F.ZCm);
			Out.FloorZOverrides.Add(F);
		}
	}

	const TSharedPtr<FJsonObject>* Features = nullptr;
	if (Root->TryGetObjectField(TEXT("features"), Features))
	{
		ReadBool(*Features, TEXT("realExterior"), Out.Features.bRealExterior);
		ReadBool(*Features, TEXT("windowPortals"), Out.Features.bWindowPortals);
		ReadBool(*Features, TEXT("physicalBalcony"), Out.Features.bPhysicalBalcony);
		ReadBool(*Features, TEXT("nativeFall"), Out.Features.bNativeFall);
		ReadBool(*Features, TEXT("floorStreaming"), Out.Features.bFloorStreaming);
		ReadBool(*Features, TEXT("persistentState"), Out.Features.bPersistentState);
	}

	const TArray<TSharedPtr<FJsonValue>>* Templates = nullptr;
	if (Root->TryGetArrayField(TEXT("templates"), Templates))
	{
		for (int32 i = 0; i < Templates->Num(); ++i)
		{
			const FJsonObj T = (*Templates)[i].IsValid() ? (*Templates)[i]->AsObject() : nullptr;
			FTricityUnitTemplateSpec Spec;
			if (T.IsValid() && ParseTemplateObject(T, Spec, Issues, FString::Printf(TEXT("%s.templates[%d]"), *W, i)))
			{
				Out.Templates.Add(Spec);
			}
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* Units = nullptr;
	if (Root->TryGetArrayField(TEXT("units"), Units))
	{
		for (int32 i = 0; i < Units->Num(); ++i)
		{
			const FJsonObj U = (*Units)[i].IsValid() ? (*Units)[i]->AsObject() : nullptr;
			const FString UW = FString::Printf(TEXT("%s.units[%d]"), *W, i);
			if (!U.IsValid()) { Issues.Error(UW + TEXT(": not an object")); continue; }
			WarnUnknownKeys(U, { TEXT("slotId"), TEXT("templateId"), TEXT("firstFloor"), TEXT("lastFloor"), TEXT("locationLocalCm"), TEXT("yawDeg"), TEXT("notes") }, Issues, UW);
			FTricityUnitSlotSpec Slot;
			Slot.SlotId = ReadName(U, TEXT("slotId"), Issues, UW, true);
			Slot.TemplateId = ReadName(U, TEXT("templateId"), Issues, UW, true);
			ReadNumber(U, TEXT("firstFloor"), Slot.FirstFloor);
			Slot.LastFloor = Slot.FirstFloor;
			ReadNumber(U, TEXT("lastFloor"), Slot.LastFloor);
			ReadVector(U, TEXT("locationLocalCm"), Slot.LocationLocalCm, Issues, UW, true);
			ReadNumber(U, TEXT("yawDeg"), Slot.YawDeg);
			Out.Units.Add(Slot);
		}
	}
	else
	{
		Issues.Error(W + TEXT(": missing units"));
	}

	const TSharedPtr<FJsonObject>* Streaming = nullptr;
	if (Root->TryGetObjectField(TEXT("streaming"), Streaming))
	{
		FTricityBuildingStreamingSpec& S = Out.Streaming;
		ReadNumber(*Streaming, TEXT("towerRadiusCm"), S.TowerRadiusCm);
		ReadNumber(*Streaming, TEXT("nearbyDetailedFloors"), S.NearbyDetailedFloors);
		ReadNumber(*Streaming, TEXT("maxActiveUnits"), S.MaxActiveUnits);
		ReadNumber(*Streaming, TEXT("maxPreparedUnits"), S.MaxPreparedUnits);
		ReadNumber(*Streaming, TEXT("prepareRadiusCm"), S.PrepareRadiusCm);
		ReadNumber(*Streaming, TEXT("footprintMarginCm"), S.FootprintMarginCm);
		ReadNumber(*Streaming, TEXT("unloadDelaySeconds"), S.UnloadDelaySeconds);
		ReadBool(*Streaming, TEXT("retainGroundCollision"), S.bRetainGroundCollision);
		const TArray<TSharedPtr<FJsonValue>>* Grids = nullptr;
		if ((*Streaming)->TryGetArrayField(TEXT("towerGrids"), Grids))
		{
			for (const TSharedPtr<FJsonValue>& G : *Grids)
			{
				FString Name;
				if (G.IsValid() && G->TryGetString(Name) && !Name.IsEmpty())
				{
					S.TowerGrids.Add(FName(*Name));
				}
			}
		}
	}
	return !Issues.HasErrors();
}

void FTricityBuildingConfigIO::MergeTemplates(const FTricityBuildingSpec& Spec, const TMap<FName, FTricityUnitTemplateSpec>& Library, TMap<FName, FTricityUnitTemplateSpec>& OutTemplates)
{
	OutTemplates.Reset();
	for (const FTricityUnitSlotSpec& Slot : Spec.Units)
	{
		if (const FTricityUnitTemplateSpec* Found = Library.Find(Slot.TemplateId))
		{
			OutTemplates.Add(Slot.TemplateId, *Found);
		}
	}
	for (const FTricityUnitTemplateSpec& Inline : Spec.Templates)
	{
		OutTemplates.Add(Inline.TemplateId, Inline);
	}
}

void FTricityBuildingConfigIO::ValidateTemplate(const FTricityUnitTemplateSpec& T, ETricityInteriorMode Mode, FTricityConfigIssues& Issues)
{
	const FString W = FString::Printf(TEXT("template[%s]"), *T.TemplateId.ToString());
	if (T.Revision < 1) { Issues.Error(W + TEXT(": revision must be >= 1")); }
	if (T.Level.IsNull()) { Issues.Error(W + TEXT(": level not set")); }
	if (!T.BoundsLocalCm.IsValid) { Issues.Error(W + TEXT(": boundsLocalCm invalid")); return; }
	if (!T.BoundsLocalCm.IsInsideOrOn(T.EntryPointLocalCm)) { Issues.Error(W + TEXT(": entryPointLocalCm outside bounds")); }

	TSet<FName> Ids;
	bool bHasSeam = false;
	for (const FTricityOpeningSpec& O : T.Openings)
	{
		const FString OW = FString::Printf(TEXT("%s.opening[%s]"), *W, *O.OpeningId.ToString());
		if (Ids.Contains(O.OpeningId)) { Issues.Error(OW + TEXT(": duplicate id")); }
		Ids.Add(O.OpeningId);
		if (O.ExtentCm.X <= 0.f || O.ExtentCm.Y <= 0.f || O.ExtentCm.Z <= 0.f) { Issues.Error(OW + TEXT(": extent must be positive")); }
		// Balconies may sit slightly outside the room box but must belong to the unit.
		if (!T.BoundsLocalCm.ExpandBy(300.f).IsInsideOrOn(O.CenterLocalCm)) { Issues.Warning(OW + TEXT(": centre more than 3 m outside the unit bounds")); }
		bHasSeam |= TricityInteriorV3::IsSeam(O.Type);
		if (Mode == ETricityInteriorMode::Remote && TricityInteriorV3::IsTraversableExterior(O))
		{
			Issues.Error(OW + TEXT(": Mode B (Remote) cannot have a traversable exterior opening; use Hybrid"));
		}
	}
	if (Mode == ETricityInteriorMode::Hybrid && !bHasSeam)
	{
		Issues.Warning(W + TEXT(": no LiftDoor/Entrance seam; remote -> physical transfers are impossible (physical-only is fine)"));
	}
}

void FTricityBuildingConfigIO::Validate(const FTricityBuildingSpec& Spec, const TMap<FName, FTricityUnitTemplateSpec>& Templates, FTricityConfigIssues& Issues)
{
	const FString W = FString::Printf(TEXT("building[%s]"), *Spec.BuildingId.ToString());
	if (Spec.BuildingId.IsNone()) { Issues.Error(TEXT("building: buildingId empty")); }
	if (Spec.Revision < 1) { Issues.Error(W + TEXT(": revision must be >= 1")); }
	if (Spec.Floors < 1 || Spec.Floors > 200) { Issues.Error(W + TEXT(": floors must be 1..200")); }
	if (Spec.FloorHeightCm < 200.f || Spec.FloorHeightCm > 1000.f) { Issues.Error(W + TEXT(": floorHeightCm must be 200..1000")); }
	if (!Spec.FootprintLocalCm.IsValid) { Issues.Error(W + TEXT(": footprintLocalCm invalid")); }
	if (Spec.Mode == ETricityInteriorMode::Hybrid && Spec.ShellKind == ETricityShellKind::Closed)
	{
		Issues.Error(W + TEXT(": Hybrid (Mode C) needs an Open or ProxyFill shell; a Closed facade hides the real unit"));
	}
	if (Spec.Features.bWindowPortals && Spec.Mode == ETricityInteriorMode::Hybrid)
	{
		Issues.Warning(W + TEXT(": windowPortals on a Hybrid building: portals stay Mode B only, physical units show real windows"));
	}
	if (Spec.Streaming.MaxActiveUnits < 1) { Issues.Error(W + TEXT(": streaming.maxActiveUnits must be >= 1")); }
	if (Spec.Streaming.TowerRadiusCm < 2000.f) { Issues.Warning(W + TEXT(": streaming.towerRadiusCm < 20 m will not cover the ground around a tower")); }
	for (const FTricityFloorOverride& F : Spec.FloorZOverrides)
	{
		if (F.Floor < 0 || F.Floor >= Spec.Floors) { Issues.Error(FString::Printf(TEXT("%s: floor override %d out of range"), *W, F.Floor)); }
	}
	for (int32 Floor = 1; Floor < Spec.Floors; ++Floor)
	{
		if (FTricityFloorMath::FloorBaseZ(Spec, Floor) <= FTricityFloorMath::FloorBaseZ(Spec, Floor - 1))
		{
			Issues.Error(FString::Printf(TEXT("%s: floor %d base is not above floor %d"), *W, Floor, Floor - 1));
		}
	}

	TSet<FName> Slots;
	for (const FTricityUnitSlotSpec& Slot : Spec.Units)
	{
		const FString SW = FString::Printf(TEXT("%s.unit[%s]"), *W, *Slot.SlotId.ToString());
		if (Slots.Contains(Slot.SlotId)) { Issues.Error(SW + TEXT(": duplicate slotId")); }
		Slots.Add(Slot.SlotId);
		if (Slot.FirstFloor < 0 || Slot.LastFloor >= Spec.Floors || Slot.FirstFloor > Slot.LastFloor)
		{
			Issues.Error(FString::Printf(TEXT("%s: floors %d..%d outside 0..%d"), *SW, Slot.FirstFloor, Slot.LastFloor, Spec.Floors - 1));
		}
		if (!Templates.Contains(Slot.TemplateId))
		{
			Issues.Error(FString::Printf(TEXT("%s: template %s not found (inline or library)"), *SW, *Slot.TemplateId.ToString()));
		}
	}
	for (const TPair<FName, FTricityUnitTemplateSpec>& Pair : Templates)
	{
		ValidateTemplate(Pair.Value, Spec.Mode, Issues);
	}

	// Units on one floor must not overlap, and should sit in the footprint.
	TArray<FTricityResolvedUnit> Units;
	ResolveUnits(Spec, Templates, FTransform::Identity, Units);
	for (int32 i = 0; i < Units.Num(); ++i)
	{
		const FTricityResolvedUnit& A = Units[i];
		if (Spec.FootprintLocalCm.IsValid && A.BoundsInBuilding.IsValid && !Spec.FootprintLocalCm.ExpandBy(350.f).IsInside(A.BoundsInBuilding))
		{
			Issues.Warning(FString::Printf(TEXT("%s: unit %s reaches more than 3.5 m outside the footprint"), *W, *A.UnitId.ToString()));
		}
		for (int32 j = i + 1; j < Units.Num(); ++j)
		{
			const FTricityResolvedUnit& B = Units[j];
			if (A.Floor == B.Floor && A.BoundsInBuilding.IsValid && B.BoundsInBuilding.IsValid
				&& A.BoundsInBuilding.ExpandBy(-10.f).Intersect(B.BoundsInBuilding.ExpandBy(-10.f)))
			{
				Issues.Error(FString::Printf(TEXT("%s: units %s and %s overlap"), *W, *A.UnitId.ToString(), *B.UnitId.ToString()));
			}
		}
	}
}

void FTricityBuildingConfigIO::ResolveUnits(const FTricityBuildingSpec& Spec, const TMap<FName, FTricityUnitTemplateSpec>& Templates, const FTransform& World, TArray<FTricityResolvedUnit>& OutUnits)
{
	OutUnits.Reset();
	for (const FTricityUnitSlotSpec& Slot : Spec.Units)
	{
		const FTricityUnitTemplateSpec* Template = Templates.Find(Slot.TemplateId);
		const int32 First = FMath::Max(0, Slot.FirstFloor);
		const int32 Last = FMath::Min(Spec.Floors - 1, Slot.LastFloor);
		for (int32 Floor = First; Floor <= Last; ++Floor)
		{
			FTricityResolvedUnit Unit;
			Unit.SlotId = Slot.SlotId;
			Unit.UnitId = TricityInteriorV3::MakeUnitId(Slot.SlotId, Floor);
			Unit.TemplateId = Slot.TemplateId;
			Unit.TemplateRevision = Template ? Template->Revision : 0;
			Unit.Floor = Floor;
			const FVector InFloor = Slot.LocationLocalCm + FVector(0.f, 0.f, FTricityFloorMath::FloorBaseZ(Spec, Floor));
			Unit.InBuilding = FTransform(FRotator(0.f, Slot.YawDeg, 0.f), InFloor);
			Unit.PhysicalWorld = Unit.InBuilding * World;
			if (Template && Template->BoundsLocalCm.IsValid)
			{
				Unit.BoundsInBuilding = Template->BoundsLocalCm.TransformBy(Unit.InBuilding);
			}
			OutUnits.Add(Unit);
		}
	}
}
