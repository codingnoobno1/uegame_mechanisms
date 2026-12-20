#include "TricityTouchControls.h"

#include "AmityMinimap.h"
#include "AmityStartMenu.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/InputSettings.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/TouchInterface.h"
#include "InputCoreTypes.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Styling/CoreStyle.h"
#include "UnrealClient.h"
#include "TricityAmbientCar.h"
#include "WheeledVehiclePawn.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SVirtualJoystick.h"

DEFINE_LOG_CATEGORY_STATIC(LogTricityTouch, Log, All);

namespace
{
	/** A press-and-hold button that sends a key down while a finger (or the mouse) is on it. */
	class STricityTouchButton : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(STricityTouchButton) : _Size(FVector2D(120.f, 120.f)), _Color(FLinearColor::Gray) {}
			SLATE_ATTRIBUTE(FText, Label)
			SLATE_ARGUMENT(FKey, Key)
			SLATE_ARGUMENT(FVector2D, Size)
			SLATE_ARGUMENT(FLinearColor, Color)
		SLATE_END_ARGS()

		void Construct(const FArguments& A)
		{
			Key = A._Key;
			Color = A._Color;
			ChildSlot
			[
				SNew(SBox)
				.WidthOverride(A._Size.X)
				.HeightOverride(A._Size.Y)
				[
					SNew(SBorder)
					.BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
					.BorderBackgroundColor_Lambda([this]() { return Color.CopyWithNewOpacity(bDown ? 0.85f : 0.42f); })
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(A._Label)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 18))
						.ColorAndOpacity(FLinearColor::White)
						.Justification(ETextJustify::Center)
					]
				]
			];
		}

		virtual ~STricityTouchButton() override { Release(); }

		virtual FReply OnTouchStarted(const FGeometry&, const FPointerEvent&) override
		{
			Press();
			return FReply::Handled().CaptureMouse(SharedThis(this));
		}
		virtual FReply OnTouchEnded(const FGeometry&, const FPointerEvent&) override
		{
			Release();
			return FReply::Handled().ReleaseMouseCapture();
		}
		virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override
		{
			Press();
			return FReply::Handled().CaptureMouse(SharedThis(this));
		}
		virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent&) override
		{
			Release();
			return FReply::Handled().ReleaseMouseCapture();
		}
		virtual void OnMouseCaptureLost(const FCaptureLostEvent&) override { Release(); }

	private:
		void Press()
		{
			if (!bDown) { bDown = true; Send(IE_Pressed); }
		}
		void Release()
		{
			if (bDown) { bDown = false; Send(IE_Released); }
		}
		void Send(EInputEvent Ev) const
		{
			if (GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport)
			{
				const FInputKeyEventArgs Args(GEngine->GameViewport->Viewport, 0, Key, Ev, Ev == IE_Pressed ? 1.f : 0.f, false);
				GEngine->GameViewport->InputKey(Args);
			}
		}

		FKey Key;
		FLinearColor Color;
		bool bDown = false;
	};
}

bool UTricityTouchControlsSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const TCHAR* Cmd = FCommandLine::Get();
	if (FParse::Param(Cmd, TEXT("NoTricityTouchControls")))
	{
		return false;
	}
	const UWorld* World = Cast<UWorld>(Outer);
	if (!World || !World->IsGameWorld())
	{
		return false;
	}
#if PLATFORM_ANDROID || PLATFORM_IOS
	return true;
#else
	return FParse::Param(Cmd, TEXT("TricityTouchControls"));
#endif
}

TStatId UTricityTouchControlsSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTricityTouchControlsSubsystem, STATGROUP_Tickables);
}

void UTricityTouchControlsSubsystem::Deinitialize()
{
	if (Overlay.IsValid())
	{
		if (UWorld* World = GetWorld())
		{
			if (UGameViewportClient* VC = World->GetGameViewport())
			{
				VC->RemoveViewportWidgetContent(Overlay.ToSharedRef());
			}
		}
		Overlay.Reset();
	}
	if (Joystick.IsValid())
	{
		if (UWorld* World = GetWorld())
		{
			if (UGameViewportClient* VC = World->GetGameViewport())
			{
				VC->RemoveViewportWidgetContent(Joystick.ToSharedRef());
			}
		}
		Joystick.Reset();
	}
	Super::Deinitialize();
}

bool UTricityTouchControlsSubsystem::GetButtonScreenCenter(const FKey& Key, FVector2D& OutScreen) const
{
	const TWeakPtr<SWidget>* W = Buttons.Find(Key);
	const TSharedPtr<SWidget> Btn = W ? W->Pin() : nullptr;
	if (!Btn.IsValid())
	{
		return false;
	}
	const FGeometry& G = Btn->GetTickSpaceGeometry();
	if (G.GetLocalSize().X < 1.f)
	{
		return false;
	}
	OutScreen = G.GetAbsolutePositionAtCoordinates(FVector2D(0.5f, 0.5f));
	return true;
}

void UTricityTouchControlsSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!bSetup)
	{
		Setup();
	}
}

void UTricityTouchControlsSubsystem::Setup()
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	UGameViewportClient* VC = World ? World->GetGameViewport() : nullptr;
	if (!PC || !VC || !PC->GetLocalPlayer())
	{
		return;
	}
	bSetup = true;

	// Left thumbstick only: keep the engine default's left stick, drop the right (look) stick so the
	// right half of the screen is free for the buttons.
	if (UTouchInterface* Default = Cast<UTouchInterface>(GetDefault<UInputSettings>()->DefaultTouchInterface.TryLoad()))
	{
		StickOnly = DuplicateObject<UTouchInterface>(Default, this);
		StickOnly->Controls.RemoveAll([](const FTouchInputControl& C) { return C.MainInputKey != EKeys::Gamepad_LeftX; });
		// The engine mounts the player controller's joystick at viewport ZOrder 0. On the Tricity drive maps the TricityUI
		// gameplay/vehicle HUD layers (ZOrder 10-20, full-screen SCompoundWidgets = hit-testable) sit above it and swallow every
		// touch, so the stick looked dead (phone test 2026-11-28). Remove the engine's joystick and mount our own at ZOrder 25:
		// above those HUD layers, below the buttons (30), prompts (40) and menus.
		PC->ActivateTouchInterface(nullptr);
		if (SVirtualJoystick::ShouldDisplayTouchInterface())
		{
			Joystick = SNew(SVirtualJoystick);
			VC->AddViewportWidgetContent(Joystick.ToSharedRef(), 25);
			StickOnly->Activate(Joystick);
		}
	}

	// the radar sits bottom-left, exactly where the thumb stick goes on a phone
	if (UAmityMinimapSubsystem* Map = World->GetSubsystem<UAmityMinimapSubsystem>())
	{
		Map->SetMinimapVisible(false);
	}

	TWeakObjectPtr<UWorld> WeakWorld(World);
	auto InCar = [WeakWorld]()
	{
		const APlayerController* P = WeakWorld.IsValid() ? WeakWorld->GetFirstPlayerController() : nullptr;
		const APawn* Pawn = P ? P->GetPawn() : nullptr;
		return Pawn && (Pawn->IsA<AWheeledVehiclePawn>() || Pawn->IsA<ATricityAmbientCar>());
	};
	auto ShowInCar = [InCar]() { return InCar() ? EVisibility::Visible : EVisibility::Collapsed; };

	const FLinearColor Green(0.10f, 0.55f, 0.20f), Red(0.65f, 0.12f, 0.10f), Orange(0.75f, 0.42f, 0.05f);
	const FLinearColor Blue(0.10f, 0.30f, 0.70f), Grey(0.25f, 0.25f, 0.28f);
	TSharedPtr<SWidget> BtnE, BtnReset, BtnSpace, BtnBrake, BtnGas;

	Overlay = SNew(SOverlay)
		// top right: MENU opens the Tricity start menu (map list, settings) - the phone has no P / Tab / Esc key
		+ SOverlay::Slot()
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Top)
		.Padding(FMargin(0.f, 24.f, 40.f, 0.f))
		[
			SNew(SBox).WidthOverride(150.f).HeightOverride(70.f)
			[
				SNew(SButton)
				.ButtonColorAndOpacity(FLinearColor(0.10f, 0.10f, 0.12f, 0.75f))
				.HAlign(HAlign_Center).VAlign(VAlign_Center)
				.OnClicked_Lambda([WeakWorld]()
				{
					if (WeakWorld.IsValid())
					{
						if (UAmityStartMenu* Menu = WeakWorld->GetSubsystem<UAmityStartMenu>())
						{
							Menu->ToggleMenu();
						}
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock).Text(FText::FromString(TEXT("MENU"))).Font(FCoreStyle::GetDefaultFontStyle("Bold", 22))
					.ColorAndOpacity(FLinearColor::White)
				]
			]
		]
		// right edge, middle: get in/out and reset
		+ SOverlay::Slot()
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Center)
		.Padding(FMargin(0.f, 0.f, 40.f, 60.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 16.f)
			[
				SAssignNew(BtnE, STricityTouchButton).Key(EKeys::E).Size(FVector2D(130.f, 90.f)).Color(Blue)
				.Label_Lambda([InCar]() { return FText::FromString(InCar() ? TEXT("EXIT\n(E)") : TEXT("ENTER\n(E)")); })
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBox).Visibility_Lambda(ShowInCar)
				[
					SAssignNew(BtnReset, STricityTouchButton).Key(EKeys::BackSpace).Size(FVector2D(130.f, 70.f)).Color(Grey)
					.Label(FText::FromString(TEXT("RESET")))
				]
			]
		]
		// bottom right: pedals and handbrake (jump on foot)
		+ SOverlay::Slot()
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(0.f, 0.f, 40.f, 40.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 0.f, 0.f, 16.f)
			[
				SAssignNew(BtnSpace, STricityTouchButton).Key(EKeys::SpaceBar).Size(FVector2D(170.f, 80.f)).Color(Orange)
				.Label_Lambda([InCar]() { return FText::FromString(InCar() ? TEXT("HANDBRAKE") : TEXT("JUMP")); })
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox).Visibility_Lambda(ShowInCar)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Bottom).Padding(0.f, 0.f, 16.f, 0.f)
				[
					SAssignNew(BtnBrake, STricityTouchButton).Key(EKeys::S).Size(FVector2D(150.f, 130.f)).Color(Red)
					.Label(FText::FromString(TEXT("BRAKE\nREVERSE")))
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SAssignNew(BtnGas, STricityTouchButton).Key(EKeys::W).Size(FVector2D(150.f, 190.f)).Color(Green)
					.Label(FText::FromString(TEXT("GAS")))
				]
			]
		];
	Buttons.Add(EKeys::E, BtnE);
	Buttons.Add(EKeys::BackSpace, BtnReset);
	Buttons.Add(EKeys::SpaceBar, BtnSpace);
	Buttons.Add(EKeys::S, BtnBrake);
	Buttons.Add(EKeys::W, BtnGas);
	VC->AddViewportWidgetContent(Overlay.ToSharedRef(), 30);
	UE_LOG(LogTricityTouch, Display, TEXT("[TricityTouch] touch controls on (stick: %s, own joystick at z25: %s)"), StickOnly ? TEXT("left only") : TEXT("none"), Joystick.IsValid() ? TEXT("yes") : TEXT("no"));
}
