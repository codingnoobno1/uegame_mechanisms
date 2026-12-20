#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "GMADADeveloperSettings.generated.h"

/** One map opted in to the GMADA pilot. Fields mirror UGMADAWorldProfile. */
USTRUCT()
struct GMADAWORLDCORE_API FGMADAMapProfileBinding
{
	GENERATED_BODY()

	/** Short map name (e.g. LV_Tricity_FreeRoam_Arcade); matched exactly, without PIE prefixes. */
	UPROPERTY(config, EditAnywhere, Category = "GMADA")
	FString MapName;

	UPROPERTY(config, EditAnywhere, Category = "GMADA")
	FName ProfileId;

	UPROPERTY(config, EditAnywhere, Category = "GMADA")
	FString RegistryFile;

	UPROPERTY(config, EditAnywhere, Category = "GMADA")
	FString ExpectedRevision;

	/** Optional sector-profiles JSON, project-relative. Empty or invalid leaves every consumer on its defaults. */
	UPROPERTY(config, EditAnywhere, Category = "GMADA")
	FString ProfilesFile;

	/** Optional tile-contract JSON, project-relative. Empty or invalid leaves every tile on its defaults. */
	UPROPERTY(config, EditAnywhere, Category = "GMADA")
	FString TilesFile;

	UPROPERTY(config, EditAnywhere, Category = "GMADA")
	int32 UtmZone = 43;

	UPROPERTY(config, EditAnywhere, Category = "GMADA")
	double OriginEastingMetres = 0.0;

	UPROPERTY(config, EditAnywhere, Category = "GMADA")
	double OriginNorthingMetres = 0.0;
};

UCLASS(config = Game, defaultconfig)
class GMADAWORLDCORE_API UGMADADeveloperSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UGMADADeveloperSettings();

	virtual FName GetCategoryName() const override;
	FSoftObjectPath GetDefaultProfile() const { return DefaultProfile; }
	const FGMADAMapProfileBinding* FindBinding(const FString& ShortMapName) const;

	UPROPERTY(config, EditAnywhere, Category = "GMADA")
	FSoftObjectPath DefaultProfile;

	/** Maps without a binding (and without DefaultProfile) never start the pilot. */
	UPROPERTY(config, EditAnywhere, Category = "GMADA")
	TArray<FGMADAMapProfileBinding> MapProfiles;
};
