// Story mode state: which chapter is being played, story flags and the comics already seen. Saved as section
// "story" of every story-mode save. A new story game plays the chapter's intro comic while the world loads behind
// it, then shows the chapter objective and points the GPS at its destination.
//
// Console: tricity.story.status | tricity.story.objective | tricity.story.newgame [chapter]

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TricitySaveTypes.h"
#include "TricityStoryTypes.h"
#include "TricityStorySubsystem.generated.h"

class FTricityStorySaveProvider;
class IConsoleObject;
class UTricityGameSave;

UCLASS()
class TRICITYSTORY_API UTricityStorySubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UTricityStorySubsystem* Get(const UObject* WorldContextObject);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	const FTricityStoryDefinition& GetDefinition() const { return Definition; }
	bool HasPlayableChapter() const { return Definition.GetFirstPlayableChapter() != nullptr; }
	/** Fills a New Game request that starts the chapter (the first playable one for None). False if it isn't playable. */
	bool MakeNewGameRequest(FName ChapterId, FTricityNewGameRequest& OutRequest) const;

	/** True while the session plays story mode. */
	bool IsStoryActive() const { return bStoryActive; }
	FName GetCurrentChapterId() const { return ChapterId; }
	const FTricityStoryChapter* GetCurrentChapter() const;
	bool HasFlag(FName Flag) const { return Flags.Contains(Flag); }
	void SetFlag(FName Flag, bool bSet);
	bool HasSeenComic(FName ComicId) const { return SeenComics.Contains(ComicId); }

	/** Shows the chapter objective and sets the GPS once the player has a pawn and nothing covers the screen. */
	void ShowCurrentObjective();

private:
	friend class FTricityStorySaveProvider;

	void ResetState();
	void PlayIntroComic(FName ComicId);
	void HandleRestoreFinished(bool bOk, const UTricityGameSave* Payload);
	bool TickObjective(float DeltaSeconds);
	void RegisterDestinations();
	void RegisterConsoleCommands();

	FTricityStoryDefinition Definition;
	bool bStoryActive = false;
	FName ChapterId;
	TSet<FName> Flags;
	TSet<FName> SeenComics;
	TSet<FName> CompletedChapters;

	float ObjectiveWaitSeconds = 0.f;
	int32 ObjectiveRouteAttempts = 0;
	TSharedPtr<FTricityStorySaveProvider> Provider;
	FTSTicker::FDelegateHandle ObjectiveTicker;
	FDelegateHandle RestoreFinishedHandle;
	TArray<IConsoleObject*> ConsoleCommands;
};
