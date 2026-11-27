// Copyright Epic Games, Inc. All Rights Reserved.

#include "AmityPerfBenchmark.h"
#include "TricityPerfUtils.h"

#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformTime.h"
#include "JsonObjectConverter.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RHI.h"
#include "RenderTimer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "WorldPartition/WorldPartition.h"
#include "WorldPartition/WorldPartitionSubsystem.h"

namespace
{
	void QueryGpuMemoryMb(double& OutUsedMb, double& OutBudgetMb, double& OutTexPoolMb)
	{
		const FTricityMemorySnapshot M = TricityPerfUtils::SampleMemory();
		OutTexPoolMb = M.TexPoolUsedMb;
		OutUsedMb = M.bDxgiValid ? M.DxgiVramUsedMb : M.TexPoolUsedMb;
		OutBudgetMb = M.bDxgiValid ? M.DxgiVramBudgetMb : M.DedicatedVramMb;
	}

	double PercentileFromSorted(const TArray<double>& Sorted, double P01)
	{
		return TricityPerfUtils::PercentileMs(Sorted, P01);
	}
}

bool UAmityPerfBenchmarkSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (const UWorld* World = Cast<UWorld>(Outer))
	{
		if (World->GetMapName().Contains(TEXT("NetworkLab")))
		{
			return false; // Yield top-right HUD slot to TricityUI Production Player Pill
		}
		return World->IsGameWorld();
	}
	return false;
}

void UAmityPerfBenchmarkSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	if (UGameInstance* GI = InWorld.GetGameInstance())
	{
		if (const UAmityGraphicsSettingsSubsystem* Gfx = GI->GetSubsystem<UAmityGraphicsSettingsSubsystem>())
		{
			bOverlayVisible = Gfx->GetConfig().bShowPerfOverlay;
		}
	}

	if (!IsRunningDedicatedServer() && GEngine && GEngine->GameViewport)
	{
		CreatePerfOverlay();
		SetPerfOverlayVisible(bOverlayVisible);
	}

	CheckCliAutoBenchmark();
}

void UAmityPerfBenchmarkSubsystem::Deinitialize()
{
	DestroyPerfOverlay();
	Super::Deinitialize();
}

TStatId UAmityPerfBenchmarkSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UAmityPerfBenchmarkSubsystem, STATGROUP_Tickables);
}

void UAmityPerfBenchmarkSubsystem::CheckCliAutoBenchmark()
{
	FString Mode;
	if (!FParse::Value(FCommandLine::Get(), TEXT("AmityAutoBenchmark="), Mode) || Mode.IsEmpty())
	{
		return;
	}

	float DurationSec = 6.0f;
	FParse::Value(FCommandLine::Get(), TEXT("AmityBenchSeconds="), DurationSec);
	FParse::Value(FCommandLine::Get(), TEXT("AmityBenchOut="), CustomExportPath);
	FParse::Value(FCommandLine::Get(), TEXT("AmityBenchFpsCap="), BenchFpsCapOverride);
	bAutoExitOnFinish = FParse::Param(FCommandLine::Get(), TEXT("AmityBenchAutoExit"));

	UE_LOG(LogTemp, Log, TEXT("[AmityBenchmark] CLI AutoBenchmark triggered: Mode=%s Duration=%.1fs Out=%s"),
		*Mode, DurationSec, *CustomExportPath);

	// Wait 2.0s after map load before launching so World Partition initial cells settle.
	if (UWorld* World = GetWorld())
	{
		FTimerHandle DelayHandle;
		World->GetTimerManager().SetTimer(DelayHandle, [this, Mode, DurationSec]()
		{
			// Ensure world is unpaused if StartMenu opened
			if (UWorld* W = GetWorld())
			{
				UGameplayStatics::SetGamePaused(W, false);
			}
			if (Mode.Equals(TEXT("All"), ESearchCase::IgnoreCase))
			{
				StartAllPresetsBenchmark(DurationSec, true);
			}
			else
			{
				StartSinglePresetBenchmark(DurationSec, true);
			}
		}, 2.0f, false);
	}
}

void UAmityPerfBenchmarkSubsystem::StartSinglePresetBenchmark(float DurationSeconds, bool bUseCameraSweep)
{
	UWorld* World = GetWorld();
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	UAmityGraphicsSettingsSubsystem* Gfx = GI ? GI->GetSubsystem<UAmityGraphicsSettingsSubsystem>() : nullptr;
	if (!World || !Gfx)
	{
		return;
	}

	SavedPreBenchmarkConfig = Gfx->GetConfig();
	PresetQueue.Reset();
	PresetQueue.Add(SavedPreBenchmarkConfig.Preset);
	CurrentQueueIndex = 0;
	MeasureDurationSec = FMath::Clamp(DurationSeconds, 2.0f, 60.0f);
	WarmupDurationSec = 1.5f;
	bBenchmarkCameraSweep = bUseCameraSweep;
	bBenchmarkActive = true;
	LastReport = FAmityBenchmarkReport();

	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		if (APawn* Pawn = PC->GetPawn())
		{
			SavedPawnLocation = Pawn->GetActorLocation();
			SavedPawnRotation = Pawn->GetActorRotation();
			bSavedPawnTransform = true;
		}
	}

	UGameplayStatics::SetGamePaused(World, false);
	SetPerfOverlayVisible(true);
	BeginNextQueuedPreset();
}

void UAmityPerfBenchmarkSubsystem::StartAllPresetsBenchmark(float SecondsPerPreset, bool bUseCameraSweep)
{
	UWorld* World = GetWorld();
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	UAmityGraphicsSettingsSubsystem* Gfx = GI ? GI->GetSubsystem<UAmityGraphicsSettingsSubsystem>() : nullptr;
	if (!World || !Gfx)
	{
		return;
	}

	SavedPreBenchmarkConfig = Gfx->GetConfig();
	PresetQueue = {
		EAmityGraphicsPreset::UltraPerformance,
		EAmityGraphicsPreset::Low,
		EAmityGraphicsPreset::Medium,
		EAmityGraphicsPreset::High,
		EAmityGraphicsPreset::Epic
	};
	CurrentQueueIndex = 0;
	MeasureDurationSec = FMath::Clamp(SecondsPerPreset, 2.0f, 30.0f);
	WarmupDurationSec = 2.0f;
	bBenchmarkCameraSweep = bUseCameraSweep;
	bBenchmarkActive = true;
	LastReport = FAmityBenchmarkReport();

	if (APlayerController* PC = World->GetFirstPlayerController())
	{
		if (APawn* Pawn = PC->GetPawn())
		{
			SavedPawnLocation = Pawn->GetActorLocation();
			SavedPawnRotation = Pawn->GetActorRotation();
			bSavedPawnTransform = true;
		}
	}

	UGameplayStatics::SetGamePaused(World, false);
	SetPerfOverlayVisible(true);
	BeginNextQueuedPreset();
}

void UAmityPerfBenchmarkSubsystem::CancelBenchmark()
{
	if (!bBenchmarkActive)
	{
		return;
	}
	bBenchmarkActive = false;

	if (UWorld* World = GetWorld())
	{
		if (UGameInstance* GI = World->GetGameInstance())
		{
			if (UAmityGraphicsSettingsSubsystem* Gfx = GI->GetSubsystem<UAmityGraphicsSettingsSubsystem>())
			{
				Gfx->ApplyConfig(SavedPreBenchmarkConfig, false);
			}
		}
		if (bSavedPawnTransform)
		{
			if (APlayerController* PC = World->GetFirstPlayerController())
			{
				if (APawn* Pawn = PC->GetPawn())
				{
					Pawn->SetActorLocationAndRotation(SavedPawnLocation, SavedPawnRotation, false, nullptr, ETeleportType::TeleportPhysics);
				}
			}
		}
	}
}

void UAmityPerfBenchmarkSubsystem::BeginNextQueuedPreset()
{
	if (!PresetQueue.IsValidIndex(CurrentQueueIndex))
	{
		FinalizeBenchmarkRun();
		return;
	}

	UWorld* World = GetWorld();
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	UAmityGraphicsSettingsSubsystem* Gfx = GI ? GI->GetSubsystem<UAmityGraphicsSettingsSubsystem>() : nullptr;
	if (!Gfx)
	{
		FinalizeBenchmarkRun();
		return;
	}

	const EAmityGraphicsPreset TargetPreset = PresetQueue[CurrentQueueIndex];
	FAmityGraphicsConfig TestCfg = (TargetPreset == EAmityGraphicsPreset::Custom)
		? SavedPreBenchmarkConfig
		: UAmityGraphicsSettingsSubsystem::MakePresetConfig(TargetPreset);

	// Apply configured FPS cap (default 0 = uncapped to measure true hardware ceiling, or explicit cap e.g. 60).
	TestCfg.FrameRateCap = BenchFpsCapOverride;
	TestCfg.bVSync = false;
	TestCfg.bShowMinimap = SavedPreBenchmarkConfig.bShowMinimap;
	TestCfg.bShowPerfOverlay = true;
	Gfx->ApplyConfig(TestCfg, false);

	StageElapsedSec = 0.0f;
	bInWarmup = true;
	BenchFrameMs.Reset();
	BenchGpuMs.Reset();
	BenchGameMs.Reset();
	BenchRenderMs.Reset();
	BenchDrawCalls.Reset();
	BenchTriangles.Reset();
	BenchShaderHitches = 0;
	BenchWpHitches = 0;
	BenchDurationAccumSec = 0.0;

	UE_LOG(LogTemp, Log, TEXT("[AmityBenchmark] Stage %d/%d -> Preset=%s (Warmup=%.1fs Measure=%.1fs)"),
		CurrentQueueIndex + 1, PresetQueue.Num(), *UAmityGraphicsSettingsSubsystem::GetPresetDisplayName(TargetPreset),
		WarmupDurationSec, MeasureDurationSec);
}

void UAmityPerfBenchmarkSubsystem::DriveBenchmarkCameraSweep(float ElapsedSec)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!PC || !Pawn)
	{
		return;
	}

	// On Tricity_Master, sweep around the Sector 82A roundabout & arterial road at street/car altitude
	// so buildings, roads v2, shadows, Lumen, and World Partition cells are stressed deterministically.
	const FString MapName = World->GetMapName();
	if (MapName.Contains(TEXT("Tricity_Master")))
	{
		const float Angle = ElapsedSec * 0.45f;
		const float RadiusCm = 14000.0f; // 140 m loop around central hub & roundabout
		const FVector Loc(FMath::Cos(Angle) * RadiusCm, FMath::Sin(Angle) * RadiusCm, 550.0f);
		const FVector LookTarget(0.0f, 0.0f, 180.0f);
		const FRotator Rot = (LookTarget - Loc).Rotation();
		Pawn->SetActorLocationAndRotation(Loc, FRotator(0.0f, Rot.Yaw, 0.0f), false, nullptr, ETeleportType::TeleportPhysics);
		PC->SetControlRotation(Rot);
	}
	else
	{
		// Indoor horror map: gentle 360-degree camera pan at current spawn location.
		const FRotator PanRot(-5.0f, SavedPawnRotation.Yaw + ElapsedSec * 55.0f, 0.0f);
		PC->SetControlRotation(PanRot);
	}
}

void UAmityPerfBenchmarkSubsystem::Tick(float DeltaTime)
{
	const double NowSec = FPlatformTime::Seconds();
	const double RawWallMs = (LastWallClockSec > 0.0) ? ((NowSec - LastWallClockSec) * 1000.0) : (static_cast<double>(DeltaTime) * 1000.0);
	LastWallClockSec = NowSec;
	// Use unclamped wall-clock delta (avoiding Unreal's MaxDeltaTime clamp hiding severe >100ms hitches)
	const double FrameMs = FMath::Clamp(RawWallMs, 0.1, 2000.0);
	const double GameMs = FPlatformTime::ToMilliseconds(GGameThreadTime);
	const double RenderMs = FPlatformTime::ToMilliseconds(GRenderThreadTime);
	const double GpuMs = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
	const FTricityRenderCounters RC = TricityPerfUtils::SampleRenderCounters();

	// Update rolling telemetry window.
	if (RollingFrameMs.Num() < RollingWindowSize)
	{
		RollingFrameMs.Add(FrameMs);
		RollingGpuMs.Add(GpuMs);
		RollingGameMs.Add(GameMs);
		RollingRenderMs.Add(RenderMs);
	}
	else
	{
		RollingFrameMs[RollingWriteIdx] = FrameMs;
		RollingGpuMs[RollingWriteIdx] = GpuMs;
		RollingGameMs[RollingWriteIdx] = GameMs;
		RollingRenderMs[RollingWriteIdx] = RenderMs;
		RollingWriteIdx = (RollingWriteIdx + 1) % RollingWindowSize;
	}

	if (FrameMs > 33.33)
	{
		++LiveSessionHitches;
	}

	// Active benchmark state machine.
	if (bBenchmarkActive)
	{
		StageElapsedSec += DeltaTime;
		if (bBenchmarkCameraSweep)
		{
			DriveBenchmarkCameraSweep(StageElapsedSec);
		}

		if (bInWarmup)
		{
			if (StageElapsedSec >= WarmupDurationSec)
			{
				bInWarmup = false;
				StageElapsedSec = 0.0f;
			}
		}
		else
		{
			BenchFrameMs.Add(FrameMs);
			BenchGpuMs.Add(GpuMs);
			BenchGameMs.Add(GameMs);
			BenchRenderMs.Add(RenderMs);
			BenchDrawCalls.Add(static_cast<double>(RC.DrawCalls));
			BenchTriangles.Add(static_cast<double>(RC.Triangles));
			if (FrameMs > 33.33)
			{
				if (RC.ShaderJobsRemaining > 0 || RC.PsoPrecompilesRemaining > 0)
				{
					++BenchShaderHitches;
				}
				if (const UWorld* W = GetWorld())
				{
					if (const UWorldPartitionSubsystem* WP = W->GetSubsystem<UWorldPartitionSubsystem>())
					{
						if (!WP->IsStreamingCompleted())
						{
							++BenchWpHitches;
						}
					}
				}
			}
			BenchDurationAccumSec += (FrameMs / 1000.0);

			if (StageElapsedSec >= MeasureDurationSec)
			{
				FinishCurrentPresetSample();
				++CurrentQueueIndex;
				BeginNextQueuedPreset();
			}
		}
	}

	// Refresh live Slate overlay at 4 Hz to keep HUD overhead near zero.
	HudRefreshAccumSec += DeltaTime;
	if (bOverlayVisible && HudRefreshAccumSec >= 0.25f)
	{
		HudRefreshAccumSec = 0.0f;
		UpdatePerfOverlayText();
	}
}

FAmityBenchmarkResult UAmityPerfBenchmarkSubsystem::ComputeResult(
	EAmityGraphicsPreset Preset,
	const FString& MapName,
	double DurationSec,
	const TArray<double>& FrameMs,
	const TArray<double>& GpuMs,
	const TArray<double>& GameMs,
	const TArray<double>& RenderMs)
{
	FAmityBenchmarkResult Res;
	Res.Preset = Preset;
	Res.PresetName = UAmityGraphicsSettingsSubsystem::GetPresetDisplayName(Preset);
	Res.MapName = MapName;
	Res.FrameCount = FrameMs.Num();
	Res.DurationSec = DurationSec;

	if (FrameMs.IsEmpty())
	{
		return Res;
	}

	auto Avg = [](const TArray<double>& Arr) -> double
	{
		if (Arr.IsEmpty()) return 0.0;
		double Sum = 0.0;
		for (double V : Arr) Sum += V;
		return Sum / Arr.Num();
	};

	TArray<double> SortedFrame = FrameMs;
	SortedFrame.Sort();
	TArray<double> SortedGpu = GpuMs;
	SortedGpu.Sort();

	Res.AvgFrameMs = Avg(FrameMs);
	Res.P95FrameMs = PercentileFromSorted(SortedFrame, 0.95);
	Res.MaxFrameMs = SortedFrame.Last();
	Res.AvgFps = (Res.AvgFrameMs > 0.001) ? (1000.0 / Res.AvgFrameMs) : 0.0;

	const double P99FrameMs = PercentileFromSorted(SortedFrame, 0.99);
	const double P999FrameMs = PercentileFromSorted(SortedFrame, 0.999);
	Res.OnePercentLowFps = (P99FrameMs > 0.001) ? (1000.0 / P99FrameMs) : 0.0;
	Res.PointOnePercentLowFps = (P999FrameMs > 0.001) ? (1000.0 / P999FrameMs) : 0.0;
	Res.TrueOnePercentLowFps = TricityPerfUtils::ComputeTrueLowFps(SortedFrame, 0.01);
	Res.TruePointOnePercentLowFps = TricityPerfUtils::ComputeTrueLowFps(SortedFrame, 0.001);

	Res.AvgGpuMs = Avg(GpuMs);
	Res.P95GpuMs = PercentileFromSorted(SortedGpu, 0.95);
	Res.MaxGpuMs = SortedGpu.Last();
	Res.AvgGameThreadMs = Avg(GameMs);
	Res.AvgRenderThreadMs = Avg(RenderMs);

	for (double F : FrameMs)
	{
		if (F > 33.33) ++Res.HitchesOver33ms;
		if (F > 50.0)  ++Res.HitchesOver50ms;
		if (F > 100.0) ++Res.HitchesOver100ms;
	}

	QueryGpuMemoryMb(Res.VramUsedMb, Res.VramBudgetMb, Res.TexStreamPoolMb);
	Res.ActualProcessVramMb = Res.VramUsedMb;
	Res.ProcessRamMb = static_cast<double>(FPlatformMemory::GetStats().UsedPhysical) / (1024.0 * 1024.0);

	// Diagnose primary bottleneck clearly for the user.
	if (Res.HitchesOver50ms >= 3 && Res.AvgFrameMs < 20.0)
	{
		Res.BottleneckDiagnosis = TEXT("Streaming/PSO Hitches (VSM/WP)");
	}
	else if (Res.AvgGpuMs >= Res.AvgGameThreadMs && Res.AvgGpuMs >= Res.AvgRenderThreadMs && Res.AvgGpuMs > 12.0)
	{
		Res.BottleneckDiagnosis = TEXT("GPU-Bound (Lumen/VSM/Fillrate)");
	}
	else if (Res.AvgRenderThreadMs > Res.AvgGameThreadMs && Res.AvgRenderThreadMs > 12.0)
	{
		Res.BottleneckDiagnosis = TEXT("RenderThread-Bound (DrawCalls)");
	}
	else if (Res.AvgGameThreadMs > 12.0)
	{
		Res.BottleneckDiagnosis = TEXT("GameThread-Bound");
	}
	else
	{
		Res.BottleneckDiagnosis = TEXT("Smooth / Balanced");
	}

	return Res;
}

void UAmityPerfBenchmarkSubsystem::FinishCurrentPresetSample()
{
	const UWorld* World = GetWorld();
	const FString MapName = World ? World->GetMapName() : TEXT("Unknown");
	const EAmityGraphicsPreset Preset = PresetQueue[CurrentQueueIndex];

	FAmityBenchmarkResult Res = ComputeResult(
		Preset, MapName, BenchDurationAccumSec, BenchFrameMs, BenchGpuMs, BenchGameMs, BenchRenderMs);
	if (!BenchDrawCalls.IsEmpty())
	{
		double SumDC = 0.0, SumTri = 0.0;
		for (int32 i = 0; i < BenchDrawCalls.Num(); ++i)
		{
			SumDC += BenchDrawCalls[i];
			SumTri += BenchTriangles[i];
		}
		Res.AvgDrawCalls = SumDC / BenchDrawCalls.Num();
		Res.AvgTriangles = SumTri / BenchTriangles.Num();
	}
	Res.HitchesDuringShaderCompile = BenchShaderHitches;
	Res.HitchesDuringWPStreaming = BenchWpHitches;
	LastReport.Results.Add(Res);

	UE_LOG(LogTemp, Log,
		TEXT("[AmityBenchmark] RESULT Preset=%-10s AvgFPS=%6.1f 1%%Low=%5.1f Frame=%.2fms (Max %.1fms) GPU=%.2fms GT=%.2fms RT=%.2fms Hitches(>33/>50/>100)=%d/%d/%d VRAM=%.0fMB Diag=%s"),
		*Res.PresetName, Res.AvgFps, Res.OnePercentLowFps, Res.AvgFrameMs, Res.MaxFrameMs,
		Res.AvgGpuMs, Res.AvgGameThreadMs, Res.AvgRenderThreadMs,
		Res.HitchesOver33ms, Res.HitchesOver50ms, Res.HitchesOver100ms, Res.VramUsedMb, *Res.BottleneckDiagnosis);
}

void UAmityPerfBenchmarkSubsystem::FinalizeBenchmarkRun()
{
	bBenchmarkActive = false;

	UWorld* World = GetWorld();
	LastReport.MapName = World ? World->GetMapName() : TEXT("Unknown");
	LastReport.GpuAdapterName = GRHIAdapterName;
	LastReport.TimestampUtc = FDateTime::UtcNow().ToIso8601();

	if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport)
	{
		const FIntPoint Size = GEngine->GameViewport->Viewport->GetSizeXY();
		LastReport.Resolution = FString::Printf(TEXT("%dx%d"), Size.X, Size.Y);
	}

	// Pick highest preset achieving >= 60 FPS avg and >= 40 FPS 1% low with minimal severe hitches.
	EAmityGraphicsPreset BestSmooth = EAmityGraphicsPreset::Low;
	for (const FAmityBenchmarkResult& R : LastReport.Results)
	{
		if (R.AvgFps >= 58.0 && R.OnePercentLowFps >= 38.0 && R.HitchesOver100ms == 0)
		{
			BestSmooth = R.Preset;
		}
	}
	LastReport.RecommendedPreset = BestSmooth;

	ExportReportFiles(LastReport);

	// Restore pawn transform and original config.
	if (World)
	{
		if (bSavedPawnTransform)
		{
			if (APlayerController* PC = World->GetFirstPlayerController())
			{
				if (APawn* Pawn = PC->GetPawn())
				{
					Pawn->SetActorLocationAndRotation(SavedPawnLocation, SavedPawnRotation, false, nullptr, ETeleportType::TeleportPhysics);
				}
			}
			bSavedPawnTransform = false;
		}
		if (UGameInstance* GI = World->GetGameInstance())
		{
			if (UAmityGraphicsSettingsSubsystem* Gfx = GI->GetSubsystem<UAmityGraphicsSettingsSubsystem>())
			{
				Gfx->ApplyConfig(SavedPreBenchmarkConfig, false);
			}
		}
	}

	OnBenchmarkFinished.Broadcast(LastReport);
	UpdatePerfOverlayText();

	if (bAutoExitOnFinish)
	{
		UE_LOG(LogTemp, Log, TEXT("[AmityBenchmark] Auto-exiting after writing report to %s"), *LastExportJsonPath);
		FGenericPlatformMisc::RequestExit(false);
	}
}

void UAmityPerfBenchmarkSubsystem::ExportReportFiles(const FAmityBenchmarkReport& Report)
{
	const FString BenchDir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Benchmarks"));
	IFileManager::Get().MakeDirectory(*BenchDir, true);

	const FString Stamp = FDateTime::Now().ToString(TEXT("%Y%m%d_%H%M%S"));
	const FString JsonPath = CustomExportPath.IsEmpty()
		? FPaths::Combine(BenchDir, FString::Printf(TEXT("benchmark_%s.json"), *Stamp))
		: CustomExportPath;
	const FString CsvPath = FPaths::ChangeExtension(JsonPath, TEXT("csv"));

	FString JsonStr;
	if (FJsonObjectConverter::UStructToJsonObjectString(Report, JsonStr))
	{
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(JsonPath), true);
		FFileHelper::SaveStringToFile(JsonStr, *JsonPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		LastExportJsonPath = JsonPath;
	}

	FString Csv = TEXT("Preset,Map,Frames,DurationSec,AvgFPS,OnePctLowFPS,TrueOnePctLowFPS,PointOnePctLowFPS,TruePointOnePctLowFPS,AvgFrameMs,P95FrameMs,MaxFrameMs,AvgGpuMs,P95GpuMs,MaxGpuMs,AvgGameMs,AvgRenderMs,AvgDrawCalls,AvgTriangles,Hitches33ms,Hitches50ms,Hitches100ms,ShaderHitches,WPHitches,ActualVramMb,TexPoolMb,RamUsedMb,Diagnosis\n");
	for (const FAmityBenchmarkResult& R : Report.Results)
	{
		Csv += FString::Printf(TEXT("%s,%s,%d,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.0f,%.0f,%d,%d,%d,%d,%d,%.1f,%.1f,%.1f,\"%s\"\n"),
			*R.PresetName, *R.MapName, R.FrameCount, R.DurationSec,
			R.AvgFps, R.OnePercentLowFps, R.TrueOnePercentLowFps, R.PointOnePercentLowFps, R.TruePointOnePercentLowFps,
			R.AvgFrameMs, R.P95FrameMs, R.MaxFrameMs,
			R.AvgGpuMs, R.P95GpuMs, R.MaxGpuMs,
			R.AvgGameThreadMs, R.AvgRenderThreadMs,
			R.AvgDrawCalls, R.AvgTriangles,
			R.HitchesOver33ms, R.HitchesOver50ms, R.HitchesOver100ms,
			R.HitchesDuringShaderCompile, R.HitchesDuringWPStreaming,
			R.ActualProcessVramMb, R.TexStreamPoolMb, R.ProcessRamMb, *R.BottleneckDiagnosis);
	}
	FFileHelper::SaveStringToFile(Csv, *CsvPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);

	UE_LOG(LogTemp, Log, TEXT("[AmityBenchmark] Exported JSON=%s and CSV=%s (Recommended=%s)"),
		*JsonPath, *CsvPath, *UAmityGraphicsSettingsSubsystem::GetPresetDisplayName(Report.RecommendedPreset));
}

FString UAmityPerfBenchmarkSubsystem::GetBenchmarkStatusText() const
{
	if (!bBenchmarkActive)
	{
		if (LastReport.Results.Num() > 0)
		{
			return FString::Printf(TEXT("Done (%d presets) | Recommended: %s"),
				LastReport.Results.Num(),
				*UAmityGraphicsSettingsSubsystem::GetPresetDisplayName(LastReport.RecommendedPreset));
		}
		return TEXT("Idle");
	}

	const FString PresetName = PresetQueue.IsValidIndex(CurrentQueueIndex)
		? UAmityGraphicsSettingsSubsystem::GetPresetDisplayName(PresetQueue[CurrentQueueIndex])
		: TEXT("Finishing");
	return FString::Printf(TEXT("BENCHMARK [%d/%d] %s — %s (%.1fs)"),
		CurrentQueueIndex + 1, PresetQueue.Num(), *PresetName,
		bInWarmup ? TEXT("Warming up...") : TEXT("Recording..."), StageElapsedSec);
}

void UAmityPerfBenchmarkSubsystem::CreatePerfOverlay()
{
	if (OverlayWidget.IsValid() || !GEngine || !GEngine->GameViewport)
	{
		return;
	}

	OverlayWidget = SNew(SOverlay)
		+ SOverlay::Slot()
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Top)
		// below the TricityUI gameplay-HUD telemetry strip (top-right, padding 20/16, ~44 px tall): both used to start at the same
		// top-right corner and overlapped (seen in the B1 Shipping run, 2026-11-26)
		.Padding(FMargin(0.0f, 66.0f, 20.0f, 0.0f))
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.02f, 0.02f, 0.03f, 0.78f))
			.Padding(FMargin(12.0f, 8.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SAssignNew(HudLinePrimary, STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 12))
					.ColorAndOpacity(FLinearColor(0.45f, 0.95f, 0.55f, 1.0f))
					.Text(FText::FromString(TEXT("FPS -- | 1% Low --")))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 0.0f)
				[
					SAssignNew(HudLineTimings, STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
					.ColorAndOpacity(FLinearColor(0.88f, 0.88f, 0.88f, 0.95f))
					.Text(FText::FromString(TEXT("Frame --ms | GPU --ms | GT --ms | RT --ms")))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 0.0f)
				[
					SAssignNew(HudLineMemory, STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
					.ColorAndOpacity(FLinearColor(0.75f, 0.82f, 0.92f, 0.9f))
					.Text(FText::FromString(TEXT("VRAM --MB | RAM --MB | Hitches 0")))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 0.0f)
				[
					SAssignNew(HudLineBenchmark, STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
					.ColorAndOpacity(FLinearColor(0.95f, 0.82f, 0.45f, 0.95f))
					.Text(FText::FromString(TEXT("[P/F10] Menu  [M] Map  [F8] Perf")))
				]
			]
		];

	GEngine->GameViewport->AddViewportWidgetContent(OverlayWidget.ToSharedRef(), 20);
}

void UAmityPerfBenchmarkSubsystem::DestroyPerfOverlay()
{
	if (OverlayWidget.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(OverlayWidget.ToSharedRef());
	}
	OverlayWidget.Reset();
	HudLinePrimary.Reset();
	HudLineTimings.Reset();
	HudLineMemory.Reset();
	HudLineBenchmark.Reset();
}

void UAmityPerfBenchmarkSubsystem::SetPerfOverlayVisible(bool bVisible)
{
	bOverlayVisible = bVisible;
	if (OverlayWidget.IsValid())
	{
		OverlayWidget->SetVisibility(bOverlayVisible ? EVisibility::HitTestInvisible : EVisibility::Collapsed);
	}
}

void UAmityPerfBenchmarkSubsystem::TogglePerfOverlay()
{
	SetPerfOverlayVisible(!bOverlayVisible);
	if (UWorld* World = GetWorld())
	{
		if (UGameInstance* GI = World->GetGameInstance())
		{
			if (UAmityGraphicsSettingsSubsystem* Gfx = GI->GetSubsystem<UAmityGraphicsSettingsSubsystem>())
			{
				FAmityGraphicsConfig Cfg = Gfx->GetConfig();
				Cfg.bShowPerfOverlay = bOverlayVisible;
				Gfx->ApplyConfig(Cfg, true);
			}
		}
	}
}

void UAmityPerfBenchmarkSubsystem::UpdatePerfOverlayText()
{
	if (!HudLinePrimary.IsValid() || RollingFrameMs.IsEmpty())
	{
		return;
	}

	auto Avg = [](const TArray<double>& A) -> double
	{
		double S = 0.0;
		for (double V : A) S += V;
		return S / FMath::Max(1, A.Num());
	};

	const double AvgFrame = Avg(RollingFrameMs);
	const double AvgGpu = Avg(RollingGpuMs);
	const double AvgGame = Avg(RollingGameMs);
	const double AvgRender = Avg(RollingRenderMs);
	const double Fps = AvgFrame > 0.01 ? 1000.0 / AvgFrame : 0.0;

	TArray<double> Sorted = RollingFrameMs;
	Sorted.Sort();
	const double P99 = PercentileFromSorted(Sorted, 0.99);
	const double Low1Fps = P99 > 0.01 ? 1000.0 / P99 : 0.0;

	FString PresetLabel = TEXT("Default");
	if (UWorld* World = GetWorld())
	{
		if (UGameInstance* GI = World->GetGameInstance())
		{
			if (const UAmityGraphicsSettingsSubsystem* Gfx = GI->GetSubsystem<UAmityGraphicsSettingsSubsystem>())
			{
				PresetLabel = UAmityGraphicsSettingsSubsystem::GetPresetDisplayName(Gfx->GetConfig().Preset);
			}
		}
	}

	double VramUsed = 0.0, VramBudget = 0.0, TexPool = 0.0;
	QueryGpuMemoryMb(VramUsed, VramBudget, TexPool);
	const double RamMb = static_cast<double>(FPlatformMemory::GetStats().UsedPhysical) / (1024.0 * 1024.0);
	const FTricityRenderCounters RC = TricityPerfUtils::SampleRenderCounters();
	const double TrueLow1 = TricityPerfUtils::ComputeTrueLowFps(Sorted, 0.01);

	const FLinearColor FpsColor = (Fps >= 55.0)
		? FLinearColor(0.35f, 0.95f, 0.50f, 1.0f)
		: (Fps >= 30.0 ? FLinearColor(0.98f, 0.80f, 0.25f, 1.0f) : FLinearColor(0.98f, 0.30f, 0.25f, 1.0f));

	HudLinePrimary->SetColorAndOpacity(FpsColor);
	HudLinePrimary->SetText(FText::FromString(FString::Printf(
		TEXT("FPS %5.1f  |  1%% Low %4.1f  |  [%s]"), Fps, TrueLow1, *PresetLabel)));

	HudLineTimings->SetText(FText::FromString(FString::Printf(
		TEXT("Frame %.1fms | GPU %.1fms | GT %.1fms | RT %.1fms | DC %d Tri %.0fK"),
		AvgFrame, AvgGpu, AvgGame, AvgRender, RC.DrawCalls, RC.Triangles / 1000.0)));

	HudLineMemory->SetText(FText::FromString(FString::Printf(
		TEXT("VRAM %.0f/%.0fMB (Tex %.0fMB) | RAM %.0fMB | Hitches(>33ms): %d"),
		VramUsed, VramBudget, TexPool, RamMb, LiveSessionHitches)));

	HudLineBenchmark->SetText(FText::FromString(
		bBenchmarkActive ? GetBenchmarkStatusText() : TEXT("[P / F10] Menu   [M] Map   [F8] Perf   [ / ] Zoom")));
}
