// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#include "TricityMissionDirectorSubsystem.h"
#include "TricityComicSubsystem.h"
#include "TricityStorySubsystem.h"
#include "TricityAbilitySystemComponent.h"
#include "TricityAttributeSet.h"
#include "TricityGameplayTags.h"
#include "TricityHealthComponent.h"
#include "TricityVehicleHealthComponent.h"
#include "AbilitySystemGlobals.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PawnMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "Styling/CoreStyle.h"
#include "UObject/UObjectGlobals.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "WorldPartition/DataLayer/DataLayerInstance.h"
#include "WorldPartition/DataLayer/DataLayerManager.h"

namespace
{
FText FailReasonToDefaultText(ETricityMissionFailReason Reason)
{
	switch (Reason)
	{
	case ETricityMissionFailReason::LeftMissionArea: return NSLOCTEXT("TricityMission", "FailArea", "You left the active mission area.");
	case ETricityMissionFailReason::PlayerEliminated: return NSLOCTEXT("TricityMission", "FailDead", "You were eliminated.");
	case ETricityMissionFailReason::VehicleDestroyed: return NSLOCTEXT("TricityMission", "FailVeh", "Your mission vehicle was destroyed.");
	case ETricityMissionFailReason::TimeExpired: return NSLOCTEXT("TricityMission", "FailTime", "Time ran out.");
	case ETricityMissionFailReason::AllyEliminated: return NSLOCTEXT("TricityMission", "FailAlly", "A key ally was lost.");
	case ETricityMissionFailReason::StealthBroken: return NSLOCTEXT("TricityMission", "FailStealth", "Your cover was blown.");
	case ETricityMissionFailReason::TargetEscaped: return NSLOCTEXT("TricityMission", "FailEscaped", "The target escaped.");
	case ETricityMissionFailReason::AbnormalAction: return NSLOCTEXT("TricityMission", "FailAbnormal", "Abnormal action disrupted the mission.");
	case ETricityMissionFailReason::Abandoned: return NSLOCTEXT("TricityMission", "FailAbandoned", "Mission abandoned.");
	default: return NSLOCTEXT("TricityMission", "FailGeneric", "Mission failed.");
	}
}

/** Lightweight zero-asset Slate HUD for Mission Failed/Passed, Out-of-Bounds, and Interactive Hacking Mini-Games (Keypad, Signal Lock, QR Scanner). */
class STricityMissionStatusOverlay : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(STricityMissionStatusOverlay) {}
		SLATE_ARGUMENT(TWeakObjectPtr<UTricityMissionDirectorSubsystem>, Director)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		Director = InArgs._Director;

		// Build 3x3 interactive keypad (digits 1..9) for SequenceLock mode
		TSharedRef<SVerticalBox> KeypadGrid = SNew(SVerticalBox);
		for (int32 Row = 0; Row < 3; ++Row)
		{
			TSharedRef<SHorizontalBox> RowBox = SNew(SHorizontalBox);
			for (int32 Col = 0; Col < 3; ++Col)
			{
				const int32 Digit = Row * 3 + Col + 1;
				RowBox->AddSlot()
				.AutoWidth()
				.Padding(FMargin(4.0f))
				[
					SNew(SBox)
					.WidthOverride(54.0f)
					.HeightOverride(40.0f)
					[
						SNew(SButton)
						.HAlign(HAlign_Center)
						.VAlign(VAlign_Center)
						.OnClicked_Lambda([this, Digit]()
						{
							if (UTricityMissionDirectorSubsystem* Dir = Director.Get())
							{
								Dir->SubmitHackKeypadDigit(Digit);
							}
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Text(FText::AsNumber(Digit))
							.ColorAndOpacity(FLinearColor::Black)
						]
					]
				];
			}
			KeypadGrid->AddSlot().AutoHeight().HAlign(HAlign_Center)[RowBox];
		}

		// Build 20-segment signal frequency bar for SignalTiming mode
		TSharedRef<SHorizontalBox> SignalBar = SNew(SHorizontalBox);
		constexpr int32 NumSignalSegments = 20;
		for (int32 SegIdx = 0; SegIdx < NumSignalSegments; ++SegIdx)
		{
			const float SegCenter = (static_cast<float>(SegIdx) + 0.5f) / static_cast<float>(NumSignalSegments);
			SignalBar->AddSlot()
			.AutoWidth()
			.Padding(FMargin(1.5f, 0.0f))
			[
				SNew(SBox)
				.WidthOverride(13.0f)
				.HeightOverride(24.0f)
				[
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor_Lambda([this, SegCenter]() -> FSlateColor
					{
						if (const UTricityMissionDirectorSubsystem* Dir = Director.Get())
						{
							const FTricityMissionRuntimeSnapshot Snap = Dir->GetRuntimeSnapshot();
							if (FMath::Abs(SegCenter - Snap.HackCursor01) <= 0.035f)
							{
								const bool bInZone = Snap.HackCursor01 >= Snap.HackZoneMin01 && Snap.HackCursor01 <= Snap.HackZoneMax01;
								return FSlateColor(bInZone ? FLinearColor(0.95f, 1.0f, 0.45f, 1.0f) : FLinearColor(1.0f, 0.30f, 0.22f, 1.0f));
							}
							if (SegCenter >= Snap.HackZoneMin01 && SegCenter <= Snap.HackZoneMax01)
							{
								return FSlateColor(FLinearColor(0.12f, 0.78f, 0.38f, 0.95f));
							}
						}
						return FSlateColor(FLinearColor(0.10f, 0.16f, 0.22f, 0.90f));
					})
				]
			];
		}

		// Build 9x9 procedural QR matrix with live laser scan line for QRAlignment mode
		TSharedRef<SVerticalBox> QRMatrix = SNew(SVerticalBox);
		constexpr int32 QRDim = 9;
		for (int32 Row = 0; Row < QRDim; ++Row)
		{
			TSharedRef<SHorizontalBox> QRRow = SNew(SHorizontalBox);
			for (int32 Col = 0; Col < QRDim; ++Col)
			{
				QRRow->AddSlot()
				.AutoWidth()
				.Padding(FMargin(1.0f))
				[
					SNew(SBox)
					.WidthOverride(16.0f)
					.HeightOverride(16.0f)
					[
						SNew(SBorder)
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor_Lambda([this, Row, Col]() -> FSlateColor
						{
							const UTricityMissionDirectorSubsystem* Dir = Director.Get();
							const FTricityMissionRuntimeSnapshot Snap = Dir ? Dir->GetRuntimeSnapshot() : FTricityMissionRuntimeSnapshot();
							const float RowPos = (static_cast<float>(Row) + 0.5f) / 9.0f;
							const bool bLaserOnRow = FMath::Abs(RowPos - Snap.HackCursor01) <= 0.065f;
							const bool bAligned = Snap.HackCursor01 >= Snap.HackZoneMin01 && Snap.HackCursor01 <= Snap.HackZoneMax01;

							if (bLaserOnRow)
							{
								return FSlateColor(bAligned ? FLinearColor(0.15f, 1.0f, 0.55f, 1.0f) : FLinearColor(0.15f, 0.85f, 1.0f, 1.0f));
							}

							const bool bTopLeftFinder = (Row < 3 && Col < 3);
							const bool bTopRightFinder = (Row < 3 && Col >= 6);
							const bool bBottomLeftFinder = (Row >= 6 && Col < 3);
							if (bTopLeftFinder || bTopRightFinder || bBottomLeftFinder)
							{
								const int32 LocalR = Row % 6;
								const int32 LocalC = Col % 6;
								const bool bOuterOrCenter = (LocalR == 0 || LocalR == 2 || LocalC == 0 || LocalC == 2 || (LocalR == 1 && LocalC == 1));
								if (bOuterOrCenter)
								{
									return FSlateColor(bAligned ? FLinearColor(0.22f, 0.92f, 0.48f, 1.0f) : FLinearColor(0.92f, 0.95f, 0.98f, 1.0f));
								}
								return FSlateColor(FLinearColor(0.05f, 0.08f, 0.12f, 1.0f));
							}

							const bool bInTargetBand = (RowPos >= Snap.HackZoneMin01 && RowPos <= Snap.HackZoneMax01);
							const int32 HashBit = ((Row * 13 + Col * 7 + Snap.HackStageCurrent * 19) ^ (Row + Col * 3)) & 1;
							if (HashBit != 0)
							{
								return FSlateColor(bInTargetBand ? FLinearColor(0.68f, 0.96f, 0.82f, 1.0f) : FLinearColor(0.84f, 0.88f, 0.92f, 0.95f));
							}
							return FSlateColor(bInTargetBand ? FLinearColor(0.06f, 0.24f, 0.18f, 0.95f) : FLinearColor(0.05f, 0.08f, 0.12f, 0.95f));
						})
					]
				];
			}
			QRMatrix->AddSlot().AutoHeight().HAlign(HAlign_Center)[QRRow];
		}

		ChildSlot
		[
			SNew(SOverlay)
			// Top-center Out-of-Bounds / Stage Timer / TimedHold Hack bar
			+ SOverlay::Slot()
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Top)
			.Padding(FMargin(0.0f, 36.0f, 0.0f, 0.0f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
				[
					SNew(SBorder)
					.Visibility(this, &STricityMissionStatusOverlay::GetWarningVisibility)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(FLinearColor(0.68f, 0.36f, 0.03f, 0.90f))
					.Padding(FMargin(20.0f, 10.0f))
					[
						SNew(STextBlock)
						.Text(this, &STricityMissionStatusOverlay::GetWarningText)
						.ColorAndOpacity(FLinearColor::White)
					]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.0f, 8.0f, 0.0f, 0.0f))
				[
					SNew(SBorder)
					.Visibility(this, &STricityMissionStatusOverlay::GetTimedHackVisibility)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(FLinearColor(0.04f, 0.24f, 0.32f, 0.90f))
					.Padding(FMargin(18.0f, 8.0f))
					[
						SNew(STextBlock)
						.Text(this, &STricityMissionStatusOverlay::GetHackText)
						.ColorAndOpacity(FLinearColor(0.75f, 0.96f, 1.0f, 1.0f))
					]
				]
			]
			// Center Interactive Hacking Terminal / Puzzle / QR Scanner Panel
			+ SOverlay::Slot()
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(SBorder)
				.Visibility(this, &STricityMissionStatusOverlay::GetPuzzlePanelVisibility)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor(0.03f, 0.09f, 0.14f, 0.95f))
				.Padding(FMargin(28.0f, 22.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						SNew(STextBlock)
						.Text(this, &STricityMissionStatusOverlay::GetHackHeaderText)
						.ColorAndOpacity(FLinearColor(0.42f, 0.94f, 1.0f, 1.0f))
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.0f, 6.0f, 0.0f, 12.0f))
					[
						SNew(STextBlock)
						.Text(this, &STricityMissionStatusOverlay::GetHackPromptText)
						.ColorAndOpacity(FLinearColor::White)
					]
					// SequenceLock 3x3 Keypad
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.0f, 4.0f))
					[
						SNew(SBox)
						.Visibility(this, &STricityMissionStatusOverlay::GetKeypadVisibility)
						[
							KeypadGrid
						]
					]
					// SignalTiming Bar + Trigger Button
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.0f, 6.0f))
					[
						SNew(SVerticalBox)
						.Visibility(this, &STricityMissionStatusOverlay::GetSignalVisibility)
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
						[
							SignalBar
						]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.0f, 12.0f, 0.0f, 0.0f))
						[
							SNew(SButton)
							.OnClicked_Lambda([this]()
							{
								if (UTricityMissionDirectorSubsystem* Dir = Director.Get())
								{
									Dir->SubmitHackTriggerAction();
								}
								return FReply::Handled();
							})
							[
								SNew(STextBlock)
								.Text(NSLOCTEXT("TricityMission", "LockSignalBtn", "  [ LOCK SIGNAL ]  "))
								.ColorAndOpacity(FLinearColor::Black)
							]
						]
					]
					// QRAlignment 9x9 Matrix + Scan Capture Button
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.0f, 6.0f))
					[
						SNew(SVerticalBox)
						.Visibility(this, &STricityMissionStatusOverlay::GetQRVisibility)
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
						[
							QRMatrix
						]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.0f, 12.0f, 0.0f, 0.0f))
						[
							SNew(SButton)
							.OnClicked_Lambda([this]()
							{
								if (UTricityMissionDirectorSubsystem* Dir = Director.Get())
								{
									Dir->SubmitHackTriggerAction();
								}
								return FReply::Handled();
							})
							[
								SNew(STextBlock)
								.Text(NSLOCTEXT("TricityMission", "ScanQRBtn", "  [ CAPTURE QR ]  "))
								.ColorAndOpacity(FLinearColor::Black)
							]
						]
					]
					// Abort Button
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.0f, 14.0f, 0.0f, 0.0f))
					[
						SNew(SButton)
						.OnClicked_Lambda([this]()
						{
							if (UTricityMissionDirectorSubsystem* Dir = Director.Get())
							{
								Dir->CancelHackSession();
							}
							return FReply::Handled();
						})
						[
							SNew(STextBlock)
							.Text(NSLOCTEXT("TricityMission", "AbortHackBtn", "ABORT HACK"))
							.ColorAndOpacity(FLinearColor::Black)
						]
					]
				]
			]
			// Center MISSION FAILED Banner
			+ SOverlay::Slot()
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(SBorder)
				.Visibility(this, &STricityMissionStatusOverlay::GetFailedVisibility)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor(0.45f, 0.04f, 0.05f, 0.92f))
				.Padding(FMargin(42.0f, 26.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						SNew(STextBlock)
						.Text(NSLOCTEXT("TricityMission", "FailedHeader", "MISSION FAILED"))
						.ColorAndOpacity(FLinearColor(1.0f, 0.86f, 0.86f, 1.0f))
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.0f, 8.0f, 0.0f, 0.0f))
					[
						SNew(STextBlock)
						.Text(this, &STricityMissionStatusOverlay::GetFailedDetailText)
						.ColorAndOpacity(FLinearColor::White)
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.0f, 12.0f, 0.0f, 0.0f))
					[
						SNew(STextBlock)
						.Text(NSLOCTEXT("TricityMission", "FailedHint", "Console/Bind: tricity.mission.retry  |  tricity.mission.abandon"))
						.ColorAndOpacity(FLinearColor(0.85f, 0.85f, 0.85f, 0.9f))
					]
				]
			]
			// Center Gold MISSION PASSED Banner
			+ SOverlay::Slot()
			.HAlign(HAlign_Center)
			.VAlign(VAlign_Center)
			[
				SNew(SBorder)
				.Visibility(this, &STricityMissionStatusOverlay::GetPassedVisibility)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor(0.11f, 0.09f, 0.03f, 0.92f))
				.Padding(FMargin(46.0f, 26.0f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						SNew(STextBlock)
						.Text(NSLOCTEXT("TricityMission", "PassedHeader", "MISSION PASSED"))
						.ColorAndOpacity(FLinearColor(0.95f, 0.78f, 0.24f, 1.0f))
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(FMargin(0.0f, 8.0f, 0.0f, 0.0f))
					[
						SNew(STextBlock)
						.Text(this, &STricityMissionStatusOverlay::GetPassedDetailText)
						.ColorAndOpacity(FLinearColor::White)
					]
				]
			]
		];
	}

private:
	EVisibility GetWarningVisibility() const
	{
		if (const UTricityMissionDirectorSubsystem* Dir = Director.Get())
		{
			const FTricityMissionRuntimeSnapshot Snap = Dir->GetRuntimeSnapshot();
			if (Snap.State == ETricityMissionState::OutOfBoundsWarning || (Snap.State == ETricityMissionState::Active && Snap.StageTimerRemainingSec > 0.0f))
			{
				return EVisibility::HitTestInvisible;
			}
		}
		return EVisibility::Collapsed;
	}

	FText GetWarningText() const
	{
		if (const UTricityMissionDirectorSubsystem* Dir = Director.Get())
		{
			const FTricityMissionRuntimeSnapshot Snap = Dir->GetRuntimeSnapshot();
			if (Snap.State == ETricityMissionState::OutOfBoundsWarning)
			{
				return FText::FromString(FString::Printf(TEXT("RETURN TO MISSION AREA  —  %.1fs"), FMath::Max(0.0f, Snap.OutOfBoundsRemainingSec)));
			}
			if (Snap.StageTimerRemainingSec > 0.0f)
			{
				return FText::FromString(FString::Printf(TEXT("%s  |  TIME LEFT: %.1fs"), *Snap.ObjectiveText.ToString(), Snap.StageTimerRemainingSec));
			}
		}
		return FText::GetEmpty();
	}

	EVisibility GetTimedHackVisibility() const
	{
		if (const UTricityMissionDirectorSubsystem* Dir = Director.Get())
		{
			const FTricityMissionRuntimeSnapshot Snap = Dir->GetRuntimeSnapshot();
			return (Snap.bIsHacking && Snap.HackMode == ETricityHackMode::TimedHold) ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
		}
		return EVisibility::Collapsed;
	}

	EVisibility GetPuzzlePanelVisibility() const
	{
		if (const UTricityMissionDirectorSubsystem* Dir = Director.Get())
		{
			const FTricityMissionRuntimeSnapshot Snap = Dir->GetRuntimeSnapshot();
			return (Snap.bIsHacking && Snap.HackMode != ETricityHackMode::TimedHold) ? EVisibility::Visible : EVisibility::Collapsed;
		}
		return EVisibility::Collapsed;
	}

	EVisibility GetKeypadVisibility() const
	{
		if (const UTricityMissionDirectorSubsystem* Dir = Director.Get())
		{
			const FTricityMissionRuntimeSnapshot Snap = Dir->GetRuntimeSnapshot();
			return (Snap.bIsHacking && Snap.HackMode == ETricityHackMode::SequenceLock) ? EVisibility::Visible : EVisibility::Collapsed;
		}
		return EVisibility::Collapsed;
	}

	EVisibility GetSignalVisibility() const
	{
		if (const UTricityMissionDirectorSubsystem* Dir = Director.Get())
		{
			const FTricityMissionRuntimeSnapshot Snap = Dir->GetRuntimeSnapshot();
			return (Snap.bIsHacking && Snap.HackMode == ETricityHackMode::SignalTiming) ? EVisibility::Visible : EVisibility::Collapsed;
		}
		return EVisibility::Collapsed;
	}

	EVisibility GetQRVisibility() const
	{
		if (const UTricityMissionDirectorSubsystem* Dir = Director.Get())
		{
			const FTricityMissionRuntimeSnapshot Snap = Dir->GetRuntimeSnapshot();
			return (Snap.bIsHacking && Snap.HackMode == ETricityHackMode::QRAlignment) ? EVisibility::Visible : EVisibility::Collapsed;
		}
		return EVisibility::Collapsed;
	}

	FText GetHackHeaderText() const
	{
		if (const UTricityMissionDirectorSubsystem* Dir = Director.Get())
		{
			const FTricityMissionRuntimeSnapshot Snap = Dir->GetRuntimeSnapshot();
			return FText::FromString(FString::Printf(
				TEXT("%s  |  STAGE %d/%d  |  %.1fs"),
				*Snap.HackLabel.ToString(),
				Snap.HackStageCurrent,
				Snap.HackStageTarget,
				FMath::Max(0.0f, Snap.HackTimeRemainingSec)));
		}
		return FText::GetEmpty();
	}

	FText GetHackPromptText() const
	{
		if (const UTricityMissionDirectorSubsystem* Dir = Director.Get())
		{
			return FText::FromString(Dir->GetRuntimeSnapshot().HackPromptCode);
		}
		return FText::GetEmpty();
	}

	FText GetHackText() const
	{
		if (const UTricityMissionDirectorSubsystem* Dir = Director.Get())
		{
			const FTricityMissionRuntimeSnapshot Snap = Dir->GetRuntimeSnapshot();
			const int32 Pct = FMath::RoundToInt(FMath::Clamp(Snap.HackProgress01, 0.0f, 1.0f) * 100.0f);
			return FText::FromString(FString::Printf(TEXT("%s  [%d%%]"), *Snap.HackLabel.ToString(), Pct));
		}
		return FText::GetEmpty();
	}

	EVisibility GetFailedVisibility() const
	{
		if (const UTricityMissionDirectorSubsystem* Dir = Director.Get())
		{
			return Dir->GetMissionState() == ETricityMissionState::Failed ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
		}
		return EVisibility::Collapsed;
	}

	FText GetFailedDetailText() const
	{
		if (const UTricityMissionDirectorSubsystem* Dir = Director.Get())
		{
			return Dir->GetRuntimeSnapshot().FailDetailText;
		}
		return FText::GetEmpty();
	}

	EVisibility GetPassedVisibility() const
	{
		if (const UTricityMissionDirectorSubsystem* Dir = Director.Get())
		{
			return Dir->GetRuntimeSnapshot().bShowPassedBanner ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
		}
		return EVisibility::Collapsed;
	}

	FText GetPassedDetailText() const
	{
		if (const UTricityMissionDirectorSubsystem* Dir = Director.Get())
		{
			const FTricityMissionRuntimeSnapshot Snap = Dir->GetRuntimeSnapshot();
			if (Snap.LastRewardCurrency > 0)
			{
				return FText::FromString(FString::Printf(TEXT("%s  |  +Rs. %d"), *Snap.PassedTitleText.ToString(), Snap.LastRewardCurrency));
			}
			return Snap.PassedTitleText;
		}
		return FText::GetEmpty();
	}

	TWeakObjectPtr<UTricityMissionDirectorSubsystem> Director;
};
} // namespace

UTricityMissionDirectorSubsystem* UTricityMissionDirectorSubsystem::Get(const UObject* WorldContextObject)
{
	if (!WorldContextObject)
	{
		return nullptr;
	}
	if (const UWorld* World = WorldContextObject->GetWorld())
	{
		if (UGameInstance* GI = World->GetGameInstance())
		{
			return GI->GetSubsystem<UTricityMissionDirectorSubsystem>();
		}
	}
	return nullptr;
}

void UTricityMissionDirectorSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	RegisterDefaultVerticalSliceMissions();
	RegisterConsoleCommands();

	PostLoadMapHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UTricityMissionDirectorSubsystem::HandlePostLoadMap);
	DirectorTicker = FTSTicker::GetCoreTicker().AddTicker(
		FTickerDelegate::CreateUObject(this, &UTricityMissionDirectorSubsystem::TickDirector),
		0.033f);
}

void UTricityMissionDirectorSubsystem::Deinitialize()
{
	ClearTrackedMissionVehicle();
	SetInteractiveCursorMode(false);
	RemoveHudOverlay();
	if (DirectorTicker.IsValid())
	{
		FTSTicker::GetCoreTicker().RemoveTicker(DirectorTicker);
		DirectorTicker.Reset();
	}
	if (PostLoadMapHandle.IsValid())
	{
		FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadMapHandle);
		PostLoadMapHandle.Reset();
	}
	for (IConsoleObject* Cmd : ConsoleCommands)
	{
		IConsoleManager::Get().UnregisterConsoleObject(Cmd);
	}
	ConsoleCommands.Reset();
	Super::Deinitialize();
}

void UTricityMissionDirectorSubsystem::RegisterMission(const FTricityMissionDefinition& Definition)
{
	if (!Definition.MissionId.IsNone())
	{
		RegisteredMissions.Add(Definition.MissionId, Definition);
	}
}

bool UTricityMissionDirectorSubsystem::StartMission(FName MissionId)
{
	const FTricityMissionDefinition* Found = RegisteredMissions.Find(MissionId);
	if (!Found || Found->Stages.Num() == 0)
	{
		return false;
	}

	// If mission targets another dynamic map package, switch first and auto-resume after load
	if (!Found->TargetMapPackage.IsEmpty())
	{
		const UWorld* World = GetWorld();
		const FString CurrentPkg = World ? FPackageName::ObjectPathToPackageName(World->GetOutermost()->GetName()) : FString();
		const FString DesiredShort = FPackageName::GetShortName(Found->TargetMapPackage);
		const FString CurrentShort = FPackageName::GetShortName(CurrentPkg);
		if (!CurrentShort.Equals(DesiredShort, ESearchCase::IgnoreCase))
		{
			return TransitionToDynamicMap(Found->TargetMapPackage, MissionId);
		}
	}

	BeginMissionAfterMapReady(*Found);
	return true;
}

void UTricityMissionDirectorSubsystem::BeginMissionAfterMapReady(const FTricityMissionDefinition& Def)
{
	if (bHasActiveMission)
	{
		CleanupMissionDataLayers(ActiveMission);
	}

	ActiveMission = Def;
	bHasActiveMission = true;
	ActiveStageIndex = -1;
	LastFailReason = ETricityMissionFailReason::None;
	LastFailDetail = FText::GetEmpty();
	bHackActive = false;

	EnsureHudOverlayMounted();

	if (!ActiveMission.IntroComicId.IsNone())
	{
		if (UTricityComicSubsystem* Comic = UTricityComicSubsystem::Get(GetGameInstance()))
		{
			CurrentState = ETricityMissionState::BriefingComic;
			const FName MissionIdCopy = ActiveMission.MissionId;
			if (Comic->Play(ActiveMission.IntroComicId, FTricityComicDone::CreateWeakLambda(this, [this, MissionIdCopy](bool /*bSkipped*/)
			{
				if (bHasActiveMission && ActiveMission.MissionId == MissionIdCopy)
				{
					ActivateStage(0, true);
					OnMissionStarted.Broadcast(ActiveMission.MissionId, 0);
				}
			})))
			{
				return;
			}
		}
	}

	ActivateStage(0, true);
	OnMissionStarted.Broadcast(ActiveMission.MissionId, 0);
}

void UTricityMissionDirectorSubsystem::ActivateStage(int32 StageIdx, bool bCaptureAutoCheckpoint)
{
	if (!bHasActiveMission || !ActiveMission.Stages.IsValidIndex(StageIdx))
	{
		return;
	}

	ActiveStageIndex = StageIdx;
	const FTricityMissionStageSpec& Stage = ActiveMission.Stages[StageIdx];
	CurrentState = ETricityMissionState::Active;
	LastFailReason = ETricityMissionFailReason::None;
	LastFailDetail = FText::GetEmpty();
	OutOfBoundsRemainingSec = Stage.OutOfBoundsGraceSec;
	StageTimerRemainingSec = Stage.StageTimeLimitSec;
	bHackActive = false;

	ApplyStageDataLayers(Stage);

	if (Stage.bHasExplicitCheckpoint)
	{
		SavedCheckpointTransform = Stage.CheckpointTransform;
		bHasSavedCheckpoint = true;
	}
	else if (bCaptureAutoCheckpoint)
	{
		SaveCurrentPlayerCheckpoint();
	}

	OnMissionStageChanged.Broadcast(ActiveMission.MissionId, ActiveStageIndex);
}

bool UTricityMissionDirectorSubsystem::AdvanceStage()
{
	if (!bHasActiveMission || !IsMissionActive())
	{
		return false;
	}
	const int32 NextIdx = ActiveStageIndex + 1;
	if (ActiveMission.Stages.IsValidIndex(NextIdx))
	{
		ActivateStage(NextIdx, true);
		return true;
	}
	CompleteActiveMission();
	return true;
}

void UTricityMissionDirectorSubsystem::FailMission(ETricityMissionFailReason Reason, FText DetailText)
{
	if (!bHasActiveMission || CurrentState == ETricityMissionState::Failed || CurrentState == ETricityMissionState::Completed)
	{
		return;
	}

	if (bHackActive)
	{
		CancelHackSession();
	}
	CurrentState = ETricityMissionState::Failed;
	LastFailReason = Reason;
	LastFailDetail = DetailText.IsEmpty() ? FailReasonToDefaultText(Reason) : DetailText;

	EnsureHudOverlayMounted();
	OnMissionFailed.Broadcast(ActiveMission.MissionId, LastFailReason, LastFailDetail);
}

void UTricityMissionDirectorSubsystem::ReportAbnormalAction(FText DetailText)
{
	FailMission(ETricityMissionFailReason::AbnormalAction, DetailText);
}

bool UTricityMissionDirectorSubsystem::RetryLastCheckpoint()
{
	if (!bHasActiveMission || !ActiveMission.Stages.IsValidIndex(ActiveStageIndex))
	{
		return false;
	}

	// Zero-reload checkpoint restoration (<0.5s)
	if (bHasSavedCheckpoint)
	{
		if (APawn* Pawn = GetPrimaryPlayerPawn())
		{
			Pawn->SetActorLocationAndRotation(
				SavedCheckpointTransform.GetLocation(),
				SavedCheckpointTransform.GetRotation().Rotator(),
				false,
				nullptr,
				ETeleportType::TeleportPhysics);
			if (UPawnMovementComponent* Move = Pawn->GetMovementComponent())
			{
				Move->StopMovementImmediately();
			}
		}
	}

	RestorePlayerAndVehicleStateOnCheckpoint();
	ActivateStage(ActiveStageIndex, false);
	OnCheckpointRestored.Broadcast(ActiveMission.MissionId, ActiveStageIndex);
	return true;
}

bool UTricityMissionDirectorSubsystem::BindTrackedMissionVehicle(AActor* VehicleActor)
{
	ClearTrackedMissionVehicle();
	if (!VehicleActor)
	{
		return false;
	}
	UTricityVehicleHealthComponent* VehHealth = UTricityVehicleHealthComponent::FindVehicleHealthComponent(VehicleActor);
	if (!VehHealth)
	{
		return false;
	}
	TrackedMissionVehicle = VehicleActor;
	VehHealth->OnVehicleDestroyed.AddDynamic(this, &UTricityMissionDirectorSubsystem::HandleTrackedVehicleDestroyed);
	return true;
}

void UTricityMissionDirectorSubsystem::ClearTrackedMissionVehicle()
{
	if (AActor* Veh = TrackedMissionVehicle.Get())
	{
		if (UTricityVehicleHealthComponent* VehHealth = UTricityVehicleHealthComponent::FindVehicleHealthComponent(Veh))
		{
			VehHealth->OnVehicleDestroyed.RemoveDynamic(this, &UTricityMissionDirectorSubsystem::HandleTrackedVehicleDestroyed);
		}
	}
	TrackedMissionVehicle.Reset();
}

void UTricityMissionDirectorSubsystem::HandleTrackedVehicleDestroyed(AActor* DestroyedVehicle, AActor* /*KillerActor*/)
{
	if (bHasActiveMission && IsMissionActive() && DestroyedVehicle && DestroyedVehicle == TrackedMissionVehicle.Get())
	{
		FailMission(
			ETricityMissionFailReason::VehicleDestroyed,
			NSLOCTEXT("TricityMission", "TrackedVehLost", "Your mission vehicle was destroyed."));
	}
}

void UTricityMissionDirectorSubsystem::RestorePlayerAndVehicleStateOnCheckpoint()
{
	if (APawn* Pawn = GetPrimaryPlayerPawn())
	{
		if (UTricityHealthComponent* HealthComp = UTricityHealthComponent::FindHealthComponent(Pawn))
		{
			HealthComp->ServerResetHealth();
		}
		if (UTricityAbilitySystemComponent* TricityASC = Cast<UTricityAbilitySystemComponent>(UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn)))
		{
			TricityASC->RemoveLooseGameplayTag(TricityGameplayTags::Status_Death_Dying);
			TricityASC->RemoveLooseGameplayTag(TricityGameplayTags::Status_Death_Dead);
			TricityASC->ServerApplyGasHeal(1000.0f);
			TricityASC->ServerApplySpawnImmunity();
		}
	}
	if (AActor* Veh = TrackedMissionVehicle.Get())
	{
		if (UTricityVehicleHealthComponent* VehHealth = UTricityVehicleHealthComponent::FindVehicleHealthComponent(Veh))
		{
			VehHealth->ServerRepairVehicle();
		}
	}
}

void UTricityMissionDirectorSubsystem::AbandonMission()
{
	if (!bHasActiveMission)
	{
		return;
	}
	const FName OldId = ActiveMission.MissionId;
	CleanupMissionDataLayers(ActiveMission);
	bHasActiveMission = false;
	ActiveStageIndex = -1;
	CurrentState = ETricityMissionState::Idle;
	LastFailReason = ETricityMissionFailReason::Abandoned;
	LastFailDetail = FText::GetEmpty();
	if (bHackActive)
	{
		CancelHackSession();
	}
	bHasSavedCheckpoint = false;
	OnMissionFailed.Broadcast(OldId, ETricityMissionFailReason::Abandoned, FailReasonToDefaultText(ETricityMissionFailReason::Abandoned));
}

void UTricityMissionDirectorSubsystem::SaveCurrentPlayerCheckpoint()
{
	if (const APawn* Pawn = GetPrimaryPlayerPawn())
	{
		SavedCheckpointTransform = Pawn->GetActorTransform();
		bHasSavedCheckpoint = true;
	}
}

void UTricityMissionDirectorSubsystem::CompleteActiveMission()
{
	if (!bHasActiveMission)
	{
		return;
	}
	const FTricityMissionDefinition CompletedDef = ActiveMission;
	CurrentState = ETricityMissionState::Completed;
	if (bHackActive)
	{
		SetInteractiveCursorMode(false);
		bHackActive = false;
	}

	if (!CompletedDef.CompletionStoryFlag.IsNone())
	{
		if (UTricityStorySubsystem* Story = UTricityStorySubsystem::Get(GetGameInstance()))
		{
			Story->SetFlag(CompletedDef.CompletionStoryFlag, true);
		}
	}

	CleanupMissionDataLayers(CompletedDef);
	bHasActiveMission = false;
	ActiveStageIndex = -1;

	// Show Gold MISSION PASSED banner, then chain OutroComic -> NextMission automatically
	LastPassedTitle = CompletedDef.Title;
	LastPassedReward = CompletedDef.RewardCurrency;
	PassedBannerRemainingSec = FMath::Max(0.5f, CompletedDef.PassedBannerDurationSec);
	QueuedOutroComicId = CompletedDef.OutroComicId;
	QueuedNextMissionId = CompletedDef.NextMissionId;
	EnsureHudOverlayMounted();

	OnMissionCompleted.Broadcast(CompletedDef.MissionId, CompletedDef.RewardCurrency);
}

bool UTricityMissionDirectorSubsystem::SetDataLayerActiveByName(FName DataLayerName, bool bActivate)
{
	if (DataLayerName.IsNone())
	{
		return false;
	}
	UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	UDataLayerManager* DLM = UDataLayerManager::GetDataLayerManager(World);
	if (!DLM)
	{
		return false;
	}
	const UDataLayerInstance* Instance = DLM->GetDataLayerInstanceFromName(DataLayerName);
	if (!Instance)
	{
		return false;
	}
	return DLM->SetDataLayerInstanceRuntimeState(
		Instance,
		bActivate ? EDataLayerRuntimeState::Activated : EDataLayerRuntimeState::Unloaded,
		true);
}

bool UTricityMissionDirectorSubsystem::TransitionToDynamicMap(const FString& MapPackagePath, FName PendingMissionIdAfterLoad)
{
	UWorld* World = GetWorld();
	if (!World || MapPackagePath.IsEmpty())
	{
		return false;
	}
	PendingMissionAfterMapLoad = PendingMissionIdAfterLoad;
	RemoveHudOverlay();
	UGameplayStatics::OpenLevel(World, FName(*MapPackagePath), true);
	return true;
}

bool UTricityMissionDirectorSubsystem::StartHackSession(FName HackId, FText DisplayLabel, float DurationSec, float MaxMoveDistanceCm)
{
	const APawn* Pawn = GetPrimaryPlayerPawn();
	if (!Pawn || HackId.IsNone() || DurationSec <= 0.05f)
	{
		return false;
	}

	bHackActive = true;
	ActiveHackMode = ETricityHackMode::TimedHold;
	ActiveHackId = HackId;
	ActiveHackLabel = DisplayLabel.IsEmpty() ? NSLOCTEXT("TricityMission", "DefaultHack", "HACKING TERMINAL") : DisplayLabel;
	HackElapsedSec = 0.0f;
	HackDurationSec = DurationSec;
	HackMaxMoveCm = FMath::Max(40.0f, MaxMoveDistanceCm);
	HackStartLocation = Pawn->GetActorLocation();
	HackTargetDigits.Reset();
	HackCompletedSteps = 0;
	HackTotalSteps = 1;
	SetInteractiveCursorMode(false);
	EnsureHudOverlayMounted();
	return true;
}

bool UTricityMissionDirectorSubsystem::StartHackPuzzle(FName HackId, FText DisplayLabel, ETricityHackMode Mode, float TimeLimitSec, float MaxMoveDistanceCm)
{
	if (HackId.IsNone() || TimeLimitSec <= 0.1f)
	{
		return false;
	}
	if (Mode == ETricityHackMode::TimedHold)
	{
		return StartHackSession(HackId, DisplayLabel, TimeLimitSec, MaxMoveDistanceCm);
	}

	const APawn* Pawn = GetPrimaryPlayerPawn();
	bHackActive = true;
	ActiveHackMode = Mode;
	ActiveHackId = HackId;
	HackElapsedSec = 0.0f;
	HackDurationSec = TimeLimitSec;
	HackMaxMoveCm = FMath::Max(0.0f, MaxMoveDistanceCm);
	HackStartLocation = Pawn ? Pawn->GetActorLocation() : FVector::ZeroVector;
	HackTargetDigits.Reset();
	HackCompletedSteps = 0;
	HackCursor01 = 0.15f;
	HackCursorDir = 1.0f;

	if (Mode == ETricityHackMode::SequenceLock)
	{
		ActiveHackLabel = DisplayLabel.IsEmpty() ? NSLOCTEXT("TricityMission", "DefaultKeypad", "KEYPAD OVERRIDE") : DisplayLabel;
		HackTotalSteps = 4;
		for (int32 i = 0; i < HackTotalSteps; ++i)
		{
			HackTargetDigits.Add(FMath::RandRange(1, 9));
		}
	}
	else if (Mode == ETricityHackMode::SignalTiming)
	{
		ActiveHackLabel = DisplayLabel.IsEmpty() ? NSLOCTEXT("TricityMission", "DefaultSignal", "SIGNAL FREQUENCY BREACH") : DisplayLabel;
		HackTotalSteps = 3;
		const float Center = FMath::FRandRange(0.28f, 0.72f);
		HackZoneMin01 = FMath::Clamp(Center - 0.13f, 0.05f, 0.90f);
		HackZoneMax01 = FMath::Clamp(Center + 0.13f, 0.10f, 0.95f);
	}
	else // QRAlignment
	{
		ActiveHackLabel = DisplayLabel.IsEmpty() ? NSLOCTEXT("TricityMission", "DefaultQR", "SECURE QR AUTH SCANNER") : DisplayLabel;
		HackTotalSteps = 3;
		const float Center = FMath::FRandRange(0.30f, 0.70f);
		HackZoneMin01 = FMath::Clamp(Center - 0.14f, 0.08f, 0.88f);
		HackZoneMax01 = FMath::Clamp(Center + 0.14f, 0.12f, 0.92f);
	}

	EnsureHudOverlayMounted();
	SetInteractiveCursorMode(true);
	return true;
}

bool UTricityMissionDirectorSubsystem::SubmitHackKeypadDigit(int32 Digit)
{
	if (!bHackActive || ActiveHackMode != ETricityHackMode::SequenceLock || !HackTargetDigits.IsValidIndex(HackCompletedSteps))
	{
		return false;
	}

	if (HackTargetDigits[HackCompletedSteps] == Digit)
	{
		++HackCompletedSteps;
		if (HackCompletedSteps >= HackTotalSteps)
		{
			FinishHackSession(true);
		}
		return true;
	}

	// Wrong digit applies a 1.5s time penalty instead of instant frustrating wipe
	HackElapsedSec = FMath::Min(HackDurationSec, HackElapsedSec + 1.5f);
	if (HackElapsedSec >= HackDurationSec)
	{
		FinishHackSession(false);
	}
	return false;
}

bool UTricityMissionDirectorSubsystem::SubmitHackTriggerAction()
{
	if (!bHackActive || (ActiveHackMode != ETricityHackMode::SignalTiming && ActiveHackMode != ETricityHackMode::QRAlignment))
	{
		return false;
	}

	if (HackCursor01 >= HackZoneMin01 && HackCursor01 <= HackZoneMax01)
	{
		++HackCompletedSteps;
		if (HackCompletedSteps >= HackTotalSteps)
		{
			FinishHackSession(true);
			return true;
		}
		// Narrow and shift the target zone for each progressive lock stage
		const float HalfWidth = (ActiveHackMode == ETricityHackMode::QRAlignment)
			? FMath::Max(0.09f, 0.14f - HackCompletedSteps * 0.02f)
			: FMath::Max(0.08f, 0.13f - HackCompletedSteps * 0.02f);
		const float Center = FMath::FRandRange(0.24f, 0.76f);
		HackZoneMin01 = FMath::Clamp(Center - HalfWidth, 0.05f, 0.90f);
		HackZoneMax01 = FMath::Clamp(Center + HalfWidth, 0.10f, 0.95f);
		return true;
	}

	// Missed timing bar or QR laser alignment: 1.5s penalty
	HackElapsedSec = FMath::Min(HackDurationSec, HackElapsedSec + 1.5f);
	if (HackElapsedSec >= HackDurationSec)
	{
		FinishHackSession(false);
	}
	return false;
}

void UTricityMissionDirectorSubsystem::FinishHackSession(bool bSucceeded)
{
	if (!bHackActive)
	{
		return;
	}
	const FName FinishedId = ActiveHackId;
	bHackActive = false;
	HackElapsedSec = bSucceeded ? HackDurationSec : 0.0f;
	SetInteractiveCursorMode(false);
	OnHackCompleted.Broadcast(FinishedId, bSucceeded);
}

void UTricityMissionDirectorSubsystem::SetInteractiveCursorMode(bool bEnableCursor)
{
	if (IsRunningDedicatedServer())
	{
		return;
	}
	if (UWorld* World = GetWorld())
	{
		if (APlayerController* PC = World->GetFirstPlayerController())
		{
			PC->SetShowMouseCursor(bEnableCursor);
			if (bEnableCursor)
			{
				FInputModeGameAndUI Mode;
				Mode.SetHideCursorDuringCapture(false);
				Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
				PC->SetInputMode(Mode);
			}
			else
			{
				FInputModeGameOnly Mode;
				PC->SetInputMode(Mode);
			}
		}
	}
}

void UTricityMissionDirectorSubsystem::CancelHackSession()
{
	FinishHackSession(false);
}

FTricityMissionRuntimeSnapshot UTricityMissionDirectorSubsystem::GetRuntimeSnapshot() const
{
	FTricityMissionRuntimeSnapshot Snap;
	Snap.State = CurrentState;
	Snap.FailReason = LastFailReason;
	Snap.FailDetailText = LastFailDetail;
	Snap.OutOfBoundsRemainingSec = OutOfBoundsRemainingSec;
	Snap.StageTimerRemainingSec = StageTimerRemainingSec;
	Snap.bIsHacking = bHackActive;
	Snap.HackLabel = ActiveHackLabel;
	Snap.HackMode = ActiveHackMode;
	Snap.HackTimeRemainingSec = bHackActive ? FMath::Max(0.0f, HackDurationSec - HackElapsedSec) : 0.0f;
	Snap.HackStageCurrent = HackCompletedSteps;
	Snap.HackStageTarget = HackTotalSteps;
	Snap.HackCursor01 = HackCursor01;
	Snap.HackZoneMin01 = HackZoneMin01;
	Snap.HackZoneMax01 = HackZoneMax01;

	if (bHackActive)
	{
		if (ActiveHackMode == ETricityHackMode::TimedHold)
		{
			Snap.HackProgress01 = (HackDurationSec > 0.0f) ? FMath::Clamp(HackElapsedSec / HackDurationSec, 0.0f, 1.0f) : 0.0f;
		}
		else
		{
			Snap.HackProgress01 = (HackTotalSteps > 0) ? FMath::Clamp(static_cast<float>(HackCompletedSteps) / static_cast<float>(HackTotalSteps), 0.0f, 1.0f) : 0.0f;
			if (ActiveHackMode == ETricityHackMode::SequenceLock)
			{
				FString CodeStr = TEXT("SEQUENCE: ");
				for (int32 i = 0; i < HackTargetDigits.Num(); ++i)
				{
					if (i > 0)
					{
						CodeStr += TEXT(" - ");
					}
					if (i < HackCompletedSteps)
					{
						CodeStr += FString::Printf(TEXT("[%d]"), HackTargetDigits[i]);
					}
					else if (i == HackCompletedSteps)
					{
						CodeStr += FString::Printf(TEXT(">%d<"), HackTargetDigits[i]);
					}
					else
					{
						CodeStr += FString::Printf(TEXT("%d"), HackTargetDigits[i]);
					}
				}
				Snap.HackPromptCode = CodeStr;
			}
			else if (ActiveHackMode == ETricityHackMode::SignalTiming)
			{
				Snap.HackPromptCode = TEXT("PRESS [LOCK SIGNAL] WHEN CURSOR ENTERS GREEN BAND");
			}
			else
			{
				Snap.HackPromptCode = TEXT("PRESS [CAPTURE QR] WHEN LASER ALIGNS WITH GREEN BAND");
			}
		}
	}

	Snap.bShowPassedBanner = (PassedBannerRemainingSec > 0.0f);
	Snap.PassedTitleText = LastPassedTitle;
	Snap.LastRewardCurrency = LastPassedReward;

	if (bHasActiveMission)
	{
		Snap.MissionId = ActiveMission.MissionId;
		Snap.MissionTitle = ActiveMission.Title;
		Snap.StageIndex = ActiveStageIndex;
		Snap.TotalStages = ActiveMission.Stages.Num();
		if (ActiveMission.Stages.IsValidIndex(ActiveStageIndex))
		{
			Snap.ObjectiveText = ActiveMission.Stages[ActiveStageIndex].ObjectiveText;
		}
	}
	return Snap;
}

void UTricityMissionDirectorSubsystem::ApplyStageDataLayers(const FTricityMissionStageSpec& Stage)
{
	for (const FName& Layer : Stage.UnloadDataLayers)
	{
		SetDataLayerActiveByName(Layer, false);
	}
	for (const FName& Layer : Stage.ActivateDataLayers)
	{
		SetDataLayerActiveByName(Layer, true);
	}
}

void UTricityMissionDirectorSubsystem::CleanupMissionDataLayers(const FTricityMissionDefinition& Def)
{
	for (const FName& Layer : Def.CleanupDataLayersOnEnd)
	{
		SetDataLayerActiveByName(Layer, false);
	}
}

bool UTricityMissionDirectorSubsystem::TickDirector(float DeltaSeconds)
{
	if (PassedBannerRemainingSec > 0.0f)
	{
		PassedBannerRemainingSec = FMath::Max(0.0f, PassedBannerRemainingSec - DeltaSeconds);
		if (PassedBannerRemainingSec <= 0.0f)
		{
			const FName OutroComic = QueuedOutroComicId;
			const FName NextMission = QueuedNextMissionId;
			QueuedOutroComicId = NAME_None;
			QueuedNextMissionId = NAME_None;

			bool bPlayedComic = false;
			if (!OutroComic.IsNone())
			{
				if (UTricityComicSubsystem* Comic = UTricityComicSubsystem::Get(GetGameInstance()))
				{
					bPlayedComic = Comic->Play(OutroComic, FTricityComicDone::CreateWeakLambda(this, [this, NextMission](bool /*bSkipped*/)
					{
						if (!NextMission.IsNone())
						{
							StartMission(NextMission);
						}
					}));
				}
			}
			if (!bPlayedComic && !NextMission.IsNone())
			{
				StartMission(NextMission);
			}
		}
	}

	if (bHackActive)
	{
		const APawn* Pawn = GetPrimaryPlayerPawn();
		const bool bMovedTooFar = (Pawn != nullptr && HackMaxMoveCm > 0.0f && FVector::Dist(Pawn->GetActorLocation(), HackStartLocation) > HackMaxMoveCm);
		if ((ActiveHackMode == ETricityHackMode::TimedHold && !Pawn) || bMovedTooFar)
		{
			CancelHackSession();
		}
		else
		{
			HackElapsedSec += DeltaSeconds;
			if (ActiveHackMode == ETricityHackMode::TimedHold)
			{
				if (HackElapsedSec >= HackDurationSec)
				{
					FinishHackSession(true);
				}
			}
			else
			{
				// Animate oscillating cursor for SignalTiming and laser bar for QRAlignment
				if (ActiveHackMode == ETricityHackMode::SignalTiming || ActiveHackMode == ETricityHackMode::QRAlignment)
				{
					const float Speed = 0.65f + (static_cast<float>(HackCompletedSteps) * 0.22f);
					HackCursor01 += HackCursorDir * Speed * DeltaSeconds;
					if (HackCursor01 >= 0.96f)
					{
						HackCursor01 = 0.96f;
						HackCursorDir = -1.0f;
					}
					else if (HackCursor01 <= 0.04f)
					{
						HackCursor01 = 0.04f;
						HackCursorDir = 1.0f;
					}
				}
				if (HackElapsedSec >= HackDurationSec)
				{
					FinishHackSession(false);
				}
			}
		}
	}

	if (!bHasActiveMission || !IsMissionActive() || !ActiveMission.Stages.IsValidIndex(ActiveStageIndex))
	{
		return true;
	}

	const FTricityMissionStageSpec& Stage = ActiveMission.Stages[ActiveStageIndex];

	// 0. Automatic Lyra GAS & HealthComponent Player Death + Tracked Vehicle Integrity Check
	if (const APawn* Pawn = GetPrimaryPlayerPawn())
	{
		bool bPlayerDead = false;
		if (const UTricityHealthComponent* HealthComp = UTricityHealthComponent::FindHealthComponent(Pawn))
		{
			bPlayerDead = HealthComp->IsEliminated();
		}
		if (!bPlayerDead)
		{
			if (const UTricityAbilitySystemComponent* TricityASC = Cast<UTricityAbilitySystemComponent>(UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn)))
			{
				const bool bHasDeathTag =
					TricityASC->HasMatchingGameplayTag(TricityGameplayTags::Status_Death_Dying) ||
					TricityASC->HasMatchingGameplayTag(TricityGameplayTags::Status_Death_Dead);
				const UTricityAttributeSet* Attrs = TricityASC->GetTricityAttributes();
				if (bHasDeathTag || (Attrs && Attrs->GetHealth() <= 0.0f))
				{
					bPlayerDead = true;
				}
			}
		}
		if (bPlayerDead)
		{
			FailMission(ETricityMissionFailReason::PlayerEliminated, NSLOCTEXT("TricityMission", "PlayerDeadGAS", "You were eliminated."));
			return true;
		}
	}
	if (const AActor* Veh = TrackedMissionVehicle.Get())
	{
		if (const UTricityVehicleHealthComponent* VehHealth = UTricityVehicleHealthComponent::FindVehicleHealthComponent(Veh))
		{
			if (VehHealth->IsDestroyed())
			{
				FailMission(ETricityMissionFailReason::VehicleDestroyed, NSLOCTEXT("TricityMission", "TrackedVehDestroyedTick", "Your mission vehicle was destroyed."));
				return true;
			}
		}
	}

	// 1. Optional Stage Countdown Timer (e.g., 90s NetGrid C4 escape)
	if (Stage.StageTimeLimitSec > 0.0f)
	{
		StageTimerRemainingSec = FMath::Max(0.0f, StageTimerRemainingSec - DeltaSeconds);
		if (StageTimerRemainingSec <= 0.0f)
		{
			FailMission(ETricityMissionFailReason::TimeExpired, NSLOCTEXT("TricityMission", "TimerZero", "Objective timer expired."));
			return true;
		}
	}

	// 2. Strict Boundary Enforcement (keeps open-world gameplay focused without extra maps!)
	if (Stage.SoftBoundaryRadiusCm > 0.0f || Stage.HardBoundaryRadiusCm > 0.0f)
	{
		if (const APawn* Pawn = GetPrimaryPlayerPawn())
		{
			const float Dist2D = FVector::Dist2D(Pawn->GetActorLocation(), Stage.ZoneCenter);
			if (Stage.HardBoundaryRadiusCm > 0.0f && Dist2D > Stage.HardBoundaryRadiusCm)
			{
				FailMission(ETricityMissionFailReason::LeftMissionArea, NSLOCTEXT("TricityMission", "LeftHard", "You strayed too far from the mission zone."));
				return true;
			}
			if (Stage.SoftBoundaryRadiusCm > 0.0f && Dist2D > Stage.SoftBoundaryRadiusCm)
			{
				CurrentState = ETricityMissionState::OutOfBoundsWarning;
				OutOfBoundsRemainingSec = FMath::Max(0.0f, OutOfBoundsRemainingSec - DeltaSeconds);
				if (OutOfBoundsRemainingSec <= 0.0f)
				{
					FailMission(ETricityMissionFailReason::LeftMissionArea, NSLOCTEXT("TricityMission", "LeftGrace", "You abandoned the mission area."));
					return true;
				}
			}
			else if (CurrentState == ETricityMissionState::OutOfBoundsWarning)
			{
				CurrentState = ETricityMissionState::Active;
				OutOfBoundsRemainingSec = Stage.OutOfBoundsGraceSec;
			}
		}
	}

	return true;
}

void UTricityMissionDirectorSubsystem::HandlePostLoadMap(UWorld* LoadedWorld)
{
	if (!LoadedWorld || PendingMissionAfterMapLoad.IsNone())
	{
		return;
	}
	const FName NextMission = PendingMissionAfterMapLoad;
	PendingMissionAfterMapLoad = NAME_None;
	if (const FTricityMissionDefinition* Def = RegisteredMissions.Find(NextMission))
	{
		BeginMissionAfterMapReady(*Def);
	}
}

void UTricityMissionDirectorSubsystem::EnsureHudOverlayMounted()
{
	if (IsRunningDedicatedServer() || !GEngine || !GEngine->GameViewport)
	{
		return;
	}
	UGameViewportClient* VP = GEngine->GameViewport;
	if (HudOverlayWidget.IsValid() && HudOverlayViewport.Get() == VP)
	{
		return;
	}
	RemoveHudOverlay();
	HudOverlayWidget = SNew(STricityMissionStatusOverlay).Director(this);
	HudOverlayViewport = VP;
	VP->AddViewportWidgetContent(HudOverlayWidget.ToSharedRef(), 40);
}

void UTricityMissionDirectorSubsystem::RemoveHudOverlay()
{
	if (HudOverlayWidget.IsValid())
	{
		if (UGameViewportClient* VP = HudOverlayViewport.Get())
		{
			VP->RemoveViewportWidgetContent(HudOverlayWidget.ToSharedRef());
		}
	}
	HudOverlayWidget.Reset();
	HudOverlayViewport.Reset();
}

APawn* UTricityMissionDirectorSubsystem::GetPrimaryPlayerPawn() const
{
	if (const UWorld* World = GetWorld())
	{
		if (const APlayerController* PC = World->GetFirstPlayerController())
		{
			return PC->GetPawn();
		}
	}
	return nullptr;
}

void UTricityMissionDirectorSubsystem::RegisterDefaultVerticalSliceMissions()
{
	// Built-in template for Chapter 1 Mission 1 (Borrowed Iron) demonstrating strict bounds & Data Layer reuse
	FTricityMissionDefinition BorrowedIron;
	BorrowedIron.MissionId = TEXT("M05_BorrowedIron");
	BorrowedIron.Title = NSLOCTEXT("TricityMission", "M05Title", "Borrowed Iron");
	BorrowedIron.CompletionStoryFlag = TEXT("story.m05_borrowed_iron_complete");
	BorrowedIron.RewardCurrency = 35000;
	BorrowedIron.CleanupDataLayersOnEnd = { TEXT("DL_Mission_M05_BorrowedIron") };

	FTricityMissionStageSpec Stage1;
	Stage1.StageId = TEXT("InfiltrateYard");
	Stage1.ObjectiveText = NSLOCTEXT("TricityMission", "M05S1", "Crouch into the Motor Market yard, cut the breaker, and hack the rear bay keypad.");
	Stage1.SoftBoundaryRadiusCm = 12000.0f; // 120 m focused mission radius
	Stage1.HardBoundaryRadiusCm = 20000.0f;
	Stage1.OutOfBoundsGraceSec = 10.0f;
	Stage1.ActivateDataLayers = { TEXT("DL_Mission_M05_BorrowedIron") };
	BorrowedIron.Stages.Add(Stage1);

	FTricityMissionStageSpec Stage2;
	Stage2.StageId = TEXT("EscapeYard");
	Stage2.ObjectiveText = NSLOCTEXT("TricityMission", "M05S2", "Clear the gate switch with your 12-round Vektor P9 and evade chase cars back to Sector 13.");
	Stage2.SoftBoundaryRadiusCm = 85000.0f;
	Stage2.OutOfBoundsGraceSec = 10.0f;
	BorrowedIron.Stages.Add(Stage2);

	RegisterMission(BorrowedIron);
}

void UTricityMissionDirectorSubsystem::RegisterConsoleCommands()
{
	auto& CM = IConsoleManager::Get();
	ConsoleCommands.Add(CM.RegisterConsoleCommand(
		TEXT("tricity.mission.start"),
		TEXT("Start a registered story mission by ID (e.g. tricity.mission.start M05_BorrowedIron)."),
		FConsoleCommandWithArgsDelegate::CreateWeakLambda(this, [this](const TArray<FString>& Args)
		{
			const FName Id = Args.Num() > 0 ? FName(*Args[0]) : FName(TEXT("M05_BorrowedIron"));
			StartMission(Id);
		}),
		ECVF_Default));

	ConsoleCommands.Add(CM.RegisterConsoleCommand(
		TEXT("tricity.mission.advance"),
		TEXT("Advance active story mission to next stage or complete."),
		FConsoleCommandDelegate::CreateWeakLambda(this, [this]() { AdvanceStage(); }),
		ECVF_Default));

	ConsoleCommands.Add(CM.RegisterConsoleCommand(
		TEXT("tricity.mission.fail"),
		TEXT("Trigger MISSION FAILED on active mission for testing."),
		FConsoleCommandDelegate::CreateWeakLambda(this, [this]()
		{
			FailMission(ETricityMissionFailReason::LeftMissionArea, FText::GetEmpty());
		}),
		ECVF_Default));

	ConsoleCommands.Add(CM.RegisterConsoleCommand(
		TEXT("tricity.mission.retry"),
		TEXT("Retry last saved checkpoint without reloading level."),
		FConsoleCommandDelegate::CreateWeakLambda(this, [this]() { RetryLastCheckpoint(); }),
		ECVF_Default));

	ConsoleCommands.Add(CM.RegisterConsoleCommand(
		TEXT("tricity.mission.abandon"),
		TEXT("Abandon active mission and unload mission Data Layers."),
		FConsoleCommandDelegate::CreateWeakLambda(this, [this]() { AbandonMission(); }),
		ECVF_Default));

	ConsoleCommands.Add(CM.RegisterConsoleCommand(
		TEXT("tricity.datalayer.set"),
		TEXT("Toggle a World Partition Runtime Data Layer by name: tricity.datalayer.set <Name> <0|1>"),
		FConsoleCommandWithArgsDelegate::CreateWeakLambda(this, [this](const TArray<FString>& Args)
		{
			if (Args.Num() >= 2)
			{
				SetDataLayerActiveByName(FName(*Args[0]), FCString::Atoi(*Args[1]) != 0);
			}
		}),
		ECVF_Default));

	ConsoleCommands.Add(CM.RegisterConsoleCommand(
		TEXT("tricity.hack.keypad"),
		TEXT("Launch interactive SequenceLock keypad puzzle overlay."),
		FConsoleCommandDelegate::CreateWeakLambda(this, [this]()
		{
			StartHackPuzzle(TEXT("ConsoleKeypad"), NSLOCTEXT("TricityMission", "CmdKeypad", "VAULT KEYPAD OVERRIDE"), ETricityHackMode::SequenceLock, 20.0f, 300.0f);
		}),
		ECVF_Default));

	ConsoleCommands.Add(CM.RegisterConsoleCommand(
		TEXT("tricity.hack.signal"),
		TEXT("Launch interactive SignalTiming frequency lock puzzle overlay."),
		FConsoleCommandDelegate::CreateWeakLambda(this, [this]()
		{
			StartHackPuzzle(TEXT("ConsoleSignal"), NSLOCTEXT("TricityMission", "CmdSignal", "BANK VAULT FREQUENCY BREACH"), ETricityHackMode::SignalTiming, 18.0f, 300.0f);
		}),
		ECVF_Default));

	ConsoleCommands.Add(CM.RegisterConsoleCommand(
		TEXT("tricity.hack.qr"),
		TEXT("Launch interactive 9x9 QRAlignment scanner puzzle overlay."),
		FConsoleCommandDelegate::CreateWeakLambda(this, [this]()
		{
			StartHackPuzzle(TEXT("ConsoleQR"), NSLOCTEXT("TricityMission", "CmdQR", "CORPORATE SERVER QR SCAN"), ETricityHackMode::QRAlignment, 18.0f, 300.0f);
		}),
		ECVF_Default));

	ConsoleCommands.Add(CM.RegisterConsoleCommand(
		TEXT("tricity.hack.cancel"),
		TEXT("Cancel any active hacking minigame."),
		FConsoleCommandDelegate::CreateWeakLambda(this, [this]() { CancelHackSession(); }),
		ECVF_Default));
}
