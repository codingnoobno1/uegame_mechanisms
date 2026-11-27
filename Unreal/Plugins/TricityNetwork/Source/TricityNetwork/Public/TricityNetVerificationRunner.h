#pragma once
#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricityNetVerificationRunner.generated.h"

/**
 * Automated end-to-end 2-player LAN runtime verification driver.
 * Dormant by default; activates ONLY when -TricityNetTestRole=Host or -TricityNetTestRole=Client is passed.
 */
UCLASS()
class TRICITYNETWORK_API UTricityNetVerificationRunner : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

private:
	void RunHostStep(float ElapsedSec);
	void RunClientStep(float ElapsedSec);
	void CaptureShot(const FString& FileName);
	void WriteStepRecord(const FString& StepName, bool bPassed, const FString& Detail);
	void FlushReport();

	bool bIsHostRole = false;
	bool bIsClientRole = false;
	bool bIsReconnectRole = false;
	bool bHasInitiatedSession = false;
	bool bFinished = false;
	bool bLiveTelemetryDumped = false;
	int32 CurrentStage = 0;
	double StageStartWallSec = 0.0;
	double TestStartWallSec = 0.0;
	FString OutDir;
	TArray<FString> StepLogs;
	float WalkMoveAccum = 0.0f;
	int32 FrameCount = 0;
	float FrameTimeSumMs = 0.0f;
	TArray<float> FrameTimesMs;
};
