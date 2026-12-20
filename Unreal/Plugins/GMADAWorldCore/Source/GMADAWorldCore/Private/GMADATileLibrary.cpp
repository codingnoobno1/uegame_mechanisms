#include "GMADATileLibrary.h"

#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace GMADATiles
{
	/** Positions in the document are rounded to a centimetre. */
	constexpr double BorderToleranceMetres = 0.05;
	constexpr double OriginToleranceMetres = 0.01;
	/** FName asserts on longer text. */
	constexpr int32 MaxNameLength = 128;

	const TCHAR* const FeatureNames[] =
	{
		TEXT("terrain"), TEXT("collision"), TEXT("roads"), TEXT("traffic"), TEXT("pedestrians"), TEXT("navigation"),
		TEXT("interiors"), TEXT("hlod"), TEXT("lighting"), TEXT("audio"), TEXT("missions")
	};
	static_assert(UE_ARRAY_COUNT(FeatureNames) == static_cast<int32>(EGMADATileFeature::Count), "one name per feature");

	const TCHAR* const SupportNames[] = { TEXT("undeclared"), TEXT("provided"), TEXT("none") };
	const TCHAR* const ClassNames[] = { TEXT("undeclared"), TEXT("terrain_only"), TEXT("roads"), TEXT("partial"), TEXT("full") };
	const TCHAR* const MeasurementNames[] = { TEXT("unmeasured"), TEXT("measured"), TEXT("failed") };
	const TCHAR* const KindNames[] = { TEXT("road"), TEXT("pedestrian"), TEXT("corridor"), TEXT("portal") };
	const TCHAR* const StatusNames[] = { TEXT("unverified"), TEXT("verified"), TEXT("blocked") };
	const TCHAR* const SeverityNames[] = { TEXT("info"), TEXT("warning"), TEXT("error") };

	template <typename EnumType, int32 N>
	bool ParseEnum(const FString& Text, const TCHAR* const (&Names)[N], EnumType& Out)
	{
		for (int32 Index = 0; Index < N; ++Index)
		{
			if (Text.Equals(Names[Index], ESearchCase::CaseSensitive))
			{
				Out = static_cast<EnumType>(Index);
				return true;
			}
		}
		return false;
	}

	/** Absent and null both read as "not given". */
	const TSharedPtr<FJsonValue>* FindValue(const FJsonObject& Object, const TCHAR* Field)
	{
		const TSharedPtr<FJsonValue>* Value = Object.Values.Find(Field);
		return Value && Value->IsValid() && (*Value)->Type != EJson::Null ? Value : nullptr;
	}

	// The typed getters on FJsonObject convert between text and numbers, so types are checked here instead.
	bool ReadString(const FJsonObject& Object, const TCHAR* Field, FString& Out)
	{
		const TSharedPtr<FJsonValue>* Value = FindValue(Object, Field);
		if (!Value || (*Value)->Type != EJson::String)
		{
			return false;
		}
		Out = (*Value)->AsString();
		return true;
	}

	bool ReadNumber(const FJsonObject& Object, const TCHAR* Field, double& Out)
	{
		const TSharedPtr<FJsonValue>* Value = FindValue(Object, Field);
		if (!Value || (*Value)->Type != EJson::Number || !FMath::IsFinite((*Value)->AsNumber()))
		{
			return false;
		}
		Out = (*Value)->AsNumber();
		return true;
	}

	bool ReadInteger(const FJsonObject& Object, const TCHAR* Field, int32& Out)
	{
		double Number = 0.0;
		if (!ReadNumber(Object, Field, Number) || Number != FMath::FloorToDouble(Number) || FMath::Abs(Number) > 1.0e9)
		{
			return false;
		}
		Out = static_cast<int32>(Number);
		return true;
	}

	bool IsUsableName(const FString& Text)
	{
		return !Text.IsEmpty() && Text.Len() <= MaxNameLength;
	}

	TSharedPtr<FJsonObject> AsObject(const TSharedPtr<FJsonValue>& Value)
	{
		return Value.IsValid() && Value->Type == EJson::Object ? Value->AsObject() : nullptr;
	}

	/** Collects issues for one tile or connector and reads its optional fields, keeping the default when one is unusable. */
	struct FRecordReader
	{
		const FJsonObject& Object;
		FString Subject;
		TArray<FGMADATileIssue>& Issues;

		void Report(EGMADATileSeverity Severity, const FString& Field, const FString& Reason) const
		{
			Issues.Add({ Severity, Subject, Field, Reason });
		}

		void Warn(const FString& Field, const FString& Reason) const
		{
			Report(EGMADATileSeverity::Warning, Field, Reason);
		}

		void Name(const TCHAR* Field, FName& Out) const
		{
			if (!FindValue(Object, Field))
			{
				return;
			}
			FString Text;
			if (ReadString(Object, Field, Text) && IsUsableName(Text))
			{
				Out = FName(*Text);
			}
			else
			{
				Warn(Field, FString::Printf(TEXT("must be text of 1 to %d characters; default used"), MaxNameLength));
			}
		}

		void Text(const TCHAR* Field, FString& Out) const
		{
			if (FindValue(Object, Field) && !ReadString(Object, Field, Out))
			{
				Warn(Field, TEXT("must be text; ignored"));
			}
		}

		void Names(const TCHAR* Field, TArray<FName>& Out) const
		{
			const TSharedPtr<FJsonValue>* Value = FindValue(Object, Field);
			if (!Value)
			{
				return;
			}
			TArray<FName> Read;
			bool bGood = (*Value)->Type == EJson::Array;
			if (bGood)
			{
				for (const TSharedPtr<FJsonValue>& Entry : (*Value)->AsArray())
				{
					if (!Entry.IsValid() || Entry->Type != EJson::String || !IsUsableName(Entry->AsString()))
					{
						bGood = false;
						break;
					}
					Read.AddUnique(FName(*Entry->AsString()));
				}
			}
			if (bGood)
			{
				Out = MoveTemp(Read);
			}
			else
			{
				Warn(Field, TEXT("must be a list of names; ignored"));
			}
		}

		void NonNegative(const TCHAR* Field, TOptional<double>& Out) const
		{
			if (!FindValue(Object, Field))
			{
				return;
			}
			double Number = 0.0;
			if (ReadNumber(Object, Field, Number) && Number >= 0.0)
			{
				Out = Number;
			}
			else
			{
				Warn(Field, TEXT("must be a number of 0 or more; ignored"));
			}
		}

		template <typename EnumType, int32 N>
		void Enum(const TCHAR* Field, const TCHAR* const (&Names)[N], EnumType& Out) const
		{
			FString Text;
			if (!ReadString(Object, Field, Text) || !ParseEnum(Text, Names, Out))
			{
				Warn(Field, TEXT("is missing or not a known value; default used"));
			}
		}

		void UnknownFields(TArrayView<const TCHAR* const> Known) const
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Field : Object.Values)
			{
				const bool bKnown = Known.ContainsByPredicate([&Field](const TCHAR* Name) { return Field.Key == Name; });
				if (!bKnown)
				{
					Warn(Field.Key, TEXT("is not a known field; ignored"));
				}
			}
		}
	};

	void ParseCapabilities(const FRecordReader& Tile, FGMADATileRecord& Out)
	{
		const TSharedPtr<FJsonValue>* Value = FindValue(Tile.Object, TEXT("capabilities"));
		const TSharedPtr<FJsonObject> Table = Value ? AsObject(*Value) : nullptr;
		if (!Table.IsValid())
		{
			Tile.Warn(TEXT("capabilities"), TEXT("is missing or not an object; every feature uses its default"));
			return;
		}
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Entry : Table->Values)
		{
			const FString Field = TEXT("capabilities.") + Entry.Key;
			EGMADATileFeature Feature;
			EGMADATileSupport Support;
			if (!ParseEnum(Entry.Key, FeatureNames, Feature))
			{
				Tile.Warn(Field, TEXT("is not a known feature; ignored"));
			}
			else if (!Entry.Value.IsValid() || Entry.Value->Type != EJson::String || !ParseEnum(Entry.Value->AsString(), SupportNames, Support))
			{
				Tile.Warn(Field, TEXT("must be provided, undeclared or none; default used"));
			}
			else
			{
				Out.Support[static_cast<int32>(Feature)] = Support;
			}
		}
	}

	void ParseMeasurement(const FRecordReader& Tile, FGMADATileRecord& Out)
	{
		const TSharedPtr<FJsonValue>* Value = FindValue(Tile.Object, TEXT("measurement"));
		const TSharedPtr<FJsonObject> Table = Value ? AsObject(*Value) : nullptr;
		if (!Table.IsValid())
		{
			Tile.Warn(TEXT("measurement"), TEXT("is missing or not an object; the tile counts as unmeasured"));
			return;
		}
		const FRecordReader Reader{ *Table, Tile.Subject, Tile.Issues };
		static const TCHAR* const Known[] = { TEXT("status"), TEXT("build_id"), TEXT("ram_delta_mib"), TEXT("vram_delta_mib"), TEXT("ready_p99_s"), TEXT("gpu_ms"), TEXT("report") };
		Reader.UnknownFields(Known);
		Reader.Enum(TEXT("status"), MeasurementNames, Out.Measurement);
		Reader.Text(TEXT("build_id"), Out.MeasuredBuildId);
		Reader.Text(TEXT("report"), Out.MeasurementReport);
		Reader.NonNegative(TEXT("ram_delta_mib"), Out.RamDeltaMiB);
		Reader.NonNegative(TEXT("vram_delta_mib"), Out.VramDeltaMiB);
		Reader.NonNegative(TEXT("ready_p99_s"), Out.ReadyP99Seconds);
		Reader.NonNegative(TEXT("gpu_ms"), Out.GpuMs);
		if (Out.Measurement == EGMADATileMeasurement::Measured
			&& (Out.MeasuredBuildId.IsEmpty() || Out.MeasurementReport.IsEmpty() || !Out.RamDeltaMiB.IsSet() || !Out.VramDeltaMiB.IsSet() || !Out.ReadyP99Seconds.IsSet()))
		{
			Out.Measurement = EGMADATileMeasurement::Unmeasured;
			Tile.Warn(TEXT("measurement"), TEXT("says measured without every figure; the tile counts as unmeasured"));
		}
	}

	bool ParseTile(const TSharedPtr<FJsonValue>& Value, int32 Index, FGMADATileRecord& Out, TArray<FGMADATileIssue>& Issues)
	{
		const FString Fallback = FString::Printf(TEXT("tiles[%d]"), Index);
		const TSharedPtr<FJsonObject> Object = AsObject(Value);
		if (!Object.IsValid())
		{
			Issues.Add({ EGMADATileSeverity::Error, Fallback, FString(), TEXT("is not an object; tile refused") });
			return false;
		}
		FString Text;
		const bool bHasText = ReadString(*Object, TEXT("tile_id"), Text);
		const FRecordReader Tile{ *Object, bHasText ? Text.Left(MaxNameLength) : Fallback, Issues };
		if (!bHasText || !FGMADATileId::TryParse(Text, Out.Id))
		{
			Tile.Report(EGMADATileSeverity::Error, TEXT("tile_id"), TEXT("is not a tile name such as MT_m001_p000; tile refused"));
			return false;
		}
		int32 X = 0, Y = 0;
		if (!ReadInteger(*Object, TEXT("ix"), X) || !ReadInteger(*Object, TEXT("iy"), Y) || FGMADATileId(X, Y) != Out.Id)
		{
			Tile.Report(EGMADATileSeverity::Error, TEXT("ix, iy"), TEXT("do not match tile_id; tile refused"));
			return false;
		}

		static const TCHAR* const Known[] = { TEXT("tile_id"), TEXT("ix"), TEXT("iy"), TEXT("content_revision"), TEXT("content_class"), TEXT("capabilities"),
			TEXT("look_profile"), TEXT("corridor_ids"), TEXT("building_ids"), TEXT("budget_class"), TEXT("measurement"), TEXT("notes"), TEXT("city_id"), TEXT("submap_id") };
		Tile.UnknownFields(Known);
		Out.bDeclared = true;
		if (!ReadInteger(*Object, TEXT("content_revision"), Out.ContentRevision) || Out.ContentRevision < 1)
		{
			Out.ContentRevision = 0;
			Tile.Warn(TEXT("content_revision"), TEXT("must be a whole number of 1 or more; treated as unknown"));
		}
		Tile.Enum(TEXT("content_class"), ClassNames, Out.ContentClass);
		Tile.Name(TEXT("city_id"), Out.CityId);
		Tile.Name(TEXT("submap_id"), Out.SubmapId);
		if (!Out.SubmapId.IsNone() && !Out.SubmapId.ToString().StartsWith(Out.CityId.ToString() + TEXT("-")))
		{
			Tile.Warn(TEXT("submap_id"), FString::Printf(TEXT("%s does not belong to city %s; ignored"), *Out.SubmapId.ToString(), *Out.CityId.ToString()));
			Out.SubmapId = NAME_None;
		}
		Tile.Name(TEXT("look_profile"), Out.LookProfile);
		Tile.Name(TEXT("budget_class"), Out.BudgetClass);
		Tile.Names(TEXT("corridor_ids"), Out.CorridorIds);
		Tile.Names(TEXT("building_ids"), Out.BuildingIds);
		ParseCapabilities(Tile, Out);
		ParseMeasurement(Tile, Out);
		return true;
	}

	bool IsOnSharedBorder(const FGMADATileId& A, const FGMADATileId& B, const FVector2D& Position)
	{
		const FVector2D Slack(BorderToleranceMetres, BorderToleranceMetres);
		const FBox2D BoxA = A.GetBoundsMetres();
		const FBox2D BoxB = B.GetBoundsMetres();
		return FBox2D(BoxA.Min - Slack, BoxA.Max + Slack).IsInsideOrOn(Position) && FBox2D(BoxB.Min - Slack, BoxB.Max + Slack).IsInsideOrOn(Position);
	}

	bool ParseConnector(const TSharedPtr<FJsonValue>& Value, int32 Index, const TMap<FGMADATileId, int32>& Tiles, FGMADATileConnector& Out, TArray<FGMADATileIssue>& Issues)
	{
		const FString Fallback = FString::Printf(TEXT("connectors[%d]"), Index);
		const TSharedPtr<FJsonObject> Object = AsObject(Value);
		if (!Object.IsValid())
		{
			Issues.Add({ EGMADATileSeverity::Error, Fallback, FString(), TEXT("is not an object; connector refused") });
			return false;
		}
		FString Text;
		const bool bHasId = ReadString(*Object, TEXT("connector_id"), Text) && IsUsableName(Text);
		const FRecordReader Connector{ *Object, bHasId ? Text : Fallback, Issues };
		auto Refuse = [&Connector](const TCHAR* Field, const TCHAR* Reason)
		{
			Connector.Report(EGMADATileSeverity::Error, Field, FString(Reason) + TEXT("; connector refused"));
			return false;
		};
		if (!bHasId)
		{
			return Refuse(TEXT("connector_id"), TEXT("is missing or too long"));
		}
		Out.Id = FName(*Text);

		const TPair<const TCHAR*, FGMADATileId*> Ends[] = { { TEXT("tile_a"), &Out.TileA }, { TEXT("tile_b"), &Out.TileB } };
		for (const TPair<const TCHAR*, FGMADATileId*>& End : Ends)
		{
			if (!ReadString(*Object, End.Key, Text) || !FGMADATileId::TryParse(Text, *End.Value) || !Tiles.Contains(*End.Value))
			{
				return Refuse(End.Key, TEXT("is not an accepted tile"));
			}
		}
		if (!Out.TileA.IsNeighbourOf(Out.TileB))
		{
			return Refuse(TEXT("tile_a, tile_b"), TEXT("are not side by side"));
		}

		const TSharedPtr<FJsonValue>* Position = FindValue(*Object, TEXT("position_enu_m"));
		if (!Position || (*Position)->Type != EJson::Array || (*Position)->AsArray().Num() != 2)
		{
			return Refuse(TEXT("position_enu_m"), TEXT("must hold two numbers"));
		}
		for (int32 Axis = 0; Axis < 2; ++Axis)
		{
			const TSharedPtr<FJsonValue>& Number = (*Position)->AsArray()[Axis];
			if (!Number.IsValid() || Number->Type != EJson::Number || !FMath::IsFinite(Number->AsNumber()))
			{
				return Refuse(TEXT("position_enu_m"), TEXT("must hold two numbers"));
			}
			Out.PositionMetres[Axis] = Number->AsNumber();
		}
		if (!IsOnSharedBorder(Out.TileA, Out.TileB, Out.PositionMetres))
		{
			return Refuse(TEXT("position_enu_m"), TEXT("is not on the border the tiles share"));
		}

		static const TCHAR* const Known[] = { TEXT("connector_id"), TEXT("kind"), TEXT("tile_a"), TEXT("tile_b"), TEXT("position_enu_m"), TEXT("elevation_m"),
			TEXT("heading_enu_deg"), TEXT("lanes"), TEXT("one_way"), TEXT("road_class"), TEXT("road_name"), TEXT("source"), TEXT("status"), TEXT("reason") };
		Connector.UnknownFields(Known);
		Connector.Enum(TEXT("kind"), KindNames, Out.Kind);
		Connector.Enum(TEXT("status"), StatusNames, Out.Status);
		Connector.Name(TEXT("road_class"), Out.RoadClass);
		Connector.Text(TEXT("road_name"), Out.RoadName);
		if (!ReadNumber(*Object, TEXT("heading_enu_deg"), Out.HeadingDegrees))
		{
			Connector.Warn(TEXT("heading_enu_deg"), TEXT("must be a number; 0 used"));
		}
		if (!ReadInteger(*Object, TEXT("lanes"), Out.Lanes) || Out.Lanes < 0)
		{
			Out.Lanes = 0;
			Connector.Warn(TEXT("lanes"), TEXT("must be a whole number of 0 or more; treated as unknown"));
		}
		const TSharedPtr<FJsonValue>* OneWay = FindValue(*Object, TEXT("one_way"));
		if (OneWay && (*OneWay)->Type == EJson::Boolean)
		{
			Out.bOneWay = (*OneWay)->AsBool();
		}
		else
		{
			Connector.Warn(TEXT("one_way"), TEXT("must be true or false; false used"));
		}
		double Elevation = 0.0;
		if (ReadNumber(*Object, TEXT("elevation_m"), Elevation))
		{
			Out.ElevationMetres = Elevation;
		}
		else if (FindValue(*Object, TEXT("elevation_m")))
		{
			Connector.Warn(TEXT("elevation_m"), TEXT("must be a number; treated as unmeasured"));
		}
		if (Out.Status == EGMADAConnectorStatus::Verified && !Out.ElevationMetres.IsSet())
		{
			Out.Status = EGMADAConnectorStatus::Unverified;
			Connector.Warn(TEXT("status"), TEXT("says verified without a measured elevation; treated as unverified"));
		}
		return true;
	}

	bool CheckHeader(const FJsonObject& Root, const FGMADAProjectedFrame& Frame, const FString& ExpectedRegistryRevision, FString& OutRevision, FString& OutError)
	{
		double Number = 0.0;
		if (!ReadNumber(Root, TEXT("schema_version"), Number) || Number != 1.0)
		{
			OutError = TEXT("schema_version must be 1");
			return false;
		}
		if (!ReadString(Root, TEXT("revision"), OutRevision) || OutRevision.IsEmpty())
		{
			OutError = TEXT("revision is missing");
			return false;
		}
		FString Registry;
		if (!ReadString(Root, TEXT("registry_revision"), Registry) || Registry != ExpectedRegistryRevision)
		{
			OutError = FString::Printf(TEXT("built for sector registry '%s', but '%s' is loaded"), *Registry, *ExpectedRegistryRevision);
			return false;
		}
		const TSharedPtr<FJsonValue>* LatticeValue = FindValue(Root, TEXT("lattice"));
		const TSharedPtr<FJsonObject> Lattice = LatticeValue ? AsObject(*LatticeValue) : nullptr;
		if (!Lattice.IsValid())
		{
			OutError = TEXT("lattice must be an object");
			return false;
		}
		const FString ExpectedFrame = FString::Printf(TEXT("EPSG:%d"), (Frame.bNorthernHemisphere ? 32600 : 32700) + Frame.UtmZone);
		FString FrameName;
		if (!ReadString(*Lattice, TEXT("frame"), FrameName) || FrameName != ExpectedFrame)
		{
			OutError = FString::Printf(TEXT("lattice.frame must be %s"), *ExpectedFrame);
			return false;
		}
		if (!ReadNumber(*Lattice, TEXT("tile_m"), Number) || Number != FGMADATileId::SizeMetres)
		{
			OutError = FString::Printf(TEXT("lattice.tile_m must be %.0f"), FGMADATileId::SizeMetres);
			return false;
		}
		double Easting = 0.0, Northing = 0.0;
		if (!ReadNumber(*Lattice, TEXT("origin_easting_m"), Easting) || !ReadNumber(*Lattice, TEXT("origin_northing_m"), Northing)
			|| !FMath::IsNearlyEqual(Easting, Frame.OriginMetres.X, OriginToleranceMetres) || !FMath::IsNearlyEqual(Northing, Frame.OriginMetres.Y, OriginToleranceMetres))
		{
			OutError = TEXT("the lattice origin is not the world origin");
			return false;
		}
		return true;
	}
}

const TCHAR* LexToString(EGMADATileFeature Value)
{
	return Value < EGMADATileFeature::Count ? GMADATiles::FeatureNames[static_cast<int32>(Value)] : TEXT("unknown");
}

const TCHAR* LexToString(EGMADATileSupport Value) { return GMADATiles::SupportNames[static_cast<int32>(Value)]; }
const TCHAR* LexToString(EGMADATileClass Value) { return GMADATiles::ClassNames[static_cast<int32>(Value)]; }
const TCHAR* LexToString(EGMADATileMeasurement Value) { return GMADATiles::MeasurementNames[static_cast<int32>(Value)]; }
const TCHAR* LexToString(EGMADAConnectorStatus Value) { return GMADATiles::StatusNames[static_cast<int32>(Value)]; }
const TCHAR* LexToString(EGMADATileSeverity Value) { return GMADATiles::SeverityNames[static_cast<int32>(Value)]; }

bool FGMADATileId::IsValid() const
{
	return X >= -MaxIndex && X <= MaxIndex && Y >= -MaxIndex && Y <= MaxIndex;
}

FString FGMADATileId::ToString() const
{
	if (!IsValid())
	{
		return TEXT("none");
	}
	return FString::Printf(TEXT("MT_%c%03d_%c%03d"), X < 0 ? TEXT('m') : TEXT('p'), FMath::Abs(X), Y < 0 ? TEXT('m') : TEXT('p'), FMath::Abs(Y));
}

bool FGMADATileId::TryParse(const FString& Text, FGMADATileId& OutId)
{
	OutId = FGMADATileId();
	if (Text.Len() != 12)
	{
		return false;
	}
	auto ReadIndex = [&Text](int32 Start)
	{
		const int32 Value = (Text[Start + 1] - TEXT('0')) * 100 + (Text[Start + 2] - TEXT('0')) * 10 + (Text[Start + 3] - TEXT('0'));
		return Text[Start] == TEXT('m') ? -Value : Value;
	};
	const FGMADATileId Parsed(ReadIndex(3), ReadIndex(8));
	// Comparing with the canonical text also rejects non-digits, wrong separators and m000.
	if (!Parsed.IsValid() || !Parsed.ToString().Equals(Text, ESearchCase::CaseSensitive))
	{
		return false;
	}
	OutId = Parsed;
	return true;
}

FGMADATileId FGMADATileId::FromLocalMetres(double East, double North)
{
	const double Limit = SizeMetres * (MaxIndex + 1);
	if (!FMath::IsFinite(East) || !FMath::IsFinite(North) || FMath::Abs(East) >= Limit || FMath::Abs(North) >= Limit)
	{
		return FGMADATileId();
	}
	const FGMADATileId Id(FMath::FloorToInt32(East / SizeMetres), FMath::FloorToInt32(North / SizeMetres));
	return Id.IsValid() ? Id : FGMADATileId();
}

FGMADATileId FGMADATileId::FromWorldCm(const FVector& PositionCm)
{
	return FromLocalMetres(PositionCm.X / 100.0, -PositionCm.Y / 100.0);
}

FBox2D FGMADATileId::GetBoundsMetres() const
{
	if (!IsValid())
	{
		return FBox2D(ForceInit);
	}
	const FVector2D Min(X * SizeMetres, Y * SizeMetres);
	return FBox2D(Min, Min + FVector2D(SizeMetres, SizeMetres));
}

FBox2D FGMADATileId::GetBoundsWorldCm() const
{
	if (!IsValid())
	{
		return FBox2D(ForceInit);
	}
	const FBox2D Metres = GetBoundsMetres();
	return FBox2D(FVector2D(Metres.Min.X, -Metres.Max.Y) * 100.0, FVector2D(Metres.Max.X, -Metres.Min.Y) * 100.0);
}

bool FGMADATileId::IsNeighbourOf(const FGMADATileId& Other) const
{
	return IsValid() && Other.IsValid() && FMath::Abs(X - Other.X) + FMath::Abs(Y - Other.Y) == 1;
}

EGMADATileSupport FGMADATileRecord::GetSupport(EGMADATileFeature Feature) const
{
	return Feature < EGMADATileFeature::Count ? Support[static_cast<int32>(Feature)] : EGMADATileSupport::Undeclared;
}

FString FGMADATileIssue::ToString() const
{
	return FString::Printf(TEXT("%s: %s%s%s %s"), LexToString(Severity), *Subject, Field.IsEmpty() ? TEXT("") : TEXT(" "), *Field, *Reason);
}

void FGMADATileLibrary::Reset()
{
	Revision.Reset();
	Tiles.Reset();
	Connectors.Reset();
	Issues.Reset();
	TileIndexById.Reset();
	ConnectorIndexByTile.Reset();
}

bool FGMADATileLibrary::LoadFromJsonFile(const FString& Path, const FGMADAProjectedFrame& Frame, const FString& ExpectedRegistryRevision, FString& OutError)
{
	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *Path))
	{
		Reset();
		OutError = FString::Printf(TEXT("cannot read %s"), *Path);
		return false;
	}
	return LoadFromJsonString(Json, Frame, ExpectedRegistryRevision, OutError);
}

bool FGMADATileLibrary::LoadFromJsonString(const FString& Json, const FGMADAProjectedFrame& Frame, const FString& ExpectedRegistryRevision, FString& OutError)
{
	using namespace GMADATiles;
	Reset();
	OutError.Reset();

	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root.IsValid())
	{
		OutError = TEXT("document is not a JSON object");
		return false;
	}
	FString NewRevision;
	if (!CheckHeader(*Root, Frame, ExpectedRegistryRevision, NewRevision, OutError))
	{
		return false;
	}
	const TSharedPtr<FJsonValue>* TileValues = FindValue(*Root, TEXT("tiles"));
	if (!TileValues || (*TileValues)->Type != EJson::Array)
	{
		OutError = TEXT("tiles must be a list");
		return false;
	}

	const TArray<TSharedPtr<FJsonValue>>& TileArray = (*TileValues)->AsArray();
	Tiles.Reserve(TileArray.Num());
	for (int32 Index = 0; Index < TileArray.Num(); ++Index)
	{
		FGMADATileRecord Tile;
		if (!ParseTile(TileArray[Index], Index, Tile, Issues))
		{
			continue;
		}
		if (TileIndexById.Contains(Tile.Id))
		{
			Issues.Add({ EGMADATileSeverity::Error, Tile.Id.ToString(), TEXT("tile_id"), TEXT("is declared twice; the later one is refused") });
			continue;
		}
		TileIndexById.Add(Tile.Id, Tiles.Num());
		Tiles.Add(MoveTemp(Tile));
	}
	if (Tiles.Num() == 0)
	{
		Reset();
		OutError = TEXT("no tile could be used");
		return false;
	}

	if (const TSharedPtr<FJsonValue>* ConnectorValues = FindValue(*Root, TEXT("connectors")); ConnectorValues && (*ConnectorValues)->Type == EJson::Array)
	{
		TSet<FName> Seen;
		const TArray<TSharedPtr<FJsonValue>>& ConnectorArray = (*ConnectorValues)->AsArray();
		for (int32 Index = 0; Index < ConnectorArray.Num(); ++Index)
		{
			FGMADATileConnector Connector;
			if (!ParseConnector(ConnectorArray[Index], Index, TileIndexById, Connector, Issues))
			{
				continue;
			}
			bool bDuplicate = false;
			Seen.Add(Connector.Id, &bDuplicate);
			if (bDuplicate)
			{
				Issues.Add({ EGMADATileSeverity::Error, Connector.Id.ToString(), TEXT("connector_id"), TEXT("is declared twice; the later one is refused") });
				continue;
			}
			const int32 NewIndex = Connectors.Add(MoveTemp(Connector));
			ConnectorIndexByTile.Add(Connectors[NewIndex].TileA, NewIndex);
			ConnectorIndexByTile.Add(Connectors[NewIndex].TileB, NewIndex);
		}
	}
	else
	{
		Issues.Add({ EGMADATileSeverity::Warning, TEXT("document"), TEXT("connectors"), TEXT("is missing or not a list; no crossing is known") });
	}

	Revision = NewRevision;
	return true;
}

int32 FGMADATileLibrary::CountIssues(EGMADATileSeverity Severity) const
{
	int32 Count = 0;
	for (const FGMADATileIssue& Issue : Issues)
	{
		Count += Issue.Severity == Severity ? 1 : 0;
	}
	return Count;
}

const FGMADATileRecord& FGMADATileLibrary::Find(const FGMADATileId& Id) const
{
	static const FGMADATileRecord Default;
	const int32* Index = TileIndexById.Find(Id);
	return Index ? Tiles[*Index] : Default;
}

EGMADATileSupport FGMADATileLibrary::GetSupport(const FGMADATileId& Id, EGMADATileFeature Feature) const
{
	return Find(Id).GetSupport(Feature);
}

TArray<const FGMADATileConnector*> FGMADATileLibrary::FindConnectors(const FGMADATileId& Id) const
{
	TArray<int32> Indices;
	ConnectorIndexByTile.MultiFind(Id, Indices);
	Indices.Sort();
	TArray<const FGMADATileConnector*> Found;
	Found.Reserve(Indices.Num());
	for (const int32 Index : Indices)
	{
		Found.Add(&Connectors[Index]);
	}
	return Found;
}
