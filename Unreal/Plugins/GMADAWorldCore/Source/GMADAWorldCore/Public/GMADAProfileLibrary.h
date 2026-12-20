#pragma once

#include "CoreMinimal.h"

/** One named bag of tuning values. Consumers read the keys they know and supply their own defaults. */
struct GMADAWORLDCORE_API FGMADAProfile
{
	FName Name;
	TMap<FName, double> Numbers;
	TMap<FName, FString> Strings;
	TMap<FName, TArray<double>> Curves;
	TArray<FName> Tags;
};

/**
 * Data-driven tuning shared by GMADA consumers (streaming, prediction, population, ...).
 *
 * { "schema_version": 1, "revision": "...", "categories": { "<category>": { "<profile>": {
 *     "extends": "<profile in the same category>",
 *     "numbers": { "key": 1.0 }, "strings": { "key": "text" }, "curves": { "key": [ ... ] }, "tags": [ "..." ] } } } }
 *
 * A child value replaces its parent's value; inheritance is flattened at load.
 * Any violation (bad type, unknown field, missing parent, cycle) leaves the library empty, so every consumer falls back to its defaults.
 * New categories and keys need no code change here.
 */
class GMADAWORLDCORE_API FGMADAProfileLibrary
{
public:
	bool LoadFromJsonString(const FString& Json, FString& OutError);
	bool LoadFromJsonFile(const FString& Path, FString& OutError);
	void Reset();

	bool IsLoaded() const { return !Revision.IsEmpty(); }
	const FString& GetRevision() const { return Revision; }
	/** Registry revision the document was authored against; empty when it does not say. */
	const FString& GetRegistryRevision() const { return RegistryRevision; }
	int32 Num() const;

	const FGMADAProfile* Find(FName Category, FName Profile) const;
	double GetNumber(FName Category, FName Profile, FName Key, double Default) const;
	FString GetString(FName Category, FName Profile, FName Key, const FString& Default) const;
	const TArray<double>* FindCurve(FName Category, FName Profile, FName Key) const;
	void GetProfileNames(FName Category, TArray<FName>& OutNames) const;

	/**
	 * N evenly spaced samples over a day; sample i is centred at (i + 0.5) * 24 / N hours.
	 * Linear between neighbours and wrapping at midnight. An empty curve returns Default.
	 */
	static double SampleDailyCurve(const TArray<double>& Curve, double Hour, double Default = 1.0);

private:
	FString Revision;
	FString RegistryRevision;
	TMap<FName, TMap<FName, FGMADAProfile>> Categories;
};
