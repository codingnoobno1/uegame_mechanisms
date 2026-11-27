// Copyright Epic Games, Inc. All Rights Reserved.
// Shared profiling telemetry helpers: real DXGI process VRAM, Texture Streaming Pool,
// RHI draw calls & triangles, shader/PSO backlog, and true 1%/0.1% low FPS computation.

#pragma once

#include "CoreMinimal.h"
#include "DynamicRHI.h"
#include "HAL/PlatformMemory.h"
#include "RHI.h"
#include "RHIStats.h"
#include "ShaderPipelineCache.h"

#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <dxgi1_4.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

struct FTricityMemorySnapshot
{
	double ProcessRamMb = 0.0;
	double PeakProcessRamMb = 0.0;
	double TexPoolUsedMb = 0.0;
	double DedicatedVramMb = 0.0;
	double DxgiVramUsedMb = 0.0;
	double DxgiVramBudgetMb = 0.0;
	bool bDxgiValid = false;
};

struct FTricityRenderCounters
{
	int32 DrawCalls = 0;
	int32 Triangles = 0;
	int32 ShaderJobsRemaining = 0;
	uint32 PsoPrecompilesRemaining = 0;
};

namespace TricityPerfUtils
{
	inline FTricityMemorySnapshot SampleMemory()
	{
		FTricityMemorySnapshot Out;
		const FPlatformMemoryStats MemStats = FPlatformMemory::GetStats();
		Out.ProcessRamMb = static_cast<double>(MemStats.UsedPhysical) / (1024.0 * 1024.0);
		Out.PeakProcessRamMb = static_cast<double>(MemStats.PeakUsedPhysical) / (1024.0 * 1024.0);

		FTextureMemoryStats TexStats;
		RHIGetTextureMemoryStats(TexStats);
		Out.TexPoolUsedMb = static_cast<double>(TexStats.StreamingMemorySize) / (1024.0 * 1024.0);
		Out.DedicatedVramMb = static_cast<double>(TexStats.DedicatedVideoMemory) / (1024.0 * 1024.0);

#if PLATFORM_WINDOWS
		static IDXGIAdapter3* CachedAdapter3 = nullptr;
		static bool bInitTried = false;
		if (!bInitTried)
		{
			bInitTried = true;
			IDXGIFactory4* Factory = nullptr;
			if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&Factory))) && Factory)
			{
				const FString TargetName = GRHIAdapterName;
				IDXGIAdapter1* BestAdapter = nullptr;
				SIZE_T BestMem = 0;
				for (UINT Idx = 0; ; ++Idx)
				{
					IDXGIAdapter1* Cand = nullptr;
					if (Factory->EnumAdapters1(Idx, &Cand) == DXGI_ERROR_NOT_FOUND || !Cand)
					{
						break;
					}
					DXGI_ADAPTER_DESC1 Desc;
					if (SUCCEEDED(Cand->GetDesc1(&Desc)) && !(Desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE))
					{
						const FString CandName(Desc.Description);
						if (!TargetName.IsEmpty() && CandName.Contains(TargetName, ESearchCase::IgnoreCase))
						{
							if (BestAdapter) { BestAdapter->Release(); }
							BestAdapter = Cand;
							break;
						}
						if (Desc.DedicatedVideoMemory > BestMem)
						{
							if (BestAdapter) { BestAdapter->Release(); }
							BestAdapter = Cand;
							BestMem = Desc.DedicatedVideoMemory;
							continue;
						}
					}
					Cand->Release();
				}
				if (BestAdapter)
				{
					BestAdapter->QueryInterface(IID_PPV_ARGS(&CachedAdapter3));
					BestAdapter->Release();
				}
				Factory->Release();
			}
		}

		if (CachedAdapter3)
		{
			DXGI_QUERY_VIDEO_MEMORY_INFO Info = {};
			if (SUCCEEDED(CachedAdapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &Info)))
			{
				Out.DxgiVramUsedMb = static_cast<double>(Info.CurrentUsage) / (1024.0 * 1024.0);
				Out.DxgiVramBudgetMb = static_cast<double>(Info.Budget) / (1024.0 * 1024.0);
				Out.bDxgiValid = true;
			}
		}
#endif
		return Out;
	}

	inline FTricityRenderCounters SampleRenderCounters()
	{
		FTricityRenderCounters Out;
		Out.DrawCalls = GNumDrawCallsRHI[0];
		Out.Triangles = GNumPrimitivesDrawnRHI[0];
#if WITH_EDITOR
		if (GShaderCompilingManager)
		{
			Out.ShaderJobsRemaining = GShaderCompilingManager->GetNumRemainingJobs();
		}
#endif
		Out.PsoPrecompilesRemaining = FShaderPipelineCache::NumPrecompilesRemaining();
		return Out;
	}

	/** Percentile from ascending-sorted frame times (ms). */
	inline double PercentileMs(const TArray<double>& SortedMs, double P01)
	{
		if (SortedMs.IsEmpty())
		{
			return 0.0;
		}
		const int32 Idx = FMath::Clamp(FMath::FloorToInt(SortedMs.Num() * P01), 0, SortedMs.Num() - 1);
		return SortedMs[Idx];
	}

	/**
	 * True N% low FPS (standard profiling definition: 1000 / mean of the slowest WorstFraction of frames).
	 * E.g. WorstFraction = 0.01 -> 1% low FPS; WorstFraction = 0.001 -> 0.1% low FPS.
	 */
	inline double ComputeTrueLowFps(const TArray<double>& SortedMs, double WorstFraction)
	{
		if (SortedMs.IsEmpty())
		{
			return 0.0;
		}
		const int32 Count = FMath::Clamp(FMath::CeilToInt(SortedMs.Num() * WorstFraction), 1, SortedMs.Num());
		double Sum = 0.0;
		for (int32 i = SortedMs.Num() - Count; i < SortedMs.Num(); ++i)
		{
			Sum += SortedMs[i];
		}
		const double MeanWorstMs = Sum / static_cast<double>(Count);
		return MeanWorstMs > 0.001 ? (1000.0 / MeanWorstMs) : 0.0;
	}
}
