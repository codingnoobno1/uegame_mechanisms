#include "LiftInsidePanel.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "LiftDoor.h"
#include "TricityBuildingInterior.h"
#include "TricityPortal.h"

DEFINE_LOG_CATEGORY_STATIC(LogTricityLift, Log, All);

ALiftInsidePanel::ALiftInsidePanel()
{
    PrimaryActorTick.bCanEverTick = false;

    PanelMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PanelMesh"));
    PanelMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    RootComponent = PanelMesh;

    CabinVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("CabinVolume"));
    CabinVolume->SetupAttachment(PanelMesh);
    CabinVolume->SetBoxExtent(FVector(135.f, 135.f, 160.f));
    CabinVolume->SetCollisionProfileName(TEXT("Trigger"));

    ApproachVolume = CreateDefaultSubobject<UBoxComponent>(TEXT("ApproachVolume"));
    ApproachVolume->SetupAttachment(PanelMesh);
    ApproachVolume->SetBoxExtent(FVector(260.f, 260.f, 160.f));
    ApproachVolume->SetCollisionProfileName(TEXT("Trigger"));
}

void ALiftInsidePanel::BeginPlay()
{
    Super::BeginPlay();

    if (PanelMesh && PanelMesh->GetStaticMesh() == nullptr)
    {
        PanelMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }

    if (CabinVolume)
    {
        CabinVolume->SetBoxExtent(CabinBoxExtent);
    }

    if (Destinations.IsEmpty())
    {
        FLiftDestination D0; D0.DisplayName = TEXT("Ground Floor  (GATE 1)");    D0.LevelPath = TEXT("/Game/newmaps/gfloor/GATE1"); D0.FloorLabel = TEXT("G"); Destinations.Add(D0);
        FLiftDestination D1; D1.DisplayName = TEXT("First Floor  (Classrooms)"); D1.LevelPath = TEXT("/Game/newmaps/1stfloorclass"); D1.FloorLabel = TEXT("1"); Destinations.Add(D1);
        FLiftDestination D2; D2.DisplayName = TEXT("Hostel Floors");             D2.LevelPath = TEXT("/Game/newmaps/hostlefloors");  D2.FloorLabel = TEXT("4"); Destinations.Add(D2);
    }

    CabinVolume->OnComponentBeginOverlap.AddDynamic(this, &ALiftInsidePanel::OnPlayerEnter);
    CabinVolume->OnComponentEndOverlap  .AddDynamic(this, &ALiftInsidePanel::OnPlayerExit);
    ApproachVolume->OnComponentBeginOverlap.AddDynamic(this, &ALiftInsidePanel::OnApproachEnter);
    ApproachVolume->OnComponentEndOverlap  .AddDynamic(this, &ALiftInsidePanel::OnApproachExit);
}

void ALiftInsidePanel::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (UWorld* W = GetWorld())
    {
        W->GetTimerManager().ClearTimer(TravelTimerHandle);
        W->GetTimerManager().ClearTimer(DoorCloseTimerHandle);
    }
    HideHint();
    HideMenu();
    bTravelInProgress = false;

    Super::EndPlay(EndPlayReason);
}

ALiftInsidePanel* ALiftInsidePanel::FindLiftStop(UWorld* World, const FString& StopId)
{
    if (!World || StopId.IsEmpty()) return nullptr;
    for (TActorIterator<ALiftInsidePanel> It(World); It; ++It)
    {
        ALiftInsidePanel* P = *It;
        if (IsValid(P) && P->LiftStopId == StopId)
        {
            return P;
        }
    }
    return nullptr;
}

void ALiftInsidePanel::OpenLinkedDoor()
{
    if (UWorld* W = GetWorld())
    {
        W->GetTimerManager().ClearTimer(DoorCloseTimerHandle);
    }
    if (IsValid(LinkedDoor))
    {
        LinkedDoor->OpenDoor();
    }
}

bool ALiftInsidePanel::TriggerFloorTravelByStopId(const FString& TargetStopId, ACharacter* OptionalPassenger)
{
    if (bTravelInProgress || TargetStopId.IsEmpty()) return false;
    for (const FLiftDestination& Dest : Destinations)
    {
        if (Dest.TargetStopId == TargetStopId)
        {
            if (IsValid(OptionalPassenger))
            {
                ActivePassenger = OptionalPassenger;
            }
            BeginTravel(Dest);
            return bTravelInProgress;
        }
    }
    LastTravelStatus = FString::Printf(TEXT("unknown_stop:%s"), *TargetStopId);
    return false;
}

// ─── Approach auto-door ─────────────────────────────────────────────────────

void ALiftInsidePanel::OnApproachEnter(UPrimitiveComponent*, AActor* Other,
                                       UPrimitiveComponent*, int32, bool, const FHitResult&)
{
    if (!bAutoOpenDoorOnApproach || !IsValid(LinkedDoor)) return;
    ACharacter* Ch = Cast<ACharacter>(Other);
    if (!Ch || !Ch->IsLocallyControlled()) return;
    OpenLinkedDoor();
}

void ALiftInsidePanel::OnApproachExit(UPrimitiveComponent*, AActor* Other,
                                      UPrimitiveComponent*, int32)
{
    if (!bAutoOpenDoorOnApproach || !IsValid(LinkedDoor)) return;
    ACharacter* Ch = Cast<ACharacter>(Other);
    if (!Ch || !Ch->IsLocallyControlled()) return;

    if (UWorld* W = GetWorld())
    {
        TWeakObjectPtr<ALiftInsidePanel> WeakThis(this);
        W->GetTimerManager().SetTimer(DoorCloseTimerHandle, [WeakThis]()
        {
            if (ALiftInsidePanel* Self = WeakThis.Get())
            {
                if (!Self->bPlayerInside && IsValid(Self->LinkedDoor))
                {
                    Self->LinkedDoor->CloseDoor();
                }
            }
        }, 2.2f, false);
    }
}

// ─── Cabin Overlap ──────────────────────────────────────────────────────────

void ALiftInsidePanel::OnPlayerEnter(UPrimitiveComponent*, AActor* Other,
                                     UPrimitiveComponent*, int32, bool, const FHitResult&)
{
    ACharacter* Ch = Cast<ACharacter>(Other);
    if (!Ch || !Ch->IsLocallyControlled()) return;

    bPlayerInside = true;
    ActivePassenger = Ch;
    if (!bTravelInProgress)
    {
        ShowHint();
    }

    if (APlayerController* PC = Cast<APlayerController>(Ch->GetController()))
    {
        EnableInput(PC);
        if (InputComponent && InputComponent->KeyBindings.Num() == 0)
        {
            FInputKeyBinding& Binding = InputComponent->BindKey(EKeys::E, IE_Pressed, this, &ALiftInsidePanel::OnInteractPressed);
            Binding.bConsumeInput = false;
        }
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

    if (APlayerController* PC = Cast<APlayerController>(Ch->GetController()))
    {
        DisableInput(PC);
    }
}

// ─── E key ──────────────────────────────────────────────────────────────────

void ALiftInsidePanel::OnInteractPressed()
{
    if (!bPlayerInside || bTravelInProgress || MenuWidget.IsValid()) return;
    HideHint();
    ShowMenu();
}

// ─── Hint ("Press [E]") ─────────────────────────────────────────────────────

void ALiftInsidePanel::ShowHint()
{
    if (HintWidget.IsValid() || !GEngine || !GEngine->GameViewport) return;

    HintWidget = SNew(SOverlay)
        + SOverlay::Slot()
        .HAlign(HAlign_Center)
        .VAlign(VAlign_Bottom)
        .Padding(FMargin(0.f, 0.f, 0.f, 70.f))
        [
            SNew(SBorder)
            .BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
            .BorderBackgroundColor(FLinearColor(0.02f, 0.02f, 0.03f, 0.84f))
            .Padding(FMargin(28.f, 12.f))
            [
                SNew(STextBlock)
                .Text(FText::FromString(TEXT("[ E ]   Lift — Select Floor")))
                .Font(FCoreStyle::GetDefaultFontStyle("Bold", 17))
                .ColorAndOpacity(FSlateColor(FLinearColor(0.96f, 0.86f, 0.56f, 1.0f)))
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

// ─── Floor Menu — Pure Slate ────────────────────────────────────────────────

void ALiftInsidePanel::ShowMenu()
{
    if (!GEngine || !GEngine->GameViewport) return;

    TSharedPtr<SVerticalBox> ButtonList = SNew(SVerticalBox);
    TWeakObjectPtr<ALiftInsidePanel> WeakThis(this);

    for (const FLiftDestination& Dest : Destinations)
    {
        const FLiftDestination DestCopy = Dest;
        const bool bIsCurrent = (!LiftStopId.IsEmpty() && Dest.TargetStopId == LiftStopId);

        ButtonList->AddSlot()
        .AutoHeight()
        .Padding(FMargin(0.f, 5.f))
        [
            SNew(SButton)
            .IsEnabled(!bIsCurrent)
            .HAlign(HAlign_Left)
            .VAlign(VAlign_Center)
            .ContentPadding(FMargin(24.f, 11.f))
            .OnClicked(FOnClicked::CreateLambda([WeakThis, DestCopy]() -> FReply
            {
                if (ALiftInsidePanel* Self = WeakThis.Get())
                {
                    Self->HideMenu();
                    Self->BeginTravel(DestCopy);
                }
                return FReply::Handled();
            }))
            [
                SNew(STextBlock)
                .Text(FText::FromString(bIsCurrent
                    ? FString::Printf(TEXT("[ %s ]   %s   (Current)"), *Dest.FloorLabel, *Dest.DisplayName)
                    : FString::Printf(TEXT("[ %s ]   %s"), *Dest.FloorLabel, *Dest.DisplayName)))
                .Font(FCoreStyle::GetDefaultFontStyle("Regular", 16))
                .ColorAndOpacity(FSlateColor(bIsCurrent
                    ? FLinearColor(0.55f, 0.55f, 0.55f, 0.85f)
                    : FLinearColor(0.92f, 0.86f, 0.70f, 1.0f)))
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
            .BorderBackgroundColor(FLinearColor(0.02f, 0.02f, 0.03f, 0.94f))
            .Padding(FMargin(0.f))
            [
                SNew(SBox)
                .WidthOverride(480.f)
                [
                    SNew(SVerticalBox)

                    + SVerticalBox::Slot()
                    .AutoHeight()
                    .HAlign(HAlign_Center)
                    .Padding(FMargin(28.f, 22.f, 28.f, 14.f))
                    [
                        SNew(STextBlock)
                        .Text(FText::FromString(LiftTitle.IsEmpty() ? TEXT("SELECT FLOOR") : LiftTitle))
                        .Font(FCoreStyle::GetDefaultFontStyle("Bold", 21))
                        .ColorAndOpacity(FSlateColor(FLinearColor(0.95f, 0.86f, 0.58f, 1.0f)))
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
                        .OnClicked(FOnClicked::CreateLambda([WeakThis]() -> FReply
                        {
                            if (ALiftInsidePanel* Self = WeakThis.Get())
                            {
                                Self->HideMenu();
                                if (Self->bPlayerInside) Self->ShowHint();
                            }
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
                        .ColorAndOpacity(FSlateColor(FLinearColor(0.5f, 0.5f, 0.5f, 0.75f)))
                    ]
                ]
            ]
        ];

    GEngine->GameViewport->AddViewportWidgetContent(MenuWidget.ToSharedRef(), 10);

    if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
    {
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

    if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
    {
        PC->SetShowMouseCursor(false);
        PC->SetInputMode(FInputModeGameOnly());
    }
}

// ─── Travel Dispatch (Seamless In-World / Mode B OR Legacy OpenLevel) ───────

void ALiftInsidePanel::BeginTravel(const FLiftDestination& Dest)
{
    if (bTravelInProgress) return;

    // Seamless in-world / Mode B streaming mode
    if (!Dest.TargetStopId.IsEmpty() || Dest.bUseWorldLocation)
    {
        UWorld* W = GetWorld();
        APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
        ACharacter* Ch = ActivePassenger.IsValid() ? ActivePassenger.Get() : (PC ? Cast<ACharacter>(PC->GetPawn()) : nullptr);
        if (!W || !PC || !Ch) return;

        bTravelInProgress = true;
        LastTravelStatus = TEXT("in_progress");
        PendingDest = Dest;
        PendingPollAttempts = 0;
        ActivePassenger = Ch;

        if (IsValid(LinkedDoor))
        {
            LinkedDoor->CloseDoor();
        }

        // Kick off Mode B async interior preload immediately while fading out!
        if (!Dest.TargetBuildingId.IsEmpty() && !Dest.bLeavesInterior)
        {
            if (UTricityPortalSubsystem* Sub = W->GetSubsystem<UTricityPortalSubsystem>())
            {
                if (ATricityBuildingInterior* IntActor = Sub->FindInterior(Dest.TargetBuildingId))
                {
                    IntActor->RequestInteriorNow();
                    UE_LOG(LogTricityLift, Display, TEXT("[TricityLift] requested Mode B interior '%s' (state=%s)"),
                        *Dest.TargetBuildingId, ATricityBuildingInterior::GetStateName(IntActor->GetState()));
                }
            }
        }

        if (PC->PlayerCameraManager)
        {
            PC->PlayerCameraManager->StartCameraFade(0.f, 1.f, FadeDuration, FLinearColor::Black, false, true);
        }

        TWeakObjectPtr<ALiftInsidePanel> WeakThis(this);
        W->GetTimerManager().SetTimer(TravelTimerHandle, [WeakThis]()
        {
            if (ALiftInsidePanel* Self = WeakThis.Get())
            {
                Self->PollSeamlessTravel();
            }
        }, FMath::Max(0.25f, FadeDuration), false);
        return;
    }

    // Legacy OpenLevel mode (preserves /Game/newmaps/LIFT behavior 100%)
    if (!Dest.LevelPath.IsEmpty())
    {
        TravelToLevel(Dest.LevelPath);
    }
}

void ALiftInsidePanel::PollSeamlessTravel()
{
    UWorld* W = GetWorld();
    APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
    ACharacter* Ch = ActivePassenger.Get();
    if (!W || !PC || !IsValid(Ch))
    {
        AbortSeamlessTravel(TEXT("missing_world_or_pawn"));
        return;
    }

    UTricityPortalSubsystem* Sub = W->GetSubsystem<UTricityPortalSubsystem>();

    // 1) If entering a Mode B streamed interior, wait until collision-ready!
    if (!PendingDest.TargetBuildingId.IsEmpty() && !PendingDest.bLeavesInterior && Sub)
    {
        if (ATricityBuildingInterior* IntActor = Sub->FindInterior(PendingDest.TargetBuildingId))
        {
            if (!IntActor->IsEntrySafe())
            {
                IntActor->RequestInteriorNow();
                if (++PendingPollAttempts <= 150) // up to 15 s
                {
                    TWeakObjectPtr<ALiftInsidePanel> WeakThis(this);
                    W->GetTimerManager().SetTimer(TravelTimerHandle, [WeakThis]()
                    {
                        if (ALiftInsidePanel* Self = WeakThis.Get()) Self->PollSeamlessTravel();
                    }, 0.1f, false);
                    return;
                }
                AbortSeamlessTravel(FString::Printf(TEXT("interior_timeout_%s"), ATricityBuildingInterior::GetStateName(IntActor->GetState())));
                return;
            }
        }
        else
        {
            AbortSeamlessTravel(FString::Printf(TEXT("missing_interior_%s"), *PendingDest.TargetBuildingId));
            return;
        }
    }

    // 2) Resolve destination transform (by LiftStopId or direct fallback world loc)
    FVector DesiredLoc = PendingDest.TargetWorldLocation;
    FRotator DesiredRot(0.f, PendingDest.TargetWorldYaw, 0.f);
    ALiftInsidePanel* DestPanel = nullptr;

    if (!PendingDest.TargetStopId.IsEmpty())
    {
        DestPanel = FindLiftStop(W, PendingDest.TargetStopId);
        if (!DestPanel)
        {
            if (++PendingPollAttempts <= 150)
            {
                TWeakObjectPtr<ALiftInsidePanel> WeakThis(this);
                W->GetTimerManager().SetTimer(TravelTimerHandle, [WeakThis]()
                {
                    if (ALiftInsidePanel* Self = WeakThis.Get()) Self->PollSeamlessTravel();
                }, 0.1f, false);
                return;
            }
            AbortSeamlessTravel(FString::Printf(TEXT("missing_stop_%s"), *PendingDest.TargetStopId));
            return;
        }
        DesiredLoc = DestPanel->GetActorTransform().TransformPosition(DestPanel->LandingOffsetLocal);
        DesiredRot = FRotator(0.f, DestPanel->GetActorRotation().Yaw + DestPanel->LandingYawOffset, 0.f);
    }

    // 3) If leaving an interior to exterior WP world, validate exterior streaming readiness first
    if (PendingDest.bLeavesInterior && !PendingDest.TargetBuildingId.IsEmpty() && Sub)
    {
        if (ATricityExteriorStreamingSource* Src = Sub->FindExteriorSource(PendingDest.TargetBuildingId))
        {
            float Radius = 42.f, HalfHeight = 88.f;
            if (const UCapsuleComponent* Cap = Ch->GetCapsuleComponent())
            {
                Radius = Cap->GetScaledCapsuleRadius();
                HalfHeight = Cap->GetScaledCapsuleHalfHeight();
            }
            FString ExtReason;
            if (!Src->ValidateExteriorExitReadiness(DesiredLoc, Radius, HalfHeight, Ch, ExtReason))
            {
                if (++PendingPollAttempts <= 100)
                {
                    TWeakObjectPtr<ALiftInsidePanel> WeakThis(this);
                    W->GetTimerManager().SetTimer(TravelTimerHandle, [WeakThis]()
                    {
                        if (ALiftInsidePanel* Self = WeakThis.Get()) Self->PollSeamlessTravel();
                    }, 0.1f, false);
                    return;
                }
                AbortSeamlessTravel(FString::Printf(TEXT("exterior_not_ready_%s"), *ExtReason));
                return;
            }
        }
    }

    // 4) Validate destination floor collision + capsule clearance
    FVector SafeLoc;
    FString LandReason;
    if (!ValidateSafeLanding(DesiredLoc, Ch, DestPanel, SafeLoc, LandReason))
    {
        if (++PendingPollAttempts <= 30)
        {
            TWeakObjectPtr<ALiftInsidePanel> WeakThis(this);
            W->GetTimerManager().SetTimer(TravelTimerHandle, [WeakThis]()
            {
                if (ALiftInsidePanel* Self = WeakThis.Get()) Self->PollSeamlessTravel();
            }, 0.1f, false);
            return;
        }
        AbortSeamlessTravel(FString::Printf(TEXT("landing_invalid_%s"), *LandReason));
        return;
    }

    // 5) Update Mode B occupancy cleanly BEFORE moving
    if (!PendingDest.TargetBuildingId.IsEmpty() && Sub)
    {
        if (!PendingDest.bLeavesInterior)
        {
            const FName RetainId(*FString::Printf(TEXT("lift_occ_%s"), *Ch->GetName()));
            Sub->RegisterInteriorOccupant(PendingDest.TargetBuildingId, Ch, RetainId);
        }
        else
        {
            Sub->ReleaseInteriorOccupant(PendingDest.TargetBuildingId, Ch, TEXT("lift_exit"));
        }
    }

    // 6) Relocate passenger safely into destination lift cabin & open destination sliding doors
    Ch->SetActorLocationAndRotation(SafeLoc, DesiredRot, false, nullptr, ETeleportType::TeleportPhysics);
    PC->SetControlRotation(DesiredRot);

    if (IsValid(DestPanel))
    {
        DestPanel->OpenLinkedDoor();
    }

    UE_LOG(LogTricityLift, Display, TEXT("[TricityLift] seamless transfer '%s' -> '%s' (%s) at (%.1f, %.1f, %.1f)"),
        *LiftStopId, *PendingDest.TargetStopId, *PendingDest.DisplayName, SafeLoc.X, SafeLoc.Y, SafeLoc.Z);

    LastTravelStatus = FString::Printf(TEXT("ok:%s"), *PendingDest.TargetStopId);
    bTravelInProgress = false;
    if (PC->PlayerCameraManager)
    {
        PC->PlayerCameraManager->StartCameraFade(1.f, 0.f, 0.55f, FLinearColor::Black, false, false);
    }
}

void ALiftInsidePanel::AbortSeamlessTravel(const FString& Reason)
{
    UE_LOG(LogTricityLift, Warning, TEXT("[TricityLift] seamless transfer ABORTED (%s) from '%s' -> '%s'"),
        *Reason, *LiftStopId, *PendingDest.TargetStopId);
    LastTravelStatus = FString::Printf(TEXT("aborted:%s"), *Reason);
    bTravelInProgress = false;
    // A failed transfer leaves the passenger at the original landing. Release
    // the door even when the approach volume has not emitted a new overlap.
    OpenLinkedDoor();
    if (UWorld* W = GetWorld())
    {
        if (APlayerController* PC = W->GetFirstPlayerController())
        {
            if (PC->PlayerCameraManager)
            {
                PC->PlayerCameraManager->StartCameraFade(1.f, 0.f, 0.4f, FLinearColor::Black, false, false);
            }
        }
    }
    if (bPlayerInside)
    {
        ShowHint();
    }
}

bool ALiftInsidePanel::ValidateSafeLanding(const FVector& DesiredLoc, ACharacter* Ch, const ALiftInsidePanel* DestPanel, FVector& OutSafeLoc, FString& OutReason) const
{
    const UWorld* W = GetWorld();
    if (!W || !IsValid(Ch))
    {
        OutReason = TEXT("invalid_args");
        return false;
    }

    float Radius = 42.f, HalfHeight = 88.f;
    if (const UCapsuleComponent* Cap = Ch->GetCapsuleComponent())
    {
        Radius = Cap->GetScaledCapsuleRadius();
        HalfHeight = Cap->GetScaledCapsuleHalfHeight();
    }

    FCollisionQueryParams Q(SCENE_QUERY_STAT(TricityLiftLanding), false, Ch);
    Q.AddIgnoredActor(this);
    if (IsValid(LinkedDoor)) Q.AddIgnoredActor(LinkedDoor);
    if (IsValid(DestPanel))
    {
        Q.AddIgnoredActor(DestPanel);
        if (IsValid(DestPanel->LinkedDoor)) Q.AddIgnoredActor(DestPanel->LinkedDoor);
    }

    FHitResult Hit;
    const FVector Start = DesiredLoc + FVector(0.f, 0.f, FMath::Max(80.f, HalfHeight));
    const FVector End   = DesiredLoc - FVector(0.f, 0.f, HalfHeight + 280.f);
    if (!W->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Q))
    {
        OutReason = TEXT("no_floor");
        return false;
    }
    if (Hit.ImpactNormal.Z < 0.7f)
    {
        OutReason = TEXT("steep_floor");
        return false;
    }

    OutSafeLoc = FVector(DesiredLoc.X, DesiredLoc.Y, Hit.ImpactPoint.Z + HalfHeight + 3.0f);
    const FCollisionShape Capsule = FCollisionShape::MakeCapsule(FMath::Max(10.f, Radius - 2.f), FMath::Max(10.f, HalfHeight - 4.f));
    if (W->OverlapBlockingTestByChannel(OutSafeLoc + FVector(0.f, 0.f, 3.0f), FQuat::Identity, ECC_Pawn, Capsule, Q))
    {
        OutReason = TEXT("capsule_blocked");
        return false;
    }
    OutReason = TEXT("ok");
    return true;
}

void ALiftInsidePanel::TravelToLevel(FString Path)
{
    APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
    if (!PC) return;

    if (PC->PlayerCameraManager)
    {
        PC->PlayerCameraManager->StartCameraFade(
            0.f, 1.f, FadeDuration, FLinearColor::Black, false, true);
    }

    TWeakObjectPtr<APlayerController> WeakPC(PC);
    float Delay = FadeDuration + 0.05f;
    GetWorld()->GetTimerManager().SetTimer(TravelTimerHandle, [WeakPC, Path]()
    {
        if (APlayerController* ValidPC = WeakPC.Get())
        {
            UGameplayStatics::OpenLevel(ValidPC, FName(*Path));
        }
    }, Delay, false);
}
