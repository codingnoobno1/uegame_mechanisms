#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GMADAWorldProfile.generated.h"

/** Map opt-in. An empty profile does not bind a director or start a pilot. */
UCLASS()
class GMADAWORLDCORE_API UGMADAWorldProfile : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	bool ResolveBindings(FName& OutStatus) const;

	/** Absolute path of the registry document; relative paths resolve against the project directory. */
	FString GetRegistryFullPath() const;

	/** Absolute path of the sector-profiles document; empty when the profile names none. */
	FString GetProfilesFullPath() const;

	/** Absolute path of the tile-contract document; empty when the profile names none. */
	FString GetTilesFullPath() const;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FName ProfileId;

	/** sector-registry JSON, project-relative. */
	UPROPERTY(EditAnywhere, Category = "GMADA")
	FString RegistryFile;

	/** The pilot refuses a registry whose revision differs. Empty refuses every registry. */
	UPROPERTY(EditAnywhere, Category = "GMADA")
	FString ExpectedRevision;

	/** Optional sector-profiles JSON, project-relative. The registry still gates the pilot on its own. */
	UPROPERTY(EditAnywhere, Category = "GMADA")
	FString ProfilesFile;

	/** Optional tile-contract JSON, project-relative. */
	UPROPERTY(EditAnywhere, Category = "GMADA")
	FString TilesFile;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	int32 UtmZone = 43;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	bool bNorthernHemisphere = true;

	/** Projected position of the Unreal world origin. */
	UPROPERTY(EditAnywhere, Category = "GMADA")
	double OriginEastingMetres = 0.0;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	double OriginNorthingMetres = 0.0;
};
