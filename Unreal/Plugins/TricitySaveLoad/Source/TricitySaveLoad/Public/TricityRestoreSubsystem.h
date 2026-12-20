// Applies a save (or a New Game payload) in the world that was opened for it.
//
// The player is frozen behind a black veil while the providers run: Environment (sky, weather, clock), Placement
// (where the player and the car are, interiors), Pawn, Late (story, objectives). The veil fades out when the last
// provider finishes and no one holds it (a comic holds it while it plays).

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricityRestoreScheduler.h"
#include "TricitySaveTypes.h"
#include "TricityRestoreSubsystem.generated.h"

class APawn;
class APlayerController;
class SWidget;
class UTricityGameSave;

UCLASS()
class TRICITYSAVELOAD_API UTricityRestoreSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

	/** True from world begin play until every provider has finished. */
	bool IsRestoring() const { return Payload != nullptr && !bFinished; }
	/** The payload this world was opened for, kept after the restore finishes. Null for a plain map load. */
	const UTricityGameSave* GetPayload() const { return Payload; }
	const FTricityRestoreScheduler& GetScheduler() const { return Scheduler; }

	/** Keeps the veil up (fading it in if needed) and the player frozen until every hold is released: a comic, sleeping. */
	void AddVeilHold(FName Reason, const FText& Status = FText::GetEmpty(), float FadeInSeconds = 0.f);
	void RemoveVeilHold(FName Reason);
	bool IsVeilVisible() const { return VeilWidget.IsValid(); }
	bool IsVeilOpaque() const { return VeilWidget.IsValid() && VeilOpacity >= 0.99f; }

	/** World-scoped twin of UTricitySaveSubsystem::OnRestoreFinished. */
	FTricityRestoreFinished OnFinished;

private:
	void BeginRestore();
	void FlushSchedulerLog();
	void Finish();
	void SetPlayerFrozen(bool bFreeze);
	void ShowVeil(float FadeInSeconds);
	void DestroyVeil();
	void UpdateVeil(float DeltaTime);
	FText GetVeilText() const;

	UPROPERTY(Transient)
	TObjectPtr<UTricityGameSave> Payload;

	FTricityRestoreScheduler Scheduler;
	FTricityNewGameRequest NewGameRequest;
	bool bHasNewGameRequest = false;
	bool bStartPending = false;
	bool bFinished = false;

	TSet<FName> VeilHolds;
	TSharedPtr<SWidget> VeilWidget;
	FText HoldStatusText;
	float VeilOpacity = 0.f;
	float VeilTarget = 0.f;
	float VeilFadeSeconds = 0.8f;

	TWeakObjectPtr<APlayerController> FrozenController;
	TArray<TWeakObjectPtr<APawn>> FrozenPawns;
	bool bPlayerFrozen = false;
	double RestoreSeconds = 0.0;
	int32 LoggedLines = 0;
};
