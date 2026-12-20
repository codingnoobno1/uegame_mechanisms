// Plays comic books full screen. While a comic is open it takes every key and button (the console key excepted),
// keeps the world veiled and the player frozen, and reports whether the player read it to the end or skipped.
//
// Console: tricity.comic.play <id> | tricity.comic.list

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TricityComicTypes.h"
#include "TricityComicSubsystem.generated.h"

class IConsoleObject;
class IInputProcessor;
class STricityComicViewer;
class UGameViewportClient;

DECLARE_DELEGATE_OneParam(FTricityComicDone, bool /*bSkipped*/);
DECLARE_MULTICAST_DELEGATE_TwoParams(FTricityComicFinished, FName /*ComicId*/, bool /*bSkipped*/);

UCLASS()
class TRICITYSTORY_API UTricityComicSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UTricityComicSubsystem* Get(const UObject* WorldContextObject);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Loads Comics/<id>/comic.json and opens it. OnDone runs when it closes. */
	bool Play(FName ComicId, FTricityComicDone OnDone, FString* OutError = nullptr);
	bool PlayBook(const TSharedRef<const FTricityComicBook>& Book, FTricityComicDone OnDone);
	/** Closes the open comic at once; it counts as skipped. */
	void Stop();
	bool IsPlaying() const { return Viewer.IsValid(); }
	FName GetPlayingComicId() const { return PlayingId; }

	FTricityComicFinished OnComicFinished;

private:
	void HandleViewerClosed(bool bSkipped);
	void Teardown(bool bSkipped);
	void HandlePreLoadMap(const FString& MapName);
	void RegisterConsoleCommands();

	TSharedPtr<STricityComicViewer> Viewer;
	TSharedPtr<IInputProcessor> Input;
	TWeakObjectPtr<UGameViewportClient> Viewport;
	TWeakObjectPtr<UWorld> HoldWorld;
	FTricityComicDone PendingDone;
	FName PlayingId;
	FDelegateHandle PreLoadMapHandle;
	TArray<IConsoleObject*> ConsoleCommands;
};
