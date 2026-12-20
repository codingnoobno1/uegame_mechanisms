#pragma once

#include "CoreMinimal.h"
#include "GMADATypes.h"

/** Clock stays unset until an authoritative epoch is restored. */
struct GMADAWORLDCORE_API FGMADATimeModel
{
	bool HasEpoch() const { return bHasEpoch; }
	int32 GetTick() const { return Tick; }
	int64 GetEpochUtcSeconds() const { return EpochUtcSeconds; }

	bool RestoreEpoch(int64 UtcSeconds)
	{
		if (UtcSeconds < 0)
		{
			return false;
		}
		bHasEpoch = true;
		EpochUtcSeconds = UtcSeconds;
		return true;
	}

	bool Advance(double DeltaSeconds)
	{
		if (!bHasEpoch || DeltaSeconds < 0.0)
		{
			return false;
		}
		CarrySeconds += DeltaSeconds;
		const int32 WholeSeconds = static_cast<int32>(CarrySeconds);
		if (WholeSeconds <= 0)
		{
			return true;
		}
		CarrySeconds -= WholeSeconds;
		EpochUtcSeconds += WholeSeconds;
		Tick += WholeSeconds;
		return true;
	}

private:
	bool bHasEpoch = false;
	int64 EpochUtcSeconds = 0;
	int32 Tick = 0;
	double CarrySeconds = 0.0;
};

struct GMADAWORLDCORE_API FGMADASolarPositionSolver
{
	bool SolveSun(const FGMADATimeModel& Time, FVector& OutDirection) const
	{
		(void)Time;
		OutDirection = FVector::ZeroVector;
		return false;
	}
};

struct GMADAWORLDCORE_API FGMADALunarPositionSolver
{
	bool SolveMoon(const FGMADATimeModel& Time, float& OutPhase01) const
	{
		(void)Time;
		OutPhase01 = 0.f;
		return false;
	}
};

struct GMADAWORLDCORE_API FGMADAWeatherForecastModel
{
	bool NextTransition(const FGMADATimeModel& Time, FName& OutProfileId) const
	{
		(void)Time;
		OutProfileId = NAME_None;
		return false;
	}
};

struct GMADAWORLDCORE_API FGMADAWeatherZoneRegistry
{
	bool QueryModifiers(const FVector3d& ProjectedMetres, float& OutWeight) const
	{
		(void)ProjectedMetres;
		OutWeight = 0.f;
		return false;
	}
};

struct GMADAWORLDCORE_API FGMADASurfaceWeatherSystem
{
	bool Integrate(const FGMADAWeatherState& Sample, float DeltaSeconds)
	{
		(void)Sample;
		(void)DeltaSeconds;
		return false;
	}

	bool CatchUp(double ElapsedSeconds)
	{
		(void)ElapsedSeconds;
		return false;
	}
};

struct GMADAWORLDCORE_API FGMADALocalLightingPolicy
{
	TArray<FName> RankFixtures(const FGMADATimeModel& Time) const
	{
		(void)Time;
		return {};
	}
};

struct GMADAWORLDCORE_API FGMADARenderCapabilityDetector
{
	FGMADAHardwareCapabilities Snapshot() const
	{
		return FGMADAHardwareCapabilities();
	}
};

struct GMADAWORLDCORE_API FGMADARenderSettingsTransaction
{
	bool Validate() const { return false; }
	bool Trial() { return false; }
	bool Confirm() { return false; }
	bool Revert() { return false; }
	FName Rejection = TEXT("GMADA-SETTINGS-UNBOUND");
};

struct GMADAWORLDCORE_API FGMADAPerformanceGovernor
{
	void Observe(float FrameMilliseconds)
	{
		(void)FrameMilliseconds;
	}

	bool Recommend(FName& OutRecommendation) const
	{
		OutRecommendation = TEXT("GMADA-GOVERNOR-HOLD");
		return false;
	}
};

/**
 * Speculative streaming budget. Hard and navigation demand never pass through it.
 * Pressure starts after EnterWindows consecutive samples above EnterPressure and clears after ExitWindows samples below
 * ExitPressure. Under pressure every reservation is refused, so speculative look-ahead is the first thing to stop.
 */
struct GMADAWORLDCORE_API FGMADAStreamingBudgetManager
{
	int32 MaxSlots = 6;
	/** 0 disables the byte cap. */
	int64 MaxBytes = 0;
	double EnterPressure = 0.85;
	double ExitPressure = 0.70;
	int32 EnterWindows = 2;
	int32 ExitWindows = 3;

	/** Idempotent per consumer. Refused under pressure, or when slots or bytes are spent. */
	bool Reserve(FName ConsumerId, int64 Bytes);
	void Return(FName ConsumerId);
	void ReturnAll();
	bool Holds(FName ConsumerId) const { return Reservations.Contains(ConsumerId); }
	int32 NumReserved() const { return Reservations.Num(); }
	int64 ReservedBytes() const;

	/** One sample window of used memory in [0, 1]. Returns true when the pressure state flips. */
	bool Observe(double UsedFraction);
	bool IsUnderPressure() const { return bPressure; }
	double GetLastSample() const { return LastSample; }

private:
	TMap<FName, int64> Reservations;
	bool bPressure = false;
	int32 AboveCount = 0;
	int32 BelowCount = 0;
	double LastSample = 0.0;
};
