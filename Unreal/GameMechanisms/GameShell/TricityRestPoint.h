// A rest / sleep trigger. Overlap opens a wake-time chooser; confirming fades out, applies time (and ClearNight
// at 22:30), autosaves, and fades back in.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TricityStartPoints.h"
#include "TricityRestPoint.generated.h"

class UBoxComponent;
class SWidget;

UCLASS()
class AMITYHORROR_API ATricityRestPoint : public AActor
{
	GENERATED_BODY()

public:
	ATricityRestPoint();

	void Configure(const FTricityRestPointDef& Def);

	UPROPERTY(VisibleAnywhere, Category = "Tricity|Rest")
	TObjectPtr<UBoxComponent> Trigger;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Rest")
	FString RestId;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Rest")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Rest")
	FText Prompt;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tricity|Rest")
	FString BuildingId;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UFUNCTION()
	void OnBeginOverlap(UPrimitiveComponent* Overlapped, AActor* Other, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& Sweep);
	UFUNCTION()
	void OnEndOverlap(UPrimitiveComponent* Overlapped, AActor* Other, UPrimitiveComponent* OtherComp, int32 OtherBodyIndex);

	void OpenChooser();
	void CloseChooser();
	void ConfirmRest(float Hours);
	void TickRest(float DeltaSeconds);

	enum class EPhase : uint8 { Idle, Choosing, FadeOut, Apply, FadeIn };
	EPhase Phase = EPhase::Idle;
	float PhaseAlpha = 0.f;
	float PendingHours = 7.f;
	TWeakObjectPtr<APawn> Occupant;
	TSharedPtr<SWidget> Chooser;
	TSharedPtr<SWidget> Veil;
	FTricityRestPointDef PendingDef;
	bool bConfigured = false;
};
