#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TricityBalconyFallTransition.generated.h"
class ACharacter;
class ATricityPortalWindow;
class UMaterialInterface;

/** Maps a fall from a remote Mode-B apartment to its real exterior; never snaps to ground. */
UCLASS()
class AMITYHORROR_API ATricityBalconyFallTransition : public AActor
{
	GENERATED_BODY()
public:
	ATricityBalconyFallTransition();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	UPROPERTY(EditAnywhere, Category="Balcony Fall") FString BuildingId = TEXT("LUX_MAR_3BHK_T2");
	UPROPERTY(EditAnywhere, Category="Balcony Fall") float ExteriorFloorZ = 4160.f;
	UPROPERTY(EditAnywhere, Category="Balcony Fall") float TriggerBelowFloor = -100.f;
	UPROPERTY(EditAnywhere, Category="Balcony Fall") float BalconyMinY = 850.f;
	UPROPERTY(EditAnywhere, Category="Balcony Fall") FVector InteriorAnchor = FVector(824.f, 1100.f, 0.f);
	UPROPERTY(EditAnywhere, Category="Balcony Fall") FVector ExteriorOffset = FVector(0.f, -1500.f, 0.f);
	UPROPERTY(EditAnywhere, Category="Balcony View") bool bEnableBalconyView = true;
private:
	UPROPERTY() TObjectPtr<UMaterialInterface> BalconyViewMaterial;
	UPROPERTY(Transient) TObjectPtr<ATricityPortalWindow> BalconyView;
	TWeakObjectPtr<ACharacter> PendingPawn;
	FVector SavedVelocity = FVector::ZeroVector;
	FVector SavedLocal = FVector::ZeroVector;
	float PendingSeconds = 0.f;
};
