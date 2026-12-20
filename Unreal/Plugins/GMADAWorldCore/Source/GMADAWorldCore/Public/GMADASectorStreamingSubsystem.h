#pragma once

#include "CoreMinimal.h"
#include "GMADAPolicies.h"
#include "GMADAStreamingTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "GMADASectorStreamingSubsystem.generated.h"

DECLARE_MULTICAST_DELEGATE_ThreeParams(FGMADASectorStateChanged, FName /*SectorId*/, EGMADASectorState /*Previous*/, EGMADASectorState /*Current*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FGMADAAdmissionChanged, FName /*DemandId*/, bool /*bAdmitted*/);

/**
 * Consumer leases on registry sectors, merged per sector and handed to streaming providers.
 *
 * Runs only while the GMADA pilot is active. A demand is admitted only when every provider that handles each of its
 * sectors proves the level its class needs; a sector no provider handles never admits. Speculative demand passes
 * through the budget and is the first to stop under memory pressure. Dropped demand cools down before it is withdrawn,
 * and a new demand cancels the cooldown. A provider failure retries with backoff, then holds until the demand is renewed.
 */
UCLASS()
class GMADAWORLDCORE_API UGMADASectorStreamingSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override;
	virtual bool IsTickableInEditor() const override { return false; }

	/** Insert or replace a lease. Refused while the pilot is inactive. */
	bool AcquireDemand(const FGMADADemandRequest& Request, FName& OutStatus);
	void ReleaseDemand(FName DemandId);
	int32 ReleaseConsumer(FName ConsumerId);

	/** Kept until unregistered or the pilot ends. Registering an existing id replaces that provider. */
	void RegisterProvider(const TSharedRef<IGMADASectorStreamingProvider>& Provider);
	void UnregisterProvider(FName ProviderId);

	bool IsActive() const { return bActive; }
	/** True when a registered provider streams this sector. Demand on any other sector is never admitted. */
	bool HasProviderFor(FName SectorId) const;
	bool IsDemandAdmitted(FName DemandId) const;
	EGMADASectorState GetSectorState(FName SectorId) const;
	FName GetSectorDiagnostic(FName SectorId) const;
	const FGMADAStreamingBudgetManager& GetBudget() const { return Budget; }
	void DumpStatus(FOutputDevice& Ar) const;

	FGMADASectorStateChanged OnSectorStateChanged;
	FGMADAAdmissionChanged OnAdmissionChanged;

private:
	struct FSectorRuntime
	{
		EGMADASectorState State = EGMADASectorState::MetadataReady;
		FName Diagnostic;
		EGMADADemandLevel Applied = EGMADADemandLevel::None;
		EGMADADemandClass AppliedClass = EGMADADemandClass::Visual;
		TArray<FVector> AppliedFocus;
		TSet<FName> AppliedProviders;
		EGMADAProviderReadiness Readiness = EGMADAProviderReadiness::Pending;
		bool bDeferred = false;
		bool bLatencyLogged = false;
		double RequestedAt = 0.0;
		double CoolUntil = 0.0;
		double RetryAt = 0.0;
		int32 Attempts = 0;
	};

	void HandlePilotStateChanged(bool bPilotActive, uint32 Generation);
	void Activate(uint32 Generation);
	void Deactivate(const TCHAR* Reason);
	void Evaluate(double Now);
	void ApplyToProviders(FName SectorId, FSectorRuntime& Runtime, const FGMADASectorDemand& Demand, bool bForce);
	void WithdrawFromProviders(FName SectorId, FSectorRuntime& Runtime);
	EGMADAProviderReadiness QueryProviders(FName SectorId) const;
	void SetState(FName SectorId, FSectorRuntime& Runtime, EGMADASectorState NewState, FName Diagnostic);
	void UpdateAdmissions();
	void SampleMemory();
	double NowSeconds() const;

	FGMADADemandLedger Ledger;
	FGMADAStreamingBudgetManager Budget;
	TArray<TSharedRef<IGMADASectorStreamingProvider>> Providers;
	TMap<FName, FSectorRuntime> Sectors;
	TMap<FName, bool> Admissions;
	FDelegateHandle PilotHandle;
	uint32 PilotGeneration = 0;
	bool bActive = false;
	bool bDirty = false;
	float EvaluateAccumulator = 0.f;
	float MemoryAccumulator = 0.f;
	float SummaryAccumulator = 0.f;
	double GraceSeconds = 2.0;
	int32 MaxAttempts = 3;
};
