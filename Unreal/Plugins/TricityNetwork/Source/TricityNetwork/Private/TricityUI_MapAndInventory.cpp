#include "TricityNetworkModule.h"
#include "TricityUIStyle.h"
#include "TricityUIManagerSubsystem.h"
#include "TricityMapDataSubsystem.h"
#include "TricityInventoryComponent.h"
#include "TricityEquipmentManagerComponent.h"
#include "TricityMultiplayerCharacter.h"
#include "TricityMultiplayerGameFramework.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "WheeledVehiclePawn.h"

#if !UE_SERVER
#include "Rendering/DrawElements.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	// =========================================================================
	// LAYER 4: FULL-SCREEN GEOGRAPHICAL MAP (E16 — REAL WorldCompiler Tiles + A* Graph)
	// =========================================================================
	class STricityGeoMapCanvas : public SLeafWidget
	{
	public:
		SLATE_BEGIN_ARGS(STricityGeoMapCanvas) {}
			SLATE_ARGUMENT(TWeakObjectPtr<UGameInstance>, GameInstance)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			GI = InArgs._GameInstance;
			CenterEnuM = FVector2D(3500.0, 5500.0);
			MetersPerPixel = 28.0;
			const FString TilesRoot = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("Tricity_UT/UI/MapTiles"));
			TileZ0 = FTricityRuntimeTextureCache::Get().LoadPngBrushFromDisk(FPaths::Combine(TilesRoot, TEXT("tiles_z0/tile_0_0.png")));
			Tile82A = FTricityRuntimeTextureCache::Get().LoadPngBrushFromDisk(FPaths::Combine(TilesRoot, TEXT("tiles_z1/tile_82a.png")));
			TileSukhna = FTricityRuntimeTextureCache::Get().LoadPngBrushFromDisk(FPaths::Combine(TilesRoot, TEXT("tiles_z1/tile_sukhna.png")));
		}

		void SetView(FVector2D NewCenterEnu, double NewMpp) { CenterEnuM = NewCenterEnu; MetersPerPixel = FMath::Clamp(NewMpp, 1.0, 35.0); }
		void ZoomBy(double Factor) { MetersPerPixel = FMath::Clamp(MetersPerPixel * Factor, 1.0, 35.0); }
		void CenterOnLocalPlayer()
		{
			if (UGameInstance* Inst = GI.Get())
				if (UWorld* W = Inst->GetWorld())
					if (APlayerController* PC = W->GetFirstPlayerController())
						if (APawn* P = PC->GetPawn())
							SetView(UTricityMapDataSubsystem::UnrealWorldCmToEnuM(P->GetActorLocation()), 3.2);
		}

		bool bShowPois = true;
		bool bShowPlayers = true;
		bool bShowVehicles = true;
		bool bShowRoute = true;
		FString LastWaypointFeedback = TEXT("Click inside Mohali Sector 82A or Sukhna Lake to set a waypoint.");

		virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(900.0f, 560.0f); }

		FVector2D EnuToLocalPx(FVector2D Enu, FVector2D CanvasSize) const
		{
			return FVector2D(
				CanvasSize.X * 0.5 + (Enu.X - CenterEnuM.X) / MetersPerPixel,
				CanvasSize.Y * 0.5 - (Enu.Y - CenterEnuM.Y) / MetersPerPixel);
		}

		FVector2D LocalPxToEnu(FVector2D Px, FVector2D CanvasSize) const
		{
			return FVector2D(
				CenterEnuM.X + (Px.X - CanvasSize.X * 0.5) * MetersPerPixel,
				CenterEnuM.Y - (Px.Y - CanvasSize.Y * 0.5) * MetersPerPixel);
		}

		virtual FReply OnMouseWheel(const FGeometry&, const FPointerEvent& MouseEvent) override
		{
			ZoomBy(MouseEvent.GetWheelDelta() > 0 ? 0.82 : 1.22);
			return FReply::Handled();
		}

		virtual FReply OnMouseButtonDown(const FGeometry& Geo, const FPointerEvent& MouseEvent) override
		{
			if (MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
			{
				bDragging = true;
				LastMouseScreen = MouseEvent.GetScreenSpacePosition();
				return FReply::Handled().CaptureMouse(SharedThis(this));
			}
			if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
			{
				const FVector2D Local = Geo.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
				const FVector2D ClickedEnu = LocalPxToEnu(Local, Geo.GetLocalSize());
				if (UGameInstance* Inst = GI.Get())
				{
					if (UTricityMapDataSubsystem* MapSys = Inst->GetSubsystem<UTricityMapDataSubsystem>())
					{
						if (MapSys->SetCustomWaypoint(ClickedEnu))
						{
							FVector2D StartEnu(50.0, -350.0);
							if (UWorld* W = Inst->GetWorld())
								if (APlayerController* PC = W->GetFirstPlayerController())
									if (APawn* P = PC->GetPawn())
									{
										const FVector2D PEnu = UTricityMapDataSubsystem::UnrealWorldCmToEnuM(P->GetActorLocation());
										if (MapSys->IsPointInPlayableArea(PEnu)) StartEnu = PEnu;
									}
							const FTricityNavRouteResult Res = MapSys->UpdateActiveRouteFrom(StartEnu, ETricityNavMode::Vehicle);
							if (Res.Status == ETricityRouteStatus::Ok)
								LastWaypointFeedback = FString::Printf(TEXT("Route OK: %.0f m (%d nodes) to E:%.0fm N:%.0fm"), Res.TotalDistanceM, Res.WaypointsEnuM.Num(), ClickedEnu.X, ClickedEnu.Y);
							else if (Res.Status == ETricityRouteStatus::DisconnectedRegions)
								LastWaypointFeedback = TEXT("CORRIDOR UNAVAILABLE: Amity-to-Sukhna corridor is not yet connected.");
							else
								LastWaypointFeedback = TEXT("Waypoint set inside playable region (move closer to road for A* route).");
						}
						else
						{
							LastWaypointFeedback = TEXT("Blocked: Selected point is outside compiled playable coverage.");
						}
					}
				}
				return FReply::Handled();
			}
			return FReply::Unhandled();
		}

		virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent& MouseEvent) override
		{
			if (bDragging && MouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
			{
				bDragging = false;
				return FReply::Handled().ReleaseMouseCapture();
			}
			return FReply::Unhandled();
		}

		virtual FReply OnMouseMove(const FGeometry&, const FPointerEvent& MouseEvent) override
		{
			if (bDragging)
			{
				const FVector2D Cur = MouseEvent.GetScreenSpacePosition();
				const FVector2D Delta = Cur - LastMouseScreen;
				LastMouseScreen = Cur;
				CenterEnuM.X -= Delta.X * MetersPerPixel;
				CenterEnuM.Y += Delta.Y * MetersPerPixel;
				return FReply::Handled();
			}
			return FReply::Unhandled();
		}

		virtual int32 OnPaint(const FPaintArgs&, const FGeometry& AllottedGeometry, const FSlateRect&, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle&, bool) const override
		{
			const FVector2D Size = AllottedGeometry.GetLocalSize();
			const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
			OutDrawElements.PushClip(FSlateClippingZone(AllottedGeometry));

			// Dark map ocean/canvas base
			FSlateDrawElement::MakeBox(OutDrawElements, LayerId++, AllottedGeometry.ToPaintGeometry(), White, ESlateDrawEffect::None, FLinearColor(0.045f, 0.055f, 0.072f, 1.0f));

			auto DrawGeoTile = [&](const FSlateBrush* Brush, double XMin, double YMin, double XMax, double YMax)
			{
				if (!Brush) return;
				const FVector2D TL = EnuToLocalPx(FVector2D(XMin, YMax), Size);
				const FVector2D BR = EnuToLocalPx(FVector2D(XMax, YMin), Size);
				const FVector2D BoxSz = BR - TL;
				if (BoxSz.X <= 4.0 || BoxSz.Y <= 4.0) return;
				FSlateDrawElement::MakeBox(OutDrawElements, LayerId++, AllottedGeometry.ToPaintGeometry(BoxSz, FSlateLayoutTransform(TL)), Brush, ESlateDrawEffect::None, FLinearColor::White);
			};

			// Real WorldCompiler tiles (from map_manifest.json bounds!)
			DrawGeoTile(TileZ0, -2500.0, -2000.0, 11000.0, 14500.0);
			if (MetersPerPixel < 8.0)
			{
				DrawGeoTile(Tile82A, -1008.0, -1008.0, 1008.0, 1008.0);
				DrawGeoTile(TileSukhna, 5300.0, 9600.0, 9600.0, 13400.0);
			}

			UGameInstance* Inst = GI.Get();
			UTricityMapDataSubsystem* MapSys = Inst ? Inst->GetSubsystem<UTricityMapDataSubsystem>() : nullptr;
			if (MapSys)
			{
				// Draw A* active route polyline
				if (bShowRoute && MapSys->GetActiveRoute().WaypointsEnuM.Num() >= 2)
				{
					TArray<FVector2D> LinePts;
					for (const FVector2D& Wp : MapSys->GetActiveRoute().WaypointsEnuM)
					{
						LinePts.Add(EnuToLocalPx(Wp, Size));
					}
					FSlateDrawElement::MakeLines(OutDrawElements, LayerId++, AllottedGeometry.ToPaintGeometry(), LinePts, ESlateDrawEffect::None, TricityUIStyle::ChandigarhGold, true, 3.5f);
				}

				// Draw POIs
				if (bShowPois)
				{
					const FSlateFontInfo PoiFont = TricityUIStyle::MakeBoldFont(9);
					for (const auto& P : MapSys->GetPois())
					{
						const FVector2D Pt = EnuToLocalPx(P.PositionEnuM, Size);
						if (Pt.X < 0 || Pt.Y < 0 || Pt.X > Size.X || Pt.Y > Size.Y) continue;
						const FLinearColor Col = P.bPlayable ? TricityUIStyle::StatusConnected : TricityUIStyle::StatusWarning;
						FSlateDrawElement::MakeBox(OutDrawElements, LayerId++, AllottedGeometry.ToPaintGeometry(FVector2D(8.0f, 8.0f), FSlateLayoutTransform(Pt - FVector2D(4.0f, 4.0f))), White, ESlateDrawEffect::None, Col);
						FSlateDrawElement::MakeText(OutDrawElements, LayerId++, AllottedGeometry.ToPaintGeometry(FVector2D(200.0f, 16.0f), FSlateLayoutTransform(Pt + FVector2D(6.0f, -6.0f))), P.DisplayName, PoiFont, ESlateDrawEffect::None, TricityUIStyle::TextPrimary);
					}
				}
			}

			// Draw live Local & Remote Multiplayer Players + Vehicles
			if (UWorld* W = Inst ? Inst->GetWorld() : nullptr)
			{
				const FSlateFontInfo MarkerFont = TricityUIStyle::MakeBoldFont(9);
				if (bShowVehicles)
				{
					for (TActorIterator<AWheeledVehiclePawn> It(W); It; ++It)
					{
						const FVector2D Pt = EnuToLocalPx(UTricityMapDataSubsystem::UnrealWorldCmToEnuM(It->GetActorLocation()), Size);
						FSlateDrawElement::MakeBox(OutDrawElements, LayerId++, AllottedGeometry.ToPaintGeometry(FVector2D(12.0f, 12.0f), FSlateLayoutTransform(Pt - FVector2D(6.0f, 6.0f))), White, ESlateDrawEffect::None, FLinearColor(0.18f, 0.55f, 1.0f, 1.0f));
						FSlateDrawElement::MakeText(OutDrawElements, LayerId++, AllottedGeometry.ToPaintGeometry(FVector2D(140.0f, 16.0f), FSlateLayoutTransform(Pt + FVector2D(8.0f, -6.0f))), TEXT("VEHICLE"), MarkerFont, ESlateDrawEffect::None, FLinearColor(0.55f, 0.82f, 1.0f, 1.0f));
					}
				}
				if (bShowPlayers)
				{
					APawn* LocalPawn = W->GetFirstPlayerController() ? W->GetFirstPlayerController()->GetPawn() : nullptr;
					for (TActorIterator<ATricityMultiplayerCharacter> It(W); It; ++It)
					{
						const bool bIsLocal = (*It == LocalPawn);
						const FVector2D Pt = EnuToLocalPx(UTricityMapDataSubsystem::UnrealWorldCmToEnuM(It->GetActorLocation()), Size);
						const FLinearColor Col = bIsLocal ? TricityUIStyle::ChandigarhGold : TricityUIStyle::StatusConnected;
						FSlateDrawElement::MakeBox(OutDrawElements, LayerId++, AllottedGeometry.ToPaintGeometry(FVector2D(12.0f, 12.0f), FSlateLayoutTransform(Pt - FVector2D(6.0f, 6.0f))), White, ESlateDrawEffect::None, Col);
						const FString PlayerTag = bIsLocal ? TEXT("YOU") : TEXT("PLAYER");
						FSlateDrawElement::MakeText(OutDrawElements, LayerId++, AllottedGeometry.ToPaintGeometry(FVector2D(120.0f, 16.0f), FSlateLayoutTransform(Pt + FVector2D(8.0f, -6.0f))), PlayerTag, MarkerFont, ESlateDrawEffect::None, Col);
					}
				}
			}

			OutDrawElements.PopClip();
			return LayerId;
		}

	private:
		TWeakObjectPtr<UGameInstance> GI;
		const FSlateBrush* TileZ0 = nullptr;
		const FSlateBrush* Tile82A = nullptr;
		const FSlateBrush* TileSukhna = nullptr;
		FVector2D CenterEnuM;
		double MetersPerPixel = 18.0;
		bool bDragging = false;
		FVector2D LastMouseScreen = FVector2D::ZeroVector;
	};

	class STricityFullScreenMapLayer : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(STricityFullScreenMapLayer) {}
			SLATE_ARGUMENT(TWeakObjectPtr<UGameInstance>, GameInstance)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			GI = InArgs._GameInstance;
			ChildSlot
			[
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(TricityUIStyle::ObsidianSolid)
				.Padding(24.0f)
				[
					SNew(SVerticalBox)
					// Header + Corridor Notice
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 10.0f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
						[
							SNew(STextBlock).Text(FText::FromString(TEXT("TRICITY GEOGRAPHICAL MAP  ·  REAL WORLDCOMPILER OSM / DEM DATA"))).Font(TricityUIStyle::MakeItalicFont(18)).ColorAndOpacity(TricityUIStyle::ChandigarhGold)
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
						[
							SNew(SButton)
							.OnClicked_Lambda([this]() {
								if (UGameInstance* Inst = GI.Get())
									if (UWorld* W = Inst->GetWorld())
										if (auto* PC = Cast<ATricityMultiplayerPlayerController>(W->GetFirstPlayerController()))
											PC->ActionToggleMap();
								return FReply::Handled();
							})
							[
								SNew(STextBlock).Text(FText::FromString(TEXT(" CLOSE [M] "))).Font(TricityUIStyle::MakeBoldFont(11))
							]
						]
					]
					// Explicit Corridor Availability Banner (E16 Mandatory!)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 10.0f)
					[
						SNew(SBorder)
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(FLinearColor(0.35f, 0.22f, 0.04f, 0.92f))
						.Padding(FMargin(14.0f, 7.0f))
						[
							SNew(STextBlock)
							.Text(FText::FromString([this]() -> FString {
								const UWorld* W = GI.IsValid() ? GI->GetWorld() : nullptr;
								const FString Map = W ? W->GetMapName() : FString();
								if (Map.Contains(TEXT("LV_Tricity_FreeRoam")) || Map.Contains(TEXT("LV_Tricity_M35")))
								{
									return TEXT("AMITY 82A <-> SUKHNA LAKE CORRIDOR: fully drivable in this map. Mouse wheel = zoom, drag = pan, M / Esc = close.");
								}
								return TEXT("AMITY-TO-SUKHNA CORRIDOR UNAVAILABLE: Playable coverage includes Mohali Sector 82A & Chandigarh Sukhna Lake. Corridor routing remains locked until Unreal integration is verified.");
							}()))
							.Font(TricityUIStyle::MakeBoldFont(10))
							.ColorAndOpacity(TricityUIStyle::ChandigarhGold)
						]
					]
					// Controls Toolbar
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0f, 0.0f, 0.0f, 10.0f)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
						[ SNew(SButton).OnClicked_Lambda([this]() { if (Canvas) Canvas->SetView(FVector2D(3500.0, 5500.0), 18.0); return FReply::Handled(); }) [ SNew(STextBlock).Text(FText::FromString(TEXT(" Tricity Overview "))).Font(TricityUIStyle::MakeBoldFont(10)) ] ]
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
						[ SNew(SButton).OnClicked_Lambda([this]() { if (Canvas) Canvas->SetView(FVector2D(0.0, 0.0), 2.8); return FReply::Handled(); }) [ SNew(STextBlock).Text(FText::FromString(TEXT(" Sector 82A "))).Font(TricityUIStyle::MakeBoldFont(10)) ] ]
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
						[ SNew(SButton).OnClicked_Lambda([this]() { if (Canvas) Canvas->SetView(FVector2D(7369.0, 11230.0), 5.5); return FReply::Handled(); }) [ SNew(STextBlock).Text(FText::FromString(TEXT(" Sukhna Lake "))).Font(TricityUIStyle::MakeBoldFont(10)) ] ]
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
						[ SNew(SButton).OnClicked_Lambda([this]() { if (Canvas) Canvas->CenterOnLocalPlayer(); return FReply::Handled(); }) [ SNew(STextBlock).Text(FText::FromString(TEXT(" Center Player "))).Font(TricityUIStyle::MakeBoldFont(10)) ] ]
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
						[ SNew(SButton).OnClicked_Lambda([this]() { if (Canvas) Canvas->ZoomBy(0.75); return FReply::Handled(); }) [ SNew(STextBlock).Text(FText::FromString(TEXT(" Zoom + "))).Font(TricityUIStyle::MakeBoldFont(10)) ] ]
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
						[ SNew(SButton).OnClicked_Lambda([this]() { if (Canvas) Canvas->ZoomBy(1.33); return FReply::Handled(); }) [ SNew(STextBlock).Text(FText::FromString(TEXT(" Zoom - "))).Font(TricityUIStyle::MakeBoldFont(10)) ] ]
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
						[ SNew(SButton).OnClicked_Lambda([this]() { if (Canvas) Canvas->bShowPois = !Canvas->bShowPois; return FReply::Handled(); }) [ SNew(STextBlock).Text(FText::FromString(TEXT(" Toggle POIs "))).Font(TricityUIStyle::MakeBoldFont(10)) ] ]
						+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center).Padding(12, 0, 0, 0)
						[
							SNew(STextBlock)
							.Text_Lambda([this]() { return FText::FromString(Canvas.IsValid() ? Canvas->LastWaypointFeedback : TEXT("")); })
							.Font(TricityUIStyle::MakeRegularFont(10))
							.ColorAndOpacity(TricityUIStyle::TextSecondary)
						]
					]
					// Interactive Real-Tile Geo Canvas
					+ SVerticalBox::Slot().FillHeight(1.0f)
					[
						SAssignNew(Canvas, STricityGeoMapCanvas).GameInstance(GI)
					]
				]
			];
		}

	private:
		TWeakObjectPtr<UGameInstance> GI;
		TSharedPtr<STricityGeoMapCanvas> Canvas;
	};

	// =========================================================================
	// LAYER 5: INVENTORY & WEAPONS PANEL (Matches User Reference Image 2 Right Panel!)
	// =========================================================================
	class STricityInventoryOverlayLayer : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(STricityInventoryOverlayLayer) {}
			SLATE_ARGUMENT(TWeakObjectPtr<UGameInstance>, GameInstance)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			GI = InArgs._GameInstance;

			ChildSlot
			[
				SNew(SOverlay)
				+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0.0f, 24.0f, 28.0f, 24.0f)
				[
					SNew(SBox).WidthOverride(640.0f).HeightOverride(610.0f)
					[
						SNew(SBorder)
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(TricityUIStyle::ObsidianGlass)
						.Padding(FMargin(20.0f, 16.0f))
						[
							SNew(SVerticalBox)
							// Header + Capacity Bar
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
								[
									SNew(STextBlock).Text(FText::FromString(TEXT("INVENTORY & WEAPONS"))).Font(TricityUIStyle::MakeItalicFont(18)).ColorAndOpacity(TricityUIStyle::TextPrimary)
								]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 12, 0)
								[
									SAssignNew(CapacityText, STextBlock).Text(FText::FromString(TEXT("Capacity 0/24 · 0/60 kg"))).Font(TricityUIStyle::MakeBoldFont(11)).ColorAndOpacity(TricityUIStyle::ChandigarhGold)
								]
								+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
								[
									SNew(SButton)
									.OnClicked_Lambda([this]() {
										if (UGameInstance* Inst = GI.Get())
											if (UWorld* W = Inst->GetWorld())
												if (auto* PC = Cast<ATricityMultiplayerPlayerController>(W->GetFirstPlayerController()))
													PC->ActionToggleInventory();
										return FReply::Handled();
									})
									[ SNew(STextBlock).Text(FText::FromString(TEXT(" X "))).Font(TricityUIStyle::MakeBoldFont(11)) ]
								]
							]
							// Category Tabs (matches Image 2: All / Weapons / Consumables / Key Items / Tools)
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
							[
								SAssignNew(TabsBox, SHorizontalBox)
							]
							// Equipped Loadout Row (matches Image 2: [1] Vektor P9 RARE | [2] Tactical Machete UNCOMMON)
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)
							[
								SNew(STextBlock).Text(FText::FromString(TEXT("EQUIPPED LOADOUT"))).Font(TricityUIStyle::MakeBoldFont(10)).ColorAndOpacity(TricityUIStyle::TextSecondary)
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 8, 0)
								[
									SNew(SButton).ButtonStyle(FCoreStyle::Get(), "NoBorder")
									.OnClicked_Lambda([this]() { EquipQuickWeapon(TEXT("wep.vektor_p9")); return FReply::Handled(); })
									[
										SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(TricityUIStyle::ObsidianCard).Padding(12.0f)
										[
											SNew(SVerticalBox)
											+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(TEXT("[1] VEKTOR P9  ·  RARE"))).Font(TricityUIStyle::MakeBoldFont(12)).ColorAndOpacity(TricityUIStyle::ChandigarhGold) ]
											+ SVerticalBox::Slot().AutoHeight() [ SAssignNew(Slot1MetaText, STextBlock).Text(FText::FromString(TEXT("Pistol  ·  12 / 60"))).Font(TricityUIStyle::MakeRegularFont(10)).ColorAndOpacity(TricityUIStyle::TextSecondary) ]
										]
									]
								]
								+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(8, 0, 0, 0)
								[
									SNew(SButton).ButtonStyle(FCoreStyle::Get(), "NoBorder")
									.OnClicked_Lambda([this]() { EquipQuickWeapon(TEXT("wep.tactical_machete")); return FReply::Handled(); })
									[
										SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush")).BorderBackgroundColor(TricityUIStyle::ObsidianCard).Padding(12.0f)
										[
											SNew(SVerticalBox)
											+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(TEXT("[2] TACTICAL MACHETE  ·  UNCOMMON"))).Font(TricityUIStyle::MakeBoldFont(12)).ColorAndOpacity(TricityUIStyle::StatusConnected) ]
											+ SVerticalBox::Slot().AutoHeight() [ SNew(STextBlock).Text(FText::FromString(TEXT("Melee  ·  INF"))).Font(TricityUIStyle::MakeRegularFont(10)).ColorAndOpacity(TricityUIStyle::TextSecondary) ]
										]
									]
								]
							]
							// Backpack Section
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
							[
								SNew(STextBlock).Text(FText::FromString(TEXT("BACKPACK (AUTHORITATIVE SERVER INVENTORY)"))).Font(TricityUIStyle::MakeBoldFont(10)).ColorAndOpacity(TricityUIStyle::TextSecondary)
							]
							+ SVerticalBox::Slot().FillHeight(1.0f)
							[
								SAssignNew(ItemsScroll, SScrollBox)
							]
							// Selected Item Detail + Server RPC Actions
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 10, 0, 0)
							[
								SNew(SBorder)
								.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
								.BorderBackgroundColor(TricityUIStyle::ObsidianCard)
								.Padding(FMargin(12.0f, 10.0f))
								[
									SNew(SVerticalBox)
									+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
									[
										SAssignNew(SelectedDetailText, STextBlock).Text(FText::FromString(TEXT("Select an item to Equip, Consume, Split, Drop, or Transfer."))).Font(TricityUIStyle::MakeRegularFont(11)).ColorAndOpacity(TricityUIStyle::TextPrimary)
									]
									+ SVerticalBox::Slot().AutoHeight()
									[
										SNew(SHorizontalBox)
										+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
										[ SNew(SButton).OnClicked_Lambda([this]() { InvokeItemAction(0); return FReply::Handled(); }) [ SNew(STextBlock).Text(FText::FromString(TEXT(" Equip / Use "))).Font(TricityUIStyle::MakeBoldFont(10)) ] ]
										+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
										[ SNew(SButton).OnClicked_Lambda([this]() { InvokeItemAction(1); return FReply::Handled(); }) [ SNew(STextBlock).Text(FText::FromString(TEXT(" Split Stack "))).Font(TricityUIStyle::MakeBoldFont(10)) ] ]
										+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
										[ SNew(SButton).OnClicked_Lambda([this]() { InvokeItemAction(2); return FReply::Handled(); }) [ SNew(STextBlock).Text(FText::FromString(TEXT(" Drop (1) "))).Font(TricityUIStyle::MakeBoldFont(10)) ] ]
										+ SHorizontalBox::Slot().AutoWidth()
										[ SNew(SButton).OnClicked_Lambda([this]() { InvokeItemAction(3); return FReply::Handled(); }) [ SNew(STextBlock).Text(FText::FromString(TEXT(" Transfer Nearby "))).Font(TricityUIStyle::MakeBoldFont(10)) ] ]
									]
								]
							]
						]
					]
				]
			];

			RebuildTabs();
			RefreshInventoryList();
			RegisterActiveTimer(0.5f, FWidgetActiveTimerDelegate::CreateSP(this, &STricityInventoryOverlayLayer::OnRefreshTimer));
		}

	private:
		TWeakObjectPtr<UGameInstance> GI;
		FString ActiveCategoryFilter = TEXT("All");
		int64 SelectedUid = 0;
		FName SelectedItemId = NAME_None;
		TSharedPtr<SHorizontalBox> TabsBox;
		TSharedPtr<SScrollBox> ItemsScroll;
		TSharedPtr<STextBlock> CapacityText, Slot1MetaText, SelectedDetailText;

		UTricityInventoryComponent* GetLocalInventory() const
		{
			if (UGameInstance* Inst = GI.Get())
				if (UWorld* W = Inst->GetWorld())
					if (auto* PC = Cast<ATricityMultiplayerPlayerController>(W->GetFirstPlayerController()))
						if (ATricityMultiplayerCharacter* Char = PC->GetOwnedTricityCharacter())
							return Char->InventoryComponent;
			return nullptr;
		}

		void EquipQuickWeapon(FName WepId)
		{
			if (UGameInstance* Inst = GI.Get())
				if (UWorld* W = Inst->GetWorld())
					if (auto* PC = Cast<ATricityMultiplayerPlayerController>(W->GetFirstPlayerController()))
						if (ATricityMultiplayerCharacter* Char = PC->GetOwnedTricityCharacter())
							if (Char->EquipmentComponent)
								Char->EquipmentComponent->Server_EquipWeaponById(WepId);
		}

		void InvokeItemAction(int32 ActionKind)
		{
			UTricityInventoryComponent* Inv = GetLocalInventory();
			if (!Inv || SelectedUid == 0) return;

			FTricityItemDisplayMeta Meta;
			Inv->GetItemDisplayMeta(SelectedItemId, Meta);

			if (ActionKind == 0) // Equip or Consume
			{
				if (Meta.bConsumable) Inv->Server_RequestConsume(SelectedUid);
				else
				{
					Inv->Server_RequestEquip(SelectedUid);
					if (SelectedItemId == TEXT("item.weapon.vektor_p9")) EquipQuickWeapon(TEXT("wep.vektor_p9"));
					else if (SelectedItemId == TEXT("item.weapon.tactical_machete")) EquipQuickWeapon(TEXT("wep.tactical_machete"));
				}
			}
			else if (ActionKind == 1) Inv->Server_RequestSplit(SelectedUid, 1);
			else if (ActionKind == 2) Inv->Server_RequestDrop(SelectedUid, 1);
			else if (ActionKind == 3)
			{
				if (UGameInstance* Inst = GI.Get())
					if (UWorld* W = Inst->GetWorld())
						if (auto* PC = Cast<ATricityMultiplayerPlayerController>(W->GetFirstPlayerController()))
							PC->Server_TransferItemToNearestPlayer(SelectedItemId, 1, FGuid::NewGuid().ToString(EGuidFormats::Digits));
			}
		}

		void RebuildTabs()
		{
			if (!TabsBox.IsValid()) return;
			TabsBox->ClearChildren();
			const TArray<FString> Cats = { TEXT("All"), TEXT("Weapons"), TEXT("Consumables"), TEXT("Key Items"), TEXT("Tools") };
			for (const FString& Cat : Cats)
			{
				const bool bAct = (Cat == ActiveCategoryFilter);
				TabsBox->AddSlot().AutoWidth().Padding(0, 0, 6, 0)
				[
					SNew(SButton).ButtonStyle(FCoreStyle::Get(), "NoBorder")
					.OnClicked_Lambda([this, Cat]() { ActiveCategoryFilter = Cat; RebuildTabs(); RefreshInventoryList(); return FReply::Handled(); })
					[
						SNew(SBorder)
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(bAct ? TricityUIStyle::ChandigarhGold : TricityUIStyle::ObsidianCard)
						.Padding(FMargin(14.0f, 6.0f))
						[
							SNew(STextBlock).Text(FText::FromString(Cat)).Font(TricityUIStyle::MakeBoldFont(11)).ColorAndOpacity(bAct ? TricityUIStyle::TextDarkOnGold : TricityUIStyle::TextPrimary)
						]
					]
				];
			}
		}

		void RefreshInventoryList()
		{
			if (!ItemsScroll.IsValid()) return;
			ItemsScroll->ClearChildren();
			UTricityInventoryComponent* Inv = GetLocalInventory();
			if (!Inv) return;

			if (CapacityText)
			{
				CapacityText->SetText(FText::FromString(FString::Printf(TEXT("Capacity %d/%d  ·  %.1f/%.0f kg"),
					Inv->GetUsedSlots(), Inv->GetMaxSlots(), Inv->GetCurrentWeightKg(), Inv->GetMaxWeightKg())));
			}
			if (Slot1MetaText)
			{
				Slot1MetaText->SetText(FText::FromString(FString::Printf(TEXT("Pistol  ·  Reserve %d"), Inv->GetItemCount(TEXT("item.ammo.9mm_abstract")))));
			}

			for (const auto& Entry : Inv->GetReplicatedItems())
			{
				FTricityItemDisplayMeta Meta;
				if (!Inv->GetItemDisplayMeta(Entry.ItemId, Meta))
				{
					Meta.ItemId = Entry.ItemId;
					Meta.DisplayName = Entry.ItemId.ToString();
					Meta.CategoryLabel = TEXT("Tools");
					Meta.RarityLabel = TEXT("COMMON");
				}
				if (ActiveCategoryFilter != TEXT("All") && Meta.CategoryLabel != ActiveCategoryFilter) continue;

				const bool bSel = (Entry.InstanceUid == SelectedUid);
				const FLinearColor RarityCol = TricityUIStyle::GetRarityColor(Meta.RarityLabel);
				ItemsScroll->AddSlot().Padding(0, 0, 0, 6)
				[
					SNew(SButton).ButtonStyle(FCoreStyle::Get(), "NoBorder")
					.OnClicked_Lambda([this, Entry, Meta]() {
						SelectedUid = Entry.InstanceUid;
						SelectedItemId = Entry.ItemId;
						if (SelectedDetailText)
							SelectedDetailText->SetText(FText::FromString(FString::Printf(TEXT("%s (x%d) [%s] — %s"), *Meta.DisplayName, Entry.Quantity, *Meta.RarityLabel, *Meta.Description)));
						RefreshInventoryList();
						return FReply::Handled();
					})
					[
						SNew(SBorder)
						.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(bSel ? TricityUIStyle::ChandigarhGoldDim : TricityUIStyle::ObsidianCard)
						.Padding(FMargin(12.0f, 8.0f))
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
							[
								SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%s  x%d"), *Meta.DisplayName, Entry.Quantity))).Font(TricityUIStyle::MakeBoldFont(12)).ColorAndOpacity(TricityUIStyle::TextPrimary)
							]
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0, 0, 0)
							[
								SNew(STextBlock).Text(FText::FromString(Meta.RarityLabel)).Font(TricityUIStyle::MakeBoldFont(10)).ColorAndOpacity(RarityCol)
							]
						]
					]
				];
			}
		}

		EActiveTimerReturnType OnRefreshTimer(double, float)
		{
			RefreshInventoryList();
			return EActiveTimerReturnType::Continue;
		}
	};
}

TSharedRef<SWidget> CreateTricityFullScreenMapLayer(UGameInstance* GI)
{
	return SNew(STricityFullScreenMapLayer).GameInstance(GI);
}

TSharedRef<SWidget> CreateTricityInventoryOverlayLayer(UGameInstance* GI)
{
	return SNew(STricityInventoryOverlayLayer).GameInstance(GI);
}
#endif // !UE_SERVER
