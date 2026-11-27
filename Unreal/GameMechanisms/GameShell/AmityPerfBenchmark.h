// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "AmityGraphicsSettings.h"
#include "AmityPerfBenchmark.generated.h"

class SWidget;
class STextBlock;

USTRUCT(BlueprintType)
struct FAmityBenchmarkResult
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	FString PresetName;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	EAmityGraphicsPreset Preset = EAmityGraphicsPreset::Medium;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	FString MapName;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	int32 FrameCount = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	double DurationSec = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	double AvgFps = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	double OnePercentLowFps = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	double PointOnePercentLowFps = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	double AvgFrameMs = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	double P95FrameMs = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	double MaxFrameMs = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	double AvgGpuMs = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	double P95GpuMs = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	double MaxGpuMs = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	double AvgGameThreadMs = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	double AvgRenderThreadMs = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	int32 HitchesOver33ms = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	int32 HitchesOver50ms = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	int32 HitchesOver100ms = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	double VramUsedMb = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	double VramBudgetMb = 0.0;

	/** Texture streaming pool usage (previously displayed alone as VRAM). */
	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	double TexStreamPoolMb = 0.0;

	/** Real DXGI process-committed GPU VRAM allocation (Windows WDDM local segment). */
	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	double ActualProcessVramMb = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	double ProcessRamMb = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	double AvgDrawCalls = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	double AvgTriangles = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	double TrueOnePercentLowFps = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	double TruePointOnePercentLowFps = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	int32 HitchesDuringShaderCompile = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	int32 HitchesDuringWPStreaming = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	FString BottleneckDiagnosis;
};

USTRUCT(BlueprintType)
struct FAmityBenchmarkReport
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	FString MapName;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	FString GpuAdapterName;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	FString Resolution;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	FString TimestampUtc;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	EAmityGraphicsPreset RecommendedPreset = EAmityGraphicsPreset::Medium;

	UPROPERTY(BlueprintReadOnly, Category = "Benchmark")
	TArray<FAmityBenchmarkResult> Results;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FOnAmityBenchmarkFinished, const FAmityBenchmarkReport&);

/**
 * In-game C++ GPU/CPU benchmarking suite and live performance telemetry overlay.
 * - Samples per-frame Frame, GameThread, RenderThread, and real RHI GPU frame times + VRAM + hitch counts.
 * - Supports single-preset and full 5-preset automated camera/world sweeps with JSON + CSV export.
 * - Renders a zero-overhead live Slate telemetry HUD (toggle via F8 or Enhanced Menu).
 */
UCLASS()
class AMITYHORROR_API UAmityPerfBenchmarkSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickableWhenPaused() const override { return true; }

	UFUNCTION(BlueprintCallable, Category = "Amity|Benchmark")
	void StartSinglePresetBenchmark(float DurationSeconds = 6.0f, bool bUseCameraSweep = true);

	UFUNCTION(BlueprintCallable, Category = "Amity|Benchmark")
	void StartAllPresetsBenchmark(float SecondsPerPreset = 6.0f, bool bUseCameraSweep = true);

	UFUNCTION(BlueprintCallable, Category = "Amity|Benchmark")
	void CancelBenchmark();

	UFUNCTION(BlueprintPure, Category = "Amity|Benchmark")
	bool IsBenchmarkRunning() const { return bBenchmarkActive; }

	UFUNCTION(BlueprintPure, Category = "Amity|Benchmark")
	FString GetBenchmarkStatusText() const;

	const FAmityBenchmarkReport& GetLastReport() const { return LastReport; }
	FString GetLastExportPath() const { return LastExportJsonPath; }

	void SetPerfOverlayVisible(bool bVisible);
	bool IsPerfOverlayVisible() const { return bOverlayVisible; }
	void TogglePerfOverlay();

	FOnAmityBenchmarkFinished OnBenchmarkFinished;

private:
	// Rolling live telemetry window (last 180 frames)
	static constexpr int32 RollingWindowSize = 180;
	TArray<double> RollingFrameMs;
	TArray<double> RollingGpuMs;
	TArray<double> RollingGameMs;
	TArray<double> RollingRenderMs;
	int32 RollingWriteIdx = 0;
	int32 LiveSessionHitches = 0;
	float HudRefreshAccumSec = 0.0f;

	// Active benchmark state machine
	bool bBenchmarkActive = false;
	bool bBenchmarkCameraSweep = true;
	bool bAutoExitOnFinish = false;
	FString CustomExportPath;
	FString LastExportJsonPath;

	TArray<EAmityGraphicsPreset> PresetQueue;
	int32 CurrentQueueIndex = 0;
	float WarmupDurationSec = 2.0f;
	float MeasureDurationSec = 6.0f;
	float StageElapsedSec = 0.0f;
	bool bInWarmup = true;

	FAmityGraphicsConfig SavedPreBenchmarkConfig;
	FVector SavedPawnLocation = FVector::ZeroVector;
	FRotator SavedPawnRotation = FRotator::ZeroRotator;
	bool bSavedPawnTransform = false;

	TArray<double> BenchFrameMs;
	TArray<double> BenchGpuMs;
	TArray<double> BenchGameMs;
	TArray<double> BenchRenderMs;
	TArray<double> BenchDrawCalls;
	TArray<double> BenchTriangles;
	int32 BenchShaderHitches = 0;
	int32 BenchWpHitches = 0;
	double BenchDurationAccumSec = 0.0;
	double LastWallClockSec = 0.0;
	int32 BenchFpsCapOverride = 0; // 0 = uncapped, >0 = capped benchmark run

	FAmityBenchmarkReport LastReport;

	// Live Slate HUD
	bool bOverlayVisible = true;
	TSharedPtr<SWidget> OverlayWidget;
	TSharedPtr<STextBlock> HudLinePrimary;
	TSharedPtr<STextBlock> HudLineTimings;
	TSharedPtr<STextBlock> HudLineMemory;
	TSharedPtr<STextBlock> HudLineBenchmark;

	void CreatePerfOverlay();
	void DestroyPerfOverlay();
	void UpdatePerfOverlayText();

	void BeginNextQueuedPreset();
	void FinishCurrentPresetSample();
	void FinalizeBenchmarkRun();
	void DriveBenchmarkCameraSweep(float ElapsedSec);
	void ExportReportFiles(const FAmityBenchmarkReport& Report);
	void CheckCliAutoBenchmark();

	static FAmityBenchmarkResult ComputeResult(
		EAmityGraphicsPreset Preset,
		const FString& MapName,
		double DurationSec,
		const TArray<double>& FrameMs,
		const TArray<double>& GpuMs,
		const TArray<double>& GameMs,
		const TArray<double>& RenderMs);
};
