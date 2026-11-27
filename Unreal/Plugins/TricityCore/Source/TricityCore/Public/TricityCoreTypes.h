#pragma once
#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "TricityCoreTypes.generated.h"

USTRUCT(BlueprintType)
struct TRICITYCORE_API FTricityPlayerIdentity
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Identity")
	FString PlayerId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Identity")
	FString Handle;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Identity")
	FString DisplayName;
};

USTRUCT(BlueprintType)
struct TRICITYCORE_API FTricityGeoId
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Geo")
	FName RegionId = TEXT("mohali_82a_amity");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Geo")
	FName MacroTileId = TEXT("MT_p000_m001");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Geo")
	FString EntityId;
};

USTRUCT(BlueprintType)
struct TRICITYCORE_API FTricityGameplayEventPayload
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Events")
	FGameplayTag EventTag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Events")
	FString SubjectId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Events")
	FString Message;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Events")
	float Magnitude = 0.0f;
};
