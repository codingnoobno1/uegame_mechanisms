#include "TricityRestPoint.h"

#include "Components/BoxComponent.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/Reply.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Styling/CoreStyle.h"
#include "TricityBuildingInterior.h"
#include "TricityEnvironmentSubsystem.h"
#include "TricityNotice.h"
#include "TricityRestoreSubsystem.h"
#include "TricitySaveSubsystem.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"

DEFINE_LOG_CATEGORY_STATIC(LogTricityRest, Log, All);

#define LOCTEXT_NAMESPACE "TricityRest"

namespace TricityRestPrivate
{
	struct FWakeOption
	{
		const TCHAR* Label;
		float Hours;
		bool bForceClearNight;
	};

	static const FWakeOption Options[] = {
		{ TEXT("07:00 · Morning"), 7.0f, false },
		{ TEXT("12:30 · Noon"), 12.5f, false },
		{ TEXT("17:45 · Evening"), 17.75f, false },
		{ TEXT("22:30 · Night"), 22.5f, true },
	};

	constexpr float FadeSeconds = 0.7f;
}

ATricityRestPoint::ATricityRestPoint()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
	Trigger = CreateDefaultSubobject<UBoxComponent>(TEXT("Trigger"));
	SetRootComponent(Trigger);
	Trigger->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Trigger->SetCollisionResponseToAllChannels(ECR_Ignore);
	Trigger->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	Trigger->SetGenerateOverlapEvents(true);
	Trigger->SetBoxExtent(FVector(200.f, 200.f, 150.f));
}

void ATricityRestPoint::Configure(const FTricityRestPointDef& Def)
{
	PendingDef = Def;
	RestId = Def.Id;
	DisplayName = Def.DisplayName;
	Prompt = Def.Prompt;
	BuildingId = Def.BuildingId;
	bConfigured = true;

	Trigger->SetBoxExtent(Def.ExtentCm.IsNearlyZero() ? FVector(200.f, 200.f, 150.f) : Def.ExtentCm);
	if (Def.Kind.Equals(TEXT("interior"), ESearchCase::IgnoreCase))
	{
		// World position is filled in BeginPlay once the interior vault actor exists.
		SetActorLocation(FVector(0.f, 200000.f, 0.f) + Def.LocalCm);
		SetActorRotation(FRotator(0.f, Def.YawDegrees, 0.f));
	}
	else
	{
		SetActorLocation(Def.WorldCm);
		SetActorRotation(FRotator(0.f, Def.YawDegrees, 0.f));
	}
}

void ATricityRestPoint::BeginPlay()
{
	Super::BeginPlay();
	Trigger->OnComponentBeginOverlap.AddDynamic(this, &ATricityRestPoint::OnBeginOverlap);
	Trigger->OnComponentEndOverlap.AddDynamic(this, &ATricityRestPoint::OnEndOverlap);

	if (bConfigured && PendingDef.Kind.Equals(TEXT("interior"), ESearchCase::IgnoreCase) && !BuildingId.IsEmpty())
	{
		for (TActorIterator<ATricityBuildingInterior> It(GetWorld()); It; ++It)
		{
			if (It->BuildingId == BuildingId)
			{
				SetActorLocation(It->GetActorTransform().TransformPosition(PendingDef.LocalCm));
				SetActorRotation(FRotator(0.f, PendingDef.YawDegrees, 0.f));
				break;
			}
		}
	}
}

void ATricityRestPoint::EndPlay(const EEndPlayReason::Type Reason)
{
	CloseChooser();
	if (Veil.IsValid())
	{
		if (GEngine && GEngine->GameViewport)
		{
			GEngine->GameViewport->RemoveViewportWidgetContent(Veil.ToSharedRef());
		}
		Veil.Reset();
	}
	Super::EndPlay(Reason);
}

void ATricityRestPoint::OnBeginOverlap(UPrimitiveComponent*, AActor* Other, UPrimitiveComponent*, int32, bool, const FHitResult&)
{
	APawn* Pawn = Cast<APawn>(Other);
	if (!Pawn || !Pawn->IsPlayerControlled() || Phase != EPhase::Idle)
	{
		return;
	}
	Occupant = Pawn;
	OpenChooser();
}

void ATricityRestPoint::OnEndOverlap(UPrimitiveComponent*, AActor* Other, UPrimitiveComponent*, int32)
{
	if (Occupant.Get() == Other && Phase == EPhase::Choosing)
	{
		CloseChooser();
		Phase = EPhase::Idle;
		Occupant.Reset();
	}
}

void ATricityRestPoint::OpenChooser()
{
	CloseChooser();
	if (!GEngine || !GEngine->GameViewport || !FSlateApplication::IsInitialized())
	{
		return;
	}
	Phase = EPhase::Choosing;
	TWeakObjectPtr<ATricityRestPoint> WeakThis(this);
	TSharedRef<SVerticalBox> Buttons = SNew(SVerticalBox);
	for (const TricityRestPrivate::FWakeOption& Option : TricityRestPrivate::Options)
	{
		const float Hours = Option.Hours;
		Buttons->AddSlot().AutoHeight().Padding(0.f, 4.f)
		[
			SNew(SButton)
			.OnClicked_Lambda([WeakThis, Hours]()
			{
				if (ATricityRestPoint* Self = WeakThis.Get())
				{
					Self->ConfirmRest(Hours);
				}
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Text(FText::FromString(Option.Label))
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 16))
				.ColorAndOpacity(FLinearColor::White)
			]
		];
	}
	Buttons->AddSlot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
	[
		SNew(SButton)
		.OnClicked_Lambda([WeakThis]()
		{
			if (ATricityRestPoint* Self = WeakThis.Get())
			{
				Self->CloseChooser();
				Self->Phase = EPhase::Idle;
			}
			return FReply::Handled();
		})
		[
			SNew(STextBlock).Text(LOCTEXT("Cancel", "Not now")).Font(FCoreStyle::GetDefaultFontStyle("Regular", 14))
		]
	];

	Chooser = SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			SNew(SBorder)
			.Padding(24.f)
			.BorderBackgroundColor(FLinearColor(0.02f, 0.03f, 0.05f, 0.92f))
			[
				SNew(SBox).WidthOverride(360.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 12.f)
					[
						SNew(STextBlock)
						.Text(DisplayName.IsEmpty() ? Prompt : DisplayName)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 20))
						.ColorAndOpacity(FLinearColor(1.f, 0.82f, 0.35f))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("WakeAt", "Wake up at"))
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 14))
						.ColorAndOpacity(FLinearColor(0.85f, 0.85f, 0.85f))
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						Buttons
					]
				]
			]
		];
	GEngine->GameViewport->AddViewportWidgetContent(Chooser.ToSharedRef(), 970);
}

void ATricityRestPoint::CloseChooser()
{
	if (Chooser.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(Chooser.ToSharedRef());
	}
	Chooser.Reset();
}

void ATricityRestPoint::ConfirmRest(float Hours)
{
	CloseChooser();
	PendingHours = Hours;
	Phase = EPhase::FadeOut;
	PhaseAlpha = 0.f;
	if (UTricityRestoreSubsystem* Restore = GetWorld() ? GetWorld()->GetSubsystem<UTricityRestoreSubsystem>() : nullptr)
	{
		Restore->AddVeilHold(TEXT("rest"), LOCTEXT("Resting", "Resting"), TricityRestPrivate::FadeSeconds);
	}
	UE_LOG(LogTricityRest, Display, TEXT("[TricityRest] %s resting until %.2f"), *RestId, Hours);
}

void ATricityRestPoint::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Phase == EPhase::FadeOut || Phase == EPhase::Apply || Phase == EPhase::FadeIn)
	{
		TickRest(DeltaSeconds);
	}
}

void ATricityRestPoint::TickRest(float DeltaSeconds)
{
	using namespace TricityRestPrivate;
	UWorld* World = GetWorld();
	UTricityRestoreSubsystem* Restore = World ? World->GetSubsystem<UTricityRestoreSubsystem>() : nullptr;
	if (Phase == EPhase::FadeOut)
	{
		PhaseAlpha = FMath::Min(1.f, PhaseAlpha + DeltaSeconds / FadeSeconds);
		if (PhaseAlpha >= 1.f)
		{
			Phase = EPhase::Apply;
		}
		return;
	}
	if (Phase == EPhase::Apply)
	{
		if (UTricityEnvironmentSubsystem* Env = World ? World->GetSubsystem<UTricityEnvironmentSubsystem>() : nullptr)
		{
			Env->SetTimeOfDayWithDayNight(PendingHours);
		}
		FText Message;
		if (UTricitySaveSubsystem* Saves = UTricitySaveSubsystem::Get(World))
		{
			Saves->AutoSave(TEXT("rest"), Message);
		}
		TricityNotice::Show(LOCTEXT("Rested", "Rested"),
			FText::Format(LOCTEXT("RestedBody", "It's {0}."), FText::FromString(FString::Printf(TEXT("%02d:%02d"),
				int32(PendingHours) % 24, int32(FMath::Fmod(PendingHours, 1.f) * 60.f)))),
			TricityNotice::EKind::Success, 3.5f);
		Phase = EPhase::FadeIn;
		PhaseAlpha = 1.f;
		return;
	}
	if (Phase == EPhase::FadeIn)
	{
		PhaseAlpha = FMath::Max(0.f, PhaseAlpha - DeltaSeconds / FadeSeconds);
		if (PhaseAlpha <= 0.f)
		{
			if (Restore)
			{
				Restore->RemoveVeilHold(TEXT("rest"));
			}
			Phase = EPhase::Idle;
			Occupant.Reset();
		}
	}
}

#undef LOCTEXT_NAMESPACE
