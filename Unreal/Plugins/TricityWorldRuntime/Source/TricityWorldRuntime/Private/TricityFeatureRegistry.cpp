#include "TricityFeatureRegistry.h"

bool FTricityFeatureRegistry::IsAcceptableId(FName FeatureId, FName& OutRejection)
{
	const FString Text = FeatureId.ToString();
	if (FeatureId.IsNone() || Text.IsEmpty())
	{
		OutRejection = TricityWorldDiag::IdEmpty();
		return false;
	}
	if (Text.StartsWith(TEXT("/")))
	{
		OutRejection = TricityWorldDiag::IdLabel();
		return false;
	}

	bool bAllDigits = true;
	for (const TCHAR Character : Text)
	{
		if (!FChar::IsDigit(Character))
		{
			bAllDigits = false;
			break;
		}
	}
	if (bAllDigits)
	{
		OutRejection = TricityWorldDiag::IdCell();
		return false;
	}

	const FString Lower = Text.ToLower();
	const bool bCellPrefix = Lower.StartsWith(TEXT("cell_"))
		|| Lower.StartsWith(TEXT("cell-"))
		|| Lower.StartsWith(TEXT("runtimecell"))
		|| Lower.StartsWith(TEXT("wpcell"))
		|| Lower.StartsWith(TEXT("gridcell"))
		|| (Lower.StartsWith(TEXT("cell")) && Lower.Len() > 4 && FChar::IsDigit(Lower[4]));
	const bool bGridName = Lower.Equals(TEXT("maingrid"))
		|| Lower.Equals(TEXT("terraingrid"))
		|| Lower.Equals(TEXT("foliagegrid"))
		|| Lower.Equals(TEXT("buildingmaingrid"))
		|| Lower.Equals(TEXT("terrainroadgrid"))
		|| Lower.Equals(TEXT("collisiongrid"));
	if (bCellPrefix || bGridName)
	{
		OutRejection = TricityWorldDiag::IdCell();
		return false;
	}

	if (Text.Contains(TEXT("UAID")) || Text.Contains(TEXT(" ")) || Lower.StartsWith(TEXT("bp_")) || Lower.EndsWith(TEXT("_c")))
	{
		OutRejection = TricityWorldDiag::IdLabel();
		return false;
	}

	OutRejection = NAME_None;
	return true;
}

bool FTricityFeatureRegistry::Register(const FTricityFeatureRecord& Record, FName& OutRejection)
{
	if (!IsAcceptableId(Record.FeatureId, OutRejection))
	{
		return false;
	}
	if (Records.Contains(Record.FeatureId))
	{
		OutRejection = TricityWorldDiag::IdDuplicate();
		return false;
	}

	FTricityFeatureRecord Stored = Record;
	Stored.Revision = FMath::Max(1, Record.Revision);
	Records.Add(Stored.FeatureId, Stored);
	OutRejection = NAME_None;
	return true;
}

bool FTricityFeatureRegistry::Resolve(FName FeatureId, FTricityFeatureRecord& OutRecord) const
{
	if (const FTricityFeatureRecord* Found = Records.Find(FeatureId))
	{
		OutRecord = *Found;
		return true;
	}
	return false;
}

void FTricityFeatureRegistry::Reset()
{
	Records.Reset();
}
