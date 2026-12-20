// Tricity save/load: slots, saving, loading and New Game.
//
// Files live in Saved/SaveGames/<SaveFolderName>/<slot>.sav. Every write goes to <slot>.sav.tmp first, is read back
// and compared, then the previous good file becomes <slot>.sav.bak and the temp file takes its place. A damaged
// main file is read from the backup instead.
//
// Loading and New Game both travel to the payload's map with ?TricityRestore=1; UTricityRestoreSubsystem in the new
// world takes the payload and runs the providers.
//
// Console: tricity.save.list | save [slot] | load [slot] | quick | auto | quickload | delete <slot> | dump <slot>

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "TricitySaveTypes.h"
#include "TricitySaveSubsystem.generated.h"

class ITricitySaveProvider;
class IConsoleObject;
class UTricityGameSave;

DECLARE_MULTICAST_DELEGATE_ThreeParams(FTricitySaveFinished, bool /*bOk*/, const FString& /*SlotName*/, const FText& /*Message*/);
/** Opens a map URL. The game routes it through its loading screen; unbound, the subsystem calls OpenLevel. */
DECLARE_DELEGATE_RetVal_TwoParams(bool, FTricityTravelHandler, const FString& /*MapUrl*/, const FString& /*DisplayName*/);

UCLASS()
class TRICITYSAVELOAD_API UTricitySaveSubsystem : public UGameInstanceSubsystem, public FTickableGameObject
{
	GENERATED_BODY()

public:
	static UTricitySaveSubsystem* Get(const UObject* WorldContextObject);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	virtual void Tick(float DeltaTime) override;
	virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Conditional; }
	virtual bool IsTickable() const override;
	virtual bool IsTickableWhenPaused() const override { return false; }
	virtual TStatId GetStatId() const override;
	virtual UWorld* GetTickableGameObjectWorld() const override;

	// Providers
	void RegisterProvider(const TSharedRef<ITricitySaveProvider>& Provider);
	void UnregisterProvider(const ITricitySaveProvider* Provider);
	TArray<TSharedPtr<ITricitySaveProvider>> GetProviders() const;

	// Saving
	bool CanSaveNow(FText& OutReason) const;
	bool SaveToSlot(const FString& SlotName, ETricitySaveKind Kind, FText& OutMessage);
	bool QuickSave(FText& OutMessage);
	/** Writes the next autosave slot (rotating). */
	bool AutoSave(const FString& Reason, FText& OutMessage);

	// Slots
	/** Every slot file with a readable header, newest first. */
	TArray<FTricitySlotInfo> ListSlots() const;
	bool FindLatestSlot(FTricitySlotInfo& Out) const;
	bool HasAnySave() const;
	bool GetSlotInfo(const FString& SlotName, FTricitySlotInfo& Out) const;
	bool DeleteSlot(const FString& SlotName);
	FString GetSaveDirectory() const;
	int32 GetManualSlotCount() const;

	// Loading
	bool LoadSlot(const FString& SlotName, FText& OutMessage);
	bool QuickLoad(FText& OutMessage);
	bool StartNewGame(const FTricityNewGameRequest& Request, FText& OutMessage);
	/** Payload waiting for the next world. Peek only; UTricityRestoreSubsystem takes it. */
	const UTricityGameSave* GetPendingPayload() const { return PendingPayload; }
	/** Hands the pending payload to a world that was opened for it (?TricityRestore=1 and the same map). */
	UTricityGameSave* TakePendingPayload(const UWorld& World);
	void SetTravelHandler(FTricityTravelHandler Handler) { TravelHandler = Handler; }

	// Session
	bool IsSessionActive() const { return bSessionActive; }
	ETricityPlayMode GetPlayMode() const { return PlayMode; }
	double GetPlayTimeSeconds() const { return PlayTimeSeconds; }
	/** Called by the restore subsystem when a payload has been applied. */
	void NotifyRestoreFinished(bool bOk, const UTricityGameSave& Payload);

	FTricitySaveFinished OnSaveFinished;
	FTricityRestoreFinished OnRestoreFinished;

	// File format (static so tests can use a scratch folder)
	static bool SerializePayload(UTricityGameSave& Save, TArray<uint8>& OutBytes);
	static UTricityGameSave* DeserializePayload(const TArray<uint8>& Bytes, FString& OutProblem);
	static bool WriteSlotFileAtomic(const FString& Directory, const FString& SlotName, const TArray<uint8>& Bytes, FString& OutProblem);
	static UTricityGameSave* ReadSlotFile(const FString& Directory, const FString& SlotName, bool& bOutFromBackup, FString& OutProblem);

private:
	UTricityGameSave* CapturePayload(ETricitySaveKind Kind, const FString& SlotName, FText& OutReason);
	bool TravelToPayload(UTricityGameSave* Payload, const FString& DisplayName, FText& OutMessage);
	void RegisterConsoleCommands();
	void UnregisterConsoleCommands();
	void InvalidateSlotCache(const FString& SlotName) const;

	struct FCachedSlot
	{
		FDateTime FileTime;
		int64 FileSize = -1;
		FTricitySlotInfo Info;
	};

	UPROPERTY(Transient)
	TObjectPtr<UTricityGameSave> PendingPayload;

	TArray<TWeakPtr<ITricitySaveProvider>> Providers;
	FTricityTravelHandler TravelHandler;
	TArray<IConsoleObject*> ConsoleCommands;
	mutable TMap<FString, FCachedSlot> SlotCache;
	ETricityPlayMode PlayMode = ETricityPlayMode::FreeRoam;
	double PlayTimeSeconds = 0.0;
	double SecondsSinceSave = 0.0;
	bool bSessionActive = false;
};
