#include "TricityNetworkModule.h"
#include "TricityUIStyle.h"
#include "TricityUIManagerSubsystem.h"
#include "TricityPhoneSubsystem.h"
#include "TricitySessionSubsystem.h"
#include "TricityMultiplayerGameFramework.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"

#if !UE_SERVER
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SNullWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	// =========================================================================
	// LAYER 6: SMARTPHONE OVERLAY (Matches User Reference Image 2 Center Phone!)
	// =========================================================================
	class STricityPhoneOverlayLayer : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(STricityPhoneOverlayLayer) {}
			SLATE_ARGUMENT(TWeakObjectPtr<UGameInstance>, GameInstance)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			GI = InArgs._GameInstance;
			ChildSlot
			[
				SNew(SOverlay)
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(360.0f).HeightOverride(600.0f)
					[
						SNew(SBorder)
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(TricityUIStyle::ObsidianSolid)
						.Padding(FMargin(16.0f, 14.0f))
						[
							SNew(SVerticalBox)
							// Status Bar: 18:47 · 5G
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().FillWidth(1.0f) [ SNew(STextBlock).Text(FText::FromString(TEXT("18:47  ·  TRICITY///"))).Font(TricityUIStyle::MakeBoldFont(11)).ColorAndOpacity(TricityUIStyle::ChandigarhGold) ]
								+ SHorizontalBox::Slot().AutoWidth() [ SNew(STextBlock).Text(FText::FromString(TEXT("5G  ·  HD"))).Font(TricityUIStyle::MakeBoldFont(10)).ColorAndOpacity(TricityUIStyle::StatusConnected) ]
							]
							// App Switcher Bar
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0) [ SNew(SButton).OnClicked_Lambda([this]() { ActiveTab = 0; RebuildBody(); return FReply::Handled(); }) [ SNew(STextBlock).Text(FText::FromString(TEXT("Home"))).Font(TricityUIStyle::MakeBoldFont(10)) ] ]
								+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2, 0) [ SNew(SButton).OnClicked_Lambda([this]() { ActiveTab = 1; RebuildBody(); return FReply::Handled(); }) [ SNew(STextBlock).Text(FText::FromString(TEXT("Calls"))).Font(TricityUIStyle::MakeBoldFont(10)) ] ]
								+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2, 0) [ SNew(SButton).OnClicked_Lambda([this]() { ActiveTab = 2; RebuildBody(); return FReply::Handled(); }) [ SNew(STextBlock).Text(FText::FromString(TEXT("Msgs"))).Font(TricityUIStyle::MakeBoldFont(10)) ] ]
								+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(4, 0, 0, 0) [ SNew(SButton).OnClicked_Lambda([this]() {
									if (UGameInstance* Inst = GI.Get())
										if (UWorld* W = Inst->GetWorld())
											if (auto* PC = Cast<ATricityMultiplayerPlayerController>(W->GetFirstPlayerController()))
												PC->ActionTogglePhone();
									return FReply::Handled();
								}) [ SNew(STextBlock).Text(FText::FromString(TEXT("Close"))).Font(TricityUIStyle::MakeBoldFont(10)) ] ]
							]
							+ SVerticalBox::Slot().FillHeight(1.0f)
							[
								SAssignNew(BodyHost, SBorder)
								.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
								.BorderBackgroundColor(TricityUIStyle::ObsidianCard)
								.Padding(12.0f)
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 8, 0, 0)
							[
								SAssignNew(FooterStatusText, STextBlock)
								.Text(FText::FromString(TEXT("Companion Unpaired · Gateway Offline (Scripted Fallback)")))
								.Font(TricityUIStyle::MakeRegularFont(9))
								.ColorAndOpacity(TricityUIStyle::TextSecondary)
							]
						]
					]
				]
			];
			RebuildBody();
		}

	private:
		TWeakObjectPtr<UGameInstance> GI;
		int32 ActiveTab = 0; // 0=Home/Contacts, 1=Calls, 2=Messages
		TSharedPtr<SBorder> BodyHost;
		TSharedPtr<STextBlock> FooterStatusText;

		void RebuildBody()
		{
			if (!BodyHost.IsValid()) return;
			UTricityPhoneSubsystem* Phone = GI.IsValid() ? GI->GetSubsystem<UTricityPhoneSubsystem>() : nullptr;
			if (Phone && FooterStatusText)
			{
				FooterStatusText->SetText(FText::FromString(Phone->GetCompanionDeviceStatus() + TEXT(" · ") + Phone->GetGatewayConnectionStatus()));
			}

			TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);
			if (ActiveTab == 0) // Home + Contacts
			{
				Box->AddSlot().AutoHeight().Padding(0, 0, 0, 8)
				[ SNew(STextBlock).Text(FText::FromString(TEXT("CONTACTS & QUICK APPS"))).Font(TricityUIStyle::MakeBoldFont(11)).ColorAndOpacity(TricityUIStyle::ChandigarhGold) ];
				if (Phone)
				{
					for (const auto& C : Phone->GetContacts())
					{
						Box->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
						[
							SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(TricityUIStyle::ObsidianGlass).Padding(10.0f)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().FillWidth(1.0f)
								[
									SNew(SVerticalBox)
									+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(C.DisplayName)).Font(TricityUIStyle::MakeBoldFont(11)).ColorAndOpacity(TricityUIStyle::TextPrimary) ]
									+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(C.RoleLabel)).Font(TricityUIStyle::MakeRegularFont(9)).ColorAndOpacity(TricityUIStyle::TextSecondary) ]
								]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
								[
									SNew(SButton).OnClicked_Lambda([this, Handle = C.Handle]() {
										if (UTricityPhoneSubsystem* Ph = GI.IsValid() ? GI->GetSubsystem<UTricityPhoneSubsystem>() : nullptr)
											Ph->StartOutgoingCall(Handle);
										ActiveTab = 1;
										RebuildBody();
										return FReply::Handled();
									})
									[ SNew(STextBlock).Text(FText::FromString(TEXT(" Call "))).Font(TricityUIStyle::MakeBoldFont(10)) ]
								]
							]
						];
					}
				}
			}
			else if (ActiveTab == 1) // Active Call Screen (matches Image 2 Ongoing Call!)
			{
				const FString Peer = Phone ? Phone->GetActiveCallPeerName() : TEXT("Raghav Malhotra");
				const FString Role = Phone ? Phone->GetActiveCallPeerRole() : TEXT("Contact · NPC");
				const bool bConnected = Phone && Phone->GetActiveCallState() == ETricityCallLifecycleState::Connected;
				const FString Endpoint = Phone ? Phone->GetActiveEndpoint() : TEXT("pc_game");

				Box->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 24, 0, 6)
				[ SNew(STextBlock).Text(FText::FromString(Peer)).Font(TricityUIStyle::MakeBoldFont(18)).ColorAndOpacity(TricityUIStyle::TextPrimary) ];
				Box->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 10)
				[ SNew(STextBlock).Text(FText::FromString(Role)).Font(TricityUIStyle::MakeRegularFont(11)).ColorAndOpacity(TricityUIStyle::TextSecondary) ];
				Box->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 0, 0, 14)
				[
					SNew(STextBlock)
					.Text(FText::FromString(bConnected ? FString::Printf(TEXT("Connected  ·  Endpoint: %s"), *Endpoint) : TEXT("No Active Call")))
					.Font(TricityUIStyle::MakeBoldFont(12))
					.ColorAndOpacity(bConnected ? TricityUIStyle::StatusConnected : TricityUIStyle::TextSecondary)
				];
				Box->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 6)
				[
					SNew(SButton).OnClicked_Lambda([this]() {
						if (UTricityPhoneSubsystem* Ph = GI.IsValid() ? GI->GetSubsystem<UTricityPhoneSubsystem>() : nullptr)
						{
							Ph->RequestDeviceHandoff(TEXT("android_companion"), TEXT("handoff_demo_tok"));
							Ph->CompleteDeviceHandoff(TEXT("handoff_demo_tok"), false); // Safe rollback demo when companion offline!
						}
						RebuildBody();
						return FReply::Handled();
					})
					[ SNew(STextBlock).Text(FText::FromString(TEXT(" Test Handoff (Safe Rollback) "))).Font(TricityUIStyle::MakeBoldFont(10)) ]
				];
				Box->AddSlot().AutoHeight().HAlign(HAlign_Center).Padding(0, 12)
				[
					SNew(SButton).ButtonStyle(FCoreStyle::Get(), "NoBorder")
					.OnClicked_Lambda([this]() {
						if (UTricityPhoneSubsystem* Ph = GI.IsValid() ? GI->GetSubsystem<UTricityPhoneSubsystem>() : nullptr)
							Ph->RejectOrEndCall();
						RebuildBody();
						return FReply::Handled();
					})
					[
						SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(TricityUIStyle::StatusDanger).Padding(FMargin(24.0f, 10.0f))
						[ SNew(STextBlock).Text(FText::FromString(TEXT("HANG UP"))).Font(TricityUIStyle::MakeBoldFont(12)).ColorAndOpacity(TricityUIStyle::TricolorWhite) ]
					]
				];
			}
			else // Messages
			{
				Box->AddSlot().AutoHeight().Padding(0, 0, 0, 8)
				[ SNew(STextBlock).Text(FText::FromString(TEXT("MESSAGES"))).Font(TricityUIStyle::MakeBoldFont(11)).ColorAndOpacity(TricityUIStyle::ChandigarhGold) ];
				if (Phone)
				{
					for (const auto& M : Phone->GetMessages())
					{
						Box->AddSlot().AutoHeight().Padding(0, 0, 0, 6)
						[
							SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(TricityUIStyle::ObsidianGlass).Padding(8.0f)
							[
								SNew(SVerticalBox)
								+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(M.SenderName + TEXT("  ·  ") + M.TimestampText)).Font(TricityUIStyle::MakeBoldFont(10)).ColorAndOpacity(TricityUIStyle::ChandigarhGold) ]
								+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(M.Body)).Font(TricityUIStyle::MakeRegularFont(10)).ColorAndOpacity(TricityUIStyle::TextPrimary).AutoWrapText(true) ]
							]
						];
					}
					Box->AddSlot().AutoHeight().Padding(0, 8, 0, 0)
					[
						SNew(SButton).OnClicked_Lambda([this]() {
							if (UTricityPhoneSubsystem* Ph = GI.IsValid() ? GI->GetSubsystem<UTricityPhoneSubsystem>() : nullptr)
								Ph->SendMessageToContact(TEXT("npc_rohan_pg"), TEXT("Checking PG Sector 82A gate timing."));
							RebuildBody();
							return FReply::Handled();
						})
						[ SNew(STextBlock).Text(FText::FromString(TEXT(" Ping PG Caretaker (NPC) "))).Font(TricityUIStyle::MakeBoldFont(10)) ]
					];
				}
			}
			BodyHost->SetContent(Box);
		}
	};

	// =========================================================================
	// LAYER 7: MULTIPLAYER SESSION / PLAYER LIST / DIAGNOSTICS OVERLAY (E17)
	// =========================================================================
	class STricityMultiplayerOverlayLayer : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(STricityMultiplayerOverlayLayer) {}
			SLATE_ARGUMENT(TWeakObjectPtr<UGameInstance>, GameInstance)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			GI = InArgs._GameInstance;
			ChildSlot
			[
				SNew(SOverlay)
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(640.0f).HeightOverride(480.0f)
					[
						SNew(SBorder)
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(TricityUIStyle::ObsidianGlass)
						.Padding(20.0f)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().FillWidth(1.0f) [ SNew(STextBlock).Text(FText::FromString(TEXT("MULTIPLAYER SESSION & PLAYER ROSTER"))).Font(TricityUIStyle::MakeItalicFont(18)).ColorAndOpacity(TricityUIStyle::ChandigarhGold) ]
								+ SHorizontalBox::Slot().AutoWidth() [ SNew(SButton).OnClicked_Lambda([this]() {
									if (UGameInstance* Inst = GI.Get())
										if (UWorld* W = Inst->GetWorld())
											if (auto* PC = Cast<ATricityMultiplayerPlayerController>(W->GetFirstPlayerController()))
												PC->ActionToggleMultiplayerOverlay();
									return FReply::Handled();
								}) [ SNew(STextBlock).Text(FText::FromString(TEXT(" CLOSE [F6] "))).Font(TricityUIStyle::MakeBoldFont(10)) ] ]
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
							[
								SAssignNew(SessionSummaryText, STextBlock).Font(TricityUIStyle::MakeBoldFont(11)).ColorAndOpacity(TricityUIStyle::StatusConnected)
							]
							+ SVerticalBox::Slot().FillHeight(1.0f)
							[
								SAssignNew(RosterScroll, SScrollBox)
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
								[
									SNew(SButton).OnClicked_Lambda([this]() {
										if (UGameInstance* Inst = GI.Get())
											if (UWorld* W = Inst->GetWorld())
												if (auto* PC = Cast<ATricityMultiplayerPlayerController>(W->GetFirstPlayerController()))
													PC->Server_SaveMyStateNow();
										return FReply::Handled();
									})
									[ SNew(STextBlock).Text(FText::FromString(TEXT(" Save State "))).Font(TricityUIStyle::MakeBoldFont(10)) ]
								]
								+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
								[
									SNew(SButton).OnClicked_Lambda([this]() {
										if (UGameInstance* Inst = GI.Get())
											if (auto* S = Inst->GetSubsystem<UTricitySessionSubsystem>()) S->ShowEOSInviteOverlay();
										RefreshRoster();
										return FReply::Handled();
									})
									[ SNew(STextBlock).Text(FText::FromString(TEXT(" Invite (EOS) "))).Font(TricityUIStyle::MakeBoldFont(10)) ]
								]
								+ SHorizontalBox::Slot().FillWidth(1.0f) [ SNullWidget::NullWidget ]
								+ SHorizontalBox::Slot().AutoWidth()
								[
									SNew(SButton).ButtonStyle(FCoreStyle::Get(), "NoBorder")
									.OnClicked_Lambda([this]() {
										if (UGameInstance* Inst = GI.Get())
											if (UWorld* W = Inst->GetWorld())
												if (auto* PC = Cast<ATricityMultiplayerPlayerController>(W->GetFirstPlayerController()))
													PC->TricityDisconnect();
										return FReply::Handled();
									})
									[
										SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(TricityUIStyle::StatusDanger).Padding(FMargin(14.0f, 6.0f))
										[ SNew(STextBlock).Text(FText::FromString(TEXT("DISCONNECT"))).Font(TricityUIStyle::MakeBoldFont(11)).ColorAndOpacity(TricityUIStyle::TricolorWhite) ]
									]
								]
							]
						]
					]
				]
			];
			RefreshRoster();
			RegisterActiveTimer(0.5f, FWidgetActiveTimerDelegate::CreateSP(this, &STricityMultiplayerOverlayLayer::OnTimer));
		}

	private:
		TWeakObjectPtr<UGameInstance> GI;
		TSharedPtr<STextBlock> SessionSummaryText;
		TSharedPtr<SScrollBox> RosterScroll;

		void RefreshRoster()
		{
			UGameInstance* Inst = GI.Get();
			UWorld* W = Inst ? Inst->GetWorld() : nullptr;
			if (!W || !RosterScroll.IsValid()) return;
			RosterScroll->ClearChildren();

			if (ATricityMultiplayerGameState* GS = W->GetGameState<ATricityMultiplayerGameState>())
			{
				if (SessionSummaryText)
				{
					SessionSummaryText->SetText(FText::FromString(FString::Printf(
						TEXT("Session: %s  |  Players: %d/%d  |  Server Tick: %.1f Hz (%.1f ms)  |  RepActors: %d"),
						*GS->SessionTitle, GS->ConnectedPlayerCount, GS->MaxPlayers, GS->ServerTickRateHz, GS->ServerFrameTimeMs, GS->ActiveReplicatedActorCount)));
				}
				for (APlayerState* BasePS : GS->PlayerArray)
				{
					ATricityMultiplayerPlayerState* TPS = Cast<ATricityMultiplayerPlayerState>(BasePS);
					const FString Name = TPS ? TPS->DisplayHandle : (BasePS ? BasePS->GetPlayerName() : TEXT("Player"));
					const FString State = TPS
						? FString::Printf(TEXT("ID:%s  ·  %s  ·  Wep:%s  ·  HP:%d%%  ·  %.0f ms"),
							*TPS->TricityPlayerId, TPS->bIsDrivingVehicle ? TEXT("DRIVING") : TEXT("ON FOOT"), *TPS->ActiveWeaponLabel, FMath::RoundToInt(TPS->HealthNormalized * 100.0f), TPS->GetPingInMilliseconds())
						: TEXT("Connected");
					RosterScroll->AddSlot().Padding(0, 0, 0, 6)
					[
						SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(TricityUIStyle::ObsidianCard).Padding(10.0f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.0f) [ SNew(STextBlock).Text(FText::FromString(Name)).Font(TricityUIStyle::MakeBoldFont(12)).ColorAndOpacity(TricityUIStyle::TextPrimary) ]
							+ SHorizontalBox::Slot().AutoWidth() [ SNew(STextBlock).Text(FText::FromString(State)).Font(TricityUIStyle::MakeRegularFont(10)).ColorAndOpacity(TricityUIStyle::TextSecondary) ]
						]
					];
				}
			}
		}

		EActiveTimerReturnType OnTimer(double, float)
		{
			RefreshRoster();
			return EActiveTimerReturnType::Continue;
		}
	};
}

TSharedRef<SWidget> CreateTricityPhoneOverlayLayer(UGameInstance* GI)
{
	return SNew(STricityPhoneOverlayLayer).GameInstance(GI);
}

TSharedRef<SWidget> CreateTricityMultiplayerOverlayLayer(UGameInstance* GI)
{
	return SNew(STricityMultiplayerOverlayLayer).GameInstance(GI);
}
#endif // !UE_SERVER
