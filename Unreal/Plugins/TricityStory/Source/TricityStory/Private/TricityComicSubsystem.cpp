#include "TricityComicSubsystem.h"

#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/InputSettings.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "STricityComicViewer.h"
#include "TricityRestoreSubsystem.h"
#include "UObject/UObjectGlobals.h"

namespace TricityComicInput
{
	const FName VeilHold(TEXT("comic"));
	/** Above the start menu (1000), below the loading screen (1150). */
	constexpr int32 ComicZOrder = 1100;

	enum class EAction : uint8
	{
		None,
		Next,
		Back,
		Mode,
		Auto,
		Skip
	};

	EAction ActionFor(const FKey& Key)
	{
		if (Key == EKeys::SpaceBar || Key == EKeys::Enter || Key == EKeys::Right || Key == EKeys::D || Key == EKeys::E
			|| Key == EKeys::Gamepad_FaceButton_Bottom || Key == EKeys::Gamepad_RightShoulder || Key == EKeys::Gamepad_DPad_Right || Key == EKeys::Gamepad_RightTrigger)
		{
			return EAction::Next;
		}
		if (Key == EKeys::BackSpace || Key == EKeys::Left || Key == EKeys::A || Key == EKeys::Q
			|| Key == EKeys::Gamepad_LeftShoulder || Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_LeftTrigger)
		{
			return EAction::Back;
		}
		if (Key == EKeys::F || Key == EKeys::Tab || Key == EKeys::Gamepad_FaceButton_Top)
		{
			return EAction::Mode;
		}
		if (Key == EKeys::X || Key == EKeys::Gamepad_FaceButton_Left)
		{
			return EAction::Auto;
		}
		if (Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right || Key == EKeys::Gamepad_Special_Right)
		{
			return EAction::Skip;
		}
		return EAction::None;
	}

	bool IsConsoleKey(const FKey& Key)
	{
		const UInputSettings* Settings = GetDefault<UInputSettings>();
		return Settings && Settings->ConsoleKeys.Contains(Key);
	}

	/** Registered in front of every other processor while a comic is open, so the game and the menu see nothing. */
	class FProcessor : public IInputProcessor
	{
	public:
		explicit FProcessor(const TSharedRef<STricityComicViewer>& InViewer) : Viewer(InViewer) {}

		virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}

		virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& Event) override
		{
			const TSharedPtr<STricityComicViewer> Pinned = Viewer.Pin();
			if (!Pinned.IsValid() || IsConsoleKey(Event.GetKey()))
			{
				return false;
			}
			Pinned->SetUsingGamepad(Event.GetKey().IsGamepadKey());
			if (Event.IsRepeat())
			{
				return true;
			}
			switch (ActionFor(Event.GetKey()))
			{
			case EAction::Next: Pinned->Next(); break;
			case EAction::Back: Pinned->Back(); break;
			case EAction::Mode: Pinned->ToggleReadingMode(); break;
			case EAction::Auto: Pinned->ToggleAutoplay(); break;
			case EAction::Skip: Pinned->SetSkipHeld(true); break;
			default: break;
			}
			return true;
		}

		virtual bool HandleKeyUpEvent(FSlateApplication& SlateApp, const FKeyEvent& Event) override
		{
			const TSharedPtr<STricityComicViewer> Pinned = Viewer.Pin();
			if (!Pinned.IsValid() || IsConsoleKey(Event.GetKey()))
			{
				return false;
			}
			if (ActionFor(Event.GetKey()) == EAction::Skip)
			{
				Pinned->SetSkipHeld(false);
			}
			return true;
		}

		virtual bool HandleAnalogInputEvent(FSlateApplication& SlateApp, const FAnalogInputEvent& Event) override
		{
			return Viewer.IsValid();
		}

		virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& Event) override
		{
			const TSharedPtr<STricityComicViewer> Pinned = Viewer.Pin();
			if (!Pinned.IsValid())
			{
				return false;
			}
			Pinned->SetUsingGamepad(false);
			if (Event.GetEffectingButton() == EKeys::LeftMouseButton)
			{
				Pinned->Next();
			}
			else if (Event.GetEffectingButton() == EKeys::RightMouseButton)
			{
				Pinned->Back();
			}
			return true;
		}

		virtual bool HandleMouseButtonUpEvent(FSlateApplication& SlateApp, const FPointerEvent& Event) override
		{
			return Viewer.IsValid();
		}

		virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication& SlateApp, const FPointerEvent& Event) override
		{
			return HandleMouseButtonDownEvent(SlateApp, Event);
		}

		virtual bool HandleMouseWheelOrGestureEvent(FSlateApplication& SlateApp, const FPointerEvent& Event, const FPointerEvent* GestureEvent) override
		{
			const TSharedPtr<STricityComicViewer> Pinned = Viewer.Pin();
			if (!Pinned.IsValid())
			{
				return false;
			}
			if (Event.GetWheelDelta() < 0.f)
			{
				Pinned->Next();
			}
			else if (Event.GetWheelDelta() > 0.f)
			{
				Pinned->Back();
			}
			return true;
		}

		virtual const TCHAR* GetDebugName() const override { return TEXT("TricityComicInput"); }

	private:
		TWeakPtr<STricityComicViewer> Viewer;
	};
}

UTricityComicSubsystem* UTricityComicSubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UTricityComicSubsystem>() : nullptr;
}

void UTricityComicSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	PreLoadMapHandle = FCoreUObjectDelegates::PreLoadMap.AddUObject(this, &UTricityComicSubsystem::HandlePreLoadMap);
	RegisterConsoleCommands();
}

void UTricityComicSubsystem::Deinitialize()
{
	FCoreUObjectDelegates::PreLoadMap.Remove(PreLoadMapHandle);
	for (IConsoleObject* Command : ConsoleCommands)
	{
		IConsoleManager::Get().UnregisterConsoleObject(Command);
	}
	ConsoleCommands.Reset();
	Teardown(true);
	Super::Deinitialize();
}

bool UTricityComicSubsystem::Play(FName ComicId, FTricityComicDone OnDone, FString* OutError)
{
	const TSharedRef<FTricityComicBook> Book = MakeShared<FTricityComicBook>();
	TArray<FString> Problems;
	const bool bLoaded = TricityComics::LoadBook(ComicId, *Book, Problems);
	for (const FString& Problem : Problems)
	{
		UE_LOG(LogTricityStory, Warning, TEXT("[TricityComic] %s: %s"), *ComicId.ToString(), *Problem);
	}
	if (!bLoaded)
	{
		if (OutError)
		{
			*OutError = FString::Join(Problems, TEXT("; "));
		}
		return false;
	}
	return PlayBook(Book, MoveTemp(OnDone));
}

bool UTricityComicSubsystem::PlayBook(const TSharedRef<const FTricityComicBook>& Book, FTricityComicDone OnDone)
{
	UGameViewportClient* GameViewport = GEngine ? GEngine->GameViewport : nullptr;
	if (!GameViewport || !FSlateApplication::IsInitialized() || IsRunningDedicatedServer() || Book->Pages.Num() == 0)
	{
		return false;
	}
	Teardown(true);

	PlayingId = Book->Id;
	PendingDone = MoveTemp(OnDone);
	Viewer = SNew(STricityComicViewer)
		.Book(Book)
		.OnClosed_UObject(this, &UTricityComicSubsystem::HandleViewerClosed);
	Viewport = GameViewport;
	GameViewport->AddViewportWidgetContent(Viewer.ToSharedRef(), TricityComicInput::ComicZOrder);
	Input = MakeShared<TricityComicInput::FProcessor>(Viewer.ToSharedRef());
	FSlateApplication::Get().RegisterInputPreProcessor(Input, 0);

	if (UWorld* World = GetGameInstance()->GetWorld())
	{
		if (UTricityRestoreSubsystem* Restore = World->GetSubsystem<UTricityRestoreSubsystem>())
		{
			Restore->AddVeilHold(TricityComicInput::VeilHold, FText::GetEmpty(), 0.3f);
			HoldWorld = World;
		}
	}
	UE_LOG(LogTricityStory, Display, TEXT("[TricityComic] playing %s: %d pages, %d panels, %d texts"),
		*PlayingId.ToString(), Book->Pages.Num(), Book->CountPanels(), Book->CountTexts());
	return true;
}

void UTricityComicSubsystem::Stop()
{
	Teardown(true);
}

void UTricityComicSubsystem::HandleViewerClosed(bool bSkipped)
{
	// the viewer calls this from its own Tick; take it down on the next frame instead of inside that call
	const TWeakObjectPtr<UTricityComicSubsystem> WeakThis(this);
	const TWeakPtr<STricityComicViewer> Closing = Viewer;
	FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([WeakThis, Closing, bSkipped](float)
	{
		UTricityComicSubsystem* Self = WeakThis.Get();
		if (Self && Self->Viewer.IsValid() && Self->Viewer == Closing.Pin())
		{
			Self->Teardown(bSkipped);
		}
		return false;
	}));
}

void UTricityComicSubsystem::Teardown(bool bSkipped)
{
	if (!Viewer.IsValid())
	{
		return;
	}
	if (Input.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(Input);
	}
	Input.Reset();
	if (UGameViewportClient* GameViewport = Viewport.Get())
	{
		GameViewport->RemoveViewportWidgetContent(Viewer.ToSharedRef());
	}
	Viewer.Reset();
	Viewport.Reset();
	if (UWorld* World = HoldWorld.Get())
	{
		if (UTricityRestoreSubsystem* Restore = World->GetSubsystem<UTricityRestoreSubsystem>())
		{
			Restore->RemoveVeilHold(TricityComicInput::VeilHold);
		}
	}
	HoldWorld.Reset();

	const FName ComicId = PlayingId;
	PlayingId = NAME_None;
	FTricityComicDone Done = MoveTemp(PendingDone);
	PendingDone.Unbind();
	UE_LOG(LogTricityStory, Display, TEXT("[TricityComic] %s %s"), *ComicId.ToString(), bSkipped ? TEXT("skipped") : TEXT("read to the end"));
	Done.ExecuteIfBound(bSkipped);
	OnComicFinished.Broadcast(ComicId, bSkipped);
}

void UTricityComicSubsystem::HandlePreLoadMap(const FString& MapName)
{
	Teardown(true);
}

void UTricityComicSubsystem::RegisterConsoleCommands()
{
	IConsoleManager& Console = IConsoleManager::Get();
	if (Console.FindConsoleObject(TEXT("tricity.comic.play")))
	{
		return;   // another game instance (PIE) owns them
	}
	const TWeakObjectPtr<UTricityComicSubsystem> WeakThis(this);
	ConsoleCommands.Add(Console.RegisterConsoleCommand(TEXT("tricity.comic.play"), TEXT("tricity.comic.play <id>: open a comic from Content/Tricity_UT/Data/Story/Comics"),
		FConsoleCommandWithArgsDelegate::CreateLambda([WeakThis](const TArray<FString>& Args)
		{
			UTricityComicSubsystem* Self = WeakThis.Get();
			if (!Self || Args.Num() == 0)
			{
				UE_LOG(LogTricityStory, Display, TEXT("[TricityComic] usage: tricity.comic.play <id>"));
				return;
			}
			FString Error;
			if (!Self->Play(FName(*Args[0]), FTricityComicDone(), &Error))
			{
				UE_LOG(LogTricityStory, Warning, TEXT("[TricityComic] can't play %s: %s"), *Args[0], Error.IsEmpty() ? TEXT("no game viewport") : *Error);
			}
		}), ECVF_Default));
	ConsoleCommands.Add(Console.RegisterConsoleCommand(TEXT("tricity.comic.list"), TEXT("List the comics and check them for problems"),
		FConsoleCommandDelegate::CreateLambda([]()
		{
			for (const FName Id : TricityComics::ListBooks())
			{
				FTricityComicBook Book;
				TArray<FString> Problems;
				const bool bOk = TricityComics::LoadBook(Id, Book, Problems);
				UE_LOG(LogTricityStory, Display, TEXT("[TricityComic] %s \"%s\": %s, %d pages, %d panels, %d texts, %d problem(s)"), *Id.ToString(),
					*Book.Title.ToString(), bOk ? TEXT("ok") : TEXT("BROKEN"), Book.Pages.Num(), Book.CountPanels(), Book.CountTexts(), Problems.Num());
				for (const FString& Problem : Problems)
				{
					UE_LOG(LogTricityStory, Display, TEXT("[TricityComic]     %s"), *Problem);
				}
			}
		}), ECVF_Default));
}
