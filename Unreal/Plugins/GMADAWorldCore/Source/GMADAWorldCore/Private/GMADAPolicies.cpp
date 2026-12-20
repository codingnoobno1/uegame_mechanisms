#include "GMADAPolicies.h"

bool FGMADAStreamingBudgetManager::Reserve(FName ConsumerId, int64 Bytes)
{
	if (ConsumerId.IsNone() || Bytes < 0)
	{
		return false;
	}
	if (bPressure)
	{
		return false;
	}
	if (const int64* Held = Reservations.Find(ConsumerId))
	{
		if (MaxBytes > 0 && ReservedBytes() - *Held + Bytes > MaxBytes)
		{
			return false;
		}
		Reservations.Add(ConsumerId, Bytes);
		return true;
	}
	if (Reservations.Num() >= FMath::Max(0, MaxSlots))
	{
		return false;
	}
	if (MaxBytes > 0 && ReservedBytes() + Bytes > MaxBytes)
	{
		return false;
	}
	Reservations.Add(ConsumerId, Bytes);
	return true;
}

void FGMADAStreamingBudgetManager::Return(FName ConsumerId)
{
	Reservations.Remove(ConsumerId);
}

void FGMADAStreamingBudgetManager::ReturnAll()
{
	Reservations.Reset();
}

int64 FGMADAStreamingBudgetManager::ReservedBytes() const
{
	int64 Total = 0;
	for (const TPair<FName, int64>& Reservation : Reservations)
	{
		Total += Reservation.Value;
	}
	return Total;
}

bool FGMADAStreamingBudgetManager::Observe(double UsedFraction)
{
	LastSample = FMath::Clamp(UsedFraction, 0.0, 1.0);
	if (!bPressure)
	{
		BelowCount = 0;
		AboveCount = LastSample > EnterPressure ? AboveCount + 1 : 0;
		if (AboveCount >= FMath::Max(1, EnterWindows))
		{
			bPressure = true;
			AboveCount = 0;
			Reservations.Reset();
			return true;
		}
		return false;
	}
	AboveCount = 0;
	BelowCount = LastSample < ExitPressure ? BelowCount + 1 : 0;
	if (BelowCount >= FMath::Max(1, ExitWindows))
	{
		bPressure = false;
		BelowCount = 0;
		return true;
	}
	return false;
}
