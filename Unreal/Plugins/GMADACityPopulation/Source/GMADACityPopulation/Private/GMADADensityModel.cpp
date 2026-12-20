#include "GMADADensityModel.h"

#include "GMADAProfileLibrary.h"

namespace
{
	const FName SectorCategory(TEXT("sector"));
	const FName LandUseCategory(TEXT("landuse"));
	const FName RoleCategory(TEXT("role"));
	const FName EnvironmentCategory(TEXT("environment"));
	const FName LimitsCategory(TEXT("limits"));
	const FName DefaultName(TEXT("default"));
	const FName BaseName(TEXT("base"));
	const FName LandUseKey(TEXT("landuse"));
	const FName ZoneTagKey(TEXT("zone_tag"));

	constexpr int32 ChannelCount = 3;
	const FName NumberKeys[ChannelCount] = { FName(TEXT("pedestrians")), FName(TEXT("traffic")), FName(TEXT("parked")) };
	const FName CurveKeys[ChannelCount] = { FName(TEXT("pedestrians_by_hour")), FName(TEXT("traffic_by_hour")), FName(TEXT("parked_by_hour")) };

	/** What one source states for each channel: a base number and the hourly curve value at the sampled hour. */
	struct FSource
	{
		TOptional<double> Number[ChannelCount];
		TOptional<double> Curve[ChannelCount];
		FName ZoneTag;
	};

	FSource FromProfile(const FGMADAProfile* Profile, double Hour)
	{
		FSource Source;
		if (!Profile)
		{
			return Source;
		}
		for (int32 Channel = 0; Channel < ChannelCount; ++Channel)
		{
			if (const double* Number = Profile->Numbers.Find(NumberKeys[Channel]))
			{
				Source.Number[Channel] = *Number;
			}
			if (const TArray<double>* Curve = Profile->Curves.Find(CurveKeys[Channel]))
			{
				Source.Curve[Channel] = FGMADAProfileLibrary::SampleDailyCurve(*Curve, Hour, 1.0);
			}
		}
		if (const FString* Tag = Profile->Strings.Find(ZoneTagKey))
		{
			if (!Tag->IsEmpty())
			{
				Source.ZoneTag = FName(**Tag);
			}
		}
		return Source;
	}

	void Underlay(FSource& Specific, const FSource& General)
	{
		for (int32 Channel = 0; Channel < ChannelCount; ++Channel)
		{
			if (!Specific.Number[Channel].IsSet())
			{
				Specific.Number[Channel] = General.Number[Channel];
			}
			if (!Specific.Curve[Channel].IsSet())
			{
				Specific.Curve[Channel] = General.Curve[Channel];
			}
		}
		if (Specific.ZoneTag.IsNone())
		{
			Specific.ZoneTag = General.ZoneTag;
		}
	}

	/** A sector or role profile, completed by the land-use profile it names. */
	FSource FromProfileWithLandUse(const FGMADAProfileLibrary& Profiles, const FGMADAProfile* Profile, double Hour)
	{
		FSource Source = FromProfile(Profile, Hour);
		if (Profile)
		{
			if (const FString* LandUse = Profile->Strings.Find(LandUseKey))
			{
				Underlay(Source, FromProfile(Profiles.Find(LandUseCategory, FName(**LandUse)), Hour));
			}
		}
		return Source;
	}

	bool Blend(const FGMADAProfileLibrary& Profiles, const FGMADADensityFraction& Density, double Hour, FSource& Out)
	{
		struct FShare
		{
			FName Profile;
			double Weight;
		};
		TArray<FShare, TInlineAllocator<5>> Shares;
		double Stated = 0.0;
		bool bAnyStated = false;
		auto AddShare = [&](float Fraction, const TCHAR* Profile)
		{
			if (Fraction < 0.f || !FMath::IsFinite(Fraction))
			{
				return;
			}
			bAnyStated = true;
			const double Weight = FMath::Clamp(double(Fraction), 0.0, 1.0);
			Stated += Weight;
			if (Weight > 0.0)
			{
				Shares.Add({ FName(Profile), Weight });
			}
		};
		AddShare(Density.Residential, TEXT("residential"));
		AddShare(Density.Commercial, TEXT("commercial"));
		AddShare(Density.Industrial, TEXT("industrial"));
		AddShare(Density.Vegetation, TEXT("vegetation"));
		if (!bAnyStated)
		{
			return false;
		}
		if (Stated < 1.0)
		{
			Shares.Add({ BaseName, 1.0 - Stated });
		}

		double Total = 0.0;
		const FShare* Dominant = nullptr;
		for (const FShare& Share : Shares)
		{
			Total += Share.Weight;
			if (!Dominant || Share.Weight > Dominant->Weight)
			{
				Dominant = &Share;
			}
		}
		if (Total <= 0.0)
		{
			return false;
		}

		TArray<FSource, TInlineAllocator<5>> Sources;
		for (const FShare& Share : Shares)
		{
			Sources.Add(FromProfile(Profiles.Find(LandUseCategory, Share.Profile), Hour));
		}
		for (int32 Channel = 0; Channel < ChannelCount; ++Channel)
		{
			double SumNumber = 0.0;
			double SumValue = 0.0;
			for (int32 Index = 0; Index < Shares.Num(); ++Index)
			{
				const double Number = Sources[Index].Number[Channel].Get(1.0);
				const double Curve = Sources[Index].Curve[Channel].Get(1.0);
				SumNumber += Shares[Index].Weight * Number;
				SumValue += Shares[Index].Weight * Number * Curve;
			}
			Out.Number[Channel] = SumNumber / Total;
			Out.Curve[Channel] = SumNumber > KINDA_SMALL_NUMBER ? SumValue / SumNumber : 1.0;
		}
		Out.ZoneTag = Sources[static_cast<int32>(Dominant - Shares.GetData())].ZoneTag;
		return true;
	}
}

FName FGMADADensityModel::RoleProfileName(EGMADASectorRole Role)
{
	switch (Role)
	{
	case EGMADASectorRole::Administrative: return TEXT("administrative");
	case EGMADASectorRole::ProposedDevelopment: return TEXT("proposed_development");
	case EGMADASectorRole::ExistingDevelopment: return TEXT("existing_development");
	case EGMADASectorRole::Sector: return TEXT("sector");
	case EGMADASectorRole::LandUse: return TEXT("land_use");
	case EGMADASectorRole::Corridor: return TEXT("corridor");
	case EGMADASectorRole::GameZone: return TEXT("game_zone");
	case EGMADASectorRole::Subsector: return TEXT("subsector");
	case EGMADASectorRole::Parcel: return TEXT("parcel");
	default: return NAME_None;
	}
}

FGMADADensitySample FGMADADensityModel::Evaluate(
	const FGMADASectorDescriptor* Area,
	const FGMADASectorDescriptor* Parcel,
	const FGMADAProfileLibrary& Profiles,
	double Hour)
{
	FGMADADensitySample Sample;
	Sample.AreaId = Area ? Area->Id : NAME_None;
	Sample.ParcelId = Parcel ? Parcel->Id : NAME_None;
	const FGMADASectorDescriptor* MostSpecific = Parcel ? Parcel : Area;
	if (!Profiles.IsLoaded() || !MostSpecific)
	{
		return Sample;
	}
	const double DayHour = FMath::IsFinite(Hour) ? FMath::Fmod(FMath::Fmod(Hour, 24.0) + 24.0, 24.0) : 12.0;

	FSource Result;
	auto Apply = [&Result, &Sample](const FSource& Source, const TCHAR* Basis, FName SourceId)
	{
		bool bContributed = false;
		for (int32 Channel = 0; Channel < ChannelCount; ++Channel)
		{
			if (!Result.Number[Channel].IsSet() && Source.Number[Channel].IsSet())
			{
				Result.Number[Channel] = Source.Number[Channel];
				bContributed = true;
			}
			if (!Result.Curve[Channel].IsSet() && Source.Curve[Channel].IsSet())
			{
				Result.Curve[Channel] = Source.Curve[Channel];
				bContributed = true;
			}
		}
		if (Result.ZoneTag.IsNone() && !Source.ZoneTag.IsNone())
		{
			Result.ZoneTag = Source.ZoneTag;
			bContributed = true;
		}
		if (bContributed && Sample.Basis.IsNone())
		{
			Sample.Basis = Basis;
			Sample.SourceId = SourceId;
		}
	};

	for (const FGMADASectorDescriptor* Descriptor : { Parcel, Area })
	{
		if (!Descriptor)
		{
			continue;
		}
		if (const FGMADAProfile* Override = Profiles.Find(SectorCategory, Descriptor->Id))
		{
			Apply(FromProfileWithLandUse(Profiles, Override, DayHour), TEXT("override"), Descriptor->Id);
		}
		FSource Blended;
		if (Blend(Profiles, Descriptor->Density, DayHour, Blended))
		{
			Apply(Blended, TEXT("landuse"), Descriptor->Id);
		}
	}
	for (const FGMADASectorDescriptor* Descriptor : { Parcel, Area })
	{
		if (Descriptor)
		{
			Apply(FromProfileWithLandUse(Profiles, Profiles.Find(RoleCategory, RoleProfileName(Descriptor->Role)), DayHour), TEXT("role"), Descriptor->Id);
		}
	}
	Apply(FromProfile(Profiles.Find(LandUseCategory, BaseName), DayHour), TEXT("base"), MostSpecific->Id);
	if (Sample.Basis.IsNone())
	{
		Sample.Basis = TEXT("base");
		Sample.SourceId = MostSpecific->Id;
	}

	const FName EnvironmentName = (Parcel && !Parcel->EnvironmentProfile.IsNone())
		? Parcel->EnvironmentProfile
		: (Area ? Area->EnvironmentProfile : NAME_None);
	const FSource Environment = FromProfile(EnvironmentName.IsNone() ? nullptr : Profiles.Find(EnvironmentCategory, EnvironmentName), DayHour);

	const double MinScale = FMath::Max(0.0, Profiles.GetNumber(LimitsCategory, DefaultName, TEXT("min_scale"), 0.0));
	const double MaxScale = FMath::Max(MinScale, Profiles.GetNumber(LimitsCategory, DefaultName, TEXT("max_scale"), 2.5));
	float Scales[ChannelCount];
	for (int32 Channel = 0; Channel < ChannelCount; ++Channel)
	{
		double Value = Result.Number[Channel].Get(1.0) * Result.Curve[Channel].Get(1.0)
			* Environment.Number[Channel].Get(1.0) * Environment.Curve[Channel].Get(1.0);
		if (!FMath::IsFinite(Value))
		{
			Value = 1.0;
		}
		Scales[Channel] = float(FMath::Clamp(Value, MinScale, MaxScale));
	}
	Sample.Pedestrians = Scales[0];
	Sample.Traffic = Scales[1];
	Sample.Parked = Scales[2];
	Sample.ZoneTag = Result.ZoneTag;
	Sample.bValid = true;
	return Sample;
}
