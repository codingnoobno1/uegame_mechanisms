// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "TricityMissionDirectorTypes.generated.h"

UENUM(BlueprintType)
enum class ETricityMissionState : uint8
{
	Idle = 0,
	BriefingComic,
	Active,
	OutOfBoundsWarning,
	Failed,
	Completed
};

UENUM(BlueprintType)
enum class ETricityHackMode : uint8
{
	TimedHold = 0,
	SequenceLock,
	SignalTiming,
	QRAlignment
};

UENUM(BlueprintType)
enum class ETricityMissionFailReason : uint8
{
	None = 0,
	LeftMissionArea,
	PlayerEliminated,
	VehicleDestroyed,
	TimeExpired,
	AllyEliminated,
	StealthBroken,
	TargetEscaped,
	AbnormalAction,
	Abandoned
};

/** Single focused mission stage with strict play-area bounds, optional countdown, checkpoint, and World Partition Data Layers. */
USTRUCT(BlueprintType)
struct TRICITYSTORY_API FTricityMissionStageSpec
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Mission")
	FName StageId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Mission")
	FText ObjectiveText;

	/** Center of active play area in world cm. Used when SoftBoundaryRadiusCm > 0. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Mission|Bounds")
	FVector ZoneCenter = FVector::ZeroVector;

	/** Distance (cm) at which a countdown warning begins (0 = no soft radius limit). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Mission|Bounds")
	float SoftBoundaryRadiusCm = 0.0f;

	/** Hard instant-fail distance (cm). 0 = fail only when OutOfBoundsGraceSec hits zero. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Mission|Bounds")
	float HardBoundaryRadiusCm = 0.0f;

	/** Seconds allowed outside SoftBoundaryRadiusCm before MISSION FAILED triggers. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Mission|Bounds")
	float OutOfBoundsGraceSec = 10.0f;

	/** Optional stage countdown in seconds (0 = unlimited, e.g., 90s for NetGrid C4 escape). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Mission|Timer")
	float StageTimeLimitSec = 0.0f;

	/** Checkpoint player transform used on RetryLastCheckpoint(). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Mission|Checkpoint")
	FTransform CheckpointTransform = FTransform::Identity;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Mission|Checkpoint")
	bool bHasExplicitCheckpoint = false;

	/** World Partition Runtime Data Layer names activated when this stage starts (e.g., DL_Mission_M05_BorrowedIron). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Mission|WorldPartition")
	TArray<FName> ActivateDataLayers;

	/** World Partition Runtime Data Layer names unloaded when this stage starts (e.g., DL_Jannat_Intact). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Mission|WorldPartition")
	TArray<FName> UnloadDataLayers;
};

/** Full mission definition supporting dynamic map transitions, comic panels, and multi-stage strict bounds. */
USTRUCT(BlueprintType)
struct TRICITYSTORY_API FTricityMissionDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Mission")
	FName MissionId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Mission")
	FText Title;

	/** Optional target map package (e.g., /Game/Tricity_UT/MasterWorld/Dev/LV_Tricity_World). Empty = stay in current map. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Mission|Map")
	FString TargetMapPackage;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Mission|Narrative")
	FName IntroComicId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Mission|Narrative")
	FName OutroComicId;

	/** Optional next mission automatically triggered after MISSION PASSED banner and OutroComicId finish. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Mission|Narrative")
	FName NextMissionId;

	/** Duration (s) the MISSION PASSED celebration banner displays before chaining to OutroComic / NextMission. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Mission|Narrative")
	float PassedBannerDurationSec = 3.0f;

	/** Story flag written to UTricityStorySubsystem upon successful completion. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Mission|Narrative")
	FName CompletionStoryFlag;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Mission|Rewards")
	int32 RewardCurrency = 0;

	/** Mission-owned Data Layers automatically unloaded when the mission completes or is abandoned. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Mission|WorldPartition")
	TArray<FName> CleanupDataLayersOnEnd;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Tricity|Mission")
	TArray<FTricityMissionStageSpec> Stages;
};

/** Read-only runtime snapshot for HUD / Slate overlays. */
USTRUCT(BlueprintType)
struct TRICITYSTORY_API FTricityMissionRuntimeSnapshot
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Mission")
	FName MissionId;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Mission")
	FText MissionTitle;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Mission")
	int32 StageIndex = -1;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Mission")
	int32 TotalStages = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Mission")
	FText ObjectiveText;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Mission")
	ETricityMissionState State = ETricityMissionState::Idle;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Mission")
	ETricityMissionFailReason FailReason = ETricityMissionFailReason::None;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Mission")
	FText FailDetailText;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Mission")
	float OutOfBoundsRemainingSec = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Mission")
	float StageTimerRemainingSec = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Mission")
	bool bIsHacking = false;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Mission")
	FText HackLabel;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Mission")
	float HackProgress01 = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Mission")
	ETricityHackMode HackMode = ETricityHackMode::TimedHold;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Mission")
	float HackTimeRemainingSec = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Mission")
	int32 HackStageCurrent = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Mission")
	int32 HackStageTarget = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Mission")
	FString HackPromptCode;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Mission")
	float HackCursor01 = 0.5f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Mission")
	float HackZoneMin01 = 0.35f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Mission")
	float HackZoneMax01 = 0.65f;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Mission")
	bool bShowPassedBanner = false;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Mission")
	FText PassedTitleText;

	UPROPERTY(BlueprintReadOnly, Category = "Tricity|Mission")
	int32 LastRewardCurrency = 0;
};
