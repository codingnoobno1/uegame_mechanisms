#include "TricityRestoreSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Styling/CoreStyle.h"
#include "TricityGameSave.h"
#include "TricitySaveLoadSettings.h"
#include "TricitySaveSubsystem.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "TricitySave"

namespace TricityRestorePrivate
{
	/** Above the HUD and prompts, below the start menu (1000) and the comic viewer. */
	constexpr int32 VeilZOrder = 950;
}

bool UTricityRestoreSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UTricityRestoreSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTricityRestoreSubsystem, STATGROUP_Tickables);
}

void UTricityRestoreSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	UGameInstance* GameInstance = InWorld.GetGameInstance();
	UTricitySaveSubsystem* Saves = GameInstance ? GameInstance->GetSubsystem<UTricitySaveSubsystem>() : nullptr;
	Payload = Saves ? Saves->TakePendingPayload(InWorld) : nullptr;
	if (!Payload)
	{
		return;
	}
	bHasNewGameRequest = Payload->IsNewGame() && Payload->GetNewGameRequest(NewGameRequest);
	bStartPending = true;   // providers register from their own OnWorldBeginPlay; start once they all have
	bFinished = false;
	RestoreSeconds = 0.0;
	ShowVeil(0.f);
	SetPlayerFrozen(true);
	UE_LOG(LogTricitySave, Display, TEXT("[TricityRestore] %s payload for %s (slot \"%s\", place \"%s\")"),
		Payload->IsNewGame() ? TEXT("new game") : TEXT("save"), *InWorld.GetMapName(), *Payload->Header.SlotName, *Payload->Header.PlaceName);
}

void UTricityRestoreSubsystem::Deinitialize()
{
	if (Scheduler.IsRunning())
	{
		FTricityRestoreContext Context;
		Context.World = GetWorld();
		Context.Save = Payload;
		Scheduler.Abort(Context);
	}
	SetPlayerFrozen(false);
	DestroyVeil();
	Super::Deinitialize();
}

void UTricityRestoreSubsystem::Tick(float DeltaTime)
{
	UpdateVeil(DeltaTime);
	if (IsRestoring() || VeilHolds.Num() > 0)
	{
		SetPlayerFrozen(true);
	}
	if (!Payload || bFinished)
	{
		return;
	}
	if (bStartPending)
	{
		bStartPending = false;
		BeginRestore();
	}
	RestoreSeconds += DeltaTime;

	FTricityRestoreContext Context;
	Context.World = GetWorld();
	Context.Save = Payload;
	Context.NewGame = bHasNewGameRequest ? &NewGameRequest : nullptr;
	const bool bWorkLeft = Scheduler.Tick(Context, FMath::Min(DeltaTime, 0.25f));
	FlushSchedulerLog();
	if (!bWorkLeft)
	{
		Finish();
	}
}

void UTricityRestoreSubsystem::BeginRestore()
{
	UTricitySaveSubsystem* Saves = UTricitySaveSubsystem::Get(this);
	const TArray<TSharedPtr<ITricitySaveProvider>> Providers = Saves ? Saves->GetProviders() : TArray<TSharedPtr<ITricitySaveProvider>>();
	Scheduler.Start(Providers, *Payload, GetDefault<UTricitySaveLoadSettings>()->RestorePhaseTimeoutSeconds);
	TArray<FString> Names;
	for (const FTricityRestoreScheduler::FEntry& Entry : Scheduler.GetEntries())
	{
		Names.Add(FString::Printf(TEXT("%s(%s%s)"), *Entry.Provider->GetSectionId().ToString(),
			FTricityRestoreScheduler::PhaseName(static_cast<int32>(Entry.Provider->GetRestorePhase())), Entry.Section.IsValid() ? TEXT("") : TEXT(", no section")));
	}
	UE_LOG(LogTricitySave, Display, TEXT("[TricityRestore] start: %s"), *FString::Join(Names, TEXT(" ")));
	FlushSchedulerLog();
}

void UTricityRestoreSubsystem::FlushSchedulerLog()
{
	const TArray<FString>& Lines = Scheduler.GetLog();
	for (; LoggedLines < Lines.Num(); ++LoggedLines)
	{
		UE_LOG(LogTricitySave, Display, TEXT("[TricityRestore] %s"), *Lines[LoggedLines]);
	}
}

void UTricityRestoreSubsystem::Finish()
{
	bFinished = true;
	const bool bOk = Scheduler.GetFailureCount() == 0;
	FlushSchedulerLog();
	UE_LOG(LogTricitySave, Display, TEXT("[TricityRestore] finished in %.1f s, %s"), RestoreSeconds,
		bOk ? TEXT("all providers done") : *FString::Printf(TEXT("%d provider(s) failed"), Scheduler.GetFailureCount()));
	if (VeilHolds.Num() == 0)
	{
		SetPlayerFrozen(false);
		VeilTarget = 0.f;
		VeilFadeSeconds = GetDefault<UTricitySaveLoadSettings>()->VeilFadeOutSeconds;
	}
	if (UTricitySaveSubsystem* Saves = UTricitySaveSubsystem::Get(this))
	{
		Saves->NotifyRestoreFinished(bOk, *Payload);
	}
	OnFinished.Broadcast(bOk, Payload);
}

void UTricityRestoreSubsystem::SetPlayerFrozen(bool bFreeze)
{
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	if (bFreeze)
	{
		if (!PC)
		{
			return;
		}
		if (!bPlayerFrozen)
		{
			PC->SetIgnoreMoveInput(true);
			PC->SetIgnoreLookInput(true);
			FrozenController = PC;
			bPlayerFrozen = true;
		}
		// the pawn changes during a restore (car at spawn, then the walker), so each new one is frozen as it appears;
		// pawns whose input someone else already disabled are left to their owner
		APawn* Pawn = PC->GetPawn();
		if (Pawn && Pawn->InputEnabled() && !FrozenPawns.Contains(Pawn))
		{
			Pawn->DisableInput(nullptr);
			FrozenPawns.Add(Pawn);
		}
		return;
	}
	if (!bPlayerFrozen)
	{
		return;
	}
	if (APlayerController* Frozen = FrozenController.Get())
	{
		Frozen->SetIgnoreMoveInput(false);
		Frozen->SetIgnoreLookInput(false);
	}
	for (const TWeakObjectPtr<APawn>& Weak : FrozenPawns)
	{
		if (APawn* Pawn = Weak.Get())
		{
			Pawn->EnableInput(nullptr);
		}
	}
	FrozenPawns.Reset();
	FrozenController.Reset();
	bPlayerFrozen = false;
}

// ------------------------------------------------------------------------------------------------ veil

void UTricityRestoreSubsystem::AddVeilHold(FName Reason, const FText& Status, float FadeInSeconds)
{
	VeilHolds.Add(Reason);
	if (!Status.IsEmpty())
	{
		HoldStatusText = Status;
	}
	ShowVeil(FadeInSeconds);
	SetPlayerFrozen(true);
}

void UTricityRestoreSubsystem::RemoveVeilHold(FName Reason)
{
	if (VeilHolds.Remove(Reason) == 0 || VeilHolds.Num() > 0)
	{
		return;
	}
	HoldStatusText = FText::GetEmpty();
	if (!IsRestoring())
	{
		SetPlayerFrozen(false);
		VeilTarget = 0.f;
		VeilFadeSeconds = GetDefault<UTricitySaveLoadSettings>()->VeilFadeOutSeconds;
	}
}

void UTricityRestoreSubsystem::ShowVeil(float FadeInSeconds)
{
	VeilTarget = 1.f;
	VeilFadeSeconds = FadeInSeconds;
	if (FadeInSeconds <= 0.f)
	{
		VeilOpacity = 1.f;
	}
	if (VeilWidget.IsValid() || !GEngine || !GEngine->GameViewport)
	{
		return;
	}
	if (FadeInSeconds > 0.f)
	{
		VeilOpacity = 0.f;
	}
	TWeakObjectPtr<UTricityRestoreSubsystem> WeakThis(this);
	VeilWidget = SNew(SBorder)
		.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
		.BorderBackgroundColor_Lambda([WeakThis]()
		{
			const UTricityRestoreSubsystem* Self = WeakThis.Get();
			return FSlateColor(FLinearColor(0.f, 0.f, 0.f, Self ? Self->VeilOpacity : 0.f));
		})
		.Padding(FMargin(0.f, 0.f, 64.f, 52.f))
		.HAlign(HAlign_Right)
		.VAlign(VAlign_Bottom)
		[
			SNew(STextBlock)
			.Font(FCoreStyle::GetDefaultFontStyle("Bold", 15))
			.ColorAndOpacity_Lambda([WeakThis]()
			{
				const UTricityRestoreSubsystem* Self = WeakThis.Get();
				const float A = Self ? FMath::Clamp((Self->VeilOpacity - 0.6f) / 0.4f, 0.f, 1.f) : 0.f;
				return FSlateColor(FLinearColor(0.93f, 0.89f, 0.80f, A));
			})
			.Text_Lambda([WeakThis]()
			{
				const UTricityRestoreSubsystem* Self = WeakThis.Get();
				return Self ? Self->GetVeilText() : FText::GetEmpty();
			})
		];
	GEngine->GameViewport->AddViewportWidgetContent(VeilWidget.ToSharedRef(), TricityRestorePrivate::VeilZOrder);
}

void UTricityRestoreSubsystem::DestroyVeil()
{
	if (VeilWidget.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(VeilWidget.ToSharedRef());
	}
	VeilWidget.Reset();
	VeilOpacity = 0.f;
	VeilTarget = 0.f;
}

void UTricityRestoreSubsystem::UpdateVeil(float DeltaTime)
{
	if (!VeilWidget.IsValid())
	{
		return;
	}
	const float Step = VeilFadeSeconds > 0.f ? FMath::Min(DeltaTime, 0.05f) / VeilFadeSeconds : 1.f;
	VeilOpacity = VeilTarget > VeilOpacity ? FMath::Min(VeilTarget, VeilOpacity + Step) : FMath::Max(VeilTarget, VeilOpacity - Step);
	if (VeilTarget <= 0.f && VeilOpacity <= 0.f)
	{
		DestroyVeil();
	}
}

FText UTricityRestoreSubsystem::GetVeilText() const
{
	FText Status = HoldStatusText;
	if (Status.IsEmpty())
	{
		Status = IsRestoring() ? Scheduler.GetStatusText() : LOCTEXT("VeilSettling", "Settling in");
	}
	const int32 Dots = static_cast<int32>(FPlatformTime::Seconds() * 2.5) % 4;
	return FText::Format(LOCTEXT("VeilFormat", "{0}{1}"), Status, FText::FromString(FString::ChrN(Dots, TEXT('.'))));
}

#undef LOCTEXT_NAMESPACE
