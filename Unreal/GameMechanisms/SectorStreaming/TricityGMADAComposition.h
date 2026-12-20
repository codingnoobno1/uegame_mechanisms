#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "TricityPopulationDensity.h"
#include "TricityGMADAComposition.generated.h"

class APawn;
class UGMADAPredictiveStreamingComponent;

/**
 * Connects the GMADA pilot to the game's own systems while the pilot is active: registry land-use density feeds the
 * population director, the player's look-ahead (with the GPS route) feeds sector streaming, and placed sector anchors
 * become a streaming provider. The GMADA plugins never depend on the game module; this subsystem is the only seam.
 */
UCLASS()
class AMITYHORROR_API UTricityGMADACompositionSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return bComposed; }
	virtual bool IsTickableInEditor() const override { return false; }

	void DumpStatus(FOutputDevice& Ar) const;

private:
	void HandlePilotStateChanged(bool bActive, uint32 Generation);
	void Compose();
	void Decompose();
	void TrackPawn();
	void DetachPredictor();
	void HandlePredictionChanged(const TArray<FName>& SectorsAhead);
	FTricityPopulationDensitySample QueryDensity(const FVector& PositionCm) const;
	double CurrentHour() const;
	TFunction<bool(TArray<FVector>&)> MakeRouteSource() const;

	TWeakObjectPtr<APawn> TrackedPawn;
	TWeakObjectPtr<UGMADAPredictiveStreamingComponent> Predictor;
	FDelegateHandle PilotHandle;
	FDelegateHandle PredictionHandle;
	float PawnPollAccumulator = 0.f;
	bool bAddedPredictor = false;
	bool bComposed = false;
};
