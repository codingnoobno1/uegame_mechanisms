// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TricityMissionDirectorTypes.h"
#include "TricityMissionDirectorSubsystem.generated.h"

class IConsoleObject;
class SWidget;
class UGameViewportClient;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTricityMissionStarted, FName, MissionId, int32, StageIndex);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTricityMissionStageChanged, FName, MissionId, int32, NewStageIndex);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnTricityMissionFailed, FName, MissionId, ETricityMissionFailReason, Reason, FText, DetailText);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTricityMissionCheckpointRestored, FName, MissionId, int32, StageIndex);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTricityMissionCompleted, FName, MissionId, int32, RewardCurrency);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnTricityHackCompleted, FName, HackId, bool, bSucceeded);

/**
 * Modular C++ Mission & Narrative Focus Director:
 * - Enforces strict mission boundaries (soft countdown warning -> MISSION FAILED).
 * - Provides unified MISSION FAILED handling and instant zero-reload checkpoint resets.
 * - Dynamically toggles World Partition Runtime Data Layers (same-map reuse) and transitions across story maps.
 * - Drives lightweight timed hacking/sabotage interactions with zero custom animations required.
 */
UCLASS()
class TRICITYSTORY_API UTricityMissionDirectorSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UTricityMissionDirectorSubsystem* Get(const UObject* WorldContextObject);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// ---- Mission Registry & Lifecycle ----
	UFUNCTION(BlueprintCallable, Category = "Tricity|Story|Mission")
	void RegisterMission(const FTricityMissionDefinition& Definition);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Story|Mission")
	bool StartMission(FName MissionId);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Story|Mission")
	bool AdvanceStage();

	UFUNCTION(BlueprintCallable, Category = "Tricity|Story|Mission")
	void FailMission(ETricityMissionFailReason Reason, FText DetailText);

	/** Reports an abnormal player action (harming ally/civilian, abandoning objective vehicle, breaking stealth) -> MISSION FAILED. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Story|Mission")
	void ReportAbnormalAction(FText DetailText);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Story|Mission")
	bool RetryLastCheckpoint();

	UFUNCTION(BlueprintCallable, Category = "Tricity|Story|Mission")
	void AbandonMission();

	UFUNCTION(BlueprintCallable, Category = "Tricity|Story|Mission")
	void SaveCurrentPlayerCheckpoint();

	/** Tracks a mission-critical vehicle so destruction auto-triggers MISSION FAILED and checkpoint retry auto-repairs it. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Story|Vehicle")
	bool BindTrackedMissionVehicle(AActor* VehicleActor);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Story|Vehicle")
	void ClearTrackedMissionVehicle();

	// ---- Dynamic World Partition Data Layers & Multi-Map Switching ----
	UFUNCTION(BlueprintCallable, Category = "Tricity|Story|World")
	bool SetDataLayerActiveByName(FName DataLayerName, bool bActivate);

	UFUNCTION(BlueprintCallable, Category = "Tricity|Story|World")
	bool TransitionToDynamicMap(const FString& MapPackagePath, FName PendingMissionIdAfterLoad = NAME_None);

	// ---- Lightweight Hacking / Puzzle / QR Scanning Sessions ----
	UFUNCTION(BlueprintCallable, Category = "Tricity|Story|Hacking")
	bool StartHackSession(FName HackId, FText DisplayLabel, float DurationSec = 5.0f, float MaxMoveDistanceCm = 180.0f);

	/** Launches an interactive Slate mini-game: SequenceLock (Keypad), SignalTiming (Frequency Lock), or QRAlignment (QR Scanner). */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Story|Hacking")
	bool StartHackPuzzle(FName HackId, FText DisplayLabel, ETricityHackMode Mode, float TimeLimitSec = 15.0f, float MaxMoveDistanceCm = 240.0f);

	/** Submits a keypad digit [0..9] for SequenceLock mode. */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Story|Hacking")
	bool SubmitHackKeypadDigit(int32 Digit);

	/** Attempts to lock current signal cursor (SignalTiming) or capture aligned QR finder (QRAlignment). */
	UFUNCTION(BlueprintCallable, Category = "Tricity|Story|Hacking")
	bool SubmitHackTriggerAction();

	UFUNCTION(BlueprintCallable, Category = "Tricity|Story|Hacking")
	void CancelHackSession();

	// ---- Queries ----
	UFUNCTION(BlueprintPure, Category = "Tricity|Story|Mission")
	FTricityMissionRuntimeSnapshot GetRuntimeSnapshot() const;

	UFUNCTION(BlueprintPure, Category = "Tricity|Story|Mission")
	bool IsMissionActive() const
	{
		return CurrentState == ETricityMissionState::Active || CurrentState == ETricityMissionState::OutOfBoundsWarning;
	}

	UFUNCTION(BlueprintPure, Category = "Tricity|Story|Mission")
	ETricityMissionState GetMissionState() const { return CurrentState; }

	// ---- Delegates ----
	UPROPERTY(BlueprintAssignable, Category = "Tricity|Story|Events")
	FOnTricityMissionStarted OnMissionStarted;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Story|Events")
	FOnTricityMissionStageChanged OnMissionStageChanged;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Story|Events")
	FOnTricityMissionFailed OnMissionFailed;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Story|Events")
	FOnTricityMissionCheckpointRestored OnCheckpointRestored;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Story|Events")
	FOnTricityMissionCompleted OnMissionCompleted;

	UPROPERTY(BlueprintAssignable, Category = "Tricity|Story|Events")
	FOnTricityHackCompleted OnHackCompleted;

private:
	void BeginMissionAfterMapReady(const FTricityMissionDefinition& Def);
	void ActivateStage(int32 StageIdx, bool bCaptureAutoCheckpoint);
	void CompleteActiveMission();
	void ApplyStageDataLayers(const FTricityMissionStageSpec& Stage);
	void CleanupMissionDataLayers(const FTricityMissionDefinition& Def);
	bool TickDirector(float DeltaSeconds);
	void HandlePostLoadMap(UWorld* LoadedWorld);
	void EnsureHudOverlayMounted();
	void RemoveHudOverlay();
	void RegisterConsoleCommands();
	void RegisterDefaultVerticalSliceMissions();
	APawn* GetPrimaryPlayerPawn() const;
	void RestorePlayerAndVehicleStateOnCheckpoint();

	UFUNCTION()
	void HandleTrackedVehicleDestroyed(AActor* DestroyedVehicle, AActor* KillerActor);

	TWeakObjectPtr<AActor> TrackedMissionVehicle;

	TMap<FName, FTricityMissionDefinition> RegisteredMissions;
	FTricityMissionDefinition ActiveMission;
	bool bHasActiveMission = false;
	int32 ActiveStageIndex = -1;
	ETricityMissionState CurrentState = ETricityMissionState::Idle;
	ETricityMissionFailReason LastFailReason = ETricityMissionFailReason::None;
	FText LastFailDetail;

	float OutOfBoundsRemainingSec = 0.0f;
	float StageTimerRemainingSec = 0.0f;
	FTransform SavedCheckpointTransform = FTransform::Identity;
	bool bHasSavedCheckpoint = false;

	FName PendingMissionAfterMapLoad;

	// Lightweight Hack / Puzzle / QR Scan State
	bool bHackActive = false;
	ETricityHackMode ActiveHackMode = ETricityHackMode::TimedHold;
	FName ActiveHackId;
	FText ActiveHackLabel;
	float HackElapsedSec = 0.0f;
	float HackDurationSec = 5.0f;
	float HackMaxMoveCm = 180.0f;
	FVector HackStartLocation = FVector::ZeroVector;
	TArray<int32> HackTargetDigits;
	int32 HackCompletedSteps = 0;
	int32 HackTotalSteps = 3;
	float HackCursor01 = 0.0f;
	float HackCursorDir = 1.0f;
	float HackZoneMin01 = 0.35f;
	float HackZoneMax01 = 0.65f;
	void FinishHackSession(bool bSucceeded);
	void SetInteractiveCursorMode(bool bEnableCursor);

	// MISSION PASSED banner & next-mission chaining state
	float PassedBannerRemainingSec = 0.0f;
	FText LastPassedTitle;
	int32 LastPassedReward = 0;
	FName QueuedOutroComicId;
	FName QueuedNextMissionId;

	FTSTicker::FDelegateHandle DirectorTicker;
	FDelegateHandle PostLoadMapHandle;
	TSharedPtr<SWidget> HudOverlayWidget;
	TWeakObjectPtr<UGameViewportClient> HudOverlayViewport;
	TArray<IConsoleObject*> ConsoleCommands;
};
