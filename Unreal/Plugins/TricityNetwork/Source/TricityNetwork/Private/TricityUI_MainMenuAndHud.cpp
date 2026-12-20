#include "TricityProductionUIHost.h"
#include "TricityNetworkModule.h"
#include "TricityUIManagerSubsystem.h"
#include "TricityUIStyle.h"
#include "TricityGameInstance.h"
#include "TricitySessionSubsystem.h"
#include "TricityGraphicsOrchestrator.h"
#include "TricityMapDataSubsystem.h"
#include "TricityMultiplayerCharacter.h"
#include "TricityMultiplayerGameFramework.h"
#include "TricityNetworkedVehicleComponent.h"
#include "TricityVehicleBase.h"
#include "TricityVehicleInteractionComponent.h"
#include "TricityInventoryComponent.h"
#include "TricityEquipmentManagerComponent.h"
#include "TricityHealthComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/Paths.h"
#include "WheeledVehiclePawn.h"

#if !UE_SERVER
#include "Rendering/SlateRenderTransform.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

// Forward declarations of independent layer widgets defined in sibling files
TSharedRef<SWidget> CreateTricityFullScreenMapLayer(UGameInstance* GI);
TSharedRef<SWidget> CreateTricityInventoryOverlayLayer(UGameInstance* GI);
TSharedRef<SWidget> CreateTricityPhoneOverlayLayer(UGameInstance* GI);
TSharedRef<SWidget> CreateTricityMultiplayerOverlayLayer(UGameInstance* GI);

namespace
{
	TSharedRef<SWidget> BuildTricityWordmarkWidget(int32 MainSize = 44, int32 SubSize = 11)
	{
		return SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("TRICITY")))
					.Font(TricityUIStyle::MakeItalicFont(MainSize))
					.ColorAndOpacity(TricityUIStyle::TricolorWhite)
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(6.0f, 0.0f, 0.0f, 0.0f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(FText::FromString(TEXT("/"))).Font(TricityUIStyle::MakeItalicFont(MainSize)).ColorAndOpacity(TricityUIStyle::TricolorSaffron)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(FText::FromString(TEXT("/"))).Font(TricityUIStyle::MakeItalicFont(MainSize)).ColorAndOpacity(TricityUIStyle::TricolorWhite)
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(FText::FromString(TEXT("/"))).Font(TricityUIStyle::MakeItalicFont(MainSize)).ColorAndOpacity(TricityUIStyle::TricolorGreen)
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(2.0f, 2.0f, 0.0f, 0.0f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(TEXT("O P E N   W O R L D   P R O T O T Y P E")))
				.Font(TricityUIStyle::MakeBoldFont(SubSize))
				.ColorAndOpacity(TricityUIStyle::ChandigarhGold)
			];
	}

	// =========================================================================
	// LAYER 1: PRODUCTION MAIN MENU (Matches User Reference Image 1)
	// =========================================================================
	enum class EMainMenuPanel : uint8
	{
		Overview, FreeRoam, Online, HostSession, JoinSession, ServerBrowser, LoadGame, Settings, Credits
	};

	class STricityMainMenuLayer : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(STricityMainMenuLayer) {}
			SLATE_ARGUMENT(TWeakObjectPtr<UGameInstance>, GameInstance)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			GI = InArgs._GameInstance;
			if (UGameInstance* Inst = GI.Get())
			{
				if (UTricityUIManagerSubsystem* UI = Inst->GetSubsystem<UTricityUIManagerSubsystem>())
				{
					Backdrops = UI->DiscoverBackdropArtworkPaths();
				}
			}
			ActiveBrush = (Backdrops.Num() > 0)
				? FTricityRuntimeTextureCache::Get().LoadPngBrushFromDisk(Backdrops[0])
				: nullptr;

			ChildSlot
			[
				SNew(SOverlay)
				// Background artwork layer (NO menu labels baked into image!)
				+ SOverlay::Slot()
				[
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(TricityUIStyle::ObsidianSolid)
					[
						ActiveBrush
							? StaticCastSharedRef<SWidget>(SNew(SImage).Image(ActiveBrush).ColorAndOpacity(FLinearColor(0.72f, 0.70f, 0.68f, 1.0f)))
							: StaticCastSharedRef<SWidget>(SNew(SSpacer))
					]
				]
				// Left dark atmospheric scrim for crisp contrast
				+ SOverlay::Slot()
				.HAlign(HAlign_Left)
				.VAlign(VAlign_Fill)
				[
					SNew(SBox).WidthOverride(420.0f)
					[
						SNew(SBorder)
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(FLinearColor(0.03f, 0.035f, 0.045f, 0.78f))
					]
				]
				// Main Menu Grid: Left Rail + Right Contextual Detail Card
				+ SOverlay::Slot()
				.Padding(44.0f, 36.0f, 44.0f, 28.0f)
				[
					SNew(SVerticalBox)
					// Top Wordmark
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 22.0f)
					[
						BuildTricityWordmarkWidget(44, 11)
					]
					// Middle: Left Navigation Rail + Right Active Panel
					+ SVerticalBox::Slot().FillHeight(1.0f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SBox).WidthOverride(305.0f)
							[
								SAssignNew(RailContainer, SVerticalBox)
							]
						]
						+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(48.0f, 0.0f, 0.0f, 0.0f).VAlign(VAlign_Top)
						[
							SAssignNew(DetailHost, SBorder)
							.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
							.BorderBackgroundColor(TricityUIStyle::ObsidianGlass)
							.Padding(FMargin(24.0f, 20.0f))
						]
					]
					// Bottom Tagline + ALPHA Version Tag (matches Image 1)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 16.0f, 0.0f, 0.0f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(STextBlock).Text(FText::FromString(TEXT("/// "))).Font(TricityUIStyle::MakeItalicFont(13)).ColorAndOpacity(TricityUIStyle::ChandigarhGold)
						]
						+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(FText::FromString(TEXT("Build the city. Explore the tricity.")))
							.Font(TricityUIStyle::MakeItalicFont(13))
							.ColorAndOpacity(TricityUIStyle::TextPrimary)
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(FText::FromString(TEXT("ALPHA  ·  PHASE 3E")))
							.Font(TricityUIStyle::MakeItalicFont(13))
							.ColorAndOpacity(TricityUIStyle::TextSecondary)
						]
					]
				]
			];

			RebuildRail();
			RebuildDetailPanel();
		}

	private:
		TWeakObjectPtr<UGameInstance> GI;
		TArray<FString> Backdrops;
		const FSlateBrush* ActiveBrush = nullptr;
		EMainMenuPanel SelectedPanel = EMainMenuPanel::Overview;
		TSharedPtr<SVerticalBox> RailContainer;
		TSharedPtr<SBorder> DetailHost;
		TSharedPtr<SEditableTextBox> DirectIpBox;
		FString FeedbackText;

		TSharedRef<SWidget> MakeMenuSlab(const FString& Label, const FString& Badge, bool bActive, bool bEnabled, TFunction<void()> OnClick)
		{
			const FLinearColor Bg = bActive ? TricityUIStyle::ChandigarhGold : (bEnabled ? TricityUIStyle::ObsidianGlass : FLinearColor(0.06f, 0.06f, 0.07f, 0.55f));
			const FLinearColor Fg = bActive ? TricityUIStyle::TextDarkOnGold : (bEnabled ? TricityUIStyle::TextPrimary : FLinearColor(0.45f, 0.47f, 0.50f, 0.85f));
			const FString Prefix = bActive ? TEXT(">  ") : TEXT("   ");

			return SNew(SBox).Padding(FMargin(0.0f, 0.0f, 0.0f, 6.0f))
			[
				SNew(SButton)
				.IsEnabled(bEnabled)
				.ButtonStyle(FCoreStyle::Get(), "NoBorder")
				.ContentPadding(FMargin(0.0f))
				.OnClicked_Lambda([OnClick]() { if (OnClick) OnClick(); return FReply::Handled(); })
				[
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(Bg)
					.Padding(FMargin(14.0f, 9.0f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(FText::FromString(Prefix + Label))
							.Font(TricityUIStyle::MakeItalicFont(14))
							.ColorAndOpacity(Fg)
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Text(FText::FromString(Badge))
							.Font(TricityUIStyle::MakeBoldFont(9))
							.ColorAndOpacity(bActive ? TricityUIStyle::TextDarkOnGold : TricityUIStyle::ChandigarhGold)
						]
					]
				]
			];
		}

		void CloseMenuIntoGame()
		{
			if (UGameInstance* Inst = GI.Get())
			{
				if (UTricityUIManagerSubsystem* UI = Inst->GetSubsystem<UTricityUIManagerSubsystem>())
				{
					UI->SetLayerVisible(ETricityUILayer::PauseMenu, false);
				}
				if (UWorld* W = Inst->GetWorld())
				{
					if (APlayerController* PC = W->GetFirstPlayerController())
					{
						PC->bShowMouseCursor = false;
						PC->SetInputMode(FInputModeGameOnly());
					}
				}
			}
		}

		void RebuildRail()
		{
			if (!RailContainer.IsValid()) return;
			RailContainer->ClearChildren();

			bool bHasSave = false;
			if (UGameInstance* Inst = GI.Get())
			{
				if (auto* P = Inst->GetSubsystem<UTricityPersistenceSubsystem>())
					bHasSave = P->HasSavedPlayerRecord(TEXT("plr_host_01")) || P->HasSavedPlayerRecord(TEXT("plr_tricity_01"));
			}

			RailContainer->AddSlot().AutoHeight()
			[
				MakeMenuSlab(TEXT("CONTINUE"), bHasSave ? TEXT("READY") : TEXT("RESUME"), SelectedPanel == EMainMenuPanel::Overview, true, [this]() {
					CloseMenuIntoGame();
				})
			];
			RailContainer->AddSlot().AutoHeight()
			[
				MakeMenuSlab(TEXT("STORY MODE"), TEXT("LOCKED"), false, false, nullptr)
			];
			RailContainer->AddSlot().AutoHeight()
			[
				MakeMenuSlab(TEXT("FREE ROAM"), TEXT("MAPS"), SelectedPanel == EMainMenuPanel::FreeRoam, true, [this]() {
					SelectedPanel = EMainMenuPanel::FreeRoam; RebuildRail(); RebuildDetailPanel();
				})
			];
			RailContainer->AddSlot().AutoHeight()
			[
				MakeMenuSlab(TEXT("ONLINE"), TEXT("EOS/LAN"), SelectedPanel == EMainMenuPanel::Online, true, [this]() {
					SelectedPanel = EMainMenuPanel::Online; RebuildRail(); RebuildDetailPanel();
				})
			];
			RailContainer->AddSlot().AutoHeight()
			[
				MakeMenuSlab(TEXT("HOST SESSION"), TEXT("LISTEN"), SelectedPanel == EMainMenuPanel::HostSession, true, [this]() {
					SelectedPanel = EMainMenuPanel::HostSession; RebuildRail(); RebuildDetailPanel();
				})
			];
			RailContainer->AddSlot().AutoHeight()
			[
				MakeMenuSlab(TEXT("JOIN SESSION"), TEXT("DIRECT IP"), SelectedPanel == EMainMenuPanel::JoinSession, true, [this]() {
					SelectedPanel = EMainMenuPanel::JoinSession; RebuildRail(); RebuildDetailPanel();
				})
			];
			RailContainer->AddSlot().AutoHeight()
			[
				MakeMenuSlab(TEXT("SERVER BROWSER"), TEXT("LAN"), SelectedPanel == EMainMenuPanel::ServerBrowser, true, [this]() {
					SelectedPanel = EMainMenuPanel::ServerBrowser;
					if (UGameInstance* Inst = GI.Get())
						if (auto* S = Inst->GetSubsystem<UTricitySessionSubsystem>()) S->FindLANSessions();
					RebuildRail(); RebuildDetailPanel();
				})
			];
			RailContainer->AddSlot().AutoHeight()
			[
				MakeMenuSlab(TEXT("LOAD GAME"), TEXT("SAVES"), SelectedPanel == EMainMenuPanel::LoadGame, true, [this]() {
					SelectedPanel = EMainMenuPanel::LoadGame; RebuildRail(); RebuildDetailPanel();
				})
			];
			RailContainer->AddSlot().AutoHeight()
			[
				MakeMenuSlab(TEXT("SETTINGS"), TEXT("GRAPHICS"), SelectedPanel == EMainMenuPanel::Settings, true, [this]() {
					SelectedPanel = EMainMenuPanel::Settings; RebuildRail(); RebuildDetailPanel();
				})
			];
			RailContainer->AddSlot().AutoHeight()
			[
				MakeMenuSlab(TEXT("CREDITS"), TEXT(""), SelectedPanel == EMainMenuPanel::Credits, true, [this]() {
					SelectedPanel = EMainMenuPanel::Credits; RebuildRail(); RebuildDetailPanel();
				})
			];
			RailContainer->AddSlot().AutoHeight()
			[
				MakeMenuSlab(TEXT("EXIT"), TEXT(""), false, true, [this]() {
					if (UGameInstance* Inst = GI.Get())
						if (UWorld* W = Inst->GetWorld())
							UKismetSystemLibrary::QuitGame(W, W->GetFirstPlayerController(), EQuitPreference::Quit, false);
				})
			];
		}

		TSharedRef<SWidget> MakeGoldActionButton(const FString& Text, TFunction<void()> OnClick)
		{
			return SNew(SButton)
				.ButtonStyle(FCoreStyle::Get(), "NoBorder")
				.OnClicked_Lambda([OnClick]() { if (OnClick) OnClick(); return FReply::Handled(); })
				[
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(TricityUIStyle::ChandigarhGold)
					.Padding(FMargin(18.0f, 10.0f))
					[
						SNew(STextBlock)
						.Text(FText::FromString(Text))
						.Font(TricityUIStyle::MakeBoldFont(12))
						.ColorAndOpacity(TricityUIStyle::TextDarkOnGold)
					]
				];
		}

		void RebuildDetailPanel()
		{
			if (!DetailHost.IsValid()) return;
			TSharedRef<SVerticalBox> Box = SNew(SVerticalBox);

			auto AddHeading = [&](const FString& Title, const FString& Sub)
			{
				Box->AddSlot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 6.0f)
				[
					SNew(STextBlock).Text(FText::FromString(Title)).Font(TricityUIStyle::MakeItalicFont(22)).ColorAndOpacity(TricityUIStyle::ChandigarhGold)
				];
				Box->AddSlot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 16.0f)
				[
					SNew(STextBlock).Text(FText::FromString(Sub)).Font(TricityUIStyle::MakeRegularFont(12)).ColorAndOpacity(TricityUIStyle::TextSecondary).AutoWrapText(true)
				];
			};

			if (SelectedPanel == EMainMenuPanel::Overview)
			{
				AddHeading(TEXT("TRICITY OPEN WORLD PROTOTYPE"),
					TEXT("Authoritative Unreal Engine 5.3.2 multiplayer simulation spanning Mohali Sector 82A and Chandigarh Sukhna Lake. Choose Host Session or Join Session on the left rail to start LAN multiplayer."));
				Box->AddSlot().AutoHeight().Padding(0.0f, 8.0f)
				[
					MakeGoldActionButton(TEXT("HOST MULTIPLAYER LAN (NETWORKLAB)"), [this]() {
						if (UGameInstance* Inst = GI.Get())
							if (auto* S = Inst->GetSubsystem<UTricitySessionSubsystem>())
								S->HostLANSession(TEXT("/Game/Tricity_UT/Simulation/Tricity_NetworkLab"), TEXT("Tricity NetworkLab LAN"), 8);
					})
				];
			}
			else if (SelectedPanel == EMainMenuPanel::FreeRoam)
			{
				AddHeading(TEXT("FREE ROAM REGIONS"), TEXT("Select a verified playable Unreal level. Loading screens appear ONLY for full map transitions (never during World Partition streaming)."));
				const TArray<TPair<FString, FString>> Maps = {
					{ TEXT("Tricity NetworkLab (Multiplayer Sandbox)"), TEXT("/Game/Tricity_UT/Simulation/Tricity_NetworkLab") },
					{ TEXT("Chandigarh Sukhna Lake — Level 2 Realism"), TEXT("/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Realism") },
					{ TEXT("Chandigarh Sukhna Lake — Stabilized Baseline"), TEXT("/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Stab") },
					{ TEXT("Tricity Vehicle Lab"), TEXT("/Game/Tricity_UT/Simulation/Tricity_VehicleLab") }
				};
				for (const auto& M : Maps)
				{
					Box->AddSlot().AutoHeight().Padding(0.0f, 4.0f)
					[
						MakeGoldActionButton(TEXT("LAUNCH: ") + M.Key, [this, M]() {
							if (UGameInstance* Inst = GI.Get())
								if (auto* UI = Inst->GetSubsystem<UTricityUIManagerSubsystem>())
									UI->BeginAsyncLevelLoad(M.Value, true, M.Key);
						})
					];
				}
			}
			else if (SelectedPanel == EMainMenuPanel::Online)
			{
				FString Diag = TEXT("Unavailable");
				if (UGameInstance* Inst = GI.Get())
					if (auto* S = Inst->GetSubsystem<UTricitySessionSubsystem>()) Diag = S->GetOnlineBackendDiagnostic();
				AddHeading(TEXT("ONLINE SERVICES & EOS STATUS"), Diag);
				Box->AddSlot().AutoHeight().Padding(0.0f, 6.0f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(TEXT("Epic Online Services (EOS) requires authorized Epic Developer Portal ProductId, SandboxId, DeploymentId, and ClientCredentials in Config/EOS/DefaultEngine_EOS_DevTemplate.ini. Local LAN Listen Server (OnlineSubsystemNull) is 100% active right now without cloud credentials.")))
					.Font(TricityUIStyle::MakeRegularFont(12))
					.ColorAndOpacity(TricityUIStyle::TextPrimary)
					.AutoWrapText(true)
				];
			}
			else if (SelectedPanel == EMainMenuPanel::HostSession)
			{
				AddHeading(TEXT("HOST LOCAL LISTEN SERVER (UDP 7777)"), TEXT("Starts an authoritative UE 5.3.2 Listen Server hosting up to 8 players over LAN / localhost. Other Tricity instances can connect immediately via Server Browser or Direct IP 127.0.0.1:7777."));
				Box->AddSlot().AutoHeight().Padding(0.0f, 6.0f)
				[
					MakeGoldActionButton(TEXT("START LISTEN SERVER: TRICITY_NETWORKLAB"), [this]() {
						if (UGameInstance* Inst = GI.Get())
							if (auto* S = Inst->GetSubsystem<UTricitySessionSubsystem>())
								S->HostLANSession(TEXT("/Game/Tricity_UT/Simulation/Tricity_NetworkLab"), TEXT("Tricity NetworkLab LAN"), 8);
					})
				];
				Box->AddSlot().AutoHeight().Padding(0.0f, 6.0f)
				[
					MakeGoldActionButton(TEXT("START LISTEN SERVER: SUKHNA LAKE REALISM"), [this]() {
						if (UGameInstance* Inst = GI.Get())
							if (auto* S = Inst->GetSubsystem<UTricitySessionSubsystem>())
								S->HostLANSession(TEXT("/Game/Tricity_UT/Simulation/Tricity_SukhnaLake_Realism"), TEXT("Sukhna Lake LAN"), 8);
					})
				];
			}
			else if (SelectedPanel == EMainMenuPanel::JoinSession)
			{
				AddHeading(TEXT("JOIN SESSION VIA DIRECT IP"), TEXT("Enter the Listen Server IPv4 address and port (default 127.0.0.1:7777 for local multi-instance testing):"));
				Box->AddSlot().AutoHeight().Padding(0.0f, 8.0f)
				[
					SAssignNew(DirectIpBox, SEditableTextBox)
					.Text(FText::FromString(TEXT("127.0.0.1:7777")))
					.Font(TricityUIStyle::MakeBoldFont(14))
				];
				Box->AddSlot().AutoHeight().Padding(0.0f, 10.0f)
				[
					MakeGoldActionButton(TEXT("CONNECT TO HOST"), [this]() {
						const FString Addr = DirectIpBox.IsValid() ? DirectIpBox->GetText().ToString() : TEXT("127.0.0.1:7777");
						if (UGameInstance* Inst = GI.Get())
							if (auto* S = Inst->GetSubsystem<UTricitySessionSubsystem>())
								S->JoinDirectIP(Addr);
					})
				];
			}
			else if (SelectedPanel == EMainMenuPanel::ServerBrowser)
			{
				AddHeading(TEXT("LAN SERVER BROWSER"), TEXT("Discovered OnlineSubsystemNull LAN hosts on UDP broadcast:"));
				if (UGameInstance* Inst = GI.Get())
				{
					if (auto* S = Inst->GetSubsystem<UTricitySessionSubsystem>())
					{
						Box->AddSlot().AutoHeight().Padding(0.0f, 4.0f)
						[
							SNew(STextBlock).Text(FText::FromString(S->GetLastStatusMessage())).Font(TricityUIStyle::MakeBoldFont(11)).ColorAndOpacity(TricityUIStyle::StatusConnected)
						];
						for (const auto& Sess : S->GetDiscoveredSessions())
						{
							const FString RowLabel = FString::Printf(TEXT("%s  |  Slots %d/%d  |  %d ms"), *Sess.SessionName, Sess.MaxSlots - Sess.OpenSlots, Sess.MaxSlots, Sess.PingMs);
							Box->AddSlot().AutoHeight().Padding(0.0f, 4.0f)
							[
								MakeGoldActionButton(TEXT("JOIN: ") + RowLabel, [this, Idx = Sess.SearchIndex]() {
									if (UGameInstance* G = GI.Get())
										if (auto* Sub = G->GetSubsystem<UTricitySessionSubsystem>()) Sub->JoinDiscoveredSession(Idx);
								})
							];
						}
					}
				}
				Box->AddSlot().AutoHeight().Padding(0.0f, 10.0f)
				[
					MakeGoldActionButton(TEXT("REFRESH LAN SESSIONS"), [this]() {
						if (UGameInstance* Inst = GI.Get())
							if (auto* S = Inst->GetSubsystem<UTricitySessionSubsystem>()) S->FindLANSessions();
						RebuildDetailPanel();
					})
				];
			}
			else if (SelectedPanel == EMainMenuPanel::LoadGame)
			{
				AddHeading(TEXT("SAVED PLAYER PROFILES"), TEXT("Server-authoritative snapshots stored in Saved/TricityPersistence/:"));
				if (UGameInstance* Inst = GI.Get())
				{
					if (auto* P = Inst->GetSubsystem<UTricityPersistenceSubsystem>())
					{
						Box->AddSlot().AutoHeight().Padding(0.0f, 4.0f)
						[
							SNew(STextBlock).Text(FText::FromString(TEXT("Directory: ") + P->GetPersistenceDirectory())).Font(TricityUIStyle::MakeRegularFont(11)).ColorAndOpacity(TricityUIStyle::TextSecondary)
						];
						Box->AddSlot().AutoHeight().Padding(0.0f, 8.0f)
						[
							MakeGoldActionButton(TEXT("RESUME SAVED SESSION"), [this]() { CloseMenuIntoGame(); })
						];
					}
				}
			}
			else if (SelectedPanel == EMainMenuPanel::Settings)
			{
				AddHeading(TEXT("GRAPHICS & PERFORMANCE PRESETS"), TEXT("Managed via UTricityGraphicsOrchestratorSubsystem. Permanent UE5.3.2 invariant landscape.SupportGPUCulling=0 is always preserved."));
				const TArray<TPair<FString, ETricityGraphicsProfile>> Profiles = {
					{ TEXT("Windows Low (High FPS)"), ETricityGraphicsProfile::WindowsLow },
					{ TEXT("Windows Medium (Balanced)"), ETricityGraphicsProfile::WindowsMedium },
					{ TEXT("Windows High (Lumen + VSM)"), ETricityGraphicsProfile::WindowsHigh },
					{ TEXT("Windows Epic"), ETricityGraphicsProfile::WindowsEpic }
				};
				for (const auto& P : Profiles)
				{
					Box->AddSlot().AutoHeight().Padding(0.0f, 4.0f)
					[
						MakeGoldActionButton(TEXT("APPLY PRESET: ") + P.Key, [this, Prof = P.Value, Label = P.Key]() {
							if (UGameInstance* Inst = GI.Get())
								if (auto* Gfx = Inst->GetSubsystem<UTricityGraphicsOrchestratorSubsystem>())
									Gfx->ApplySettings(Gfx->MakeProfileSettings(Prof), true);
							FeedbackText = TEXT("Applied ") + Label;
							RebuildDetailPanel();
						})
					];
				}
			}
			else if (SelectedPanel == EMainMenuPanel::Credits)
			{
				AddHeading(TEXT("TRICITY CREDITS & LICENSES"), TEXT("Chandigarh · Mohali · Panchkula Open World Prototype (UE 5.3.2)\nMap Data: OpenStreetMap (ODbL), Overture Maps, Copernicus DEM\nEngine: Unreal Engine 5.3.2 + Chaos Vehicles + ReplicationGraph + OnlineSubsystemNull/EOS."));
			}

			if (!FeedbackText.IsEmpty())
			{
				Box->AddSlot().AutoHeight().Padding(0.0f, 12.0f, 0.0f, 0.0f)
				[
					SNew(STextBlock).Text(FText::FromString(FeedbackText)).Font(TricityUIStyle::MakeBoldFont(11)).ColorAndOpacity(TricityUIStyle::StatusConnected)
				];
			}

			DetailHost->SetContent(Box);
		}
	};

	// =========================================================================
	// LAYER 2: GAMEPLAY HUD (Matches User Reference Image 2)
	// Event/4Hz-polled clean Slate HUD — ZERO per-frame widget allocations
	// =========================================================================
	class STricityGameplayHudLayer : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(STricityGameplayHudLayer) {}
			SLATE_ARGUMENT(TWeakObjectPtr<UGameInstance>, GameInstance)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			GI = InArgs._GameInstance;
			const FString TilePath = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Tricity_UT/UI/MapTiles/tiles_z1/tile_82a.png"));
			MinimapBrush = FTricityRuntimeTextureCache::Get().LoadPngBrushFromDisk(TilePath);

			ChildSlot
			[
				SNew(SOverlay)
				// Top-Left compact TRICITY/// badge
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(20.0f, 16.0f)
				[
					BuildTricityWordmarkWidget(20, 8)
				]
				// Top-Right frosted Player Pill (matches Image 2: Player_Arjun98 / Lv.24 / INR / Rep / Net status)
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(20.0f, 16.0f)
				[
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(TricityUIStyle::ObsidianGlass)
					.Padding(FMargin(16.0f, 10.0f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 16.0f, 0.0f)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SAssignNew(PlayerNameText, STextBlock).Text(FText::FromString(TEXT("Player_Arjun98"))).Font(TricityUIStyle::MakeBoldFont(13)).ColorAndOpacity(TricityUIStyle::TextPrimary)
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 0.0f)
							[
								SAssignNew(PlayerLevelText, STextBlock).Text(FText::FromString(TEXT("Lv. 24  ·  HP 100%"))).Font(TricityUIStyle::MakeRegularFont(10)).ColorAndOpacity(TricityUIStyle::ChandigarhGold)
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f, 0.0f, 0.0f)
							[
								SNew(SBox).WidthOverride(130.0f).HeightOverride(4.0f)
								[
									SAssignNew(HealthBar, SProgressBar).Percent(1.0f).FillColorAndOpacity(TricityUIStyle::ChandigarhGold)
								]
							]
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.0f, 0.0f, 16.0f, 0.0f)
						[
							SAssignNew(CurrencyText, STextBlock).Text(FText::FromString(TEXT("INR 12,54,230"))).Font(TricityUIStyle::MakeBoldFont(13)).ColorAndOpacity(TricityUIStyle::ChandigarhGold)
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SAssignNew(NetStatusText, STextBlock).Text(FText::FromString(TEXT("LAN · 0 ms"))).Font(TricityUIStyle::MakeBoldFont(11)).ColorAndOpacity(TricityUIStyle::StatusConnected)
						]
					]
				]
				// Bottom-Left Minimap + Region/Time bar (matches Image 2!)
				+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(20.0f, 0.0f, 0.0f, 20.0f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBorder)
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(TricityUIStyle::ChandigarhGold)
						.Padding(2.0f)
						[
							SNew(SBox).WidthOverride(168.0f).HeightOverride(168.0f)
							[
								SNew(SOverlay)
								+ SOverlay::Slot()
								[
									MinimapBrush
										? StaticCastSharedRef<SWidget>(SNew(SImage).Image(MinimapBrush))
										: StaticCastSharedRef<SWidget>(SNew(SBorder).BorderBackgroundColor(TricityUIStyle::ObsidianSolid))
								]
								+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.0f, 3.0f)
								[
									SNew(STextBlock).Text(FText::FromString(TEXT("N"))).Font(TricityUIStyle::MakeBoldFont(10)).ColorAndOpacity(TricityUIStyle::ChandigarhGold)
								]
								+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
								[
									SNew(STextBlock).Text(FText::FromString(TEXT("^"))).Font(TricityUIStyle::MakeBoldFont(16)).ColorAndOpacity(TricityUIStyle::ChandigarhGold)
								]
							]
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 6.0f, 0.0f, 0.0f)
					[
						SNew(SBorder)
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(TricityUIStyle::ObsidianGlass)
						.Padding(FMargin(10.0f, 5.0f))
						[
							SAssignNew(LocationBarText, STextBlock)
							.Text(FText::FromString(TEXT("Sector 82A, Mohali  ·  18:47  ·  28C")))
							.Font(TricityUIStyle::MakeBoldFont(10))
							.ColorAndOpacity(TricityUIStyle::TextPrimary)
						]
					]
				]
				// Center-Screen Dynamic Blaster-Style Crosshair (HitTestInvisible, zero per-frame allocations)
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SAssignNew(CrosshairRoot, SOverlay)
					.Visibility(EVisibility::Collapsed)
					+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
					[
						SNew(SBox).WidthOverride(2.0f).HeightOverride(2.0f)
						[
							SAssignNew(CrosshairDot, SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor::White)
						]
					]
					+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
					[
						SNew(SBox).WidthOverride(2.0f).HeightOverride(10.0f)
						[
							SAssignNew(CrosshairTop, SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor::White)
						]
					]
					+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
					[
						SNew(SBox).WidthOverride(2.0f).HeightOverride(10.0f)
						[
							SAssignNew(CrosshairBottom, SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor::White)
						]
					]
					+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
					[
						SNew(SBox).WidthOverride(10.0f).HeightOverride(2.0f)
						[
							SAssignNew(CrosshairLeft, SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor::White)
						]
					]
					+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
					[
						SNew(SBox).WidthOverride(10.0f).HeightOverride(2.0f)
						[
							SAssignNew(CrosshairRight, SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(FLinearColor::White)
						]
					]
				]
				// Bottom-Center Contextual Interaction Prompt + Keybind Hint Strip
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(0.0f, 0.0f, 0.0f, 22.0f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.0f, 0.0f, 0.0f, 8.0f)
					[
						SAssignNew(PromptBorder, SBorder)
						.Visibility(EVisibility::Collapsed)
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(TricityUIStyle::ChandigarhGold)
						.Padding(FMargin(16.0f, 7.0f))
						[
							SAssignNew(PromptText, STextBlock).Font(TricityUIStyle::MakeBoldFont(12)).ColorAndOpacity(TricityUIStyle::TextDarkOnGold)
						]
					]
					+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
					[
						SNew(SBorder)
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(TricityUIStyle::ObsidianGlass)
						.Padding(FMargin(14.0f, 5.0f))
						[
							SNew(STextBlock)
							.Text(FText::FromString(TEXT("[E] Interact/Car  ·  [1/2/3] Equip  ·  [LMB] Fire  ·  [RMB] Aim  ·  [R] Reload  ·  [I] Inventory  ·  [M] Map  ·  [P] Phone  ·  [F10] Menu")))
							.Font(TricityUIStyle::MakeRegularFont(10))
							.ColorAndOpacity(TricityUIStyle::TextSecondary)
						]
					]
				]
				// Bottom-Right Equipped Weapon / Ammo Pill
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(0.0f, 0.0f, 20.0f, 20.0f)
				[
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(TricityUIStyle::ObsidianGlass)
					.Padding(FMargin(16.0f, 10.0f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SAssignNew(WeaponTitleText, STextBlock).Text(FText::FromString(TEXT("UNARMED"))).Font(TricityUIStyle::MakeBoldFont(13)).ColorAndOpacity(TricityUIStyle::TextPrimary)
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 2.0f, 0.0f, 0.0f)
						[
							SAssignNew(WeaponAmmoText, STextBlock).Text(FText::FromString(TEXT("[1] Vektor P9  ·  [2] Machete  ·  [3] Mk-4 Carbine"))).Font(TricityUIStyle::MakeBoldFont(11)).ColorAndOpacity(TricityUIStyle::ChandigarhGold)
						]
					]
				]
			];

			// Low-frequency 4 Hz refresh timer (0.25s) for HUD text stats + smooth 30 Hz timer for crosshair spread
			RegisterActiveTimer(0.25f, FWidgetActiveTimerDelegate::CreateSP(this, &STricityGameplayHudLayer::OnHudRefreshTick));
			RegisterActiveTimer(0.033f, FWidgetActiveTimerDelegate::CreateSP(this, &STricityGameplayHudLayer::OnCrosshairRefreshTick));
		}

	private:
		TWeakObjectPtr<UGameInstance> GI;
		const FSlateBrush* MinimapBrush = nullptr;
		TSharedPtr<STextBlock> PlayerNameText, PlayerLevelText, CurrencyText, NetStatusText, LocationBarText, PromptText, WeaponTitleText, WeaponAmmoText;
		TSharedPtr<SProgressBar> HealthBar;
		TSharedPtr<SBorder> PromptBorder;
		TSharedPtr<SOverlay> CrosshairRoot;
		TSharedPtr<SBorder> CrosshairDot, CrosshairTop, CrosshairBottom, CrosshairLeft, CrosshairRight;

		EActiveTimerReturnType OnCrosshairRefreshTick(double, float)
		{
			if (!CrosshairRoot.IsValid()) return EActiveTimerReturnType::Continue;
			UGameInstance* Inst = GI.Get();
			UWorld* W = Inst ? Inst->GetWorld() : nullptr;
			APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
			ATricityMultiplayerCharacter* Char = PC ? Cast<ATricityMultiplayerCharacter>(PC->GetPawn()) : nullptr;
			if (!PC || PC->bShowMouseCursor || !Char)
			{
				CrosshairRoot->SetVisibility(EVisibility::Collapsed);
				return EActiveTimerReturnType::Continue;
			}
			const FTricityCrosshairState CH = Char->GetCurrentCrosshairState();
			if (!CH.bShowCrosshair)
			{
				CrosshairRoot->SetVisibility(EVisibility::Collapsed);
				return EActiveTimerReturnType::Continue;
			}
			CrosshairRoot->SetVisibility(EVisibility::HitTestInvisible);
			const float Off = CH.SpreadPx + 7.0f;
			if (CrosshairTop) CrosshairTop->SetRenderTransform(FSlateRenderTransform(FVector2D(0.0f, -Off)));
			if (CrosshairBottom) CrosshairBottom->SetRenderTransform(FSlateRenderTransform(FVector2D(0.0f, Off)));
			if (CrosshairLeft) CrosshairLeft->SetRenderTransform(FSlateRenderTransform(FVector2D(-Off, 0.0f)));
			if (CrosshairRight) CrosshairRight->SetRenderTransform(FSlateRenderTransform(FVector2D(Off, 0.0f)));
			const FLinearColor Tint = CH.bTargetInSight
				? FLinearColor(0.96f, 0.22f, 0.20f, 0.95f)
				: (CH.bIsAiming ? FLinearColor(0.98f, 0.85f, 0.45f, 0.92f) : FLinearColor(1.0f, 1.0f, 1.0f, 0.82f));
			if (CrosshairDot) CrosshairDot->SetBorderBackgroundColor(Tint);
			if (CrosshairTop) CrosshairTop->SetBorderBackgroundColor(Tint);
			if (CrosshairBottom) CrosshairBottom->SetBorderBackgroundColor(Tint);
			if (CrosshairLeft) CrosshairLeft->SetBorderBackgroundColor(Tint);
			if (CrosshairRight) CrosshairRight->SetBorderBackgroundColor(Tint);
			return EActiveTimerReturnType::Continue;
		}

		EActiveTimerReturnType OnHudRefreshTick(double, float)
		{
			UGameInstance* Inst = GI.Get();
			UWorld* W = Inst ? Inst->GetWorld() : nullptr;
			APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
			if (!W || !PC) return EActiveTimerReturnType::Continue;

			const FString ModeTag = (W->GetNetMode() == NM_ListenServer) ? TEXT("HOST") : (W->GetNetMode() == NM_Client ? TEXT("CLIENT") : TEXT("SOLO"));
			if (ATricityMultiplayerPlayerState* PS = PC->GetPlayerState<ATricityMultiplayerPlayerState>())
			{
				if (PlayerNameText) PlayerNameText->SetText(FText::FromString(PS->DisplayHandle.IsEmpty() ? PS->GetPlayerName() : PS->DisplayHandle));
				if (PlayerLevelText) PlayerLevelText->SetText(FText::FromString(FString::Printf(TEXT("Lv. %d  ·  HP %d%%"), PS->PlayerLevel, FMath::RoundToInt(PS->HealthNormalized * 100.0f))));
				if (HealthBar) HealthBar->SetPercent(PS->HealthNormalized);
				if (CurrencyText) CurrencyText->SetText(FText::FromString(FString::Printf(TEXT("INR %d  ·  Rep %d"), PS->CurrencyINR, PS->ReputationPoints)));
				if (NetStatusText) NetStatusText->SetText(FText::FromString(FString::Printf(TEXT("%s  ·  %.0f ms"), *ModeTag, PS->GetPingInMilliseconds())));
			}

			if (ATricityMultiplayerPlayerController* TPC = Cast<ATricityMultiplayerPlayerController>(PC))
			{
				if (ATricityMultiplayerCharacter* Char = TPC->GetOwnedTricityCharacter())
				{
					const FString Prompt = Char->GetCurrentInteractPrompt();
					if (PromptBorder && PromptText)
					{
						PromptBorder->SetVisibility(Prompt.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible);
						PromptText->SetText(FText::FromString(Prompt));
					}
					if (Char->EquipmentComponent && WeaponTitleText && WeaponAmmoText)
					{
						const FString WepName = Char->EquipmentComponent->GetEquippedDisplayName();
						WeaponTitleText->SetText(FText::FromString(WepName.ToUpper()));
						if (Char->EquipmentComponent->GetEquippedWeaponId().IsNone())
						{
							WeaponAmmoText->SetText(FText::FromString(TEXT("[1] Vektor P9  ·  [2] Machete  ·  [3] Mk-4 Carbine")));
						}
						else if (Char->EquipmentComponent->GetActiveCategory() == ETricityWeaponCategory::Melee)
						{
							WeaponAmmoText->SetText(FText::FromString(TEXT("MELEE  ·  INF")));
						}
						else
						{
							const int32 Reserve = Char->InventoryComponent ? Char->InventoryComponent->GetItemCount(TEXT("item.ammo.9mm_abstract")) : 0;
							WeaponAmmoText->SetText(FText::FromString(FString::Printf(TEXT("AMMO  %d / %d"), Char->EquipmentComponent->GetMagAmmo(), Reserve)));
						}
					}
					if (LocationBarText)
					{
						const FVector2D Enu = UTricityMapDataSubsystem::UnrealWorldCmToEnuM(Char->GetActorLocation());
						FString RegionName = TEXT("Tricity NetworkLab");
						if (UTricityMapDataSubsystem* MapSys = Inst->GetSubsystem<UTricityMapDataSubsystem>())
						{
							if (MapSys->IsPointInPlayableArea(Enu)) RegionName = MapSys->GetRegionNameAtEnu(Enu);
						}
						LocationBarText->SetText(FText::FromString(FString::Printf(TEXT("%s  ·  E:%.0fm N:%.0fm  ·  18:47"), *RegionName, Enu.X, Enu.Y)));
					}
				}
			}
			return EActiveTimerReturnType::Continue;
		}
	};

	// =========================================================================
	// LAYER 2b: RADIAL WEAPON SELECTION WHEEL (Track G1 Equipment Framework)
	// =========================================================================
	class STricityWeaponWheelLayer : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(STricityWeaponWheelLayer) {}
			SLATE_ARGUMENT(TWeakObjectPtr<UGameInstance>, GameInstance)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			GI = InArgs._GameInstance;
			auto MakeSlotBtn = [this](const FString& Label, const FString& Sub, int32 WheelIdx, bool bHolsterBtn) -> TSharedRef<SWidget>
			{
				return SNew(SButton)
					.ContentPadding(FMargin(14.0f, 10.0f))
					.OnClicked_Lambda([this, WheelIdx, bHolsterBtn]() -> FReply
					{
						if (UGameInstance* Inst = GI.Get())
						{
							if (UWorld* W = Inst->GetWorld())
							{
								if (ATricityMultiplayerPlayerController* PC = Cast<ATricityMultiplayerPlayerController>(W->GetFirstPlayerController()))
								{
									if (ATricityMultiplayerCharacter* Char = PC->GetOwnedTricityCharacter())
									{
										if (Char->EquipmentComponent)
										{
											if (bHolsterBtn) { Char->EquipmentComponent->ToggleHolster(); }
											else { Char->EquipmentComponent->SelectWeaponWheelIndex(WheelIdx); }
										}
									}
								}
							}
							if (UTricityUIManagerSubsystem* UI = Inst->GetSubsystem<UTricityUIManagerSubsystem>())
							{
								UI->SetLayerVisible(ETricityUILayer::InteractionPrompt, false);
							}
						}
						return FReply::Handled();
					})
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Text(FText::FromString(Label)).Font(TricityUIStyle::MakeBoldFont(12)).ColorAndOpacity(TricityUIStyle::ChandigarhGold)
						]
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(STextBlock).Text(FText::FromString(Sub)).Font(TricityUIStyle::MakeRegularFont(9)).ColorAndOpacity(TricityUIStyle::TextPrimary)
						]
					];
			};

			ChildSlot
			[
				SNew(SOverlay)
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(TricityUIStyle::ObsidianGlass)
					.Padding(FMargin(22.0f, 18.0f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.0f, 0.0f, 0.0f, 10.0f)
						[
							SNew(STextBlock).Text(FText::FromString(TEXT("EQUIPMENT SELECTION WHEEL"))).Font(TricityUIStyle::MakeBoldFont(13)).ColorAndOpacity(TricityUIStyle::TextPrimary)
						]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.0f, 4.0f)
						[
							MakeSlotBtn(TEXT("VEKTOR P9"), TEXT("PRIMARY RANGED · 12 MAG"), 1, false)
						]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.0f, 6.0f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().Padding(6.0f, 0.0f)
							[
								MakeSlotBtn(TEXT("UNARMED"), TEXT("EMPTY HANDS"), 0, false)
							]
							+ SHorizontalBox::Slot().AutoWidth().Padding(6.0f, 0.0f)
							[
								MakeSlotBtn(TEXT("TACTICAL MACHETE"), TEXT("MELEE · INF"), 2, false)
							]
						]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.0f, 6.0f, 0.0f, 0.0f)
						[
							MakeSlotBtn(TEXT("HOLSTER / DRAW"), TEXT("TOGGLE SOCKET"), 0, true)
						]
					]
				]
			];
		}

	private:
		TWeakObjectPtr<UGameInstance> GI;
	};

	// =========================================================================
	// LAYER 3: PROFESSIONAL CONTEXTUAL DRIVING HUD (Hidden on foot & camera labs!)
	// =========================================================================
	class STricityVehicleHudLayer : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(STricityVehicleHudLayer) {}
			SLATE_ARGUMENT(TWeakObjectPtr<UGameInstance>, GameInstance)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			GI = InArgs._GameInstance;
			ChildSlot
			[
				SNew(SOverlay)
				// Top-Center GPS Turn-By-Turn Route Banner (Phase M3.6 + Track G2)
				+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(0.0f, 18.0f, 0.0f, 0.0f)
				[
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(TricityUIStyle::ObsidianGlass)
					.Padding(FMargin(18.0f, 8.0f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
						[
							SAssignNew(GpsPrimaryText, STextBlock).Text(FText::FromString(TEXT("GPS: READY — SELECT DESTINATION"))).Font(TricityUIStyle::MakeBoldFont(12)).ColorAndOpacity(TricityUIStyle::StatusConnected)
						]
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.0f, 2.0f, 0.0f, 0.0f)
						[
							SAssignNew(GpsSecondaryText, STextBlock).Text(FText::FromString(TEXT("Amity Sector 82A -> Sukhna Lake Corridor"))).Font(TricityUIStyle::MakeRegularFont(10)).ColorAndOpacity(TricityUIStyle::TextPrimary)
						]
					]
				]
				// Bottom-Right Digital Cluster: Speed, Gear, RPM, Fuel, Lights, Indicators, Camera
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(0.0f, 0.0f, 20.0f, 92.0f)
				[
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
					.BorderBackgroundColor(TricityUIStyle::ObsidianGlass)
					.Padding(FMargin(18.0f, 12.0f))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight()
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom)
							[
								SAssignNew(SpeedText, STextBlock).Text(FText::FromString(TEXT("0 KM/H"))).Font(TricityUIStyle::MakeItalicFont(26)).ColorAndOpacity(TricityUIStyle::ChandigarhGold)
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(12.0f, 0.0f, 0.0f, 4.0f)
							[
								SAssignNew(RpmText, STextBlock).Text(FText::FromString(TEXT("850 RPM"))).Font(TricityUIStyle::MakeBoldFont(10)).ColorAndOpacity(TricityUIStyle::TextPrimary)
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f)
						[
							SNew(SBox).WidthOverride(240.0f).HeightOverride(6.0f)
							[
								SAssignNew(RpmBar, SProgressBar).Percent(0.12f).FillColorAndOpacity(TricityUIStyle::ChandigarhGold)
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f)
						[
							SAssignNew(GearSeatsText, STextBlock).Text(FText::FromString(TEXT("GEAR N  ·  SEATS 1/4  ·  [C] CAM  ·  [E] EXIT"))).Font(TricityUIStyle::MakeBoldFont(10)).ColorAndOpacity(TricityUIStyle::TextPrimary)
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 3.0f)
						[
							SAssignNew(LightsIndText, STextBlock).Text(FText::FromString(TEXT("LIGHTS: OFF  ·  IND: OFF  ·  FUEL: 100%"))).Font(TricityUIStyle::MakeRegularFont(10)).ColorAndOpacity(TricityUIStyle::TextPrimary)
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 4.0f)
						[
							SNew(SBox).WidthOverride(240.0f).HeightOverride(5.0f)
							[
								SAssignNew(FuelBar, SProgressBar).Percent(1.0f).FillColorAndOpacity(FLinearColor(0.22f, 0.72f, 0.96f, 1.0f))
							]
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 3.0f)
						[
							SNew(SBox).WidthOverride(240.0f).HeightOverride(5.0f)
							[
								SAssignNew(HealthBar, SProgressBar).Percent(1.0f).FillColorAndOpacity(TricityUIStyle::StatusConnected)
							]
						]
					]
				]
			];
			RegisterActiveTimer(0.12f, FWidgetActiveTimerDelegate::CreateSP(this, &STricityVehicleHudLayer::OnVehicleTick));
		}

	private:
		TWeakObjectPtr<UGameInstance> GI;
		TSharedPtr<STextBlock> SpeedText, RpmText, GearSeatsText, LightsIndText, GpsPrimaryText, GpsSecondaryText;
		TSharedPtr<SProgressBar> RpmBar, FuelBar, HealthBar;

		EActiveTimerReturnType OnVehicleTick(double, float)
		{
			UGameInstance* Inst = GI.Get();
			UWorld* W = Inst ? Inst->GetWorld() : nullptr;
			APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
			AWheeledVehiclePawn* Veh = PC ? Cast<AWheeledVehiclePawn>(PC->GetPawn()) : nullptr;
			if (!Veh) return EActiveTimerReturnType::Continue;

			float SpeedKmh = static_cast<float>(Veh->GetVelocity().Size() * 0.036);
			int32 Gear = 0;
			float Rpm = 850.0f;
			float MaxRpm = 7000.0f;
			float FuelNorm = 1.0f;
			float HealthNorm = 1.0f;
			int32 Seats = 1;
			FString LightStr = TEXT("OFF");
			FString IndStr = TEXT("OFF");
			FString CamStr = TEXT("CHASE");

			if (const ATricityVehicleBase* Hero = Cast<ATricityVehicleBase>(Veh))
			{
				const FTricityVehicleHudTelemetry T = Hero->GetVehicleHudTelemetry();
				SpeedKmh = T.SpeedKph;
				Gear = T.Gear;
				Rpm = T.EngineRpm;
				MaxRpm = FMath::Max(1000.0f, T.MaxEngineRpm);
				FuelNorm = T.FuelNormalized;
				HealthNorm = T.HealthNormalized;
				LightStr = (T.HeadlightMode == ETricityHeadlightMode::HighBeam) ? TEXT("HIGH")
					: (T.HeadlightMode == ETricityHeadlightMode::LowBeam ? TEXT("LOW") : TEXT("OFF"));
				if (T.IndicatorMode == ETricityIndicatorMode::Left) IndStr = T.bIndicatorBlinkPhase ? TEXT("< LEFT") : TEXT("  LEFT");
				else if (T.IndicatorMode == ETricityIndicatorMode::Right) IndStr = T.bIndicatorBlinkPhase ? TEXT("RIGHT >") : TEXT("RIGHT  ");
				else if (T.IndicatorMode == ETricityIndicatorMode::Hazard) IndStr = T.bIndicatorBlinkPhase ? TEXT("< HAZARD >") : TEXT("  HAZARD  ");
				switch (T.CameraMode)
				{
				case ETricityVehicleCameraMode::NearThirdPerson:   CamStr = TEXT("NEAR"); break;
				case ETricityVehicleCameraMode::FirstPersonCockpit: CamStr = TEXT("RHD COCKPIT"); break;
				case ETricityVehicleCameraMode::ParkingTopDown:    CamStr = TEXT("PARKING"); break;
				default:                                           CamStr = TEXT("CHASE"); break;
				}
			}
			else if (UTricityNetworkedVehicleComponent* NetVeh = Veh->FindComponentByClass<UTricityNetworkedVehicleComponent>())
			{
				SpeedKmh = NetVeh->GetSpeedKmh();
				Gear = NetVeh->GetCurrentGear();
				Seats = NetVeh->GetOccupiedSeatCount();
				HealthNorm = NetVeh->GetVehicleHealthNormalized();
				Rpm = FMath::Clamp(850.0f + SpeedKmh * 34.0f, 850.0f, 6800.0f);
			}

			const FString GearLabel = (Gear < 0) ? TEXT("R") : (Gear == 0 ? TEXT("N") : FString::FromInt(Gear));
			if (SpeedText) SpeedText->SetText(FText::FromString(FString::Printf(TEXT("%.0f KM/H"), SpeedKmh)));
			if (RpmText) RpmText->SetText(FText::FromString(FString::Printf(TEXT("%.0f RPM"), Rpm)));
			if (RpmBar) RpmBar->SetPercent(FMath::Clamp(Rpm / MaxRpm, 0.0f, 1.0f));
			if (GearSeatsText) GearSeatsText->SetText(FText::FromString(FString::Printf(TEXT("GEAR %s  ·  CAM %s  ·  OCC %d  ·  [E] EXIT"), *GearLabel, *CamStr, Seats)));
			if (LightsIndText) LightsIndText->SetText(FText::FromString(FString::Printf(TEXT("[L] LIGHTS: %s  ·  IND: %s  ·  FUEL: %.0f%%"), *LightStr, *IndStr, FuelNorm * 100.0f)));
			if (FuelBar) FuelBar->SetPercent(FuelNorm);
			if (HealthBar) HealthBar->SetPercent(HealthNorm);

			// Live GPS telemetry banner
			if (UTricityMapDataSubsystem* MapSub = Inst->GetSubsystem<UTricityMapDataSubsystem>())
			{
				const FTricityGpsLiveState Gps = MapSub->UpdateGpsTelemetry(Veh->GetActorLocation(), Veh->GetVelocity(), ETricityNavMode::Vehicle);
				if (Gps.bRouteActive)
				{
					const float RemKm = Gps.RemainingDistanceM * 0.001f;
					const int32 EtaMin = FMath::Max(1, FMath::RoundToInt(Gps.EstimatedTravelTimeSec / 60.0f));
					if (GpsPrimaryText)
					{
						GpsPrimaryText->SetText(FText::FromString(Gps.bInParkingApproachZone ? Gps.ParkingGuidanceText : Gps.NextJunction.InstructionText));
					}
					if (GpsSecondaryText)
					{
						GpsSecondaryText->SetText(FText::FromString(FString::Printf(
							TEXT("DEST: %s  ·  %.2f km  ·  ETA %d min  ·  %.0f%%"),
							*Gps.ActiveDestinationName, RemKm, EtaMin, Gps.RouteProgress01 * 100.0f)));
					}
				}
			}
			return EActiveTimerReturnType::Continue;
		}
	};
}
#endif // !UE_SERVER

void UTricityProductionUIHostSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
#if !UE_SERVER
	if (IsRunningDedicatedServer()) return;
	if (UTricityUIManagerSubsystem* UI = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTricityUIManagerSubsystem>() : nullptr)
	{
		TWeakObjectPtr<UGameInstance> WeakGI = GetGameInstance();
		UI->RegisterLayerWidgetFactory(ETricityUILayer::PauseMenu, [WeakGI]() { return SNew(STricityMainMenuLayer).GameInstance(WeakGI); });
		UI->RegisterLayerWidgetFactory(ETricityUILayer::GameplayHUD, [WeakGI]() { return SNew(STricityGameplayHudLayer).GameInstance(WeakGI); });
		UI->RegisterLayerWidgetFactory(ETricityUILayer::InteractionPrompt, [WeakGI]() { return SNew(STricityWeaponWheelLayer).GameInstance(WeakGI); });
		UI->RegisterLayerWidgetFactory(ETricityUILayer::VehicleHUD, [WeakGI]() { return SNew(STricityVehicleHudLayer).GameInstance(WeakGI); });
		UI->RegisterLayerWidgetFactory(ETricityUILayer::FullScreenMap, [WeakGI]() { return CreateTricityFullScreenMapLayer(WeakGI.Get()); });
		UI->RegisterLayerWidgetFactory(ETricityUILayer::InventoryOverlay, [WeakGI]() { return CreateTricityInventoryOverlayLayer(WeakGI.Get()); });
		UI->RegisterLayerWidgetFactory(ETricityUILayer::PhoneOverlay, [WeakGI]() { return CreateTricityPhoneOverlayLayer(WeakGI.Get()); });
		UI->RegisterLayerWidgetFactory(ETricityUILayer::ModalDialog, [WeakGI]() { return CreateTricityMultiplayerOverlayLayer(WeakGI.Get()); });
		UE_LOG(LogTricityNet, Log, TEXT("UTricityProductionUIHostSubsystem registered 8 independent Tricity Slate UI layers (including Weapon Wheel & Driving HUD)."));
	}
#endif
}

void UTricityProductionUIHostSubsystem::Deinitialize()
{
	Super::Deinitialize();
}

void UTricityProductionUIHostSubsystem::OpenMainMenuScreen()
{
#if !UE_SERVER
	if (IsRunningDedicatedServer()) return;
	if (UTricityUIManagerSubsystem* UI = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTricityUIManagerSubsystem>() : nullptr)
	{
		UI->SetLayerVisible(ETricityUILayer::PauseMenu, true);
	}
#endif
}

void UTricityProductionUIHostSubsystem::CloseMainMenuScreen()
{
#if !UE_SERVER
	if (IsRunningDedicatedServer()) return;
	if (UTricityUIManagerSubsystem* UI = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTricityUIManagerSubsystem>() : nullptr)
	{
		UI->SetLayerVisible(ETricityUILayer::PauseMenu, false);
	}
#endif
}
