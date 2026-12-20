#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "GMADAProjectedFrame.h"
#include "GMADATypes.h"
#include "GMADASectorRegistry.generated.h"

/** Cook-stable sector list. An empty revision resolves nothing. */
UCLASS()
class GMADAWORLDCORE_API UGMADASectorRegistry : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	bool ResolveSector(FName SectorId, FGMADASectorDescriptor& OutDescriptor) const;
	FString GetRevision() const { return Revision; }

	/**
	 * Replaces the contents with a sector-registry JSON document (schema_version 1).
	 * Any violation leaves the registry empty with no revision, so it resolves nothing.
	 */
	bool LoadFromJsonString(const FString& Json, const FGMADAProjectedFrame& Frame, FString& OutError);
	bool LoadFromJsonFile(const FString& Path, const FGMADAProjectedFrame& Frame, FString& OutError);

	/** Content hash of the last accepted document (SHA-1 hex); empty when nothing is loaded. */
	const FString& GetContentHash() const { return ContentHash; }

	UPROPERTY(EditAnywhere, Category = "GMADA")
	FString Revision;

	UPROPERTY(EditAnywhere, Category = "GMADA")
	TArray<FGMADASectorDescriptor> Sectors;

private:
	void Reset();

	UPROPERTY(Transient)
	FString ContentHash;
};
