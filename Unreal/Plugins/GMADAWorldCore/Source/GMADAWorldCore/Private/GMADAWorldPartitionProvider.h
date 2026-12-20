#pragma once

#include "CoreMinimal.h"
#include "GMADAProjectedFrame.h"
#include "GMADAStreamingTypes.h"
#include "WorldPartition/WorldPartitionStreamingSource.h"

class FGMADAProfileLibrary;
class UWorld;

/**
 * Streams the part of a demanded sector the player reaches first: one World Partition source per focus point
 * (the sector centroid when the demand names none), sized and grid-limited by the sector's stream profile.
 * Readiness is asked of the same shapes. No intersecting cell is NoContent, which never admits.
 * Parcels and administrative areas are left to game providers; their parent sectors already cover them.
 */
class FGMADAWorldPartitionProvider final : public IGMADASectorStreamingProvider, public IWorldPartitionStreamingSourceProvider
{
public:
	FGMADAWorldPartitionProvider(UWorld& InWorld, const FGMADAProfileLibrary& Profiles, const FGMADAProjectedFrame& InFrame);
	virtual ~FGMADAWorldPartitionProvider() override;

	static bool IsAvailable(const UWorld* World);

	//~ IGMADASectorStreamingProvider
	virtual FName GetProviderId() const override;
	virtual bool HandlesSector(const FGMADASectorDescriptor& Sector) const override;
	virtual void ApplyDemand(const FGMADASectorDemand& Demand) override;
	virtual EGMADAProviderReadiness QueryReadiness(FName SectorId) const override;
	virtual void Shutdown() override;

	//~ IWorldPartitionStreamingSourceProvider
	virtual bool GetStreamingSources(TArray<FWorldPartitionStreamingSource>& OutSources) const override;

	int32 NumSources() const { return Sources.Num(); }

private:
	struct FStreamProfile
	{
		TSet<FName> Grids;
		float EntryRadiusCm = 22000.f;
		float ActivatedRadiusCm = 16000.f;
		int32 MaxFocus = 2;
	};

	struct FSectorShapes
	{
		EGMADADemandLevel Level = EGMADADemandLevel::None;
		EGMADADemandClass Class = EGMADADemandClass::Speculative;
		TArray<FVector> CentresCm;
		float RadiusCm = 0.f;
		TSet<FName> Grids;
	};

	const FStreamProfile& ResolveProfile(FName StreamProfile) const;
	void RebuildSources();
	void Unregister();

	TWeakObjectPtr<UWorld> World;
	FGMADAProjectedFrame Frame;
	FStreamProfile DefaultProfile;
	TMap<FName, FStreamProfile> StreamProfiles;
	TMap<FName, FSectorShapes> Sectors;
	TArray<FWorldPartitionStreamingSource> Sources;
	bool bRegistered = false;
};
