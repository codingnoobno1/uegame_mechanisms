#include "TricityStorySubsystem.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "TricityComicSubsystem.h"
#include "TricityComicTypes.h"
#include "TricityGameSave.h"
#include "TricityMapDataSubsystem.h"
#include "TricityNotice.h"
#include "TricityRestoreSubsystem.h"
#include "TricitySaveProvider.h"
#include "TricitySaveSubsystem.h"

#define LOCTEXT_NAMESPACE "TricityStory"

namespace TricityStoryPrivate
{
	const FName SectionId(TEXT("story"));
	const FName OverlayId(TEXT("STORY_DESTINATIONS"));
	constexpr float ObjectivePollSeconds = 0.25f;
	/** Gives up waiting for a pawn and a clear screen after this long; the objective still shows. */
	constexpr float ObjectiveTimeoutSeconds = 45.f;
	/** The road graph can be a frame behind a fresh pawn; route attempts are spread over a few polls. */
	constexpr int32 ObjectiveRouteAttempts = 8;

	TArray<TSharedPtr<FJsonValue>> ToJson(const TSet<FName>& Names)
	{
		TArray<FName> Sorted = Names.Array();
		Sorted.Sort(FNameLexicalLess());
		TArray<TSharedPtr<FJsonValue>> Out;
		for (const FName& Name : Sorted)
		{
			Out.Add(MakeShared<FJsonValueString>(Name.ToString()));
		}
		return Out;
	}

	void FromJson(const FJsonObject& Section, const TCHAR* Field, TSet<FName>& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (!Section.TryGetArrayField(Field, Values))
		{
			return;
		}
		for (const TSharedPtr<FJsonValue>& Value : *Values)
		{
			FString Name;
			if (Value.IsValid() && Value->TryGetString(Name) && !Name.IsEmpty())
			{
				Out.Add(FName(*Name));
			}
		}
	}

	FString Join(const TSet<FName>& Names)
	{
		TArray<FString> Strings;
		for (const FName& Name : Names)
		{
			Strings.Add(Name.ToString());
		}
		Strings.Sort();
		return Strings.Num() ? FString::Join(Strings, TEXT(", ")) : FString(TEXT("-"));
	}

	APawn* GetPlayerPawn(const UGameInstance* GameInstance)
	{
		UWorld* World = GameInstance ? GameInstance->GetWorld() : nullptr;
		const APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
		return Controller ? Controller->GetPawn() : nullptr;
	}
}

class FTricityStorySaveProvider final : public ITricitySaveProvider
{
public:
	explicit FTricityStorySaveProvider(UTricityStorySubsystem& InOwner)
		: Owner(&InOwner)
	{
	}

	virtual FName GetSectionId() const override { return TricityStoryPrivate::SectionId; }
	virtual ETricityRestorePhase GetRestorePhase() const override { return ETricityRestorePhase::Environment; }
	virtual int32 GetRestoreOrder() const override { return -100; }

	virtual bool CanSave(FText& OutReason) const override
	{
		const UTricityStorySubsystem* Story = Owner.Get();
		const UGameInstance* GameInstance = Story ? Story->GetGameInstance() : nullptr;
		const UTricityComicSubsystem* Comics = GameInstance ? GameInstance->GetSubsystem<UTricityComicSubsystem>() : nullptr;
		if (Comics && Comics->IsPlaying())
		{
			OutReason = LOCTEXT("ComicOpen", "Finish the comic first.");
			return false;
		}
		return true;
	}

	virtual bool CaptureSection(FJsonObject& OutSection, FTricitySaveHeader& InOutHeader) override
	{
		using namespace TricityStoryPrivate;
		const UTricityStorySubsystem* Story = Owner.Get();
		if (!Story || !Story->bStoryActive)
		{
			return false;
		}
		OutSection.SetStringField(TEXT("chapter"), Story->ChapterId.ToString());
		OutSection.SetArrayField(TEXT("flags"), ToJson(Story->Flags));
		OutSection.SetArrayField(TEXT("seen_comics"), ToJson(Story->SeenComics));
		OutSection.SetArrayField(TEXT("completed_chapters"), ToJson(Story->CompletedChapters));
		InOutHeader.ChapterId = Story->ChapterId.ToString();
		if (const FTricityStoryChapter* Chapter = Story->GetCurrentChapter())
		{
			InOutHeader.ChapterTitle = Chapter->Title.ToString();
		}
		return true;
	}

	virtual void BeginRestore(const FTricityRestoreContext& Context, const TSharedPtr<FJsonObject>& Section) override
	{
		using namespace TricityStoryPrivate;
		UTricityStorySubsystem* Story = Owner.Get();
		if (!Story)
		{
			return;
		}
		Story->ResetState();
		if (Context.NewGame)
		{
			if (Context.NewGame->PlayMode != ETricityPlayMode::Story)
			{
				return;
			}
			Story->bStoryActive = true;
			Story->ChapterId = FName(*Context.NewGame->ChapterId);
			if (Story->ChapterId.IsNone())
			{
				const FTricityStoryChapter* First = Story->Definition.GetFirstPlayableChapter();
				Story->ChapterId = First ? First->Id : NAME_None;
			}
			if (!Context.NewGame->IntroComicId.IsEmpty())
			{
				Story->PlayIntroComic(FName(*Context.NewGame->IntroComicId));
			}
			return;
		}
		const bool bStorySave = Context.Save && Context.Save->Header.PlayMode == ETricityPlayMode::Story;
		if (!Section.IsValid())
		{
			if (bStorySave)
			{
				// Damaged or hand-edited: keep the session in story mode at the chapter the header names.
				UE_LOG(LogTricityStory, Warning, TEXT("[TricityStory] story save without a story section; resuming chapter %s"), *Context.Save->Header.ChapterId);
				Story->bStoryActive = true;
				Story->ChapterId = FName(*Context.Save->Header.ChapterId);
			}
			return;
		}
		FString Chapter;
		Section->TryGetStringField(TEXT("chapter"), Chapter);
		Story->bStoryActive = true;
		Story->ChapterId = FName(*Chapter);
		FromJson(*Section, TEXT("flags"), Story->Flags);
		FromJson(*Section, TEXT("seen_comics"), Story->SeenComics);
		FromJson(*Section, TEXT("completed_chapters"), Story->CompletedChapters);
		if (!Story->Definition.FindChapter(Story->ChapterId))
		{
			UE_LOG(LogTricityStory, Warning, TEXT("[TricityStory] saved chapter %s isn't in the story data any more"), *Chapter);
		}
	}

private:
	TWeakObjectPtr<UTricityStorySubsystem> Owner;
};

UTricityStorySubsystem* UTricityStorySubsystem::Get(const UObject* WorldContextObject)
{
	const UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UTricityStorySubsystem>() : nullptr;
}

void UTricityStorySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	UTricitySaveSubsystem* Saves = Collection.InitializeDependency<UTricitySaveSubsystem>();
	Collection.InitializeDependency<UTricityComicSubsystem>();
	Collection.InitializeDependency<UTricityMapDataSubsystem>();

	TArray<FString> Problems;
	const bool bLoaded = TricityStoryData::LoadDefinition(Definition, Problems);
	for (const FString& Problem : Problems)
	{
		UE_LOG(LogTricityStory, Warning, TEXT("[TricityStory] story_v1.json: %s"), *Problem);
	}
	if (bLoaded)
	{
		UE_LOG(LogTricityStory, Display, TEXT("[TricityStory] \"%s\": %d chapters, %d destinations"),
			*Definition.Title, Definition.Chapters.Num(), Definition.Destinations.Num());
	}
	else
	{
		Definition = FTricityStoryDefinition();
	}

	RegisterDestinations();
	if (Saves)
	{
		Provider = MakeShared<FTricityStorySaveProvider>(*this);
		Saves->RegisterProvider(Provider.ToSharedRef());
		RestoreFinishedHandle = Saves->OnRestoreFinished.AddUObject(this, &UTricityStorySubsystem::HandleRestoreFinished);
	}
	RegisterConsoleCommands();
}

void UTricityStorySubsystem::Deinitialize()
{
	if (ObjectiveTicker.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(ObjectiveTicker);
		ObjectiveTicker.Reset();
	}
	if (const UGameInstance* GameInstance = GetGameInstance())
	{
		if (UTricitySaveSubsystem* Saves = GameInstance->GetSubsystem<UTricitySaveSubsystem>())
		{
			Saves->UnregisterProvider(Provider.Get());
			Saves->OnRestoreFinished.Remove(RestoreFinishedHandle);
		}
		if (UTricityMapDataSubsystem* Map = GameInstance->GetSubsystem<UTricityMapDataSubsystem>())
		{
			Map->UnregisterCorridorOverlay(TricityStoryPrivate::OverlayId);
		}
	}
	Provider.Reset();
	for (IConsoleObject* Command : ConsoleCommands)
	{
		IConsoleManager::Get().UnregisterConsoleObject(Command);
	}
	ConsoleCommands.Reset();
	Super::Deinitialize();
}

bool UTricityStorySubsystem::MakeNewGameRequest(FName InChapterId, FTricityNewGameRequest& OutRequest) const
{
	return TricityStoryData::MakeNewGameRequest(Definition, InChapterId, OutRequest);
}

const FTricityStoryChapter* UTricityStorySubsystem::GetCurrentChapter() const
{
	return Definition.FindChapter(ChapterId);
}

void UTricityStorySubsystem::SetFlag(FName Flag, bool bSet)
{
	if (bSet)
	{
		Flags.Add(Flag);
	}
	else
	{
		Flags.Remove(Flag);
	}
}

void UTricityStorySubsystem::ResetState()
{
	bStoryActive = false;
	ChapterId = NAME_None;
	Flags.Reset();
	SeenComics.Reset();
	CompletedChapters.Reset();
	if (ObjectiveTicker.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(ObjectiveTicker);
		ObjectiveTicker.Reset();
	}
}

void UTricityStorySubsystem::PlayIntroComic(FName ComicId)
{
	UTricityComicSubsystem* Comics = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTricityComicSubsystem>() : nullptr;
	FString Error;
	TWeakObjectPtr<UTricityStorySubsystem> WeakThis(this);
	const bool bPlaying = Comics && Comics->Play(ComicId, FTricityComicDone::CreateLambda([WeakThis, ComicId](bool bSkipped)
	{
		if (UTricityStorySubsystem* Story = WeakThis.Get())
		{
			Story->SeenComics.Add(ComicId);
		}
	}), &Error);
	if (!bPlaying)
	{
		UE_LOG(LogTricityStory, Warning, TEXT("[TricityStory] intro comic %s didn't start: %s"), *ComicId.ToString(), Error.IsEmpty() ? TEXT("no game viewport") : *Error);
	}
}

void UTricityStorySubsystem::HandleRestoreFinished(bool bOk, const UTricityGameSave* Payload)
{
	if (bStoryActive)
	{
		ShowCurrentObjective();
	}
}

void UTricityStorySubsystem::ShowCurrentObjective()
{
	const FTricityStoryChapter* Chapter = GetCurrentChapter();
	if (!Chapter || (Chapter->ObjectiveText.IsEmpty() && Chapter->ObjectiveDestination.IsNone()))
	{
		return;
	}
	ObjectiveWaitSeconds = 0.f;
	ObjectiveRouteAttempts = 0;
	if (!ObjectiveTicker.IsValid())
	{
		ObjectiveTicker = FTSTicker::GetCoreTicker().AddTicker(
			FTickerDelegate::CreateUObject(this, &UTricityStorySubsystem::TickObjective), TricityStoryPrivate::ObjectivePollSeconds);
	}
}

bool UTricityStorySubsystem::TickObjective(float DeltaSeconds)
{
	using namespace TricityStoryPrivate;
	const FTricityStoryChapter* Chapter = GetCurrentChapter();
	const UGameInstance* GameInstance = GetGameInstance();
	if (!Chapter || !GameInstance)
	{
		ObjectiveTicker.Reset();
		return false;
	}
	ObjectiveWaitSeconds += DeltaSeconds;
	const bool bTimedOut = ObjectiveWaitSeconds >= ObjectiveTimeoutSeconds;

	APawn* Pawn = GetPlayerPawn(GameInstance);
	const UTricityComicSubsystem* Comics = GameInstance->GetSubsystem<UTricityComicSubsystem>();
	const UWorld* World = GameInstance->GetWorld();
	const UTricityRestoreSubsystem* Restore = World ? World->GetSubsystem<UTricityRestoreSubsystem>() : nullptr;
	const bool bScreenCovered = (Comics && Comics->IsPlaying()) || (Restore && (Restore->IsRestoring() || Restore->IsVeilOpaque()));
	if ((!Pawn || bScreenCovered) && !bTimedOut)
	{
		return true;
	}

	bool bRouted = false;
	if (!Chapter->ObjectiveDestination.IsNone() && Pawn)
	{
		if (UTricityMapDataSubsystem* Map = GameInstance->GetSubsystem<UTricityMapDataSubsystem>())
		{
			bRouted = Map->SelectDestinationById(Chapter->ObjectiveDestination, Pawn->GetActorLocation(), ETricityNavMode::Vehicle);
		}
		if (!bRouted && ++ObjectiveRouteAttempts < TricityStoryPrivate::ObjectiveRouteAttempts && !bTimedOut)
		{
			return true;
		}
	}

	FText Body = Chapter->ObjectiveText;
	if (!Chapter->ObjectiveDestination.IsNone() && !bRouted)
	{
		Body = FText::Format(LOCTEXT("ObjectiveNoRoute", "{0}\n(The GPS couldn't find a road route from here.)"), Body);
	}
	TricityNotice::Show(FText::Format(LOCTEXT("ObjectiveTitle", "Objective · {0}"), Chapter->Title), Body, TricityNotice::EKind::Story, 7.f);
	UE_LOG(LogTricityStory, Display, TEXT("[TricityStory] objective for %s: %s (GPS %s)"), *Chapter->Id.ToString(), *Chapter->ObjectiveText.ToString(),
		Chapter->ObjectiveDestination.IsNone() ? TEXT("not used") : (bRouted ? TEXT("routed") : TEXT("no route")));
	ObjectiveTicker.Reset();
	return false;
}

void UTricityStorySubsystem::RegisterDestinations()
{
	UTricityMapDataSubsystem* Map = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTricityMapDataSubsystem>() : nullptr;
	if (!Map || Definition.Destinations.Num() == 0)
	{
		return;
	}
	FTricityCorridorGraphOverlay Overlay;
	Overlay.OverlayId = TricityStoryPrivate::OverlayId;
	Overlay.DisplayName = TEXT("Story destinations");
	for (const FTricityStoryDestination& Source : Definition.Destinations)
	{
		FTricityDestinationInfo& Destination = Overlay.Destinations.AddDefaulted_GetRef();
		Destination.DestId = Source.Id;
		Destination.DisplayName = Source.DisplayName;
		Destination.Category = Source.Category;
		Destination.PositionEnuM = Source.PositionEnuM;
		Destination.ParkingBaysEnuM = Source.ParkingBaysEnuM;
		Destination.ApproachHint = Source.ApproachHint;
	}
	Map->RegisterCorridorOverlay(Overlay);
}

void UTricityStorySubsystem::RegisterConsoleCommands()
{
	if (IConsoleManager::Get().FindConsoleObject(TEXT("tricity.story.status")))
	{
		return;
	}
	TWeakObjectPtr<UTricityStorySubsystem> WeakThis(this);
	ConsoleCommands.Add(IConsoleManager::Get().RegisterConsoleCommand(TEXT("tricity.story.status"),
		TEXT("Logs the story chapter, flags and comics seen."),
		FConsoleCommandDelegate::CreateLambda([WeakThis]()
		{
			using namespace TricityStoryPrivate;
			const UTricityStorySubsystem* Story = WeakThis.Get();
			if (!Story)
			{
				return;
			}
			UE_LOG(LogTricityStory, Display, TEXT("[TricityStory] %s; chapter %s; flags %s; comics seen %s; completed %s"),
				Story->bStoryActive ? TEXT("story mode") : TEXT("not in story mode"), *Story->ChapterId.ToString(),
				*Join(Story->Flags), *Join(Story->SeenComics), *Join(Story->CompletedChapters));
			for (const FTricityStoryChapter& Chapter : Story->Definition.Chapters)
			{
				UE_LOG(LogTricityStory, Display, TEXT("[TricityStory]   %-18s %-7s %s"), *Chapter.Id.ToString(),
					Chapter.bPlayable ? TEXT("ready") : TEXT("soon"), *Chapter.Title.ToString());
			}
		}), ECVF_Default));
	ConsoleCommands.Add(IConsoleManager::Get().RegisterConsoleCommand(TEXT("tricity.story.objective"),
		TEXT("Shows the current story objective again and re-routes the GPS."),
		FConsoleCommandDelegate::CreateLambda([WeakThis]()
		{
			if (UTricityStorySubsystem* Story = WeakThis.Get())
			{
				Story->ShowCurrentObjective();
			}
		}), ECVF_Default));
	ConsoleCommands.Add(IConsoleManager::Get().RegisterConsoleCommand(TEXT("tricity.story.newgame"),
		TEXT("tricity.story.newgame [chapter]: starts story mode at a chapter (default: the first playable one)."),
		FConsoleCommandWithArgsDelegate::CreateLambda([WeakThis](const TArray<FString>& Args)
		{
			UTricityStorySubsystem* Story = WeakThis.Get();
			UTricitySaveSubsystem* Saves = Story && Story->GetGameInstance() ? Story->GetGameInstance()->GetSubsystem<UTricitySaveSubsystem>() : nullptr;
			if (!Saves)
			{
				return;
			}
			FTricityNewGameRequest Request;
			const FName Chapter = Args.Num() > 0 ? FName(*Args[0]) : NAME_None;
			if (!Story->MakeNewGameRequest(Chapter, Request))
			{
				UE_LOG(LogTricityStory, Warning, TEXT("[TricityStory] chapter %s isn't playable yet"), Args.Num() > 0 ? *Args[0] : TEXT("(first)"));
				return;
			}
			FText Message;
			Saves->StartNewGame(Request, Message);
			UE_LOG(LogTricityStory, Display, TEXT("[TricityStory] %s"), *Message.ToString());
		}), ECVF_Default));
}

#undef LOCTEXT_NAMESPACE
