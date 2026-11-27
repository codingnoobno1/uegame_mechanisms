#include "LiftInsidePanel.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Kismet/GameplayStatics.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

ALiftInsidePanel::ALiftInsidePanel()
{
    PrimaryActorTick.bCanEverTick = false;

    PanelMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PanelMesh"));
    RootComponent = PanelMesh;

    CabinVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("CabinVolume"));
    CabinVolume->SetupAttachment(PanelMesh);
    CabinVolume->SetBoxExtent(FVector(130.f, 130.f, 160.f));
    CabinVolume->SetCollisionProfileName(TEXT("Trigger"));
}

void ALiftInsidePanel::BeginPlay()
{
    Super::BeginPlay();

    if (Destinations.IsEmpty())
    {
        Destinations.Add({ TEXT("Ground Floor  (GATE 1)"),  TEXT("/Game/newmaps/gfloor/GATE1"), TEXT("G") });
        Destinations.Add({ TEXT("First Floor  (Classrooms)"),TEXT("/Game/newmaps/1stfloorclass"), TEXT("1") });
        Destinations.Add({ TEXT("Hostel Floors"),           TEXT("/Game/newmaps/hostlefloors"),  TEXT("4") });
    }

    CabinVolume->OnComponentBeginOverlap.AddDynamic(this, &ALiftInsidePanel::OnPlayerEnter);
    CabinVolume->OnComponentEndOverlap  .AddDynamic(this, &ALiftInsidePanel::OnPlayerExit);
}

void ALiftInsidePanel::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    // Widgets hold lambdas that capture `this`; never leave them on screen
    // after the actor is gone.
    HideHint();
    HideMenu();

    Super::EndPlay(EndPlayReason);
}

// ─── Overlap ────────────────────────────────────────────────────────────────

void ALiftInsidePanel::OnPlayerEnter(UPrimitiveComponent*, AActor* Other,
                                      UPrimitiveComponent*, int32, bool, const FHitResult&)
{
    ACharacter* Ch = Cast<ACharacter>(Other);
    if (!Ch || !Ch->IsLocallyControlled()) return;

    bPlayerInside = true;
    ShowHint();

    if (!InputComponent)
    {
        APlayerController* PC = Cast<APlayerController>(Ch->GetController());
        EnableInput(PC);
        InputComponent->BindKey(EKeys::E, IE_Pressed, this, &ALiftInsidePanel::OnInteractPressed);
    }
}

void ALiftInsidePanel::OnPlayerExit(UPrimitiveComponent*, AActor* Other,
                                     UPrimitiveComponent*, int32)
{
    ACharacter* Ch = Cast<ACharacter>(Other);
    if (!Ch || !Ch->IsLocallyControlled()) return;

    bPlayerInside = false;
    HideHint();
    HideMenu();
}

// ─── E key ──────────────────────────────────────────────────────────────────

void ALiftInsidePanel::OnInteractPressed()
{
    if (!bPlayerInside || MenuWidget.IsValid()) return;
    HideHint();
    ShowMenu();
}

// ─── Hint ("Press [E]") — pure Slate, same approach as AmityStartMenu ───────

void ALiftInsidePanel::ShowHint()
{
    if (HintWidget.IsValid() || !GEngine || !GEngine->GameViewport) return;

    HintWidget = SNew(SOverlay)
        + SOverlay::Slot()
        .HAlign(HAlign_Center)
        .VAlign(VAlign_Bottom)
        .Padding(FMargin(0.f, 0.f, 0.f, 60.f))
        [
            SNew(SBorder)
            .BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
            .BorderBackgroundColor(FLinearColor(0.0f, 0.0f, 0.0f, 0.78f))
            .Padding(FMargin(28.f, 12.f))
            [
                SNew(STextBlock)
                .Text(FText::FromString(TEXT("[ E ]   Select Floor")))
                .Font(FCoreStyle::GetDefaultFontStyle("Regular", 17))
                .ColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.88f, 0.60f, 1.0f)))
            ]
        ];

    GEngine->GameViewport->AddViewportWidgetContent(HintWidget.ToSharedRef(), 5);
}

void ALiftInsidePanel::HideHint()
{
    if (!HintWidget.IsValid() || !GEngine || !GEngine->GameViewport) return;
    GEngine->GameViewport->RemoveViewportWidgetContent(HintWidget.ToSharedRef());
    HintWidget.Reset();
}

// ─── Floor menu — pure Slate ─────────────────────────────────────────────────

void ALiftInsidePanel::ShowMenu()
{
    if (!GEngine || !GEngine->GameViewport) return;

    // Build button list dynamically — Slate lambdas work fine (not dynamic delegates)
    TSharedPtr<SVerticalBox> ButtonList = SNew(SVerticalBox);

    for (const FLiftDestination& Dest : Destinations)
    {
        FString Path = Dest.LevelPath;    // copy for lambda capture

        ButtonList->AddSlot()
        .AutoHeight()
        .Padding(FMargin(0.f, 5.f))
        [
            SNew(SButton)
            .HAlign(HAlign_Left)
            .VAlign(VAlign_Center)
            .ContentPadding(FMargin(24.f, 10.f))
            .OnClicked(FOnClicked::CreateLambda([this, Path]() -> FReply
            {
                HideMenu();
                TravelToLevel(Path);
                return FReply::Handled();
            }))
            [
                SNew(STextBlock)
                .Text(FText::FromString(
                    FString::Printf(TEXT("[ %s ]   %s"), *Dest.FloorLabel, *Dest.DisplayName)))
                .Font(FCoreStyle::GetDefaultFontStyle("Regular", 16))
                .ColorAndOpacity(FSlateColor(FLinearColor(0.88f, 0.84f, 0.72f, 1.0f)))
            ]
        ];
    }

    MenuWidget = SNew(SOverlay)
        + SOverlay::Slot()
        .HAlign(HAlign_Center)
        .VAlign(VAlign_Center)
        [
            SNew(SBorder)
            .BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
            .BorderBackgroundColor(FLinearColor(0.02f, 0.02f, 0.02f, 0.92f))
            .Padding(FMargin(0.f))
            [
                SNew(SBox)
                .WidthOverride(420.f)
                [
                    SNew(SVerticalBox)

                    + SVerticalBox::Slot()
                    .AutoHeight()
                    .HAlign(HAlign_Center)
                    .Padding(FMargin(28.f, 22.f, 28.f, 14.f))
                    [
                        SNew(STextBlock)
                        .Text(FText::FromString(TEXT("SELECT FLOOR")))
                        .Font(FCoreStyle::GetDefaultFontStyle("Bold", 22))
                        .ColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.88f, 0.65f, 1.0f)))
                    ]

                    + SVerticalBox::Slot()
                    .AutoHeight()
                    .Padding(FMargin(28.f, 0.f, 28.f, 8.f))
                    [
                        ButtonList.ToSharedRef()
                    ]

                    + SVerticalBox::Slot()
                    .AutoHeight()
                    .HAlign(HAlign_Center)
                    .Padding(FMargin(28.f, 4.f, 28.f, 4.f))
                    [
                        SNew(SButton)
                        .HAlign(HAlign_Center)
                        .VAlign(VAlign_Center)
                        .ContentPadding(FMargin(24.f, 6.f))
                        .OnClicked(FOnClicked::CreateLambda([this]() -> FReply
                        {
                            HideMenu();
                            if (bPlayerInside) ShowHint();
                            return FReply::Handled();
                        }))
                        [
                            SNew(STextBlock)
                            .Text(FText::FromString(TEXT("Cancel")))
                            .Font(FCoreStyle::GetDefaultFontStyle("Regular", 13))
                        ]
                    ]

                    + SVerticalBox::Slot()
                    .AutoHeight()
                    .HAlign(HAlign_Center)
                    .Padding(FMargin(28.f, 6.f, 28.f, 18.f))
                    [
                        SNew(STextBlock)
                        .Text(FText::FromString(TEXT("Walk away or press Cancel")))
                        .Font(FCoreStyle::GetDefaultFontStyle("Regular", 11))
                        .ColorAndOpacity(FSlateColor(FLinearColor(0.4f, 0.4f, 0.4f, 0.7f)))
                    ]
                ]
            ]
        ];

    GEngine->GameViewport->AddViewportWidgetContent(MenuWidget.ToSharedRef(), 10);

    if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
    {
        // Game AND UI, not UI-only: UI-only blocked movement, so the player
        // couldn't "walk away to cancel" and was stuck until picking a floor.
        FInputModeGameAndUI InputMode;
        InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
        InputMode.SetHideCursorDuringCapture(false);

        PC->SetShowMouseCursor(true);
        PC->SetInputMode(InputMode);
    }
}

void ALiftInsidePanel::HideMenu()
{
    if (!MenuWidget.IsValid() || !GEngine || !GEngine->GameViewport) return;
    GEngine->GameViewport->RemoveViewportWidgetContent(MenuWidget.ToSharedRef());
    MenuWidget.Reset();

    if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
    {
        PC->SetShowMouseCursor(false);
        PC->SetInputMode(FInputModeGameOnly());
    }
}

void ALiftInsidePanel::TravelToLevel(FString Path)
{
    APlayerController* PC = GetWorld()->GetFirstPlayerController();
    if (!PC) return;

    PC->PlayerCameraManager->StartCameraFade(
        0.f, 1.f, FadeDuration, FLinearColor::Black, false, true);

    FTimerHandle Timer;
    float Delay = FadeDuration + 0.05f;
    GetWorld()->GetTimerManager().SetTimer(Timer, [PC, Path]()
    {
        UGameplayStatics::OpenLevel(PC, FName(*Path));
    }, Delay, false);
}

