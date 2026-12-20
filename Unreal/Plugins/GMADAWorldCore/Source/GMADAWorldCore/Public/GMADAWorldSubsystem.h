#pragma once

#include "CoreMinimal.h"
#include "GMADAAssetResidencyManager.h"
#include "GMADAProfileLibrary.h"
#include "GMADATypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "GMADAWorldSubsystem.generated.h"

class UGMADASectorRegistry;
class UGMADAWorldProfile;

DECLARE_MULTICAST_DELEGATE_TwoParams(FGMADAPlayerLocationChanged, const FGMADAPlayerLocation& /*Previous*/, const FGMADAPlayerLocation& /*Current*/);
/** Fired after the pilot starts and before it ends, so listeners can still query the snapshot while releasing. */
DECLARE_MULTICAST_DELEGATE_TwoParams(FGMADAPilotStateChanged, bool /*bActive*/, uint32 /*Generation*/);

/**
 * Opt-in pilot owner for one world. BeginPilot fails until a profile resolves, its registry validates,
 * the registry revision equals the profile's expected revision and the sector lookup builds.
 * Bound maps (UGMADADeveloperSettings::MapProfiles) start it at BeginPlay; -NoGMADAPilot keeps it off.
 */
UCLASS()
class GMADAWORLDCORE_API UGMADAWorldSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override;
	virtual bool IsTickableInEditor() const override { return false; }

	bool BeginPilot(FName& OutStatus);
	void EndPilot();
	bool IsPilotActive() const { return bPilotActive; }
	uint32 GetGeneration() const { return Generation; }
	FName GetPilotStatus() const { return PilotStatus; }

	/** Confirmed local-player location; empty ids outside every registered polygon. */
	const FGMADAPlayerLocation& GetPlayerLocation() const { return PlayerLocation; }

	/** Sector tuning for this pilot. Empty (never null) when the binding names no file or the file was refused. */
	const FGMADAProfileLibrary& GetProfiles() const;
	FName GetProfilesStatus() const { return ProfilesStatus; }

	/** Profile the running pilot resolved; null while inactive. */
	const UGMADAWorldProfile* GetProfile() const { return Profile; }

	/** Pawn position of the first local player, or the camera without a pawn. False when there is no local player. */
	bool GetLocalPlayerPosition(FVector& OutPositionCm) const;

	FGMADAPlayerLocationChanged OnPlayerLocationChanged;
	FGMADAPilotStateChanged OnPilotStateChanged;

private:
	UGMADAWorldProfile* ResolveProfile(FName& OutStatus);
	void SamplePlayerLocation();

	UPROPERTY()
	TObjectPtr<UGMADAAssetResidencyManager> Residency;

	UPROPERTY(Transient)
	TObjectPtr<UGMADAWorldProfile> Profile;

	UPROPERTY(Transient)
	TObjectPtr<UGMADASectorRegistry> Registry;

	TSharedPtr<const FGMADAProfileLibrary, ESPMode::ThreadSafe> Profiles;
	FName ProfilesStatus = TEXT("GMADA-PROFILES-NONE");

	bool bPilotActive = false;
	uint32 Generation = 1;
	FName PilotStatus = TEXT("GMADA-NO-PROFILE");

	FGMADAPlayerLocation PlayerLocation;
	FGMADAPlayerLocation PendingLocation;
	float PendingSeconds = 0.f;
	float SampleAccumulator = 0.f;
};
