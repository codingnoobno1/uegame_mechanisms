// Tricity save/load: the interface a game system implements to take part in saving and loading.

#pragma once

#include "CoreMinimal.h"
#include "TricitySaveTypes.h"

class FJsonObject;
class UTricityGameSave;
class UWorld;

struct TRICITYSAVELOAD_API FTricityRestoreContext
{
	UWorld* World = nullptr;
	const UTricityGameSave* Save = nullptr;
	/** Set when the payload starts a new game; read from section "newgame". */
	const FTricityNewGameRequest* NewGame = nullptr;
	/** Seconds since the current phase started. */
	double PhaseSeconds = 0.0;
};

/**
 * A system that owns part of the game state. Register it with UTricitySaveSubsystem while it is alive (usually from
 * a world subsystem) and unregister it when it goes away. Saving asks every live provider for its section. Loading
 * travels to the saved map, then runs the providers phase by phase, calling TickRestore every frame until each one
 * reports Done or Failed.
 */
class TRICITYSAVELOAD_API ITricitySaveProvider
{
public:
	virtual ~ITricitySaveProvider() = default;

	/** Section key in the save file. Unique per provider and stable across versions. */
	virtual FName GetSectionId() const = 0;
	virtual int32 GetSectionVersion() const { return 1; }
	virtual ETricityRestorePhase GetRestorePhase() const = 0;
	/** Inside a phase, lower runs first. */
	virtual int32 GetRestoreOrder() const { return 0; }

	/** False blocks saving, with a reason the player sees. */
	virtual bool CanSave(FText& OutReason) const { return true; }
	/** Fills the section; may also fill display fields of the header. False leaves the section out. */
	virtual bool CaptureSection(FJsonObject& OutSection, FTricitySaveHeader& InOutHeader) = 0;
	/** Upgrades a section written by an older version, in place. False drops it and the restore runs without it. */
	virtual bool MigrateSection(FJsonObject& Section, int32 FromVersion) { return false; }

	/** Once, when the provider's phase starts. Section is null when the payload has none for this provider. */
	virtual void BeginRestore(const FTricityRestoreContext& Context, const TSharedPtr<FJsonObject>& Section) {}
	/** Every frame until it returns Done or Failed. */
	virtual ETricityRestoreStatus TickRestore(const FTricityRestoreContext& Context, float DeltaSeconds) { return ETricityRestoreStatus::Done; }
	/** The phase timed out (or the restore was cancelled) while this provider was still pending. */
	virtual void AbortRestore(const FTricityRestoreContext& Context) {}
	/** Shown on the loading veil while this provider is pending, e.g. "Unlocking your flat". */
	virtual FText GetRestoreStatusText() const { return FText::GetEmpty(); }
};
