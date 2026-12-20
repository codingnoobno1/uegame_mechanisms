#include "AmityStartMenu.h"

#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Styling/CoreStyle.h"
#include "TricityNotice.h"
#include "TricitySaveComposition.h"
#include "TricitySaveSubsystem.h"
#include "TricitySaveTypes.h"
#include "TricityStorySubsystem.h"
#include "Input/Reply.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "AmityStartMenuGame"

namespace AmityMenuGamePrivate
{
	// Matches AmityMenuStyle in AmityStartMenu.cpp (sRGB -> linear).
	FLinearColor Srgb(uint8 R, uint8 G, uint8 B, float A = 1.f)
	{
		FLinearColor C = FLinearColor::FromSRGBColor(FColor(R, G, B));
		C.A = A;
		return C;
	}
	const FLinearColor WarmIvory = Srgb(0xF2, 0xEB, 0xDD);
	const FLinearColor MutedIvory = Srgb(0xB8, 0xBE, 0xC8);
	const FLinearColor SunsetAmber = Srgb(0xE9, 0xAD, 0x62);
	const FLinearColor MutedTeal = Srgb(0x59, 0xB5, 0xAD);
	const FLinearColor SlateCard = Srgb(0x25, 0x2D, 0x3A, 0.86f);

	FString FormatHours(float Hours)
	{
		if (Hours < 0.f)
		{
			return TEXT("--:--");
		}
		const int32 Minutes = FMath::RoundToInt(FMath::Fmod(Hours, 24.f) * 60.f) % (24 * 60);
		return FString::Printf(TEXT("%02d:%02d"), Minutes / 60, Minutes % 60);
	}

	FString SummarizeSlot(const FTricitySlotInfo& Slot)
	{
		const FTricitySaveHeader& H = Slot.Header;
		const FString Mode = H.PlayMode == ETricityPlayMode::Story ? TEXT("Story") : TEXT("Free Roam");
		const FString Chapter = H.ChapterTitle.IsEmpty() ? H.ChapterId : H.ChapterTitle;
		FString Line = FString::Printf(TEXT("%s · %s · %s"), *Mode, *H.PlaceName, *FormatHours(H.TimeOfDayHours));
		if (!Chapter.IsEmpty())
		{
			Line += TEXT(" · ") + Chapter;
		}
		if (!H.WeatherName.IsEmpty())
		{
			Line += TEXT(" · ") + H.WeatherName;
		}
		return Line;
	}
}

TSharedRef<SWidget> UAmityStartMenu::BuildGameTab()
{
	using namespace AmityMenuGamePrivate;
	UWorld* World = GetWorld();
	UTricitySaveSubsystem* Saves = UTricitySaveSubsystem::Get(World);
	UTricitySaveCompositionSubsystem* Comp = World ? World->GetSubsystem<UTricitySaveCompositionSubsystem>() : nullptr;
	TWeakObjectPtr<UAmityStartMenu> WeakThis(this);

	TSharedRef<SVerticalBox> Root = SNew(SVerticalBox);

	Root->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 16.f)
	[
		SNew(STextBlock)
		.Font(FCoreStyle::GetDefaultFontStyle("Bold", 22))
		.ColorAndOpacity(FSlateColor(WarmIvory))
		.Text(LOCTEXT("GameTitle", "GAME"))
	];

	// ---- Continue
	FTricitySlotInfo Latest;
	const bool bHasSave = Saves && Saves->FindLatestSlot(Latest) && Latest.bValid;
	Root->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
	[
		BuildHeroActionButton(
			TEXT("CONTINUE"),
			bHasSave ? SummarizeSlot(Latest) : FString(TEXT("No save yet — start a New Game")),
			bHasSave,
			SunsetAmber,
			[WeakThis, bHasSave]()
			{
				UAmityStartMenu* Self = WeakThis.Get();
				UTricitySaveSubsystem* Live = Self ? UTricitySaveSubsystem::Get(Self->GetWorld()) : nullptr;
				if (!Self || !Live || !bHasSave)
				{
					return;
				}
				FTricitySlotInfo Slot;
				FText Message;
				if (Live->FindLatestSlot(Slot) && Live->LoadSlot(Slot.SlotName, Message))
				{
					Self->HideMenu();
					TricityNotice::Show(LOCTEXT("Loading", "Loading"), Message, TricityNotice::EKind::Info, 3.f);
				}
				else
				{
					TricityNotice::Show(LOCTEXT("LoadFail", "Couldn't load"), Message, TricityNotice::EKind::Warning, 4.f);
				}
			})
	];

	// ---- New Game: Story
	Root->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 6.f)
	[
		SNew(STextBlock)
		.Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
		.ColorAndOpacity(FSlateColor(SunsetAmber))
		.Text(LOCTEXT("NewGame", "NEW GAME"))
	];
	Root->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
	[
		BuildHeroActionButton(
			TEXT("STORY · PROLOGUE"),
			TEXT("Outside the PG, comic first, GPS to Marbella Grand"),
			true,
			MutedTeal,
			[WeakThis]()
			{
				UAmityStartMenu* Self = WeakThis.Get();
				UWorld* W = Self ? Self->GetWorld() : nullptr;
				UTricityStorySubsystem* S = W && W->GetGameInstance() ? W->GetGameInstance()->GetSubsystem<UTricityStorySubsystem>() : nullptr;
				UTricitySaveSubsystem* Live = UTricitySaveSubsystem::Get(W);
				FTricityNewGameRequest Request;
				FText Message;
				if (S && Live && S->MakeNewGameRequest(NAME_None, Request) && Live->StartNewGame(Request, Message))
				{
					Self->HideMenu();
					TricityNotice::Show(LOCTEXT("StartingStory", "Starting story"), Message, TricityNotice::EKind::Story, 3.f);
				}
				else
				{
					TricityNotice::Show(LOCTEXT("StoryFail", "Story isn't ready"), Message.IsEmpty() ? LOCTEXT("StoryFailBody", "No playable chapter.") : Message,
						TricityNotice::EKind::Warning, 4.f);
				}
			})
	];

	// ---- New Game: Free Roam starts
	if (Comp)
	{
		for (const FTricityStartPoint* Start : Comp->GetCatalog().GetFreeRoamStarts())
		{
			const FString StartId = Start->Id;
			const FString Title = FString::Printf(TEXT("FREE ROAM · %s"), *Start->DisplayName.ToString().ToUpper());
			Root->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
			[
				BuildHeroActionButton(
					Title,
					TEXT("Clear summer morning · change time/weather after you load"),
					false,
					SlateCard,
					[WeakThis, StartId]()
					{
						UAmityStartMenu* Self = WeakThis.Get();
						UWorld* W = Self ? Self->GetWorld() : nullptr;
						UTricitySaveCompositionSubsystem* C = W ? W->GetSubsystem<UTricitySaveCompositionSubsystem>() : nullptr;
						UTricitySaveSubsystem* Live = UTricitySaveSubsystem::Get(W);
						FTricityNewGameRequest Request;
						FText Message;
						if (C && Live && C->MakeFreeRoamRequest(StartId, 9.5f, TEXT("ClearSummerDay"), Request)
							&& Live->StartNewGame(Request, Message))
						{
							Self->HideMenu();
							TricityNotice::Show(LOCTEXT("StartingFree", "Starting free roam"), Message, TricityNotice::EKind::Success, 3.f);
						}
						else
						{
							TricityNotice::Show(LOCTEXT("FreeFail", "Couldn't start"), Message, TricityNotice::EKind::Warning, 4.f);
						}
					})
			];
		}
	}

	// ---- Load list
	Root->AddSlot().AutoHeight().Padding(0.f, 16.f, 0.f, 6.f)
	[
		SNew(STextBlock)
		.Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
		.ColorAndOpacity(FSlateColor(SunsetAmber))
		.Text(LOCTEXT("LoadGame", "LOAD GAME"))
	];

	TSharedRef<SVerticalBox> SlotList = SNew(SVerticalBox);
	const TArray<FTricitySlotInfo> Slots = Saves ? Saves->ListSlots() : TArray<FTricitySlotInfo>();
	if (Slots.Num() == 0)
	{
		SlotList->AddSlot().AutoHeight()
		[
			SNew(STextBlock)
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
			.ColorAndOpacity(FSlateColor(MutedIvory))
			.Text(LOCTEXT("NoSlots", "No saves yet."))
		];
	}
	for (const FTricitySlotInfo& Slot : Slots)
	{
		if (!Slot.bValid)
		{
			continue;
		}
		const FString SlotName = Slot.SlotName;
		const FString Title = FString::Printf(TEXT("%s%s"), *SlotName.ToUpper(), Slot.bFromBackup ? TEXT(" (backup)") : TEXT(""));
		SlotList->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				BuildHeroActionButton(
					Title,
					SummarizeSlot(Slot),
					false,
					SlateCard,
					[WeakThis, SlotName]()
					{
						UAmityStartMenu* Self = WeakThis.Get();
						UTricitySaveSubsystem* Live = Self ? UTricitySaveSubsystem::Get(Self->GetWorld()) : nullptr;
						FText Message;
						if (Live && Live->LoadSlot(SlotName, Message))
						{
							Self->HideMenu();
							TricityNotice::Show(LOCTEXT("LoadingSlot", "Loading"), Message, TricityNotice::EKind::Info, 3.f);
						}
						else
						{
							TricityNotice::Show(LOCTEXT("LoadSlotFail", "Couldn't load"), Message, TricityNotice::EKind::Warning, 4.f);
						}
					})
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
			[
				SNew(SButton)
				.ButtonColorAndOpacity(SlateCard)
				.ContentPadding(FMargin(10.f, 8.f))
				.OnClicked_Lambda([WeakThis, SlotName]()
				{
					UAmityStartMenu* Self = WeakThis.Get();
					UTricitySaveSubsystem* Live = Self ? UTricitySaveSubsystem::Get(Self->GetWorld()) : nullptr;
					if (Live && Live->DeleteSlot(SlotName))
					{
						TricityNotice::Show(LOCTEXT("Deleted", "Deleted"), FText::FromString(SlotName), TricityNotice::EKind::Warning, 2.5f);
						Self->RequestRebuildMenu();
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
					.ColorAndOpacity(FSlateColor(WarmIvory))
					.Text(LOCTEXT("Delete", "DELETE"))
				]
			]
		];
	}
	Root->AddSlot().AutoHeight().MaxHeight(280.f)
	[
		SNew(SScrollBox)
		+ SScrollBox::Slot()
		[
			SlotList
		]
	];

	// ---- Save (pause only / session active)
	const bool bCanOfferSave = Saves && Saves->IsSessionActive();
	FText SaveBlockReason;
	const bool bCanSave = bCanOfferSave && Saves->CanSaveNow(SaveBlockReason);
	Root->AddSlot().AutoHeight().Padding(0.f, 16.f, 0.f, 6.f)
	[
		SNew(STextBlock)
		.Font(FCoreStyle::GetDefaultFontStyle("Bold", 14))
		.ColorAndOpacity(FSlateColor(SunsetAmber))
		.Text(LOCTEXT("SaveGame", "SAVE GAME"))
	];
	if (!bCanOfferSave)
	{
		Root->AddSlot().AutoHeight()
		[
			SNew(STextBlock)
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", 12))
			.ColorAndOpacity(FSlateColor(MutedIvory))
			.Text(LOCTEXT("SaveAfterStart", "Start or continue a game first."))
		];
	}
	else
	{
		Root->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			BuildHeroActionButton(
				TEXT("QUICK SAVE (F5)"),
				bCanSave ? FString(TEXT("Writes the quick slot")) : SaveBlockReason.ToString(),
				bCanSave,
				SunsetAmber,
				[WeakThis]()
				{
					UAmityStartMenu* Self = WeakThis.Get();
					UTricitySaveSubsystem* Live = Self ? UTricitySaveSubsystem::Get(Self->GetWorld()) : nullptr;
					FText Message;
					if (Live && Live->QuickSave(Message))
					{
						TricityNotice::Show(LOCTEXT("QuickSaved", "Quick save"), Message, TricityNotice::EKind::Success, 3.f);
						Self->RequestRebuildMenu();
					}
					else
					{
						TricityNotice::Show(LOCTEXT("QuickSaveFail", "Couldn't save"), Message, TricityNotice::EKind::Warning, 4.f);
					}
				})
		];
		const int32 ManualCount = Saves->GetManualSlotCount();
		for (int32 Index = 1; Index <= ManualCount; ++Index)
		{
			const FString SlotName = TricitySaveSlots::Manual(Index);
			FTricitySlotInfo Existing;
			const bool bOccupied = Saves->GetSlotInfo(SlotName, Existing) && Existing.bValid;
			const FString Title = FString::Printf(TEXT("MANUAL %02d%s"), Index, bOccupied ? TEXT(" · OVERWRITE") : TEXT(" · EMPTY"));
			const FString Sub = bOccupied ? SummarizeSlot(Existing) : FString(TEXT("Empty slot"));
			Root->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 4.f)
			[
				BuildHeroActionButton(
					Title,
					bCanSave ? Sub : SaveBlockReason.ToString(),
					bCanSave,
					SlateCard,
					[WeakThis, SlotName]()
					{
						UAmityStartMenu* Self = WeakThis.Get();
						UTricitySaveSubsystem* Live = Self ? UTricitySaveSubsystem::Get(Self->GetWorld()) : nullptr;
						FText Message;
						if (Live && Live->SaveToSlot(SlotName, ETricitySaveKind::Manual, Message))
						{
							TricityNotice::Show(LOCTEXT("Saved", "Saved"), Message, TricityNotice::EKind::Success, 3.f);
							Self->RequestRebuildMenu();
						}
						else
						{
							TricityNotice::Show(LOCTEXT("SaveFail", "Couldn't save"), Message, TricityNotice::EKind::Warning, 4.f);
						}
					})
			];
		}
	}

	return SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("NoBorder"))
		.Padding(FMargin(44.f, 24.f, 44.f, 24.f))
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				Root
			]
		];
}

#undef LOCTEXT_NAMESPACE
