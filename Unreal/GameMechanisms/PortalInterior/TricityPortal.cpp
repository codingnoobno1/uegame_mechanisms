#include "TricityPortal.h"

#include "Camera/CameraTypes.h"
#include "Camera/PlayerCameraManager.h"
#include "ChaosVehicleMovementComponent.h"
#include "ChaosVehicleWheel.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WorldPartitionStreamingSourceComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/OverlapResult.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "TextureResource.h"
#include "GameFramework/Character.h"
#include "GameFramework/SpringArmComponent.h"
#include "Engine/StaticMeshActor.h"
#include "GameFramework/Controller.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PawnMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "SceneView.h"
#include "Styling/CoreStyle.h"
#include "TricityBuildingInterior.h"
#include "UObject/ConstructorHelpers.h"
#include "UnrealClient.h"
#include "WheeledVehiclePawn.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

DEFINE_LOG_CATEGORY_STATIC(LogTricityPortal, Log, All);
DEFINE_LOG_CATEGORY_STATIC(LogTricityPortalTest, Log, All);

static TAutoConsoleVariable<int32> CVarPortalDisableAllWindows(
	TEXT("tricity.Portal.DisableAllWindows"), 0,
	TEXT("1 disables all ATricityPortalWindow captures and releases their exterior streaming requests (0-window benchmark)."));

static TAutoConsoleVariable<int32> CVarPortalEnableBenchmarkWindows(
	TEXT("tricity.Portal.EnableBenchmarkWindows"), 0,
	TEXT("1 enables bBenchmarkOnly portal windows (WIN_002..WIN_004) for multi-window scaling benchmarks."));

static TAutoConsoleVariable<float> CVarPortalUpdateHzOverride(
	TEXT("tricity.Portal.UpdateHzOverride"), 0.f,
	TEXT("If > 0, overrides ATricityPortalWindow UpdateHz across all windows."));

static TAutoConsoleVariable<float> CVarPortalResolutionScaleOverride(
	TEXT("tricity.Portal.ResolutionScaleOverride"), 0.f,
	TEXT("If > 0, overrides ATricityPortalWindow ResolutionScale across all windows."));

static TAutoConsoleVariable<int32> CVarPortalCaptureSourceMode(
	TEXT("tricity.Portal.CaptureSourceMode"), 0,
	TEXT("0 = SCS_FinalColorHDR + EyeAdaptationInverse (linear HDR, single ACES tonemap, default); 1 = SCS_SceneColorHDR raw linear."));

static TAutoConsoleVariable<int32> CVarPortalDebugHud(
	TEXT("tricity.Portal.DebugHud"), 0,
	TEXT("1 displays compact live G1 portal state HUD overlay (interior state, occupancy, exterior streaming, live vehicle)."));

// ------------------------------------------------------------------------------------------------ portal subsystem (O(1) registry + lifecycle cleanup)

void UTricityPortalSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	LogoutDelegateHandle = FGameModeEvents::OnGameModeLogoutEvent().AddUObject(this, &UTricityPortalSubsystem::OnGameModeLogout);
}

void UTricityPortalSubsystem::Deinitialize()
{
	if (DebugHudWidget.IsValid())
	{
		if (UWorld* World = GetWorld())
		{
			if (UGameViewportClient* VC = World->GetGameViewport())
			{
				VC->RemoveViewportWidgetContent(DebugHudWidget.ToSharedRef());
			}
		}
		DebugHudWidget.Reset();
	}
	if (LogoutDelegateHandle.IsValid())
	{
		FGameModeEvents::OnGameModeLogoutEvent().Remove(LogoutDelegateHandle);
		LogoutDelegateHandle.Reset();
	}

	const int32 Remaining = ActiveOccupants.Num();
	for (int32 i = ActiveOccupants.Num() - 1; i >= 0; --i)
	{
		ReleaseRecordAt(i, TEXT("world_deinitialize"));
	}
	ActiveOccupants.Reset();

	for (auto& Pair : ExteriorSources)
	{
		if (ATricityExteriorStreamingSource* Src = Pair.Value.Get())
		{
			Src->ClearAllRetainRequests(TEXT("subsystem_deinitialize"));
		}
	}

	UE_LOG(LogTricityPortal, Display,
		TEXT("[TricityPortal] subsystem deinitialized: released=%d occupants, disconnect_cleanups=%d, endplay_cleanups=%d, registry_lookups=%lld, hits=%lld, world_fallbacks=%lld, avg_lookup_us=%.3f"),
		Remaining, DisconnectCleanupCount, EndPlayCleanupCount, RegistryLookupCount, RegistryHitCount, WorldFallbackCount, GetAverageLookupMicroseconds());

	ExteriorSources.Reset();
	Interiors.Reset();
	Entrances.Reset();
	Windows.Reset();
	TrafficDrivers.Reset();
	Super::Deinitialize();
}

void UTricityPortalSubsystem::RegisterExteriorSource(ATricityExteriorStreamingSource* SourceActor)
{
	if (SourceActor && !SourceActor->BuildingId.IsEmpty())
	{
		ExteriorSources.Add(SourceActor->BuildingId, SourceActor);
		EnsureDebugHudWidget();
	}
}

void UTricityPortalSubsystem::EnsureDebugHudWidget()
{
	if (DebugHudWidget.IsValid())
	{
		return;
	}
	UWorld* World = GetWorld();
	UGameViewportClient* VC = World ? World->GetGameViewport() : nullptr;
	if (!VC)
	{
		return;
	}
	TWeakObjectPtr<UTricityPortalSubsystem> Weak(this);
	DebugHudWidget = SNew(SBox)
		.HAlign(HAlign_Left)
		.VAlign(VAlign_Top)
		.Padding(FMargin(18.f, 18.f, 0.f, 0.f))
		.Visibility_Lambda([Weak]()
		{
			return (Weak.IsValid() && CVarPortalDebugHud.GetValueOnGameThread() != 0)
				? EVisibility::HitTestInvisible
				: EVisibility::Collapsed;
		})
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
			.BorderBackgroundColor(FLinearColor(0.03f, 0.05f, 0.08f, 0.72f))
			.Padding(FMargin(12.f, 8.f))
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Mono", 11))
				.ColorAndOpacity(FLinearColor(0.92f, 0.96f, 1.0f, 1.0f))
				.Text_Lambda([Weak]() { return Weak.IsValid() ? Weak->GetDebugHudText() : FText::GetEmpty(); })
			]
		];
	VC->AddViewportWidgetContent(DebugHudWidget.ToSharedRef(), 45);
}

FText UTricityPortalSubsystem::GetDebugHudText() const
{
	FString Out = TEXT("G1 PORTAL ENGINE RUNTIME");
	TArray<ATricityBuildingInterior*> Ints;
	GetAllInteriors(Ints);
	if (Ints.Num() > 0 && Ints[0])
	{
		const ATricityBuildingInterior* I = Ints[0];
		Out += FString::Printf(TEXT("\nInterior %s : %s | AuthOcc=%d | Dist=%.0fm | Loads=%d Unloads=%d"),
			*I->BuildingId, ATricityBuildingInterior::GetStateName(I->GetState()),
			I->GetAuthoritativeOccupantCount(), FMath::Max(0.f, I->GetLastCameraDistance() / 100.f),
			I->GetLoadCount(), I->GetUnloadCount());
	}
	TArray<ATricityExteriorStreamingSource*> Srcs;
	GetAllExteriorSources(Srcs);
	if (Srcs.Num() > 0 && Srcs[0])
	{
		const ATricityExteriorStreamingSource* S = Srcs[0];
		const FString ReqStr = FString::Join(S->GetActiveRequestNames(), TEXT(", "));
		Out += FString::Printf(TEXT("\nExterior Stream : %s (%d reqs%s%s)"),
			S->IsRetaining() ? TEXT("ACTIVE") : TEXT("RELEASED"),
			S->GetActiveRequestCount(),
			ReqStr.IsEmpty() ? TEXT("") : TEXT(": "),
			*ReqStr);
	}
	TArray<ATricityPortalWindow*> Wins;
	GetAllWindows(Wins);
	int32 ActiveWins = 0;
	FString WinDetail;
	for (const ATricityPortalWindow* W : Wins)
	{
		if (W && W->IsCaptureActive())
		{
			++ActiveWins;
			if (WinDetail.IsEmpty())
			{
				WinDetail = FString::Printf(TEXT(" | %s %dx%d %.2fms"), *W->WindowId, W->GetCaptureSize().X, W->GetCaptureSize().Y, W->GetLastCaptureCpuMs());
			}
		}
	}
	Out += FString::Printf(TEXT("\nMapped Windows  : %d active%s | Registry lookups=%lld (0 scans)"),
		ActiveWins, *WinDetail, RegistryLookupCount);
	if (const ATricityPersistentTrafficDriver* TD = GetPrimaryTrafficDriver())
	{
		Out += FString::Printf(TEXT("\nLive Traffic Car: SportsCar_Pawn %.1f km/h | Wheels=%d/4 | Dist=%.0fm"),
			TD->GetCurrentSpeedKph(), TD->GetWheelsInContact(), TD->GetTotalDistanceMovedMeters());
	}
	if (const UWorld* World = GetWorld())
	{
		if (const APlayerController* PC = World->GetFirstPlayerController())
		{
			if (const APawn* P = PC->GetPawn())
			{
				const FVector L = P->GetActorLocation();
				const ACharacter* Ch = Cast<ACharacter>(P);
				Out += FString::Printf(TEXT("\nPlayer Pos (m)  : X=%.1f Y=%.1f Z=%.2f%s"),
					L.X / 100.f, L.Y / 100.f, L.Z / 100.f, (Ch && Ch->bIsCrouched) ? TEXT(" [CROUCHED]") : TEXT(""));
			}
		}
	}
	return FText::FromString(Out);
}

void UTricityPortalSubsystem::UnregisterExteriorSource(ATricityExteriorStreamingSource* SourceActor)
{
	if (SourceActor && !SourceActor->BuildingId.IsEmpty())
	{
		if (const TWeakObjectPtr<ATricityExteriorStreamingSource>* Existing = ExteriorSources.Find(SourceActor->BuildingId))
		{
			if (!Existing->IsValid() || Existing->Get() == SourceActor)
			{
				ExteriorSources.Remove(SourceActor->BuildingId);
			}
		}
	}
}

void UTricityPortalSubsystem::RegisterInterior(ATricityBuildingInterior* InteriorActor)
{
	if (InteriorActor && !InteriorActor->BuildingId.IsEmpty())
	{
		Interiors.Add(InteriorActor->BuildingId, InteriorActor);
	}
}

void UTricityPortalSubsystem::UnregisterInterior(ATricityBuildingInterior* InteriorActor)
{
	if (InteriorActor && !InteriorActor->BuildingId.IsEmpty())
	{
		if (const TWeakObjectPtr<ATricityBuildingInterior>* Existing = Interiors.Find(InteriorActor->BuildingId))
		{
			if (!Existing->IsValid() || Existing->Get() == InteriorActor)
			{
				Interiors.Remove(InteriorActor->BuildingId);
			}
		}
	}
}

void UTricityPortalSubsystem::RegisterEntrance(ATricityPortalEntrance* EntranceActor)
{
	if (EntranceActor && !EntranceActor->EntranceId.IsEmpty())
	{
		Entrances.Add(EntranceActor->EntranceId, EntranceActor);
	}
}

void UTricityPortalSubsystem::UnregisterEntrance(ATricityPortalEntrance* EntranceActor)
{
	if (EntranceActor && !EntranceActor->EntranceId.IsEmpty())
	{
		if (const TWeakObjectPtr<ATricityPortalEntrance>* Existing = Entrances.Find(EntranceActor->EntranceId))
		{
			if (!Existing->IsValid() || Existing->Get() == EntranceActor)
			{
				Entrances.Remove(EntranceActor->EntranceId);
			}
		}
	}
}

void UTricityPortalSubsystem::RegisterWindow(ATricityPortalWindow* WindowActor)
{
	if (WindowActor && !WindowActor->BuildingId.IsEmpty())
	{
		TArray<TWeakObjectPtr<ATricityPortalWindow>>& List = Windows.FindOrAdd(WindowActor->BuildingId);
		List.AddUnique(WindowActor);
	}
}

void UTricityPortalSubsystem::UnregisterWindow(ATricityPortalWindow* WindowActor)
{
	if (WindowActor && !WindowActor->BuildingId.IsEmpty())
	{
		if (TArray<TWeakObjectPtr<ATricityPortalWindow>>* List = Windows.Find(WindowActor->BuildingId))
		{
			List->RemoveAll([WindowActor](const TWeakObjectPtr<ATricityPortalWindow>& W) { return !W.IsValid() || W.Get() == WindowActor; });
			if (List->Num() == 0)
			{
				Windows.Remove(WindowActor->BuildingId);
			}
		}
	}
}

void UTricityPortalSubsystem::RegisterTrafficDriver(ATricityPersistentTrafficDriver* DriverActor)
{
	if (DriverActor)
	{
		TrafficDrivers.AddUnique(DriverActor);
	}
}

void UTricityPortalSubsystem::UnregisterTrafficDriver(ATricityPersistentTrafficDriver* DriverActor)
{
	TrafficDrivers.RemoveAll([DriverActor](const TWeakObjectPtr<ATricityPersistentTrafficDriver>& D) { return !D.IsValid() || D.Get() == DriverActor; });
}

ATricityExteriorStreamingSource* UTricityPortalSubsystem::FindExteriorSource(const FString& BuildingId) const
{
	const double T0 = FPlatformTime::Seconds();
	++RegistryLookupCount;
	ATricityExteriorStreamingSource* Out = nullptr;
	if (const TWeakObjectPtr<ATricityExteriorStreamingSource>* Found = ExteriorSources.Find(BuildingId))
	{
		Out = Found->Get();
		if (Out) { ++RegistryHitCount; }
	}
	RegistryLookupTotalUs += (FPlatformTime::Seconds() - T0) * 1e6;
	return Out;
}

ATricityBuildingInterior* UTricityPortalSubsystem::FindInterior(const FString& BuildingId) const
{
	const double T0 = FPlatformTime::Seconds();
	++RegistryLookupCount;
	ATricityBuildingInterior* Out = nullptr;
	if (const TWeakObjectPtr<ATricityBuildingInterior>* Found = Interiors.Find(BuildingId))
	{
		Out = Found->Get();
		if (Out) { ++RegistryHitCount; }
	}
	RegistryLookupTotalUs += (FPlatformTime::Seconds() - T0) * 1e6;
	return Out;
}

ATricityPortalEntrance* UTricityPortalSubsystem::FindEntrance(const FString& EntranceId) const
{
	const double T0 = FPlatformTime::Seconds();
	++RegistryLookupCount;
	ATricityPortalEntrance* Out = nullptr;
	if (const TWeakObjectPtr<ATricityPortalEntrance>* Found = Entrances.Find(EntranceId))
	{
		Out = Found->Get();
		if (Out) { ++RegistryHitCount; }
	}
	RegistryLookupTotalUs += (FPlatformTime::Seconds() - T0) * 1e6;
	return Out;
}

void UTricityPortalSubsystem::GetWindowsForBuilding(const FString& BuildingId, TArray<ATricityPortalWindow*>& OutWindows) const
{
	OutWindows.Reset();
	if (const TArray<TWeakObjectPtr<ATricityPortalWindow>>* List = Windows.Find(BuildingId))
	{
		for (const TWeakObjectPtr<ATricityPortalWindow>& W : *List)
		{
			if (ATricityPortalWindow* Win = W.Get())
			{
				OutWindows.Add(Win);
			}
		}
	}
}

void UTricityPortalSubsystem::GetAllEntrances(TArray<ATricityPortalEntrance*>& OutEntrances) const
{
	OutEntrances.Reset();
	for (const auto& P : Entrances)
	{
		if (ATricityPortalEntrance* E = P.Value.Get()) { OutEntrances.Add(E); }
	}
}

void UTricityPortalSubsystem::GetAllWindows(TArray<ATricityPortalWindow*>& OutWindows) const
{
	OutWindows.Reset();
	for (const auto& P : Windows)
	{
		for (const TWeakObjectPtr<ATricityPortalWindow>& W : P.Value)
		{
			if (ATricityPortalWindow* Win = W.Get()) { OutWindows.Add(Win); }
		}
	}
}

void UTricityPortalSubsystem::GetAllExteriorSources(TArray<ATricityExteriorStreamingSource*>& OutSources) const
{
	OutSources.Reset();
	for (const auto& P : ExteriorSources)
	{
		if (ATricityExteriorStreamingSource* S = P.Value.Get()) { OutSources.Add(S); }
	}
}

void UTricityPortalSubsystem::GetAllInteriors(TArray<ATricityBuildingInterior*>& OutInteriors) const
{
	OutInteriors.Reset();
	for (const auto& P : Interiors)
	{
		if (ATricityBuildingInterior* I = P.Value.Get()) { OutInteriors.Add(I); }
	}
}

ATricityPersistentTrafficDriver* UTricityPortalSubsystem::GetPrimaryTrafficDriver() const
{
	for (const TWeakObjectPtr<ATricityPersistentTrafficDriver>& D : TrafficDrivers)
	{
		if (ATricityPersistentTrafficDriver* Driver = D.Get())
		{
			return Driver;
		}
	}
	return nullptr;
}

bool UTricityPortalSubsystem::HasAnyRegisteredPortalActors() const
{
	return ExteriorSources.Num() > 0 || Entrances.Num() > 0 || Windows.Num() > 0;
}

void UTricityPortalSubsystem::RegisterInteriorOccupant(const FString& BuildingId, APawn* Pawn, FName RetainRequestId)
{
	if (!IsValid(Pawn) || BuildingId.IsEmpty())
	{
		return;
	}
	CleanupStaleOccupants(TEXT("pre_register"));

	// Avoid duplicate records for the same (BuildingId, Pawn)
	for (FTricityPortalOccupantRecord& Rec : ActiveOccupants)
	{
		if (Rec.BuildingId == BuildingId && Rec.Pawn.Get() == Pawn)
		{
			Rec.Controller = Pawn->GetController();
			Rec.RetainRequestId = RetainRequestId;
			if (ATricityBuildingInterior* Interior = FindInterior(BuildingId)) { Interior->RegisterAuthoritativeOccupant(Pawn); }
			if (ATricityExteriorStreamingSource* Src = FindExteriorSource(BuildingId)) { Src->SetRetain(RetainRequestId, true); }
			return;
		}
	}

	FTricityPortalOccupantRecord Rec;
	Rec.BuildingId = BuildingId;
	Rec.Pawn = Pawn;
	Rec.Controller = Pawn->GetController();
	Rec.RetainRequestId = RetainRequestId;
	Rec.EnteredAtSeconds = FPlatformTime::Seconds();
	ActiveOccupants.Add(Rec);

	Pawn->OnDestroyed.AddUniqueDynamic(this, &UTricityPortalSubsystem::OnTrackedActorDestroyed);
	if (AController* C = Pawn->GetController())
	{
		C->OnDestroyed.AddUniqueDynamic(this, &UTricityPortalSubsystem::OnTrackedActorDestroyed);
	}

	if (ATricityBuildingInterior* Interior = FindInterior(BuildingId))
	{
		Interior->RegisterAuthoritativeOccupant(Pawn);
	}
	if (ATricityExteriorStreamingSource* Src = FindExteriorSource(BuildingId))
	{
		Src->SetRetain(RetainRequestId, true);
	}
}

void UTricityPortalSubsystem::ReleaseRecordAt(int32 Index, const TCHAR* Reason)
{
	if (!ActiveOccupants.IsValidIndex(Index))
	{
		return;
	}
	const FTricityPortalOccupantRecord Rec = ActiveOccupants[Index];
	ActiveOccupants.RemoveAt(Index);

	APawn* Pawn = Rec.Pawn.Get();
	if (ATricityBuildingInterior* Interior = FindInterior(Rec.BuildingId))
	{
		Interior->UnregisterAuthoritativeOccupant(Pawn);
	}
	if (ATricityExteriorStreamingSource* Src = FindExteriorSource(Rec.BuildingId))
	{
		if (!Rec.RetainRequestId.IsNone())
		{
			Src->SetRetain(Rec.RetainRequestId, false);
		}
		// Also release any exit-probe request that may have been raised for this pawn
		if (Pawn)
		{
			Src->SetRetain(*FString::Printf(TEXT("exit_probe_%s"), *Pawn->GetName()), false);
		}
	}
	UE_LOG(LogTricityPortal, Display, TEXT("[TricityPortal] released occupant %s from %s (req=%s, reason=%s, remaining=%d)"),
		Pawn ? *Pawn->GetName() : TEXT("<destroyed>"), *Rec.BuildingId, *Rec.RetainRequestId.ToString(), Reason, ActiveOccupants.Num());
}

void UTricityPortalSubsystem::ReleaseInteriorOccupant(const FString& BuildingId, APawn* Pawn, const TCHAR* Reason)
{
	for (int32 i = ActiveOccupants.Num() - 1; i >= 0; --i)
	{
		const FTricityPortalOccupantRecord& Rec = ActiveOccupants[i];
		if ((BuildingId.IsEmpty() || Rec.BuildingId == BuildingId) && Rec.Pawn.Get() == Pawn)
		{
			ReleaseRecordAt(i, Reason);
		}
	}
}

void UTricityPortalSubsystem::ReleaseAllOccupantsForController(AController* Controller, const TCHAR* Reason)
{
	if (!Controller)
	{
		return;
	}
	APawn* ControlledPawn = Controller->GetPawn();
	int32 Released = 0;
	for (int32 i = ActiveOccupants.Num() - 1; i >= 0; --i)
	{
		const FTricityPortalOccupantRecord& Rec = ActiveOccupants[i];
		if (Rec.Controller.Get() == Controller || (ControlledPawn && Rec.Pawn.Get() == ControlledPawn))
		{
			ReleaseRecordAt(i, Reason);
			++Released;
		}
	}
	if (Released > 0)
	{
		DisconnectCleanupCount += Released;
	}
}

int32 UTricityPortalSubsystem::CleanupStaleOccupants(const TCHAR* Reason)
{
	int32 Cleaned = 0;
	for (int32 i = ActiveOccupants.Num() - 1; i >= 0; --i)
	{
		const FTricityPortalOccupantRecord& Rec = ActiveOccupants[i];
		const APawn* P = Rec.Pawn.Get();
		const bool bPawnGone = !IsValid(P) || P->IsActorBeingDestroyed();
		const bool bControllerGone = Rec.Controller.IsExplicitlyNull() ? false : (!Rec.Controller.IsValid() || Rec.Controller->IsActorBeingDestroyed());
		if (bPawnGone || bControllerGone)
		{
			ReleaseRecordAt(i, Reason);
			++Cleaned;
			++DisconnectCleanupCount;
		}
	}
	return Cleaned;
}

int32 UTricityPortalSubsystem::GetActiveOccupantCount(const FString& BuildingId) const
{
	int32 Count = 0;
	for (const FTricityPortalOccupantRecord& Rec : ActiveOccupants)
	{
		if ((BuildingId.IsEmpty() || Rec.BuildingId == BuildingId) && Rec.Pawn.IsValid())
		{
			++Count;
		}
	}
	return Count;
}

void UTricityPortalSubsystem::OnGameModeLogout(AGameModeBase* GameMode, AController* Exiting)
{
	if (!GameMode || GameMode->GetWorld() != GetWorld() || !Exiting)
	{
		return;
	}
	ReleaseAllOccupantsForController(Exiting, TEXT("player_logout"));
}

void UTricityPortalSubsystem::OnTrackedActorDestroyed(AActor* DestroyedActor)
{
	if (!DestroyedActor)
	{
		return;
	}
	int32 Released = 0;
	for (int32 i = ActiveOccupants.Num() - 1; i >= 0; --i)
	{
		const FTricityPortalOccupantRecord& Rec = ActiveOccupants[i];
		if (Rec.Pawn.Get() == DestroyedActor || Rec.Controller.Get() == DestroyedActor)
		{
			ReleaseRecordAt(i, TEXT("actor_destroyed"));
			++Released;
		}
	}
	if (Released > 0)
	{
		DisconnectCleanupCount += Released;
	}
}

int32 UTricityPortalSubsystem::SimulatePlayerDisconnectCleanup(APawn* Pawn)
{
	if (!Pawn)
	{
		return 0;
	}
	const int32 Before = DisconnectCleanupCount;
	if (AController* C = Pawn->GetController())
	{
		ReleaseAllOccupantsForController(C, TEXT("simulated_player_disconnect"));
	}
	else
	{
		const int32 Prev = ActiveOccupants.Num();
		ReleaseInteriorOccupant(FString(), Pawn, TEXT("simulated_player_disconnect"));
		DisconnectCleanupCount += FMath::Max(0, Prev - ActiveOccupants.Num());
	}
	// Also ensure any active portal windows release exterior streaming retention if simulating player disconnect
	TArray<ATricityPortalWindow*> AllWins;
	GetAllWindows(AllWins);
	for (ATricityPortalWindow* W : AllWins)
	{
		if (W)
		{
			if (ATricityExteriorStreamingSource* Src = FindExteriorSource(W->BuildingId))
			{
				Src->SetRetain(*FString::Printf(TEXT("window_%s"), *W->WindowId), false);
			}
		}
	}
	return DisconnectCleanupCount - Before;
}

// ------------------------------------------------------------------------------------------------ exterior streaming source

ATricityExteriorStreamingSource::ATricityExteriorStreamingSource()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Source = CreateDefaultSubobject<UWorldPartitionStreamingSourceComponent>(TEXT("Source"));
	Source->DisableStreamingSource();      // enabled only while a window / occupant / exit needs the exterior cells
	PrimaryActorTick.bCanEverTick = false;
}

void ATricityExteriorStreamingSource::BeginPlay()
{
	Super::BeginPlay();
	if (UWorld* World = GetWorld())
	{
		if (UTricityPortalSubsystem* Sub = World->GetSubsystem<UTricityPortalSubsystem>())
		{
			Sub->RegisterExteriorSource(this);
		}
	}
}

void ATricityExteriorStreamingSource::EndPlay(const EEndPlayReason::Type Reason)
{
	ClearAllRetainRequests(TEXT("EndPlay"));
	if (UWorld* World = GetWorld())
	{
		if (UTricityPortalSubsystem* Sub = World->GetSubsystem<UTricityPortalSubsystem>())
		{
			Sub->NoteEndPlayCleanup();
			Sub->UnregisterExteriorSource(this);
		}
	}
	Super::EndPlay(Reason);
}

void ATricityExteriorStreamingSource::SetRetain(FName RequestId, bool bRetain)
{
	if (RequestId.IsNone())
	{
		return;
	}
	const bool bWas = Requests.Num() > 0;
	if (bRetain)
	{
		Requests.Add(RequestId);
	}
	else
	{
		Requests.Remove(RequestId);
	}
	const bool bNow = Requests.Num() > 0;
	if (bNow != bWas)
	{
		if (Source)
		{
			if (bNow) { Source->EnableStreamingSource(); ++EnableCount; }
			else { Source->DisableStreamingSource(); ++DisableCount; }
		}
		UE_LOG(LogTricityPortal, Display, TEXT("[TricityPortal] exterior streaming source %s %s (%d requests, trigger=%s)"),
			*BuildingId, bNow ? TEXT("ENABLED") : TEXT("disabled"), Requests.Num(), *RequestId.ToString());
	}
}

void ATricityExteriorStreamingSource::ClearAllRetainRequests(const FString& Reason)
{
	const int32 Had = Requests.Num();
	Requests.Reset();
	if (Source && Source->IsStreamingSourceEnabled())
	{
		Source->DisableStreamingSource();
		++DisableCount;
	}
	if (Had > 0)
	{
		UE_LOG(LogTricityPortal, Display, TEXT("[TricityPortal] exterior streaming source %s cleared %d requests (reason=%s)"),
			*BuildingId, Had, *Reason);
	}
}

bool ATricityExteriorStreamingSource::IsRetaining() const
{
	return Requests.Num() > 0;
}

bool ATricityExteriorStreamingSource::IsStreamingSourceEnabled() const
{
	return Source && Source->IsStreamingSourceEnabled();
}

bool ATricityExteriorStreamingSource::IsExteriorStreamingCompleted() const
{
	if (!Source)
	{
		return false;
	}
	const UWorld* World = GetWorld();
	if (!World)
	{
		return false;
	}
	// In non-WP maps all exterior actors are always loaded.
	if (!World->GetWorldPartition())
	{
		return true;
	}
	// In WP maps, a disabled streaming source is NEVER proof that remote exterior cells are loaded!
	return Source->IsStreamingSourceEnabled() && Source->IsStreamingCompleted();
}

bool ATricityExteriorStreamingSource::ValidateExteriorExitReadiness(
	const FVector& ExitLocation,
	float CapsuleRadius,
	float CapsuleHalfHeight,
	const AActor* IgnoreActor,
	FString& OutReason) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		OutReason = TEXT("no_world");
		return false;
	}
	// 1) Independent World Partition streaming completion check
	if (World->GetWorldPartition())
	{
		if (!Source || !Source->IsStreamingSourceEnabled())
		{
			OutReason = TEXT("exterior_source_not_enabled");
			return false;
		}
		if (!Source->IsStreamingCompleted())
		{
			OutReason = TEXT("exterior_wp_streaming_incomplete");
			return false;
		}
	}
	// 2) Independent exterior floor collision & physics state check
	FCollisionQueryParams Q(SCENE_QUERY_STAT(TricityExteriorExitFloor), false, IgnoreActor);
	Q.AddIgnoredActor(this);
	FHitResult FloorHit;
	const FVector TraceStart = ExitLocation + FVector(0.f, 0.f, FMath::Max(80.f, CapsuleHalfHeight));
	const FVector TraceEnd = ExitLocation - FVector(0.f, 0.f, CapsuleHalfHeight + 280.f);
	if (!World->LineTraceSingleByChannel(FloorHit, TraceStart, TraceEnd, ECC_Visibility, Q))
	{
		OutReason = TEXT("exterior_floor_missing");
		return false;
	}
	if (FloorHit.ImpactNormal.Z < 0.7f)
	{
		OutReason = TEXT("exterior_floor_not_walkable");
		return false;
	}
	const UPrimitiveComponent* FloorComp = FloorHit.GetComponent();
	if (!FloorComp || !FloorComp->IsCollisionEnabled() || !FloorComp->IsPhysicsStateCreated())
	{
		OutReason = TEXT("exterior_floor_physics_not_ready");
		return false;
	}
	// 3) Verify nearby exterior static geometry has initialized physics state
	TArray<FOverlapResult> Overlaps;
	FCollisionObjectQueryParams ObjParams;
	ObjParams.AddObjectTypesToQuery(ECC_WorldStatic);
	if (World->OverlapMultiByObjectType(Overlaps, ExitLocation, FQuat::Identity, ObjParams, FCollisionShape::MakeSphere(350.f), Q))
	{
		for (const FOverlapResult& Ov : Overlaps)
		{
			const UPrimitiveComponent* Comp = Ov.GetComponent();
			if (Comp && Comp->IsRegistered() && Comp->IsCollisionEnabled() && !Comp->IsPhysicsStateCreated())
			{
				OutReason = TEXT("exterior_nearby_physics_not_ready");
				return false;
			}
		}
	}
	OutReason = TEXT("ready");
	return true;
}

TArray<FString> ATricityExteriorStreamingSource::GetActiveRequestNames() const
{
	TArray<FString> Out;
	Out.Reserve(Requests.Num());
	for (const FName& Req : Requests)
	{
		Out.Add(Req.ToString());
	}
	Out.Sort();
	return Out;
}

ATricityExteriorStreamingSource* ATricityExteriorStreamingSource::FindForBuilding(UWorld* World, const FString& InBuildingId)
{
	if (!World || InBuildingId.IsEmpty())
	{
		return nullptr;
	}
	if (UTricityPortalSubsystem* Sub = World->GetSubsystem<UTricityPortalSubsystem>())
	{
		if (ATricityExteriorStreamingSource* Found = Sub->FindExteriorSource(InBuildingId))
		{
			return Found;
		}
	}
	return nullptr;
}

// ------------------------------------------------------------------------------------------------ live mapped window

ATricityPortalWindow::ATricityPortalWindow()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Surface = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Surface"));
	Surface->SetupAttachment(RootComponent);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Plane(TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (Plane.Succeeded()) { Surface->SetStaticMesh(Plane.Object); }
	Surface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Surface->SetCastShadow(false);
	Surface->bReceivesDecals = false;

	Capture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("Capture"));
	Capture->SetupAttachment(RootComponent);
	Capture->SetUsingAbsoluteLocation(true);
	Capture->SetUsingAbsoluteRotation(true);
	Capture->bCaptureEveryFrame = false;        // captured manually at an adaptive rate only when visible
	Capture->bCaptureOnMovement = false;
	Capture->bAlwaysPersistRenderingState = true; // keeps VSM cache & eye adaptation warm with zero flicker/warning
	Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorHDR; // linear HDR before tone curve -> single ACES tonemap in main view
	Capture->bEnableClipPlane = true;
	Capture->PostProcessBlendWeight = 1.0f;

	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork; // strictly after PlayerController::UpdateCameraManager (LevelTick.cpp:1599)
}

FName ATricityPortalWindow::GetRetainRequestId() const
{
	return FName(*FString::Printf(TEXT("window_%s"), *WindowId));
}

FString ATricityPortalWindow::GetCaptureSourceName() const
{
	if (!Capture) { return TEXT("None"); }
	switch (Capture->CaptureSource)
	{
	case ESceneCaptureSource::SCS_FinalColorHDR: return TEXT("SCS_FinalColorHDR");
	case ESceneCaptureSource::SCS_SceneColorHDR: return TEXT("SCS_SceneColorHDR");
	case ESceneCaptureSource::SCS_FinalToneCurveHDR: return TEXT("SCS_FinalToneCurveHDR");
	case ESceneCaptureSource::SCS_FinalColorLDR: return TEXT("SCS_FinalColorLDR");
	default: return TEXT("Other");
	}
}

void ATricityPortalWindow::ConfigureCapturePostProcess(int32 Mode)
{
	if (!Capture || AppliedCaptureMode == Mode)
	{
		return;
	}
	AppliedCaptureMode = Mode;
	if (Mode == 1)
	{
		Capture->CaptureSource = ESceneCaptureSource::SCS_SceneColorHDR;
		Capture->ShowFlags.SetPostProcessing(false);
	}
	else
	{
		Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorHDR;
		Capture->ShowFlags.SetPostProcessing(true);
		Capture->ShowFlags.SetBloom(false);
		Capture->ShowFlags.SetMotionBlur(false);
		Capture->ShowFlags.SetVignette(false);
		Capture->ShowFlags.SetGrain(false);
		Capture->ShowFlags.SetLensFlares(false);
		Capture->ShowFlags.SetAntiAliasing(false); // temporal jitter is disabled with clip plane anyway
		Capture->PostProcessBlendWeight = 1.0f;
		FPostProcessSettings& PP = Capture->PostProcessSettings;
		PP.bOverride_AutoExposureMethod = true;
		PP.AutoExposureMethod = EAutoExposureMethod::AEM_Histogram;
		PP.bOverride_AutoExposureSpeedUp = true;
		PP.AutoExposureSpeedUp = 20.f;
		PP.bOverride_AutoExposureSpeedDown = true;
		PP.AutoExposureSpeedDown = 20.f;
		PP.bOverride_BloomIntensity = true;
		PP.BloomIntensity = 0.f;
		PP.bOverride_VignetteIntensity = true;
		PP.VignetteIntensity = 0.f;
		PP.bOverride_MotionBlurAmount = true;
		PP.MotionBlurAmount = 0.f;
	}
	if (Mid)
	{
		// When using SCS_FinalColorHDR (exposed linear HDR, no tone curve), divide out the interior room's main-camera EyeAdaptation
		// so the main camera's ACES filmic tonemapper runs ONCE without blowing out or darkening the exterior view.
		Mid->SetScalarParameterValue(TEXT("EyeAdaptationInverseAlpha"), Mode == 1 ? 0.f : 1.f);
		Mid->SetScalarParameterValue(TEXT("ExposureScale"), 1.f);
	}
}

void ATricityPortalWindow::TryHideExteriorBuildingActor()
{
	if (bBalconyBackdrop || bExteriorActorResolved || !Capture)
	{
		return;
	}
	UWorld* World = GetWorld();
	UTricityPortalSubsystem* Sub = World ? World->GetSubsystem<UTricityPortalSubsystem>() : nullptr;
	ATricityExteriorStreamingSource* Src = Sub ? Sub->FindExteriorSource(BuildingId) : nullptr;
	if (Src)
	{
		if (AActor* ExtActor = Src->ExteriorBuildingActor.Get())
		{
			Capture->HiddenActors.AddUnique(ExtActor);
			bExteriorActorResolved = true;
			UE_LOG(LogTricityPortal, Display, TEXT("[TricityPortal] window %s added exterior shell %s to HiddenActors via O(1) registry (defense-in-depth with clip plane)"),
				*WindowId, *ExtActor->GetActorNameOrLabel());
		}
	}
	// Fallback (merged from the runtime-verified V4.1 fix): no registry link -> find the shell by a bounds probe, once a second
	// until the exterior cells have streamed in.
	if (!bExteriorActorResolved && World && World->GetTimeSeconds() - LastShellProbeTime > 1.0)
	{
		LastShellProbeTime = World->GetTimeSeconds();
		bExteriorActorResolved = HideShellByBoundsProbe();
	}
}

bool ATricityPortalWindow::HideShellByBoundsProbe()
{
	const FVector Inside = ExteriorAnchor.GetLocation() - ExteriorAnchor.GetRotation().GetForwardVector() * ShellProbeDepthCm;
	TArray<FString> Names;
	for (TActorIterator<AActor> It(GetWorld()); It; ++It)
	{
		AActor* A = *It;
		if (A == this || A->IsA<APawn>() || Capture->HiddenActors.Contains(A))
		{
			continue;
		}
		bool bHit = false;
		A->ForEachComponent<UPrimitiveComponent>(false, [&](UPrimitiveComponent* P)
		{
			if (!bHit && P->IsRegistered() && P->IsVisible() && P->Bounds.BoxExtent.GetMax() < 5000.f && P->Bounds.GetBox().IsInside(Inside))
			{
				bHit = true;
			}
		});
		if (bHit)
		{
			Capture->HiddenActors.AddUnique(A);
			Names.Add(A->GetName());
		}
	}
	UE_LOG(LogTricityPortal, Display, TEXT("[TricityPortal] window %s exterior shell bounds probe %s: [%s] (probe %s)"), *WindowId,
		Names.Num() ? TEXT("resolved") : TEXT("not loaded yet"), *FString::Join(Names, TEXT(", ")), *Inside.ToString());
	return Names.Num() > 0;
}

void ATricityPortalWindow::ApplyWindowNearClip(FMatrix& Projection) const
{
	// Without r.AllowGlobalClipPlane the capture's clip plane is ignored (G1 root cause of the grey window). Move the near plane of
	// the exact player projection to just in front of the closest exterior-window corner along the mapped view axis. UE perspective
	// projections are reversed-Z with an infinite far plane: M[2][2] = 0, M[2][3] = 1, M[3][2] = near.
	if (Projection.M[2][2] != 0.f || Projection.M[2][3] != 1.f || Projection.M[3][3] != 0.f)
	{
		return;                                                    // not an infinite reversed-Z perspective: leave it untouched
	}
	const FVector CamLoc = MappedCamera.GetLocation();
	const FVector Fwd = MappedCamera.GetRotation().GetForwardVector();
	const FQuat Q = ExteriorAnchor.GetRotation();
	float DMin = TNumericLimits<float>::Max();
	for (int32 SX = -1; SX <= 1; SX += 2)
	{
		for (int32 SY = -1; SY <= 1; SY += 2)
		{
			const FVector Corner = ExteriorAnchor.GetLocation() + Q.GetRightVector() * (SX * ApertureCm.X * 0.5f) + Q.GetUpVector() * (SY * ApertureCm.Y * 0.5f);
			DMin = FMath::Min(DMin, float(FVector::DotProduct(Corner - CamLoc, Fwd)));
		}
	}
	const float Near = FMath::Max(float(Projection.M[3][2]), DMin - 2.f);
	Projection.M[3][2] = Near;
	const_cast<ATricityPortalWindow*>(this)->LastNearClipCm = Near;
}

void ATricityPortalWindow::DumpTarget(const FString& Tag)
{
	if (DiagDir.IsEmpty() || !Target)
	{
		return;
	}
	FTextureRenderTargetResource* Res = Target->GameThread_GetRenderTargetResource();
	TArray<FLinearColor> Px;
	if (!Res || !Res->ReadLinearColorPixels(Px) || Px.Num() != CaptureSize.X * CaptureSize.Y)
	{
		UE_LOG(LogTricityPortal, Warning, TEXT("[TricityPortal] window %s RT dump %s: readback FAILED"), *WindowId, *Tag);
		return;
	}
	double Sum = 0.0, Sum2 = 0.0, MaxL = 0.0;
	TArray64<FColor> Out;
	Out.SetNumUninitialized(Px.Num());
	for (int32 i = 0; i < Px.Num(); ++i)
	{
		const FLinearColor& C = Px[i];
		const double L = 0.2126 * C.R + 0.7152 * C.G + 0.0722 * C.B;
		Sum += L; Sum2 += L * L; MaxL = FMath::Max(MaxL, L);
		Out[i] = FLinearColor(C.R / (1.f + C.R), C.G / (1.f + C.G), C.B / (1.f + C.B), 1.f).ToFColor(true);   // Reinhard -> sRGB, viewing only
	}
	const double Mean = Sum / Px.Num(), Std = FMath::Sqrt(FMath::Max(0.0, Sum2 / Px.Num() - Mean * Mean));
	TArray64<uint8> Png;
	FImageUtils::PNGCompressImageArray(CaptureSize.X, CaptureSize.Y, TArrayView64<const FColor>(Out.GetData(), Out.Num()), Png);
	const FString File = FPaths::Combine(DiagDir, FString::Printf(TEXT("portal_rt_%s_%s.png"), *WindowId, *Tag));
	IFileManager::Get().MakeDirectory(*DiagDir, true);
	const bool bSaved = FFileHelper::SaveArrayToFile(Png, *File);
	UE_LOG(LogTricityPortal, Display, TEXT("[TricityPortal] window %s RT dump %s: %dx%d lum mean %.4f std %.4f max %.3f near %.0f cm clip=%d src=%s cam %s rot %s fov %.2f -> %s"),
		*WindowId, *Tag, CaptureSize.X, CaptureSize.Y, Mean, Std, MaxL, LastNearClipCm, bGlobalClipPlaneEnabled ? 1 : 0, *GetCaptureSourceName(),
		*MappedCamera.GetLocation().ToString(), *MappedCamera.Rotator().ToString(), LastCaptureFov, bSaved ? *File : TEXT("SAVE FAILED"));
	// pose sidecar for offline perspective measurement (marker reprojection error, aperture footprint in the RT)
	const FVector CL = MappedCamera.GetLocation(), AL = ExteriorAnchor.GetLocation();
	const FRotator CR = MappedCamera.Rotator(), AR = ExteriorAnchor.Rotator();
	const FString Json = FString::Printf(TEXT("{\"window\":\"%s\",\"tag\":\"%s\",\"rt\":[%d,%d],\"fov_deg\":%.4f,\"near_cm\":%.2f,\"global_clip\":%d,")
		TEXT("\"cam_loc\":[%.3f,%.3f,%.3f],\"cam_rot_pyr\":[%.4f,%.4f,%.4f],\"anchor_loc\":[%.3f,%.3f,%.3f],\"anchor_rot_pyr\":[%.4f,%.4f,%.4f],")
		TEXT("\"aperture_cm\":[%.2f,%.2f],\"cam_local\":[%.3f,%.3f,%.3f],\"lum_mean\":%.5f,\"lum_std\":%.5f}"),
		*WindowId, *Tag, CaptureSize.X, CaptureSize.Y, LastCaptureFov, LastNearClipCm, bGlobalClipPlaneEnabled ? 1 : 0,
		CL.X, CL.Y, CL.Z, CR.Pitch, CR.Yaw, CR.Roll, AL.X, AL.Y, AL.Z, AR.Pitch, AR.Yaw, AR.Roll, ApertureCm.X, ApertureCm.Y,
		LastCamLocal.X, LastCamLocal.Y, LastCamLocal.Z, Mean, Std);
	FFileHelper::SaveStringToFile(Json, *FPaths::ChangeExtension(File, TEXT("json")));
}

void ATricityPortalWindow::CaptureExteriorReference()
{
	// reference: an ordinary camera just outside the exterior window looking out along +X (what the window should show)
	const bool bCustom = Capture->bUseCustomProjectionMatrix;
	const bool bClip = Capture->bEnableClipPlane;
	Capture->bUseCustomProjectionMatrix = false;
	Capture->bEnableClipPlane = false;
	Capture->SetWorldLocationAndRotation(ExteriorAnchor.GetLocation() + ExteriorAnchor.GetRotation().GetForwardVector() * 30.f, ExteriorAnchor.GetRotation());
	Capture->CaptureScene();
	DumpTarget(TEXT("exterior_reference"));
	Capture->bUseCustomProjectionMatrix = bCustom;
	Capture->bEnableClipPlane = bClip;
	Capture->SetWorldLocationAndRotation(MappedCamera.GetLocation(), MappedCamera.GetRotation());
}

void ATricityPortalWindow::BeginPlay()
{
	Super::BeginPlay();
	// Plane mesh: 100 x 100 cm in XY facing +Z -> pitch +90 rotates +Z to -X (into the room), local X becomes height
	Surface->SetRelativeRotation(FRotator(90.f, 0.f, 0.f));
	// +2 cm margin keeps the plane tucked inside the window wall cutout so there are zero edge seams
	Surface->SetRelativeScale3D(FVector((ApertureCm.Y + 2.f) / 100.f, (ApertureCm.X + 2.f) / 100.f, 1.f));
	Capture->HiddenActors.AddUnique(this); // recursion prevention: capture never sees this portal surface

	if (const IConsoleVariable* ClipCVar = IConsoleManager::Get().FindConsoleVariable(TEXT("r.AllowGlobalClipPlane")))
	{
		bGlobalClipPlaneEnabled = (ClipCVar->GetInt() != 0);
	}
	if (!bGlobalClipPlaneEnabled)
	{
		UE_LOG(LogTricityPortal, Warning, TEXT("[TricityPortal] window %s: r.AllowGlobalClipPlane=0 - clip plane inactive; using near-plane clip + shell hiding fallback."), *WindowId);
	}
	FParse::Value(FCommandLine::Get(), TEXT("TricityPortalDiag="), DiagDir);

	if (PortalMaterial)
	{
		Mid = UMaterialInstanceDynamic::Create(PortalMaterial, this);
		Surface->SetMaterial(0, Mid);
	}
	if (bBalconyBackdrop)
	{
		BuildBalconyReturns();
		SetPortalSurfacesVisible(false);
	}
	ConfigureCapturePostProcess(CVarPortalCaptureSourceMode.GetValueOnGameThread());
	TryHideExteriorBuildingActor();

	if (bBenchmarkOnly && CVarPortalEnableBenchmarkWindows.GetValueOnGameThread() == 0)
	{
		Surface->SetVisibility(false, true);
	}

	if (UWorld* World = GetWorld())
	{
		if (UTricityPortalSubsystem* Sub = World->GetSubsystem<UTricityPortalSubsystem>())
		{
			Sub->RegisterWindow(this);
		}
	}
}

void ATricityPortalWindow::BuildBalconyReturns()
{
	if (!Mid || !Surface->GetStaticMesh()) return;
	const float Depth = BalconyReturnDepthCm;
	const float HalfWidth = ApertureCm.X * 0.5f;
	const float HalfHeight = ApertureCm.Y * 0.5f;
	auto AddReturn = [&](FVector Centre, FQuat Rotation, float Width, float Height)
	{
		UStaticMeshComponent* Return = NewObject<UStaticMeshComponent>(this);
		Return->SetupAttachment(RootComponent);
		Return->SetStaticMesh(Surface->GetStaticMesh());
		Return->SetMaterial(0, Mid);
		Return->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Return->SetCastShadow(false);
		Return->bReceivesDecals = false;
		Return->bAffectDynamicIndirectLighting = false;
		Return->bAffectDistanceFieldLighting = false;
		Return->bVisibleInRayTracing = false;
		Return->SetRelativeTransform(FTransform(Rotation, Centre, FVector((Width + 4.f) / 100.f, (Height + 4.f) / 100.f, 1.f)));
		Return->SetVisibility(false);
		Return->RegisterComponent();
		BalconyReturns.Add(Return);
	};
	for (float Side : {-1.f, 1.f})
	{
		AddReturn(FVector(-Depth * 0.5f, Side * HalfWidth, 0.f),
			FQuat(FVector::ForwardVector, Side * HALF_PI), Depth, ApertureCm.Y);
	}
	AddReturn(FVector(-Depth * 0.5f, 0.f, -HalfHeight), FQuat::Identity, Depth, ApertureCm.X);
	AddReturn(FVector(-Depth * 0.5f, 0.f, HalfHeight), FQuat(FVector::ForwardVector, PI), Depth, ApertureCm.X);
	Surface->bAffectDynamicIndirectLighting = false;
	Surface->bAffectDistanceFieldLighting = false;
	Surface->bVisibleInRayTracing = false;
}

void ATricityPortalWindow::SetPortalSurfacesVisible(bool bVisible)
{
	Surface->SetVisibility(bVisible);
	for (UStaticMeshComponent* Return : BalconyReturns) Return->SetVisibility(bVisible);
}

void ATricityPortalWindow::ReleaseResourcesAndRetention(const TCHAR* Reason)
{
	if (UWorld* World = GetWorld())
	{
		if (UTricityPortalSubsystem* Sub = World->GetSubsystem<UTricityPortalSubsystem>())
		{
			if (ATricityExteriorStreamingSource* Src = Sub->FindExteriorSource(BuildingId))
			{
				Src->SetRetain(GetRetainRequestId(), false);
			}
		}
	}
	bRetainingExterior = false;
	bActive = false;
	if (Capture)
	{
		Capture->TextureTarget = nullptr;
	}
	Target = nullptr;
	CaptureSize = FIntPoint::ZeroValue;
	UE_LOG(LogTricityPortal, Display, TEXT("[TricityPortal] window %s cleanup complete (reason=%s, total_captures=%d)"),
		*WindowId, Reason, CaptureCount);
}

void ATricityPortalWindow::EndPlay(const EEndPlayReason::Type Reason)
{
	ReleaseResourcesAndRetention(TEXT("EndPlay"));
	if (UWorld* World = GetWorld())
	{
		if (UTricityPortalSubsystem* Sub = World->GetSubsystem<UTricityPortalSubsystem>())
		{
			Sub->NoteEndPlayCleanup();
			Sub->UnregisterWindow(this);
		}
	}
	Super::EndPlay(Reason);
}

void ATricityPortalWindow::EnsureTarget(const FIntPoint& Viewport)
{
	const float OverrideScale = CVarPortalResolutionScaleOverride.GetValueOnGameThread();
	const float EffScale = OverrideScale > 0.f ? OverrideScale : ResolutionScale;
	const float W = FMath::Max(64.f, Viewport.X * EffScale);
	const float H = FMath::Max(64.f, Viewport.Y * EffScale);
	const float S = FMath::Min(1.f, MaxResolution / FMath::Max(W, H));
	const FIntPoint Want(FMath::Max(64, FMath::RoundToInt(W * S)), FMath::Max(64, FMath::RoundToInt(H * S)));
	if (Target && Want == CaptureSize)
	{
		return;
	}
	Target = NewObject<UTextureRenderTarget2D>(this);
	Target->RenderTargetFormat = RTF_RGBA16f;
	Target->AddressX = TA_Clamp;
	Target->AddressY = TA_Clamp;
	Target->bAutoGenerateMips = false;
	Target->bForceLinearGamma = true;
	Target->InitAutoFormat(Want.X, Want.Y);
	Target->UpdateResourceImmediate(true);
	Capture->TextureTarget = Target;
	CaptureSize = Want;
	if (Mid) { Mid->SetTextureParameterValue(TEXT("PortalRT"), Target); }
}

void ATricityPortalWindow::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	UTricityPortalSubsystem* Sub = World->GetSubsystem<UTricityPortalSubsystem>();
	ATricityExteriorStreamingSource* Src = Sub ? Sub->FindExteriorSource(BuildingId) : nullptr;

	// Benchmark / feature toggles (0, 1, 4 active window scaling tests)
	const bool bBenchAllowed = !bBenchmarkOnly || (CVarPortalEnableBenchmarkWindows.GetValueOnGameThread() != 0);
	const bool bForceDisabled = (CVarPortalDisableAllWindows.GetValueOnGameThread() != 0);
	const bool bShowSurface = bBenchAllowed && !bForceDisabled;
	if (!bBalconyBackdrop && Surface && Surface->IsVisible() != bShowSurface)
	{
		Surface->SetVisibility(bShowSurface, true);
	}
	if (!bShowSurface)
	{
		if (bBalconyBackdrop) SetPortalSurfacesVisible(false);
		if (bRetainingExterior && Src)
		{
			Src->SetRetain(GetRetainRequestId(), false);
			bRetainingExterior = false;
		}
		bActive = false;
		return;
	}

	APlayerController* PC = GEngine ? GEngine->GetFirstLocalPlayerController(World) : nullptr;
	if (!PC || !PC->PlayerCameraManager || !GEngine->GameViewport || !GEngine->GameViewport->Viewport)
	{
		if (bBalconyBackdrop && (bActive || bRetainingExterior))
		{
			SetPortalSurfacesVisible(false);
			ReleaseResourcesAndRetention(TEXT("viewport_unavailable"));
		}
		return;
	}

	ConfigureCapturePostProcess(CVarPortalCaptureSourceMode.GetValueOnGameThread());
	if (!bExteriorActorResolved)
	{
		TryHideExteriorBuildingActor();
	}

	const FTransform Interior(GetActorRotation(), GetActorLocation());
	const FMinimalViewInfo CamView = PC->PlayerCameraManager->GetCameraCacheView();
	const FTransform Cam(CamView.Rotation, CamView.Location);
	const FTransform Rel = Cam.GetRelativeTransform(Interior);     // camera in interior window anchor frame
	LastCamLocal = Rel.GetLocation();
	MappedCamera = Rel * FTransform(ExteriorAnchor.GetRotation(), ExteriorAnchor.GetLocation()); // rigid 1:1 mapping into exterior frame

	const float Dist = Rel.GetLocation().Size();
	const bool bInFront = Rel.GetLocation().X < -1.f;            // viewer on the room side of the window
	// Visibility: surface was drawn recently; otherwise probe once per second while in front & within range
	SinceProbe += DeltaSeconds;
	bool bVisible = Surface->WasRecentlyRendered(0.35f);
	if (!bVisible && bInFront && Dist < MaxActiveDistanceCm && SinceProbe > 1.f)
	{
		bVisible = true;
		SinceProbe = 0.f;
	}
	const bool bWant = bBalconyBackdrop
		? bInFront && LastCamLocal.X > -BalconyReturnDepthCm && FMath::Abs(LastCamLocal.Y) < ApertureCm.X * .5f
			&& FMath::Abs(LastCamLocal.Z) < ApertureCm.Y * .5f && Mid && Src
		: bInFront && Dist < MaxActiveDistanceCm && bVisible;

	if (Src)
	{
		if (bWant != bRetainingExterior)
		{
			Src->SetRetain(GetRetainRequestId(), bWant);
			bRetainingExterior = bWant;
		}
	}
	const bool bWasActive = bActive;
	bActive = bWant && (!bBalconyBackdrop || Src->IsExteriorStreamingCompleted());
	if (!bActive)
	{
		if (bBalconyBackdrop) SetPortalSurfacesVisible(false);
		return;
	}
	if (!bWasActive)
	{
		SinceCapture = 100.f; // immediately refresh RT when becoming active
	}

	const FIntPoint VpSize = GEngine->GameViewport->Viewport->GetSizeXY();
	if (VpSize.X <= 0 || VpSize.Y <= 0)
	{
		return;
	}
	EnsureTarget(VpSize);

	LastViewportAspect = (float)VpSize.X / (float)VpSize.Y;
	LastRenderTargetAspect = CaptureSize.Y > 0 ? ((float)CaptureSize.X / (float)CaptureSize.Y) : LastViewportAspect;

	// Build EXACT projection matrix matching the local player viewport (identical FOV, aspect ratio, axis constraint, near plane)
	FMinimalViewInfo ProjView = CamView;
	ProjView.AspectRatio = LastViewportAspect;
	ProjView.bConstrainAspectRatio = false;
	FSceneViewProjectionData ProjData;
	ProjData.SetViewRectangle(FIntRect(0, 0, VpSize.X, VpSize.Y));
	const EAspectRatioAxisConstraint AxisConstraint = PC->GetLocalPlayer()
		? PC->GetLocalPlayer()->AspectRatioAxisConstraint.GetValue()
		: EAspectRatioAxisConstraint::AspectRatio_MaintainXFOV;
	FMinimalViewInfo::CalculateProjectionMatrixGivenView(ProjView, AxisConstraint, GEngine->GameViewport->Viewport, ProjData);

	Capture->SetWorldLocationAndRotation(MappedCamera.GetLocation(), MappedCamera.GetRotation());
	Capture->FOVAngle = ProjView.FOV;
	LastCaptureFov = ProjView.FOV;
	if (!bGlobalClipPlaneEnabled)
	{
		ApplyWindowNearClip(ProjData.ProjectionMatrix);
	}
	Capture->bUseCustomProjectionMatrix = true;
	Capture->CustomProjectionMatrix = ProjData.ProjectionMatrix;

	const FVector ExtForward = ExteriorAnchor.GetRotation().GetForwardVector().GetSafeNormal();
	Capture->bEnableClipPlane = true;
	Capture->ClipPlaneBase = ExteriorAnchor.GetLocation() + ExtForward * ClipPlaneOffsetCm;
	Capture->ClipPlaneNormal = ExtForward;

	const float OverrideHz = CVarPortalUpdateHzOverride.GetValueOnGameThread();
	const float EffHz = OverrideHz > 0.f ? OverrideHz : UpdateHz;
	SinceCapture += DeltaSeconds;
	if (SinceCapture >= 1.f / FMath::Max(EffHz, 1.f))
	{
		SinceCapture = 0.f;
		const double CapT0 = FPlatformTime::Seconds();
		Capture->CaptureScene();
		if (bBalconyBackdrop) SetPortalSurfacesVisible(true);
		const double CapMs = (FPlatformTime::Seconds() - CapT0) * 1000.0;
		LastCaptureCpuMs = CapMs;
		TotalCaptureCpuMs += CapMs;
		MaxCaptureCpuMs = FMath::Max(MaxCaptureCpuMs, CapMs);
		++CaptureCount;
		if (!DiagDir.IsEmpty() && CaptureCount >= NextDumpAt && Dumps < 6)
		{
			DumpTarget(FString::Printf(TEXT("c%04d"), CaptureCount));
			if (Dumps == 0) { CaptureExteriorReference(); }
			++Dumps;
			NextDumpAt += 90;
		}
		if (!PendingDumpTag.IsEmpty() && --PendingDumpCaptures <= 0)
		{
			DumpTarget(PendingDumpTag);                 // requested by UTricityPortalTestSubsystem (camera program step)
			PendingDumpTag.Reset();
		}
	}

	SinceLog += DeltaSeconds;
	if (bDebugLog && SinceLog > 2.f)
	{
		SinceLog = 0.f;
		UE_LOG(LogTricityPortal, Display,
			TEXT("[TricityPortal] window %s active: rt=%dx%d (vp=%.4f rt=%.4f) @%.0fHz src=%s clip=%d captures=%d cpu=%.2fms cam_local=%s -> mapped=%s"),
			*WindowId, CaptureSize.X, CaptureSize.Y, LastViewportAspect, LastRenderTargetAspect, EffHz, *GetCaptureSourceName(),
			bGlobalClipPlaneEnabled ? 1 : 0, CaptureCount, LastCaptureCpuMs, *Rel.GetLocation().ToString(), *MappedCamera.GetLocation().ToString());
	}
}

// ------------------------------------------------------------------------------------------------ persistent real Chaos vehicle traffic driver

ATricityPersistentTrafficDriver::ATricityPersistentTrafficDriver()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	PrimaryActorTick.bCanEverTick = true;
}

void ATricityPersistentTrafficDriver::BeginPlay()
{
	Super::BeginPlay();
	if (UWorld* World = GetWorld())
	{
		if (UTricityPortalSubsystem* Sub = World->GetSubsystem<UTricityPortalSubsystem>())
		{
			Sub->RegisterTrafficDriver(this);
		}
	}
	if (HasAuthority())
	{
		SpawnTrafficVehicle();
	}
}

void ATricityPersistentTrafficDriver::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UWorld* World = GetWorld())
	{
		if (UTricityPortalSubsystem* Sub = World->GetSubsystem<UTricityPortalSubsystem>())
		{
			Sub->UnregisterTrafficDriver(this);
		}
	}
	if (AWheeledVehiclePawn* Car = SpawnedVehicle.Get())
	{
		Car->Destroy();
		SpawnedVehicle.Reset();
	}
	Super::EndPlay(Reason);
}

void ATricityPersistentTrafficDriver::SpawnTrafficVehicle()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	UClass* Cls = VehicleClass.LoadSynchronous();
	if (!Cls)
	{
		Cls = LoadClass<AWheeledVehiclePawn>(nullptr, TEXT("/Game/VehicleTemplate/Blueprints/SportsCar/SportsCar_Pawn.SportsCar_Pawn_C"));
	}
	if (!Cls)
	{
		UE_LOG(LogTricityPortal, Warning, TEXT("[TricityPortal] PersistentTrafficDriver could not load SportsCar_Pawn class"));
		return;
	}
	FActorSpawnParameters SP;
	SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	AWheeledVehiclePawn* Car = World->SpawnActor<AWheeledVehiclePawn>(Cls, GetActorLocation() + FVector(0.f, 0.f, 40.f), GetActorRotation(), SP);
	if (!Car)
	{
		return;
	}
	Car->Tags.AddUnique(TEXT("TricityPersistentTraffic"));
	SpawnedVehicle = Car;
	PlaceOnLaneStart(0);
	UE_LOG(LogTricityPortal, Display, TEXT("[TricityPortal] PersistentTrafficDriver spawned real Chaos vehicle %s at %s"),
		*Car->GetName(), *Car->GetActorLocation().ToString());
}

void ATricityPersistentTrafficDriver::PlaceOnLaneStart(int32 InLaneIndex)
{
	AWheeledVehiclePawn* Car = SpawnedVehicle.Get();
	UWorld* World = GetWorld();
	if (!Car || !World)
	{
		return;
	}
	LaneIndex = InLaneIndex % 2;
	const FTransform SelfT(GetActorRotation(), GetActorLocation());
	const float StartX = (LaneIndex == 0) ? -HalfLengthCm : HalfLengthCm;
	const float LaneY = (LaneIndex == 0) ? 0.f : ReturnLaneOffsetCm;
	const float LaneYawOffset = (LaneIndex == 0) ? 0.f : 180.f;

	FVector WorldLoc = SelfT.TransformPosition(FVector(StartX, LaneY, 0.f));
	FHitResult Ground;
	FCollisionQueryParams Q(SCENE_QUERY_STAT(TricityTrafficGround), false, Car);
	if (World->LineTraceSingleByChannel(Ground, WorldLoc + FVector(0.f, 0.f, 250.f), WorldLoc - FVector(0.f, 0.f, 400.f), ECC_Visibility, Q))
	{
		WorldLoc.Z = Ground.ImpactPoint.Z + 18.f;
	}
	else
	{
		WorldLoc.Z = GetActorLocation().Z + 18.f;
	}

	const FRotator WorldRot(0.f, GetActorRotation().Yaw + LaneYawOffset, 0.f);
	Car->SetActorLocationAndRotation(WorldLoc, WorldRot, false, nullptr, ETeleportType::ResetPhysics);
	if (USkeletalMeshComponent* Mesh = Car->GetMesh())
	{
		Mesh->SetPhysicsLinearVelocity(FVector::ZeroVector);
		Mesh->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
	}
	if (UChaosWheeledVehicleMovementComponent* Mov = Cast<UChaosWheeledVehicleMovementComponent>(Car->GetVehicleMovementComponent()))
	{
		Mov->ResetVehicle();
		Mov->SetRequiresControllerForInputs(false);
		Mov->SetParked(false);
		Mov->SetHandbrakeInput(false);
		Mov->SetThrottleInput(0.4f);
		Mov->SetBrakeInput(0.f);
		Mov->SetSteeringInput(0.f);
	}
	LastVehicleLoc = WorldLoc;
	bHasLastLoc = true;
	StuckSeconds = 0.f;
}

void ATricityPersistentTrafficDriver::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!HasAuthority())
	{
		return;
	}
	AWheeledVehiclePawn* Car = SpawnedVehicle.Get();
	if (!IsValid(Car))
	{
		return;
	}
	UChaosWheeledVehicleMovementComponent* Mov = Cast<UChaosWheeledVehicleMovementComponent>(Car->GetVehicleMovementComponent());
	if (!Mov)
	{
		return;
	}

	// If a player somehow possessed this vehicle, yield control
	if (Car->GetController() != nullptr)
	{
		return;
	}

	const FVector CurLoc = Car->GetActorLocation();
	if (bHasLastLoc)
	{
		const double Step = FVector::Dist(CurLoc, LastVehicleLoc);
		if (Step < 1500.0) // exclude lane-wrap repositioning
		{
			TotalDistanceMovedCm += Step;
		}
	}
	LastVehicleLoc = CurLoc;
	bHasLastLoc = true;

	const FTransform SelfT(GetActorRotation(), GetActorLocation());
	const FVector LocalPos = SelfT.InverseTransformPosition(CurLoc);
	const float LaneDir = (LaneIndex == 0) ? 1.f : -1.f;
	const float LaneY = (LaneIndex == 0) ? 0.f : ReturnLaneOffsetCm;

	// Reached end of lane (well beyond the mapped window frustum) or drifted/fell -> flip to opposite lane
	const bool bReachedEnd = (LaneIndex == 0) ? (LocalPos.X >= HalfLengthCm) : (LocalPos.X <= -HalfLengthCm);
	const bool bOffCourse = FMath::Abs(LocalPos.Y - LaneY) > 650.f || LocalPos.Z < -300.f;
	const float SpeedKph = Mov->GetForwardSpeed() * 0.036f;
	StuckSeconds = (FMath::Abs(SpeedKph) < 1.5f) ? (StuckSeconds + DeltaSeconds) : 0.f;
	if (bReachedEnd || bOffCourse || StuckSeconds > 5.f)
	{
		PlaceOnLaneStart(1 - LaneIndex);
		return;
	}

	// Pure-pursuit closed-loop lane tracking using real Chaos steering/throttle/brake inputs
	const float LookaheadCm = 900.f;
	const FVector TargetWorld = SelfT.TransformPosition(FVector(LocalPos.X + LaneDir * LookaheadCm, LaneY, LocalPos.Z));
	const FVector TargetCarLocal = Car->GetActorRotation().UnrotateVector(TargetWorld - CurLoc);
	const double Alpha = FMath::Atan2((double)TargetCarLocal.Y, FMath::Max(50.0, (double)TargetCarLocal.X));
	const double Delta = FMath::Atan2(2.0 * 270.0 * FMath::Sin(Alpha), (double)LookaheadCm);
	double MaxSteer = 40.0;
	if (Mov->Wheels.Num() > 0 && Mov->Wheels[0])
	{
		MaxSteer = FMath::Max(10.0, (double)Mov->Wheels[0]->MaxSteerAngle);
	}
	const double DesiredDeg = FMath::Clamp(FMath::RadiansToDegrees(Delta), -MaxSteer, MaxSteer);
	const float Steer = FMath::Clamp((float)(FMath::Sign(DesiredDeg) * FMath::Pow(FMath::Abs(DesiredDeg) / MaxSteer, 0.45)), -1.f, 1.f);

	const float Err = TargetSpeedKph - SpeedKph;
	const float Throttle = Err > 0.f ? FMath::Clamp(Err / 10.f, 0.f, 0.65f) : 0.f;
	const float Brake = Err < -4.f ? FMath::Clamp(-Err / 12.f, 0.f, 0.75f) : 0.f;

	Mov->SetRequiresControllerForInputs(false);
	Mov->SetParked(false);
	Mov->SetHandbrakeInput(false);
	Mov->SetSteeringInput(Steer);
	Mov->SetThrottleInput(Throttle);
	Mov->SetBrakeInput(Brake);
}

float ATricityPersistentTrafficDriver::GetCurrentSpeedKph() const
{
	const AWheeledVehiclePawn* Car = SpawnedVehicle.Get();
	const UChaosVehicleMovementComponent* Mov = Car ? Car->GetVehicleMovementComponent() : nullptr;
	return Mov ? FMath::Abs(Mov->GetForwardSpeed()) * 0.036f : 0.f;
}

int32 ATricityPersistentTrafficDriver::GetWheelsInContact() const
{
	const AWheeledVehiclePawn* Car = SpawnedVehicle.Get();
	const UChaosWheeledVehicleMovementComponent* Mov = Car ? Cast<UChaosWheeledVehicleMovementComponent>(Car->GetVehicleMovementComponent()) : nullptr;
	if (!Mov) { return 0; }
	int32 Count = 0;
	for (int32 i = 0; i < Mov->GetNumWheels(); ++i)
	{
		if (Mov->GetWheelState(i).bInContact) { ++Count; }
	}
	return Count;
}

float ATricityPersistentTrafficDriver::GetEngineRpm() const
{
	const AWheeledVehiclePawn* Car = SpawnedVehicle.Get();
	const UChaosWheeledVehicleMovementComponent* Mov = Car ? Cast<UChaosWheeledVehicleMovementComponent>(Car->GetVehicleMovementComponent()) : nullptr;
	return Mov ? Mov->GetEngineRotationSpeed() : 0.f;
}

// ------------------------------------------------------------------------------------------------ legacy lab traffic shuttle (kept for asset compat)

ATricityTrafficShuttle::ATricityTrafficShuttle()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Body = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(RootComponent);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PrimaryActorTick.bCanEverTick = true;
}

void ATricityTrafficShuttle::BeginPlay()
{
	Super::BeginPlay();
	if (SkeletalMesh) { Body->SetSkeletalMeshAsset(SkeletalMesh); }
	Origin = GetActorLocation();
}

void ATricityTrafficShuttle::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Phase += DeltaSeconds * SpeedCmPerS / FMath::Max(HalfLengthCm, 1.f);
	const float S = FMath::Sin(Phase);
	SetActorLocation(Origin + GetActorForwardVector() * (S * HalfLengthCm));
	SetActorRotation(FRotator(0.f, GetActorRotation().Yaw, 0.f));
}

// ------------------------------------------------------------------------------------------------ entrance portal

ATricityPortalEntrance::ATricityPortalEntrance()
{
	Trigger = CreateDefaultSubobject<UBoxComponent>(TEXT("Trigger"));
	RootComponent = Trigger;
	Trigger->SetCollisionProfileName(TEXT("Trigger"));
	Trigger->SetGenerateOverlapEvents(true);
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.05f;
}

void ATricityPortalEntrance::BeginPlay()
{
	Super::BeginPlay();
	Trigger->SetBoxExtent(TriggerExtent);
	Trigger->OnComponentEndOverlap.AddDynamic(this, &ATricityPortalEntrance::OnEnd);
	if (UWorld* World = GetWorld())
	{
		if (UTricityPortalSubsystem* Sub = World->GetSubsystem<UTricityPortalSubsystem>())
		{
			Sub->RegisterEntrance(this);
		}
	}
}

void ATricityPortalEntrance::EndPlay(const EEndPlayReason::Type Reason)
{
	Suppressed.Reset();
	LastRejectLogTime.Reset();
	Pair.Reset();
	if (UWorld* World = GetWorld())
	{
		if (UTricityPortalSubsystem* Sub = World->GetSubsystem<UTricityPortalSubsystem>())
		{
			Sub->NoteEndPlayCleanup();
			Sub->UnregisterEntrance(this);
		}
	}
	Super::EndPlay(Reason);
}

void ATricityPortalEntrance::OnEnd(UPrimitiveComponent*, AActor* Other, UPrimitiveComponent*, int32)
{
	if (APawn* P = Cast<APawn>(Other))
	{
		Suppressed.Remove(P);
	}
}

ATricityPortalEntrance* ATricityPortalEntrance::FindPair() const
{
	const FString TargetId = GetEffectivePairId();
	if (Pair.IsValid() && Pair->EntranceId == TargetId)
	{
		return Pair.Get();
	}
	UWorld* World = GetWorld();
	if (!World || TargetId.IsEmpty())
	{
		return nullptr;
	}
	if (UTricityPortalSubsystem* Sub = World->GetSubsystem<UTricityPortalSubsystem>())
	{
		if (ATricityPortalEntrance* Found = Sub->FindEntrance(TargetId))
		{
			const_cast<ATricityPortalEntrance*>(this)->Pair = Found;
			return Found;
		}
	}
	return nullptr;
}

ATricityBuildingInterior* ATricityPortalEntrance::FindInterior() const
{
	UWorld* World = GetWorld();
	if (!World || BuildingId.IsEmpty())
	{
		return nullptr;
	}
	UTricityPortalSubsystem* Sub = World->GetSubsystem<UTricityPortalSubsystem>();
	return Sub ? Sub->FindInterior(BuildingId) : nullptr;
}

ATricityExteriorStreamingSource* ATricityPortalEntrance::FindExteriorSource() const
{
	UWorld* World = GetWorld();
	if (!World || BuildingId.IsEmpty())
	{
		return nullptr;
	}
	UTricityPortalSubsystem* Sub = World->GetSubsystem<UTricityPortalSubsystem>();
	return Sub ? Sub->FindExteriorSource(BuildingId) : nullptr;
}

bool ATricityPortalEntrance::IsPawnSupported(const APawn* Pawn, FString& OutReason) const
{
	if (!IsValid(Pawn) || Pawn->IsActorBeingDestroyed())
	{
		OutReason = TEXT("invalid_pawn");
		return false;
	}
	if (!bAllowVehicles)
	{
		if (Pawn->IsA<AWheeledVehiclePawn>() || Pawn->FindComponentByClass<UChaosVehicleMovementComponent>() != nullptr)
		{
			OutReason = TEXT("vehicle_pawn_not_allowed");
			return false;
		}
		if (const AActor* AttachParent = Pawn->GetAttachParentActor())
		{
			if (AttachParent->IsA<AWheeledVehiclePawn>() || AttachParent->FindComponentByClass<UChaosVehicleMovementComponent>() != nullptr)
			{
				OutReason = TEXT("pawn_seated_in_vehicle");
				return false;
			}
		}
	}
	if (bRequireCharacterPawn && !Pawn->IsA<ACharacter>())
	{
		OutReason = TEXT("non_character_pawn_not_allowed");
		return false;
	}
	return true;
}

bool ATricityPortalEntrance::ShouldLogReject(const APawn* Pawn)
{
	const double Now = FPlatformTime::Seconds();
	double* Last = LastRejectLogTime.Find(Pawn);
	if (Last && (Now - *Last) < 0.5)
	{
		return false;
	}
	LastRejectLogTime.Add(Pawn, Now);
	return true;
}

bool ATricityPortalEntrance::ValidateDestinationPlacement(
	const ATricityPortalEntrance* Dest,
	const APawn* Pawn,
	const FVector& DesiredLoc,
	float Radius,
	float HalfHeight,
	FVector& OutSafeLoc,
	FString& OutFailReason) const
{
	const UWorld* World = GetWorld();
	if (!World || !Dest)
	{
		OutFailReason = TEXT("no_world_or_dest");
		return false;
	}

	FCollisionQueryParams Q(SCENE_QUERY_STAT(TricityPortalPlacement), false, Pawn);
	Q.AddIgnoredActor(this);
	Q.AddIgnoredActor(Dest);

	// 1) Validate destination floor collision & physics readiness
	FHitResult FloorHit;
	const FVector TraceStart = DesiredLoc + FVector(0.f, 0.f, FMath::Max(60.f, HalfHeight));
	const FVector TraceEnd = DesiredLoc - FVector(0.f, 0.f, HalfHeight + 260.f);
	if (!World->LineTraceSingleByChannel(FloorHit, TraceStart, TraceEnd, ECC_Visibility, Q))
	{
		OutFailReason = TEXT("no_floor_collision");
		return false;
	}
	if (FloorHit.ImpactNormal.Z < 0.7f)
	{
		OutFailReason = TEXT("floor_not_walkable");
		return false;
	}
	const UPrimitiveComponent* FloorComp = FloorHit.GetComponent();
	if (!FloorComp || !FloorComp->IsCollisionEnabled() || !FloorComp->IsPhysicsStateCreated())
	{
		OutFailReason = TEXT("floor_physics_not_ready");
		return false;
	}

	OutSafeLoc = FVector(DesiredLoc.X, DesiredLoc.Y, FloorHit.ImpactPoint.Z + HalfHeight + 2.5f);

	// 2) Validate destination capsule clearance (slightly lifted off floor plane so floor contact never false-triggers)
	const FVector ClearanceCenter = OutSafeLoc + FVector(0.f, 0.f, 3.0f);
	const FCollisionShape Capsule = FCollisionShape::MakeCapsule(FMath::Max(10.f, Radius - 1.f), FMath::Max(10.f, HalfHeight - 3.f));
	if (World->OverlapBlockingTestByChannel(ClearanceCenter, FQuat::Identity, ECC_Pawn, Capsule, Q))
	{
		OutFailReason = TEXT("capsule_blocked");
		return false;
	}

	return true;
}

bool ATricityPortalEntrance::TryTransfer(APawn* Pawn)
{
	UWorld* World = GetWorld();
	UTricityPortalSubsystem* Sub = World ? World->GetSubsystem<UTricityPortalSubsystem>() : nullptr;
	if (!World || !Sub)
	{
		return false;
	}

	// 1) Pawn class / vehicle guard (Requirement 5)
	FString SupportReason;
	if (!IsPawnSupported(Pawn, SupportReason))
	{
		if (SupportReason.Contains(TEXT("vehicle"))) { ++RejectedVehicleCount; }
		else { ++RejectedUnsupportedPawnCount; }
		if (ShouldLogReject(Pawn))
		{
			UE_LOG(LogTricityPortal, Display, TEXT("[TricityPortal] %s REJECTED pawn %s (%s)"),
				*EntranceId, *Pawn->GetName(), *SupportReason);
		}
		return false;
	}

	// Extract capsule dimensions
	float Radius = 42.f;
	float HalfHeight = 88.f;
	if (const ACharacter* Ch = Cast<ACharacter>(Pawn))
	{
		if (const UCapsuleComponent* Cap = Ch->GetCapsuleComponent())
		{
			Radius = Cap->GetScaledCapsuleRadius();
			HalfHeight = Cap->GetScaledCapsuleHalfHeight();
		}
	}

	ATricityExteriorStreamingSource* Src = FindExteriorSource();
	ATricityBuildingInterior* Interior = FindInterior();

	// 2) Destination readiness gate (Requirements 2 & 7)
	if (bLeadsIntoInterior)
	{
		if (!Interior)
		{
			++RejectedNotReadyCount;
			if (ShouldLogReject(Pawn))
			{
				UE_LOG(LogTricityPortal, Warning, TEXT("[TricityPortal] %s REJECTED: interior streamer missing for %s"), *EntranceId, *BuildingId);
			}
			return false;
		}
		if (!Interior->IsEntrySafe())
		{
			// Ensure async loading is triggered if the player reached the door before proximity preload finished
			Interior->RequestInteriorNow();
			++RejectedNotReadyCount;
			if (ShouldLogReject(Pawn))
			{
				UE_LOG(LogTricityPortal, Display, TEXT("[TricityPortal] %s WAITING: interior %s state=%s (async load in progress)"),
					*EntranceId, *BuildingId, ATricityBuildingInterior::GetStateName(Interior->GetState()));
			}
			return false;
		}
	}

	ATricityPortalEntrance* Dest = FindPair();
	if (!Dest)
	{
		++RejectedMissingPairCount;
		if (ShouldLogReject(Pawn))
		{
			UE_LOG(LogTricityPortal, Warning, TEXT("[TricityPortal] %s REJECTED: missing destination portal '%s'"),
				*EntranceId, *GetEffectivePairId());
		}
		return false;
	}

	// Compute mapped destination transform
	const FTransform Self(GetActorRotation(), GetActorLocation());
	const FTransform To(Dest->GetActorRotation(), Dest->GetActorLocation());
	FTransform NewT = Pawn->GetActorTransform().GetRelativeTransform(Self) * To;
	FQuat Delta = To.GetRotation() * Self.GetRotation().Inverse();
	if (Dest->bUseArrivalAnchor)
	{
		// Fixed authored landing spot + facing; control rotation and velocity turn by the same yaw the pawn turns.
		const float ArriveYaw = Dest->GetActorRotation().Yaw + Dest->ArrivalYawLocal;
		NewT = FTransform(FRotator(0.f, ArriveYaw, 0.f), To.TransformPosition(Dest->ArrivalAnchorLocal));
		Delta = FRotator(0.f, ArriveYaw - Pawn->GetActorRotation().Yaw, 0.f).Quaternion();
	}

	// 3) Independent exterior streaming + collision readiness gate before exit (Requirement 7)
	if (!bLeadsIntoInterior && Src)
	{
		const FName ProbeReq(*FString::Printf(TEXT("exit_probe_%s"), *Pawn->GetName()));
		if (!Src->IsStreamingSourceEnabled() && World->GetWorldPartition())
		{
			Src->SetRetain(ProbeReq, true);
		}
		FString ExtReason;
		if (!Src->ValidateExteriorExitReadiness(NewT.GetLocation(), Radius, HalfHeight, Pawn, ExtReason))
		{
			++RejectedExteriorNotReadyCount;
			if (ShouldLogReject(Pawn))
			{
				UE_LOG(LogTricityPortal, Display, TEXT("[TricityPortal] %s WAITING: exterior %s not ready (%s)"),
					*EntranceId, *BuildingId, *ExtReason);
			}
			return false;
		}
	}

	// 4) Destination floor collision + capsule clearance check (Requirement 4)
	FVector SafeDestLoc;
	FString PlacementFail;
	if (!ValidateDestinationPlacement(Dest, Pawn, NewT.GetLocation(), Radius, HalfHeight, SafeDestLoc, PlacementFail))
	{
		if (PlacementFail == TEXT("capsule_blocked")) { ++RejectedBlockedCount; }
		else { ++RejectedNoFloorCount; }
		if (ShouldLogReject(Pawn))
		{
			UE_LOG(LogTricityPortal, Warning, TEXT("[TricityPortal] %s -> %s REJECTED: destination validation failed (%s) at %s"),
				*EntranceId, *Dest->EntranceId, *PlacementFail, *NewT.GetLocation().ToString());
		}
		return false;
	}

	// 5) Register authoritative occupancy BEFORE entry relocation (Requirement 3), with rollback if relocation fails
	const FName OccupantReqId(*FString::Printf(TEXT("occupant_%s"), *Pawn->GetName()));
	if (bLeadsIntoInterior)
	{
		Sub->RegisterInteriorOccupant(BuildingId, Pawn, OccupantReqId);
	}

	const FVector PreLoc = Pawn->GetActorLocation();
	const FRotator PreRot = Pawn->GetActorRotation();
	Dest->SuppressUntilExit(Pawn);

	const bool bMoved = Pawn->SetActorLocationAndRotation(SafeDestLoc, NewT.GetRotation(), false, nullptr, ETeleportType::TeleportPhysics);
	const float ActualDist = FVector::Dist(Pawn->GetActorLocation(), SafeDestLoc);
	if (!bMoved || ActualDist > 50.f)
	{
		// Rollback cleanly on relocation failure
		Dest->ClearSuppression(Pawn);
		Pawn->SetActorLocationAndRotation(PreLoc, PreRot, false, nullptr, ETeleportType::TeleportPhysics);
		if (bLeadsIntoInterior)
		{
			Sub->ReleaseInteriorOccupant(BuildingId, Pawn, TEXT("relocation_failed"));
		}
		++RejectedRelocationFailedCount;
		UE_LOG(LogTricityPortal, Error, TEXT("[TricityPortal] %s -> %s REJECTED: relocation verification failed (bMoved=%d err=%.1f cm)"),
			*EntranceId, *Dest->EntranceId, bMoved ? 1 : 0, ActualDist);
		return false;
	}

	// Landed outside the destination trigger (arrival anchor): no end-overlap will ever clear the suppression, so clear it
	// now or the pawn could not use that entrance until it had walked in and out of it once.
	{
		const FVector L = Dest->Trigger->GetComponentTransform().InverseTransformPositionNoScale(SafeDestLoc);
		const FVector E = Dest->Trigger->GetScaledBoxExtent() + FVector(Radius, Radius, HalfHeight);
		if (FMath::Abs(L.X) > E.X || FMath::Abs(L.Y) > E.Y || FMath::Abs(L.Z) > E.Z)
		{
			Dest->ClearSuppression(Pawn);
		}
	}

	if (AController* C = Pawn->GetController())
	{
		C->SetControlRotation((Delta * C->GetControlRotation().Quaternion()).Rotator());
	}
	if (UPawnMovementComponent* M = Pawn->GetMovementComponent())
	{
		M->Velocity = Delta.RotateVector(M->Velocity);
	}

	// On exit back to exterior: release authoritative interior occupancy + exterior occupant retention (Requirements 3 & 12)
	if (!bLeadsIntoInterior)
	{
		Sub->ReleaseInteriorOccupant(BuildingId, Pawn, TEXT("portal_exit"));
	}

	++Transfers;
	UE_LOG(LogTricityPortal, Display,
		TEXT("[TricityPortal] %s -> %s: pawn %s moved %s -> %s (validated floor+capsule+reloc, auth_occ=%d, ext_reqs=%d)"),
		*EntranceId, *Dest->EntranceId, *Pawn->GetName(), *PreLoc.ToString(), *Pawn->GetActorLocation().ToString(),
		Interior ? Interior->GetAuthoritativeOccupantCount() : -1,
		Src ? Src->GetActiveRequestCount() : -1);
	return true;
}

void ATricityPortalEntrance::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!HasAuthority()) { return; } // server moves pawns; movement replicates

	if (UWorld* World = GetWorld())
	{
		if (UTricityPortalSubsystem* Sub = World->GetSubsystem<UTricityPortalSubsystem>())
		{
			Sub->CleanupStaleOccupants(TEXT("tick_stale_check"));
		}
	}

	TArray<AActor*> Over;
	Trigger->GetOverlappingActors(Over, APawn::StaticClass());
	for (AActor* A : Over)
	{
		APawn* P = Cast<APawn>(A);
		if (P && P->IsPlayerControlled() && !Suppressed.Contains(P))
		{
			TryTransfer(P);
		}
	}
}

// ------------------------------------------------------------------------------------------------ logical vs physical coordinates

FTricityLogicalLocation UTricityPortalSubsystem::ResolveLogicalLocation(const UObject* WorldContextObject, FVector PhysicalLocation)
{
	FTricityLogicalLocation R;
	R.PhysicalLocation = PhysicalLocation;
	R.LogicalLocation = PhysicalLocation;
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
	if (!World)
	{
		return R;
	}
	for (TActorIterator<ATricityBuildingInterior> It(World); It; ++It)
	{
		const ATricityBuildingInterior* I = *It;
		if (!I->OccupancyBoundsLocal.IsValid)
		{
			continue;
		}
		const FVector Local = I->GetActorTransform().InverseTransformPosition(PhysicalLocation);
		if (!I->OccupancyBoundsLocal.IsInside(Local))
		{
			continue;
		}
		const ATricityExteriorStreamingSource* Src = ATricityExteriorStreamingSource::FindForBuilding(World, I->BuildingId);
		// in-place (Mode A) interiors overlap their own exterior: physical == logical. Only a REMOTE interior is remapped.
		if (!Src || FVector::Dist2D(Src->GetActorLocation(), I->GetActorLocation()) < 10000.f)
		{
			continue;
		}
		R.bInExpandedInterior = true;
		R.BuildingId = I->BuildingId;
		R.InteriorLocal = Local;
		R.LogicalLocation = FVector(Src->GetActorLocation().X, Src->GetActorLocation().Y, PhysicalLocation.Z);
		R.LogicalYawOffset = Src->GetActorRotation().Yaw - I->GetActorRotation().Yaw;
		break;
	}
	return R;
}

// ------------------------------------------------------------------------------------------------ perspective-validation hooks (test only)

namespace
{
	bool HasPortalTestSwitch()
	{
		const TCHAR* Cmd = FCommandLine::Get();
		return FParse::Param(Cmd, TEXT("TricityPortalFirstPerson")) || FParse::Param(Cmd, TEXT("TricityPortalDepthMarkers"))
			|| FCString::Stristr(Cmd, TEXT("TricityPortalCamProgram=")) != nullptr;
	}
}

bool UTricityPortalTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && HasPortalTestSwitch();
}

void UTricityPortalTestSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	const TCHAR* Cmd = FCommandLine::Get();
	bFirstPerson = FParse::Param(Cmd, TEXT("TricityPortalFirstPerson"));
	bMarkers = FParse::Param(Cmd, TEXT("TricityPortalDepthMarkers"));
	FString Prog;
	if (FParse::Value(Cmd, TEXT("TricityPortalCamProgram="), Prog, false))
	{
		Prog.TrimQuotesInline();
		TArray<FString> Steps;
		Prog.ParseIntoArray(Steps, TEXT(";"));
		for (const FString& S : Steps)
		{
			TArray<FString> F;
			S.ParseIntoArray(F, TEXT(":"));
			if (F.Num() == 3 || F.Num() == 5)
			{
				FStep St;
				St.T = FCString::Atof(*F[0]); St.Yaw = FCString::Atof(*F[1]); St.Eye = FCString::Atof(*F[2]);
				if (F.Num() == 5) { St.Dist = FCString::Atof(*F[3]); St.Lat = FCString::Atof(*F[4]); }
				Program.Add(St);
			}
		}
		Program.Sort([](const FStep& A, const FStep& B) { return A.T < B.T; });
	}
	UE_LOG(LogTricityPortal, Display, TEXT("[TricityPortalTest] enabled: firstPerson=%d markers=%d programSteps=%d"), bFirstPerson ? 1 : 0, bMarkers ? 1 : 0, Program.Num());
}

void UTricityPortalTestSubsystem::ApplyFirstPerson(APawn* Pawn)
{
	if (USpringArmComponent* Arm = Pawn->FindComponentByClass<USpringArmComponent>())
	{
		// ThirdPerson boom origin sits at the capsule centre (~97 cm above the floor); +64 cm = ~1.6 m standing eye height
		Arm->TargetArmLength = 0.f;
		Arm->SocketOffset = FVector::ZeroVector;
		Arm->bDoCollisionTest = false;
		Arm->TargetOffset = FVector(0.f, 0.f, 64.f + EyeOffsetCm);
	}
	if (ACharacter* C = Cast<ACharacter>(Pawn))
	{
		if (USkeletalMeshComponent* Mesh = C->GetMesh()) { Mesh->SetOwnerNoSee(true); }
	}
}

void UTricityPortalTestSubsystem::SpawnMarkers(ATricityPortalWindow* Window)
{
	// poles outside the EXTERIOR window, alternating sides so they don't occlude each other; real exterior-world actors
	static const float Dist[] = { 200.f, 500.f, 1000.f, 2500.f, 5000.f };
	static const FLinearColor Col[] = { FLinearColor::Red, FLinearColor::Green, FLinearColor::Blue, FLinearColor::Yellow, FLinearColor(1.f, 0.f, 1.f) };
	UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (!Cyl) { return; }
	const FTransform A = Window->ExteriorAnchor;
	const FVector Fwd = A.GetRotation().GetForwardVector(), Right = A.GetRotation().GetRightVector();
	const float GroundZ = A.GetLocation().Z - 160.f;
	FString Lines;
	for (int32 i = 0; i < 5; ++i)
	{
		const float D = Dist[i];
		const float HalfVisible = (Window->ApertureCm.X * 0.5f) * (D + 300.f) / 300.f;     // visible half-width at D from ~3 m behind
		const float Lat = (i % 2 == 0 ? -1.f : 1.f) * 0.35f * HalfVisible;
		const FVector Loc = A.GetLocation() + Fwd * D + Right * Lat;
		AStaticMeshActor* M = GetWorld()->SpawnActor<AStaticMeshActor>(FVector(Loc.X, Loc.Y, GroundZ + 150.f), FRotator::ZeroRotator);
		if (!M) { continue; }
		UStaticMeshComponent* C = M->GetStaticMeshComponent();
		C->SetMobility(EComponentMobility::Movable);
		C->SetStaticMesh(Cyl);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		M->SetActorScale3D(FVector(0.4f, 0.4f, 3.f));                                     // 40 cm x 3 m pole
		if (Base)
		{
			UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Base, M);
			Mid->SetVectorParameterValue(TEXT("Color"), Col[i]);
			C->SetMaterial(0, Mid);
		}
		Lines += FString::Printf(TEXT("%s{\"d_cm\":%.0f,\"lat_cm\":%.1f,\"loc\":[%.2f,%.2f,%.2f],\"color\":[%.0f,%.0f,%.0f]}"), Lines.IsEmpty() ? TEXT("") : TEXT(","),
			D, Lat, Loc.X, Loc.Y, GroundZ + 150.f, Col[i].R * 255, Col[i].G * 255, Col[i].B * 255);
	}
	FString Dir;
	if (FParse::Value(FCommandLine::Get(), TEXT("TricityPortalDiag="), Dir))
	{
		FFileHelper::SaveStringToFile(FString::Printf(TEXT("{\"window\":\"%s\",\"pole_height_cm\":300,\"pole_diameter_cm\":40,\"markers\":[%s]}"), *Window->WindowId, *Lines),
			*FPaths::Combine(Dir, FString::Printf(TEXT("markers_%s.json"), *Window->WindowId)));
	}
	UE_LOG(LogTricityPortalTest, Display, TEXT("[TricityPortalTest] depth markers for %s: [%s]"), *Window->WindowId, *Lines);
}

void UTricityPortalTestSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Now += DeltaTime;
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (bFirstPerson && Pawn) { ApplyFirstPerson(Pawn); }

	SinceScan += DeltaTime;
	if (SinceScan < 0.25f) { return; }
	SinceScan = 0.f;
	TArray<ATricityPortalWindow*> Active;
	for (TActorIterator<ATricityPortalWindow> It(World); It; ++It)
	{
		if (bMarkers && !MarkedWindows.Contains(It->WindowId))
		{
			MarkedWindows.Add(It->WindowId);
			SpawnMarkers(*It);
		}
		if (It->IsCaptureActive()) { Active.Add(*It); }
	}
	if (T0 < 0.0 && Active.Num() > 0 && PC)
	{
		T0 = Now;
		BaseYaw = PC->GetControlRotation().Yaw;
		UE_LOG(LogTricityPortalTest, Display, TEXT("[TricityPortalTest] program clock started (first active window), base yaw %.2f"), BaseYaw);
	}
	if (T0 < 0.0 || !PC || NextStep >= Program.Num() || Now - T0 < Program[NextStep].T) { return; }
	const FStep& S = Program[NextStep++];
	FRotator R = PC->GetControlRotation();
	R.Yaw = BaseYaw + S.Yaw;
	R.Pitch = 0.f;
	if (S.Dist >= 0.f && Pawn)
	{
		// place the viewer in front of WIN_001's interior anchor (+X of the anchor points away from the viewer, into the window)
		ATricityPortalWindow* W = nullptr;
		for (TActorIterator<ATricityPortalWindow> It(World); It; ++It) { if (It->WindowId == TEXT("WIN_001")) { W = *It; break; } }
		if (W)
		{
			const FVector Eye = W->GetActorTransform().TransformPosition(FVector(-S.Dist, S.Lat, 0.f));
			Pawn->SetActorLocation(FVector(Eye.X, Eye.Y, Pawn->GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics);
			if (UPawnMovementComponent* Mv = Pawn->GetMovementComponent()) { Mv->StopMovementImmediately(); }
			R.Yaw = W->GetActorRotation().Yaw + S.Yaw;
		}
	}
	PC->SetControlRotation(R);
	EyeOffsetCm = S.Eye;
	const FString Tag = S.Dist >= 0.f
		? FString::Printf(TEXT("step%02d_d%.0f_lat%+.0f_yaw%+.0f_eye%+.0f"), NextStep, S.Dist, S.Lat, S.Yaw, S.Eye)
		: FString::Printf(TEXT("step%02d_t%.1f_yaw%+.0f_eye%+.0f"), NextStep, S.T, S.Yaw, S.Eye);
	// every window: one that activates right after this step's teleport dumps on its next captures; inactive ones never capture
	for (TActorIterator<ATricityPortalWindow> It(World); It; ++It) { It->RequestDiagDump(Tag); }
	UE_LOG(LogTricityPortalTest, Display, TEXT("[TricityPortalTest] step %s applied (pawn %s at %s, %d active windows)"), *Tag,
		Pawn ? *Pawn->GetName() : TEXT("-"), Pawn ? *Pawn->GetActorLocation().ToString() : TEXT("-"), Active.Num());
}
