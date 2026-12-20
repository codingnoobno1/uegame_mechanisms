#include "GMADAProfileLibrary.h"

#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	constexpr int32 MaxCurveSamples = 48;
	constexpr int32 MaxInheritanceDepth = 16;

	struct FRawProfile
	{
		FName Parent;
		FGMADAProfile Own;
	};

	bool IsString(const TSharedPtr<FJsonValue>& Value)
	{
		return Value.IsValid() && Value->Type == EJson::String;
	}

	bool IsFiniteNumber(const TSharedPtr<FJsonValue>& Value)
	{
		return Value.IsValid() && Value->Type == EJson::Number && FMath::IsFinite(Value->AsNumber());
	}

	bool ParseProfile(const FString& Where, const TSharedPtr<FJsonObject>& Object, FRawProfile& Out, FString& OutError)
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Field : Object->Values)
		{
			const FString& Key = Field.Key;
			const TSharedPtr<FJsonValue>& Value = Field.Value;
			if (Key == TEXT("extends"))
			{
				if (!IsString(Value) || Value->AsString().IsEmpty())
				{
					OutError = Where + TEXT(".extends must name a profile");
					return false;
				}
				Out.Parent = FName(*Value->AsString());
			}
			else if (Key == TEXT("numbers") || Key == TEXT("strings") || Key == TEXT("curves"))
			{
				const TSharedPtr<FJsonObject>* Table = nullptr;
				if (!Value.IsValid() || Value->Type != EJson::Object || !Value->TryGetObject(Table) || !Table || !Table->IsValid())
				{
					OutError = FString::Printf(TEXT("%s.%s must be an object"), *Where, *Key);
					return false;
				}
				for (const TPair<FString, TSharedPtr<FJsonValue>>& Entry : (*Table)->Values)
				{
					const FString EntryWhere = FString::Printf(TEXT("%s.%s.%s"), *Where, *Key, *Entry.Key);
					if (Entry.Key.IsEmpty())
					{
						OutError = Where + TEXT(": empty key");
						return false;
					}
					const FName EntryName(*Entry.Key);
					if (Key == TEXT("numbers"))
					{
						if (!IsFiniteNumber(Entry.Value))
						{
							OutError = EntryWhere + TEXT(" must be a finite number");
							return false;
						}
						Out.Own.Numbers.Add(EntryName, Entry.Value->AsNumber());
					}
					else if (Key == TEXT("strings"))
					{
						if (!IsString(Entry.Value))
						{
							OutError = EntryWhere + TEXT(" must be a string");
							return false;
						}
						Out.Own.Strings.Add(EntryName, Entry.Value->AsString());
					}
					else
					{
						const TArray<TSharedPtr<FJsonValue>>* Samples = nullptr;
						if (!Entry.Value.IsValid() || Entry.Value->Type != EJson::Array || !Entry.Value->TryGetArray(Samples)
							|| Samples->Num() == 0 || Samples->Num() > MaxCurveSamples)
						{
							OutError = FString::Printf(TEXT("%s must be an array of 1..%d numbers"), *EntryWhere, MaxCurveSamples);
							return false;
						}
						TArray<double> Curve;
						for (const TSharedPtr<FJsonValue>& Sample : *Samples)
						{
							if (!IsFiniteNumber(Sample))
							{
								OutError = EntryWhere + TEXT(" holds a value that is not a finite number");
								return false;
							}
							Curve.Add(Sample->AsNumber());
						}
						Out.Own.Curves.Add(EntryName, MoveTemp(Curve));
					}
				}
			}
			else if (Key == TEXT("tags"))
			{
				const TArray<TSharedPtr<FJsonValue>>* Tags = nullptr;
				if (!Value.IsValid() || Value->Type != EJson::Array || !Value->TryGetArray(Tags))
				{
					OutError = Where + TEXT(".tags must be an array of strings");
					return false;
				}
				for (const TSharedPtr<FJsonValue>& Tag : *Tags)
				{
					if (!IsString(Tag) || Tag->AsString().IsEmpty())
					{
						OutError = Where + TEXT(".tags must be an array of strings");
						return false;
					}
					Out.Own.Tags.AddUnique(FName(*Tag->AsString()));
				}
			}
			else if (Key == TEXT("description") || Key == TEXT("notes") || Key == TEXT("evidence"))
			{
				if (!IsString(Value))
				{
					OutError = FString::Printf(TEXT("%s.%s must be a string"), *Where, *Key);
					return false;
				}
			}
			else
			{
				OutError = FString::Printf(TEXT("%s: unknown field '%s'"), *Where, *Key);
				return false;
			}
		}
		return true;
	}

	bool Flatten(
		const FString& Category,
		FName Name,
		const TMap<FName, FRawProfile>& Raw,
		TMap<FName, FGMADAProfile>& Done,
		TSet<FName>& Visiting,
		int32 Depth,
		FString& OutError)
	{
		if (Done.Contains(Name))
		{
			return true;
		}
		if (Depth > MaxInheritanceDepth || Visiting.Contains(Name))
		{
			OutError = FString::Printf(TEXT("%s/%s: inheritance cycle"), *Category, *Name.ToString());
			return false;
		}
		const FRawProfile* Own = Raw.Find(Name);
		if (!Own)
		{
			OutError = FString::Printf(TEXT("%s: unknown parent profile '%s'"), *Category, *Name.ToString());
			return false;
		}

		Visiting.Add(Name);
		FGMADAProfile Flat;
		if (!Own->Parent.IsNone())
		{
			if (!Raw.Contains(Own->Parent))
			{
				OutError = FString::Printf(TEXT("%s/%s extends unknown profile '%s'"), *Category, *Name.ToString(), *Own->Parent.ToString());
				return false;
			}
			if (!Flatten(Category, Own->Parent, Raw, Done, Visiting, Depth + 1, OutError))
			{
				return false;
			}
			Flat = Done.FindChecked(Own->Parent);
		}
		Flat.Name = Name;
		for (const TPair<FName, double>& Number : Own->Own.Numbers)
		{
			Flat.Numbers.Add(Number.Key, Number.Value);
		}
		for (const TPair<FName, FString>& Text : Own->Own.Strings)
		{
			Flat.Strings.Add(Text.Key, Text.Value);
		}
		for (const TPair<FName, TArray<double>>& Curve : Own->Own.Curves)
		{
			Flat.Curves.Add(Curve.Key, Curve.Value);
		}
		for (const FName& Tag : Own->Own.Tags)
		{
			Flat.Tags.AddUnique(Tag);
		}
		Visiting.Remove(Name);
		Done.Add(Name, MoveTemp(Flat));
		return true;
	}
}

void FGMADAProfileLibrary::Reset()
{
	Revision.Reset();
	RegistryRevision.Reset();
	Categories.Reset();
}

bool FGMADAProfileLibrary::LoadFromJsonFile(const FString& Path, FString& OutError)
{
	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *Path))
	{
		Reset();
		OutError = FString::Printf(TEXT("cannot read %s"), *Path);
		return false;
	}
	return LoadFromJsonString(Json, OutError);
}

bool FGMADAProfileLibrary::LoadFromJsonString(const FString& Json, FString& OutError)
{
	Reset();
	auto Fail = [this, &OutError](const FString& Why)
	{
		Reset();
		OutError = Why;
		return false;
	};

	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root.IsValid())
	{
		return Fail(TEXT("document is not a JSON object"));
	}

	FString NewRevision;
	FString NewRegistryRevision;
	const TSharedPtr<FJsonObject>* CategoriesJson = nullptr;
	bool bSchema = false;
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Field : Root->Values)
	{
		if (Field.Key == TEXT("schema_version"))
		{
			if (!IsFiniteNumber(Field.Value) || Field.Value->AsNumber() != 1.0)
			{
				return Fail(TEXT("schema_version must be 1"));
			}
			bSchema = true;
		}
		else if (Field.Key == TEXT("revision"))
		{
			if (!IsString(Field.Value))
			{
				return Fail(TEXT("revision must be a string"));
			}
			NewRevision = Field.Value->AsString();
		}
		else if (Field.Key == TEXT("registry_revision"))
		{
			if (!IsString(Field.Value))
			{
				return Fail(TEXT("registry_revision must be a string"));
			}
			NewRegistryRevision = Field.Value->AsString();
		}
		else if (Field.Key == TEXT("categories"))
		{
			if (!Field.Value.IsValid() || Field.Value->Type != EJson::Object || !Field.Value->TryGetObject(CategoriesJson))
			{
				return Fail(TEXT("categories must be an object"));
			}
		}
		else if (Field.Key != TEXT("notes") && Field.Key != TEXT("description") && Field.Key != TEXT("$schema"))
		{
			return Fail(FString::Printf(TEXT("unknown root field '%s'"), *Field.Key));
		}
	}
	if (!bSchema)
	{
		return Fail(TEXT("schema_version must be 1"));
	}
	if (NewRevision.IsEmpty())
	{
		return Fail(TEXT("revision is missing"));
	}
	if (!CategoriesJson || !CategoriesJson->IsValid() || (*CategoriesJson)->Values.Num() == 0)
	{
		return Fail(TEXT("categories must hold at least one category"));
	}

	TMap<FName, TMap<FName, FGMADAProfile>> Loaded;
	for (const TPair<FString, TSharedPtr<FJsonValue>>& CategoryField : (*CategoriesJson)->Values)
	{
		const FString& Category = CategoryField.Key;
		const TSharedPtr<FJsonObject>* ProfilesJson = nullptr;
		if (Category.IsEmpty() || !CategoryField.Value.IsValid() || CategoryField.Value->Type != EJson::Object
			|| !CategoryField.Value->TryGetObject(ProfilesJson) || !ProfilesJson || !ProfilesJson->IsValid())
		{
			return Fail(FString::Printf(TEXT("category '%s' must be an object of profiles"), *Category));
		}

		TMap<FName, FRawProfile> Raw;
		for (const TPair<FString, TSharedPtr<FJsonValue>>& ProfileField : (*ProfilesJson)->Values)
		{
			const FString Where = Category + TEXT("/") + ProfileField.Key;
			const TSharedPtr<FJsonObject>* ProfileJson = nullptr;
			if (ProfileField.Key.IsEmpty() || !ProfileField.Value.IsValid() || ProfileField.Value->Type != EJson::Object
				|| !ProfileField.Value->TryGetObject(ProfileJson) || !ProfileJson || !ProfileJson->IsValid())
			{
				return Fail(Where + TEXT(" must be an object"));
			}
			const FName ProfileName(*ProfileField.Key);
			if (Raw.Contains(ProfileName))
			{
				return Fail(Where + TEXT(" is declared twice"));
			}
			FRawProfile Parsed;
			FString Error;
			if (!ParseProfile(Where, *ProfileJson, Parsed, Error))
			{
				return Fail(Error);
			}
			Raw.Add(ProfileName, MoveTemp(Parsed));
		}

		TMap<FName, FGMADAProfile> Done;
		for (const TPair<FName, FRawProfile>& Entry : Raw)
		{
			TSet<FName> Visiting;
			FString Error;
			if (!Flatten(Category, Entry.Key, Raw, Done, Visiting, 0, Error))
			{
				return Fail(Error);
			}
		}
		Loaded.Add(FName(*Category), MoveTemp(Done));
	}

	Categories = MoveTemp(Loaded);
	RegistryRevision = NewRegistryRevision;
	Revision = NewRevision;
	OutError.Reset();
	return true;
}

int32 FGMADAProfileLibrary::Num() const
{
	int32 Count = 0;
	for (const TPair<FName, TMap<FName, FGMADAProfile>>& Category : Categories)
	{
		Count += Category.Value.Num();
	}
	return Count;
}

const FGMADAProfile* FGMADAProfileLibrary::Find(FName Category, FName Profile) const
{
	if (Category.IsNone() || Profile.IsNone())
	{
		return nullptr;
	}
	const TMap<FName, FGMADAProfile>* Profiles = Categories.Find(Category);
	return Profiles ? Profiles->Find(Profile) : nullptr;
}

double FGMADAProfileLibrary::GetNumber(FName Category, FName Profile, FName Key, double Default) const
{
	const FGMADAProfile* Found = Find(Category, Profile);
	const double* Value = Found ? Found->Numbers.Find(Key) : nullptr;
	return Value ? *Value : Default;
}

FString FGMADAProfileLibrary::GetString(FName Category, FName Profile, FName Key, const FString& Default) const
{
	const FGMADAProfile* Found = Find(Category, Profile);
	const FString* Value = Found ? Found->Strings.Find(Key) : nullptr;
	return Value ? *Value : Default;
}

const TArray<double>* FGMADAProfileLibrary::FindCurve(FName Category, FName Profile, FName Key) const
{
	const FGMADAProfile* Found = Find(Category, Profile);
	return Found ? Found->Curves.Find(Key) : nullptr;
}

void FGMADAProfileLibrary::GetProfileNames(FName Category, TArray<FName>& OutNames) const
{
	OutNames.Reset();
	if (const TMap<FName, FGMADAProfile>* Profiles = Categories.Find(Category))
	{
		Profiles->GetKeys(OutNames);
	}
}

double FGMADAProfileLibrary::SampleDailyCurve(const TArray<double>& Curve, double Hour, double Default)
{
	const int32 N = Curve.Num();
	if (N == 0)
	{
		return Default;
	}
	if (N == 1)
	{
		return Curve[0];
	}
	double H = FMath::Fmod(Hour, 24.0);
	if (H < 0.0)
	{
		H += 24.0;
	}
	const double Position = H * N / 24.0 - 0.5;
	const int32 Floor = FMath::FloorToInt32(Position);
	const double Alpha = Position - Floor;
	const int32 A = ((Floor % N) + N) % N;
	const int32 B = (A + 1) % N;
	return FMath::Lerp(Curve[A], Curve[B], Alpha);
}
