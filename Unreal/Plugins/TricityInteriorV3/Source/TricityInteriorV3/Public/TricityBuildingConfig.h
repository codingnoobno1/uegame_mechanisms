#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "TricityInteriorV3Types.h"
#include "TricityBuildingConfig.generated.h"

/** Data-asset form of a building config (same struct as the JSON form). */
UCLASS(BlueprintType)
class TRICITYINTERIORV3_API UTricityBuildingConfigAsset : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|InteriorV3")
	FTricityBuildingSpec Spec;
};

struct TRICITYINTERIORV3_API FTricityConfigIssues
{
	TArray<FString> Errors;
	TArray<FString> Warnings;

	bool HasErrors() const { return Errors.Num() > 0; }
	void Error(const FString& Text) { Errors.Add(Text); }
	void Warning(const FString& Text) { Warnings.Add(Text); }
	FString ToString() const;
};

/** JSON <-> struct, and the validation rules shared by runtime and the editor validator. */
struct TRICITYINTERIORV3_API FTricityBuildingConfigIO
{
	static constexpr const TCHAR* BuildingSchema = TEXT("tricity-building-config-v1");
	static constexpr const TCHAR* TemplateLibrarySchema = TEXT("tricity-unit-templates-v1");

	/** Parses one building document. Unknown keys are warnings; missing required keys are errors. */
	static bool ParseBuilding(const FString& JsonText, FTricityBuildingSpec& OutSpec, FTricityConfigIssues& Issues);
	/** Parses a template library ({"schema":..., "templates":[...]}). */
	static bool ParseTemplateLibrary(const FString& JsonText, TArray<FTricityUnitTemplateSpec>& OutTemplates, FTricityConfigIssues& Issues);
	static bool LoadFile(const FString& ProjectRelativeOrAbsolutePath, FString& OutText, FTricityConfigIssues& Issues);

	/** Merges inline templates over the library (inline wins). */
	static void MergeTemplates(const FTricityBuildingSpec& Spec, const TMap<FName, FTricityUnitTemplateSpec>& Library, TMap<FName, FTricityUnitTemplateSpec>& OutTemplates);

	/** Static checks (doc 01 §3, §6, §7). Errors make the building inactive. */
	static void Validate(const FTricityBuildingSpec& Spec, const TMap<FName, FTricityUnitTemplateSpec>& Templates, FTricityConfigIssues& Issues);
	static void ValidateTemplate(const FTricityUnitTemplateSpec& Template, ETricityInteriorMode Mode, FTricityConfigIssues& Issues);

	/** Expands slots into units with their building-frame and world transforms. World must be upright, unit scale. */
	static void ResolveUnits(const FTricityBuildingSpec& Spec, const TMap<FName, FTricityUnitTemplateSpec>& Templates, const FTransform& World, TArray<FTricityResolvedUnit>& OutUnits);
};
