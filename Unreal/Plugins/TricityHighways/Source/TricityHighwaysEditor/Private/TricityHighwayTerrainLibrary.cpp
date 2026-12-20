#include "TricityHighwayTerrainLibrary.h"
#include "TricityHighwaysEditor.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Landscape.h"
#include "LandscapeComponent.h"
#include "LandscapeEdit.h"
#include "LandscapeInfo.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	struct FProtectedBoxEnu
	{
		double X0 = 0.0, Y0 = 0.0, X1 = 0.0, Y1 = 0.0;
		bool ContainsWorldCm(const FVector& WorldCm) const
		{
			const double EnuX = WorldCm.X * 0.01;
			const double EnuY = -WorldCm.Y * 0.01;
			return EnuX >= X0 && EnuX <= X1 && EnuY >= Y0 && EnuY <= Y1;
		}
	};

	uint16 WorldZCmToU16(double WorldZCm, const FTransform& LandscapeToWorld)
	{
		const double LocalZ = (WorldZCm - LandscapeToWorld.GetLocation().Z) / FMath::Max(1e-6, LandscapeToWorld.GetScale3D().Z);
		return static_cast<uint16>(FMath::Clamp(FMath::RoundToInt(LocalZ * 128.0 + 32768.0), 0, 65535));
	}

	double U16ToWorldZCm(uint16 Raw, const FTransform& LandscapeToWorld)
	{
		const double LocalZ = (static_cast<double>(Raw) - 32768.0) / 128.0;
		return LandscapeToWorld.GetLocation().Z + LocalZ * LandscapeToWorld.GetScale3D().Z;
	}
}

int32 UTricityHighwayTerrainLibrary::SampleLiveLandscapeHeights(
	ALandscape* Landscape,
	const TArray<FVector2D>& WorldXYCm,
	TArray<double>& OutHeightsCm)
{
	OutHeightsCm.Init(-1e9, WorldXYCm.Num());
	if (!Landscape || !Landscape->GetLandscapeInfo() || WorldXYCm.IsEmpty())
	{
		return 0;
	}

	const FTransform T = Landscape->LandscapeActorToWorld();
	if (!T.GetRotation().IsIdentity() || T.GetScale3D().X <= 0.0 || T.GetScale3D().Y <= 0.0)
	{
		return 0;
	}

	int32 X0 = MAX_int32, Y0 = MAX_int32, X1 = MIN_int32, Y1 = MIN_int32;
	TArray<FVector2D> LocalCoords;
	LocalCoords.Reserve(WorldXYCm.Num());
	for (const FVector2D& P : WorldXYCm)
	{
		const FVector L = T.InverseTransformPosition(FVector(P.X, P.Y, 0.0));
		LocalCoords.Add(FVector2D(L.X, L.Y));
		X0 = FMath::Min(X0, FMath::FloorToInt(L.X));
		Y0 = FMath::Min(Y0, FMath::FloorToInt(L.Y));
		X1 = FMath::Max(X1, FMath::CeilToInt(L.X));
		Y1 = FMath::Max(Y1, FMath::CeilToInt(L.Y));
	}

	FHeightmapAccessor<false> Accessor(Landscape->GetLandscapeInfo());
	TMap<FIntPoint, uint16> Sparse;
	Accessor.GetDataFast(X0, Y0, X1, Y1, Sparse);

	int32 Sampled = 0;
	for (int32 i = 0; i < LocalCoords.Num(); ++i)
	{
		const double PX = LocalCoords[i].X;
		const double PY = LocalCoords[i].Y;
		const int32 A = FMath::FloorToInt(PX);
		const int32 B = FMath::FloorToInt(PY);
		const uint16* AA = Sparse.Find(FIntPoint(A, B));
		const uint16* AB = Sparse.Find(FIntPoint(A + 1, B));
		const uint16* BA = Sparse.Find(FIntPoint(A, B + 1));
		const uint16* BB = Sparse.Find(FIntPoint(A + 1, B + 1));
		if (!AA || !AB || !BA || !BB)
		{
			continue;
		}
		const double V = FMath::Lerp(
			FMath::Lerp(static_cast<double>(*AA), static_cast<double>(*AB), PX - A),
			FMath::Lerp(static_cast<double>(*BA), static_cast<double>(*BB), PX - A),
			PY - B);
		const double LocalZ = (V - 32768.0) / 128.0;
		OutHeightsCm[i] = T.GetLocation().Z + LocalZ * T.GetScale3D().Z;
		++Sampled;
	}
	return Sampled;
}

int32 UTricityHighwayTerrainLibrary::ApplyRelativeTerrainDeltaPatch(
	ALandscape* Landscape,
	const FString& DeltaPatchJsonPath,
	const FString& ReversibleBackupJsonPath,
	bool bVerifyOnly)
{
	if (!Landscape || Landscape->HasLayersContent() || !Landscape->GetLandscapeInfo())
	{
		UE_LOG(LogTricityHighwaysEditor, Error, TEXT("[TricityHwyTerrain] Invalid or layered landscape."));
		return -1;
	}

	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *DeltaPatchJsonPath)
		|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root)
		|| !Root.IsValid())
	{
		UE_LOG(LogTricityHighwaysEditor, Error, TEXT("[TricityHwyTerrain] Failed to read delta patch JSON '%s'."), *DeltaPatchJsonPath);
		return -1;
	}

	const FTransform T = Landscape->LandscapeActorToWorld();
	if (!T.GetRotation().IsIdentity() || T.GetScale3D().GetMin() <= 0.0)
	{
		return -1;
	}

	// Hard protection boxes (e.g. Sukhna lake edge & RoadRepair_v001 edits must NEVER be touched!)
	TArray<FProtectedBoxEnu> ProtectedBoxes;
	const TArray<TSharedPtr<FJsonValue>>* ProtArr = nullptr;
	if (Root->TryGetArrayField(TEXT("protected_boxes_enu_m"), ProtArr) && ProtArr)
	{
		for (const auto& V : *ProtArr)
		{
			const TArray<TSharedPtr<FJsonValue>>* BoxArr = nullptr;
			if (V->TryGetArray(BoxArr) && BoxArr && BoxArr->Num() >= 4)
			{
				ProtectedBoxes.Add({ (*BoxArr)[0]->AsNumber(), (*BoxArr)[1]->AsNumber(), (*BoxArr)[2]->AsNumber(), (*BoxArr)[3]->AsNumber() });
			}
		}
	}

	const TArray<TSharedPtr<FJsonValue>>* EditsArr = nullptr;
	if (!Root->TryGetArrayField(TEXT("edits"), EditsArr) || !EditsArr || EditsArr->IsEmpty())
	{
		return 0;
	}

	struct FPendingEdit
	{
		int32 VX = 0;
		int32 VY = 0;
		FString Mode;
		double ValueCm = 0.0;
	};

	TArray<FPendingEdit> Edits;
	Edits.Reserve(EditsArr->Num());
	int32 X0 = MAX_int32, Y0 = MAX_int32, X1 = MIN_int32, Y1 = MIN_int32;

	for (const auto& EV : *EditsArr)
	{
		const TSharedPtr<FJsonObject> EO = EV->AsObject();
		if (!EO.IsValid()) continue;
		FPendingEdit E;
		if (EO->HasField(TEXT("vx")) && EO->HasField(TEXT("vy")))
		{
			E.VX = EO->GetIntegerField(TEXT("vx"));
			E.VY = EO->GetIntegerField(TEXT("vy"));
		}
		else if (EO->HasField(TEXT("world_x_cm")) && EO->HasField(TEXT("world_y_cm")))
		{
			const FVector L = T.InverseTransformPosition(FVector(EO->GetNumberField(TEXT("world_x_cm")), EO->GetNumberField(TEXT("world_y_cm")), 0.0));
			E.VX = FMath::RoundToInt(L.X);
			E.VY = FMath::RoundToInt(L.Y);
		}
		else
		{
			continue;
		}
		E.Mode = EO->GetStringField(TEXT("mode"));
		E.ValueCm = EO->GetNumberField(TEXT("value_cm"));

		const FVector WorldPos = T.TransformPosition(FVector(E.VX, E.VY, 0.0));
		for (const FProtectedBoxEnu& Box : ProtectedBoxes)
		{
			if (Box.ContainsWorldCm(WorldPos))
			{
				UE_LOG(LogTricityHighwaysEditor, Error,
					TEXT("[TricityHwyTerrain] REFUSED: edit vertex (%d,%d) ENU (%.1f, %.1f) intersects protected box!"),
					E.VX, E.VY, WorldPos.X * 0.01, -WorldPos.Y * 0.01);
				return -3;
			}
		}

		X0 = FMath::Min(X0, E.VX);
		Y0 = FMath::Min(Y0, E.VY);
		X1 = FMath::Max(X1, E.VX);
		Y1 = FMath::Max(Y1, E.VY);
		Edits.Add(MoveTemp(E));
	}

	if (Edits.IsEmpty())
	{
		return 0;
	}

	const int32 NX = X1 - X0 + 1;
	const int32 NY = Y1 - Y0 + 1;
	if (int64(NX) * NY > 8000000)
	{
		UE_LOG(LogTricityHighwaysEditor, Error, TEXT("[TricityHwyTerrain] Bounding edit window %dx%d exceeds safety cap."), NX, NY);
		return -1;
	}

	FHeightmapAccessor<false> Accessor(Landscape->GetLandscapeInfo());
	TMap<FIntPoint, uint16> Live;
	Accessor.GetDataFast(X0, Y0, X1, Y1, Live);

	TArray<uint16> Buffer;
	Buffer.SetNumUninitialized(NX * NY);
	for (int32 Y = Y0; Y <= Y1; ++Y)
	{
		for (int32 X = X0; X <= X1; ++X)
		{
			const uint16* Cur = Live.Find(FIntPoint(X, Y));
			if (!Cur)
			{
				Buffer[(Y - Y0) * NX + (X - X0)] = 32768;
			}
			else
			{
				Buffer[(Y - Y0) * NX + (X - X0)] = *Cur;
			}
		}
	}

	TArray<TSharedPtr<FJsonValue>> BackupRecords;
	int32 ChangedOrMismatched = 0;

	for (const FPendingEdit& E : Edits)
	{
		const uint16* LivePtr = Live.Find(FIntPoint(E.VX, E.VY));
		if (!LivePtr)
		{
			UE_LOG(LogTricityHighwaysEditor, Error,
				TEXT("[TricityHwyTerrain] Proxy not loaded at vertex (%d,%d). Load proxies first."), E.VX, E.VY);
			return -2;
		}
		const uint16 OldU16 = *LivePtr;
		const double LiveZCm = U16ToWorldZCm(OldU16, T);
		double TargetZCm = LiveZCm;

		if (E.Mode == TEXT("delta_cm"))
		{
			TargetZCm = LiveZCm + E.ValueCm;
		}
		else if (E.Mode == TEXT("target_cm"))
		{
			TargetZCm = E.ValueCm;
		}
		else if (E.Mode == TEXT("lower_only_cm"))
		{
			TargetZCm = FMath::Min(LiveZCm, E.ValueCm);
		}
		else if (E.Mode == TEXT("raise_only_cm"))
		{
			TargetZCm = FMath::Max(LiveZCm, E.ValueCm);
		}
		else
		{
			return -1;
		}

		const uint16 NewU16 = WorldZCmToU16(TargetZCm, T);
		if (bVerifyOnly)
		{
			if (E.Mode != TEXT("delta_cm") && OldU16 != NewU16)
			{
				++ChangedOrMismatched;
			}
			continue;
		}

		if (NewU16 != OldU16)
		{
			Buffer[(E.VY - Y0) * NX + (E.VX - X0)] = NewU16;
			++ChangedOrMismatched;

			TSharedRef<FJsonObject> Rec = MakeShared<FJsonObject>();
			Rec->SetNumberField(TEXT("vx"), E.VX);
			Rec->SetNumberField(TEXT("vy"), E.VY);
			Rec->SetNumberField(TEXT("old_u16"), OldU16);
			Rec->SetNumberField(TEXT("new_u16"), NewU16);
			BackupRecords.Add(MakeShared<FJsonValueObject>(Rec));
		}
	}

	if (bVerifyOnly)
	{
		return ChangedOrMismatched;
	}

	// Write reversible backup BEFORE mutating the live landscape!
	if (!ReversibleBackupJsonPath.IsEmpty())
	{
		TSharedRef<FJsonObject> Bak = MakeShared<FJsonObject>();
		Bak->SetStringField(TEXT("schema"), TEXT("tricity-highway-terrain-revert-v1"));
		Bak->SetStringField(TEXT("landscape"), Landscape->GetActorNameOrLabel());
		Bak->SetStringField(TEXT("source_patch"), DeltaPatchJsonPath);
		Bak->SetNumberField(TEXT("changed_vertices"), ChangedOrMismatched);
		Bak->SetArrayField(TEXT("vertices"), BackupRecords);

		IFileManager::Get().MakeDirectory(*FPaths::GetPath(ReversibleBackupJsonPath), true);
		FString BakStr;
		FJsonSerializer::Serialize(Bak, TJsonWriterFactory<>::Create(&BakStr));
		if (!FFileHelper::SaveStringToFile(BakStr, *ReversibleBackupJsonPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
		{
			UE_LOG(LogTricityHighwaysEditor, Error, TEXT("[TricityHwyTerrain] Failed to write reversible backup '%s'; aborting edit!"), *ReversibleBackupJsonPath);
			return -1;
		}
	}

	if (ChangedOrMismatched > 0)
	{
		// Re-ensure untouched vertices inside the bounding box retain exact live values
		for (int32 Y = Y0; Y <= Y1; ++Y)
		{
			for (int32 X = X0; X <= X1; ++X)
			{
				if (!Live.Contains(FIntPoint(X, Y)))
				{
					UE_LOG(LogTricityHighwaysEditor, Error,
						TEXT("[TricityHwyTerrain] Unloaded landscape proxy inside bounding window (%d,%d); aborting."), X, Y);
					return -2;
				}
			}
		}

		Landscape->Modify();
		Accessor.SetData(X0, Y0, X1, Y1, Buffer.GetData());
		Accessor.Flush();
		for (const auto& Pair : Landscape->GetLandscapeInfo()->XYtoComponentMap)
		{
			if (Pair.Value && Pair.Value->GetLandscapeProxy())
			{
				Pair.Value->GetLandscapeProxy()->MarkPackageDirty();
			}
		}
		Landscape->MarkPackageDirty();
	}

	UE_LOG(LogTricityHighwaysEditor, Display,
		TEXT("[TricityHwyTerrain] Applied relative patch '%s' to '%s': %d vertices changed (backup='%s')."),
		*DeltaPatchJsonPath, *Landscape->GetActorNameOrLabel(), ChangedOrMismatched, *ReversibleBackupJsonPath);
	return ChangedOrMismatched;
}

int32 UTricityHighwayTerrainLibrary::RevertTerrainDeltaPatch(
	ALandscape* Landscape,
	const FString& ReversibleBackupJsonPath)
{
	if (!Landscape || Landscape->HasLayersContent() || !Landscape->GetLandscapeInfo())
	{
		return -1;
	}

	FString Text;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *ReversibleBackupJsonPath)
		|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root)
		|| !Root.IsValid())
	{
		UE_LOG(LogTricityHighwaysEditor, Error, TEXT("[TricityHwyTerrain] Cannot read revert backup '%s'."), *ReversibleBackupJsonPath);
		return -1;
	}

	const TArray<TSharedPtr<FJsonValue>>* VertsArr = nullptr;
	if (!Root->TryGetArrayField(TEXT("vertices"), VertsArr) || !VertsArr || VertsArr->IsEmpty())
	{
		return 0;
	}

	struct FRevertRec { int32 VX, VY; uint16 OldU16; };
	TArray<FRevertRec> Recs;
	Recs.Reserve(VertsArr->Num());
	int32 X0 = MAX_int32, Y0 = MAX_int32, X1 = MIN_int32, Y1 = MIN_int32;

	for (const auto& V : *VertsArr)
	{
		const TSharedPtr<FJsonObject> O = V->AsObject();
		if (!O.IsValid()) continue;
		const int32 VX = O->GetIntegerField(TEXT("vx"));
		const int32 VY = O->GetIntegerField(TEXT("vy"));
		const uint16 OldU16 = static_cast<uint16>(FMath::Clamp(O->GetIntegerField(TEXT("old_u16")), 0, 65535));
		X0 = FMath::Min(X0, VX); Y0 = FMath::Min(Y0, VY);
		X1 = FMath::Max(X1, VX); Y1 = FMath::Max(Y1, VY);
		Recs.Add({ VX, VY, OldU16 });
	}

	const int32 NX = X1 - X0 + 1;
	const int32 NY = Y1 - Y0 + 1;
	if (int64(NX) * NY > 8000000) return -1;

	FHeightmapAccessor<false> Accessor(Landscape->GetLandscapeInfo());
	TMap<FIntPoint, uint16> Live;
	Accessor.GetDataFast(X0, Y0, X1, Y1, Live);

	TArray<uint16> Buffer;
	Buffer.SetNumUninitialized(NX * NY);
	for (int32 Y = Y0; Y <= Y1; ++Y)
	{
		for (int32 X = X0; X <= X1; ++X)
		{
			const uint16* Cur = Live.Find(FIntPoint(X, Y));
			if (!Cur) return -2;
			Buffer[(Y - Y0) * NX + (X - X0)] = *Cur;
		}
	}

	int32 Restored = 0;
	for (const FRevertRec& R : Recs)
	{
		uint16& Slot = Buffer[(R.VY - Y0) * NX + (R.VX - X0)];
		if (Slot != R.OldU16)
		{
			Slot = R.OldU16;
			++Restored;
		}
	}

	if (Restored > 0)
	{
		Landscape->Modify();
		Accessor.SetData(X0, Y0, X1, Y1, Buffer.GetData());
		Accessor.Flush();
		for (const auto& Pair : Landscape->GetLandscapeInfo()->XYtoComponentMap)
		{
			if (Pair.Value && Pair.Value->GetLandscapeProxy())
			{
				Pair.Value->GetLandscapeProxy()->MarkPackageDirty();
			}
		}
		Landscape->MarkPackageDirty();
	}

	UE_LOG(LogTricityHighwaysEditor, Display,
		TEXT("[TricityHwyTerrain] Reverted '%s' using '%s': %d vertices restored bit-exact."),
		*Landscape->GetActorNameOrLabel(), *ReversibleBackupJsonPath, Restored);
	return Restored;
}
