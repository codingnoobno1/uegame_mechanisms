#include "TricitySaveComposition.h"

#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "HAL/IConsoleManager.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "TricityBuildingInterior.h"
#include "TricityEnvironmentSubsystem.h"
#include "TricityGameSave.h"
#include "TricityMapDataSubsystem.h"
#include "TricityNotice.h"
#include "TricityPortal.h"
#include "TricityRestPoint.h"
#include "TricityRestoreSubsystem.h"
#include "TricitySaveProvider.h"
#include "TricitySaveSubsystem.h"
#include "TricityStorySubsystem.h"
#include "TricityUIManagerSubsystem.h"
#include "TricityVehicleEnterExit.h"
#include "TricityWeatherTypes.h"
#include "WheeledVehiclePawn.h"

DEFINE_LOG_CATEGORY_STATIC(LogTricitySaveComp, Log, All);

#define LOCTEXT_NAMESPACE "TricitySaveComp"

namespace TricitySaveCompPrivate
{
	constexpr float MaxSaveSpeedKph = 15.f;

	APawn* PlayerPawn(const UWorld* World)
	{
		const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
		return PC ? PC->GetPawn() : nullptr;
	}

	float SpeedKph(const APawn* Pawn)
	{
		if (!Pawn)
		{
			return 0.f;
		}
		return Pawn->GetVelocity().Size() * 0.036f;
	}

	bool IsFalling(const APawn* Pawn)
	{
		const ACharacter* Character = Cast<ACharacter>(Pawn);
		const UCharacterMovementComponent* Move = Character ? Character->GetCharacterMovement() : nullptr;
		return Move && Move->IsFalling();
	}

	TArray<TSharedPtr<FJsonValue>> Vec3Json(const FVector& V)
	{
		return {
			MakeShared<FJsonValueNumber>(V.X),
			MakeShared<FJsonValueNumber>(V.Y),
			MakeShared<FJsonValueNumber>(V.Z)
		};
	}

	bool ReadVec3(const FJsonObject& Object, const TCHAR* Field, FVector& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Arr = nullptr;
		double X = 0, Y = 0, Z = 0;
		if (!Object.TryGetArrayField(Field, Arr) || Arr->Num() != 3
			|| !(*Arr)[0]->TryGetNumber(X) || !(*Arr)[1]->TryGetNumber(Y) || !(*Arr)[2]->TryGetNumber(Z))
		{
			return false;
		}
		Out = FVector(X, Y, Z);
		return true;
	}

	FString DescribeHours(float Hours)
	{
		if (Hours < 0.f)
		{
			return TEXT("--:--");
		}
		const int32 Minutes = FMath::RoundToInt(FMath::Fmod(Hours, 24.f) * 60.f) % (24 * 60);
		return FString::Printf(TEXT("%02d:%02d"), Minutes / 60, Minutes % 60);
	}
}

// ------------------------------------------------------------------------------------------------ environment

class FTricityEnvironmentSaveProvider final : public ITricitySaveProvider
{
public:
	explicit FTricityEnvironmentSaveProvider(UWorld& InWorld) : World(&InWorld) {}

	virtual FName GetSectionId() const override { return TEXT("environment"); }
	virtual ETricityRestorePhase GetRestorePhase() const override { return ETricityRestorePhase::Environment; }
	virtual int32 GetRestoreOrder() const override { return 0; }

	virtual bool CaptureSection(FJsonObject& OutSection, FTricitySaveHeader& InOutHeader) override
	{
		UTricityEnvironmentSubsystem* Env = World.IsValid() ? World->GetSubsystem<UTricityEnvironmentSubsystem>() : nullptr;
		if (!Env || !Env->IsDirectorActive())
		{
			return false;
		}
		const FString Preset = UTricityEnvironmentSubsystem::GetPresetName(Env->GetActivePreset());
		const float Hours = Env->GetCurrentWeatherState().TimeOfDayHours;
		OutSection.SetBoolField(TEXT("director"), true);
		OutSection.SetStringField(TEXT("preset"), Preset);
		OutSection.SetNumberField(TEXT("hours"), Hours);
		OutSection.SetNumberField(TEXT("road_wetness"), Env->GetCurrentRoadWetness());
		OutSection.SetNumberField(TEXT("puddles"), Env->GetCurrentPuddleIntensity());
		InOutHeader.WeatherName = Preset;
		InOutHeader.TimeOfDayHours = Hours;
		InOutHeader.TravelOptions.RemoveAll([](const FString& Option) { return Option.StartsWith(TEXT("TricityWeather=")); });
		InOutHeader.TravelOptions.Add(FString::Printf(TEXT("TricityWeather=%s"), *Preset));
		return true;
	}

	virtual void BeginRestore(const FTricityRestoreContext& Context, const TSharedPtr<FJsonObject>& Section) override
	{
		bApplied = false;
		PendingPreset.Reset();
		PendingHours = -1.f;
		if (Context.NewGame)
		{
			PendingPreset = Context.NewGame->Weather;
			PendingHours = Context.NewGame->TimeOfDayHours;
		}
		else if (Section.IsValid())
		{
			Section->TryGetStringField(TEXT("preset"), PendingPreset);
			double Hours = PendingHours;
			if (Section->TryGetNumberField(TEXT("hours"), Hours))
			{
				PendingHours = static_cast<float>(Hours);
			}
		}
		else if (Context.Save)
		{
			PendingPreset = Context.Save->Header.WeatherName;
			PendingHours = Context.Save->Header.TimeOfDayHours;
		}
	}

	virtual ETricityRestoreStatus TickRestore(const FTricityRestoreContext& Context, float DeltaSeconds) override
	{
		if (bApplied)
		{
			return ETricityRestoreStatus::Done;
		}
		UWorld* LiveWorld = Context.World ? Context.World : World.Get();
		UTricityEnvironmentSubsystem* Env = LiveWorld ? LiveWorld->GetSubsystem<UTricityEnvironmentSubsystem>() : nullptr;
		if (!Env)
		{
			return ETricityRestoreStatus::Done;
		}
		if (!Env->IsDirectorActive())
		{
			Env->ActivateDirector();
			return ETricityRestoreStatus::Pending;
		}
		ETricityWeatherPreset Preset = ETricityWeatherPreset::ClearSummerDay;
		if (!PendingPreset.IsEmpty() && UTricityEnvironmentSubsystem::ParsePresetName(PendingPreset, Preset))
		{
			Env->SetPresetImmediate(Preset);
		}
		if (PendingHours >= 0.f)
		{
			Env->SetTimeOfDayWithDayNight(PendingHours);
		}
		bApplied = true;
		UE_LOG(LogTricitySaveComp, Display, TEXT("[TricitySave] environment -> %s at %s"),
			*PendingPreset, *TricitySaveCompPrivate::DescribeHours(PendingHours));
		return ETricityRestoreStatus::Done;
	}

	virtual FText GetRestoreStatusText() const override
	{
		return LOCTEXT("EnvStatus", "Setting the sky");
	}

private:
	TWeakObjectPtr<UWorld> World;
	FString PendingPreset;
	float PendingHours = -1.f;
	bool bApplied = false;
};

// ------------------------------------------------------------------------------------------------ placement

class FTricityPlacementSaveProvider final : public ITricitySaveProvider
{
public:
	explicit FTricityPlacementSaveProvider(UWorld& InWorld, const FTricityStartPointsCatalog& InCatalog)
		: World(&InWorld), Catalog(&InCatalog)
	{
	}

	virtual FName GetSectionId() const override { return TEXT("placement"); }
	virtual int32 GetSectionVersion() const override { return 1; }
	virtual ETricityRestorePhase GetRestorePhase() const override { return ETricityRestorePhase::Placement; }
	virtual int32 GetRestoreOrder() const override { return 0; }

	virtual bool CanSave(FText& OutReason) const override
	{
		using namespace TricitySaveCompPrivate;
		const APawn* Pawn = PlayerPawn(World.Get());
		if (!Pawn)
		{
			OutReason = LOCTEXT("NoPawn", "There's no player to save.");
			return false;
		}
		if (IsFalling(Pawn))
		{
			OutReason = LOCTEXT("Falling", "Land first.");
			return false;
		}
		if (SpeedKph(Pawn) > MaxSaveSpeedKph)
		{
			OutReason = LOCTEXT("TooFast", "Slow down below 15 km/h to save.");
			return false;
		}
		return true;
	}

	virtual bool CaptureSection(FJsonObject& OutSection, FTricitySaveHeader& InOutHeader) override
	{
		using namespace TricitySaveCompPrivate;
		UWorld* Live = World.Get();
		APawn* Pawn = PlayerPawn(Live);
		if (!Live || !Pawn)
		{
			return false;
		}
		const FTricityLogicalLocation Logical = UTricityPortalSubsystem::ResolveLogicalLocation(Live, Pawn->GetActorLocation());
		const bool bInVehicle = Pawn->IsA<AWheeledVehiclePawn>();
		OutSection.SetBoolField(TEXT("on_foot"), !bInVehicle);
		OutSection.SetNumberField(TEXT("yaw"), Pawn->GetActorRotation().Yaw);
		if (const APlayerController* PC = Cast<APlayerController>(Pawn->GetController()))
		{
			OutSection.SetNumberField(TEXT("control_yaw"), PC->GetControlRotation().Yaw);
		}
		if (Logical.bInExpandedInterior)
		{
			OutSection.SetObjectField(TEXT("interior"), MakeInteriorObject(Logical, Pawn->GetActorRotation().Yaw));
		}
		else
		{
			OutSection.SetArrayField(TEXT("pawn"), Vec3Json(Pawn->GetActorLocation()));
		}
		if (bInVehicle)
		{
			OutSection.SetStringField(TEXT("vehicle_class"), Pawn->GetClass()->GetPathName());
			OutSection.SetArrayField(TEXT("vehicle"), Vec3Json(Pawn->GetActorLocation()));
		}

		FString Place = InOutHeader.PlaceName;
		if (Place.IsEmpty())
		{
			if (Logical.bInExpandedInterior)
			{
				Place = Logical.BuildingId;
			}
			else if (UTricityMapDataSubsystem* Map = Live->GetGameInstance() ? Live->GetGameInstance()->GetSubsystem<UTricityMapDataSubsystem>() : nullptr)
			{
				Place = Map->GetRegionNameAtEnu(UTricityMapDataSubsystem::UnrealWorldCmToEnuM(Logical.LogicalLocation));
			}
		}
		InOutHeader.PlaceName = Place.IsEmpty() ? FString(TEXT("Tricity")) : Place;

		const FString Tag = Catalog ? TricityStartPoints::NearestM35Tag(*Catalog, Logical.LogicalLocation) : FString();
		if (!Tag.IsEmpty())
		{
			InOutHeader.TravelOptions.RemoveAll([](const FString& Option) { return Option.StartsWith(TEXT("M35Start=")); });
			InOutHeader.TravelOptions.Add(FString::Printf(TEXT("M35Start=%s"), *Tag));
		}
		return true;
	}

	virtual void BeginRestore(const FTricityRestoreContext& Context, const TSharedPtr<FJsonObject>& Section) override
	{
		Mode = EMode::None;
		WaitSeconds = 0.f;
		FallbackStep = 0;
		Interior.Reset();
		if (Context.NewGame)
		{
			StartId = Context.NewGame->StartId;
			Mode = EMode::NewGame;
			return;
		}
		SectionJson = Section;
		Mode = Section.IsValid() ? EMode::Saved : EMode::None;
	}

	virtual ETricityRestoreStatus TickRestore(const FTricityRestoreContext& Context, float DeltaSeconds) override
	{
		WaitSeconds += DeltaSeconds;
		UWorld* Live = Context.World ? Context.World : World.Get();
		APawn* Pawn = TricitySaveCompPrivate::PlayerPawn(Live);
		if (!Live || !Pawn)
		{
			return WaitSeconds < 8.f ? ETricityRestoreStatus::Pending : ETricityRestoreStatus::Failed;
		}
		if (Mode == EMode::NewGame)
		{
			return TickNewGame(Live, Pawn);
		}
		if (Mode == EMode::Saved)
		{
			return TickSaved(Live, Pawn);
		}
		return ETricityRestoreStatus::Done;
	}

	virtual void AbortRestore(const FTricityRestoreContext& Context) override
	{
		UE_LOG(LogTricitySaveComp, Warning, TEXT("[TricitySave] placement timed out after %.1fs (fallback step %d)"), WaitSeconds, FallbackStep);
	}

	virtual FText GetRestoreStatusText() const override
	{
		return Mode == EMode::NewGame ? LOCTEXT("PlaceNew", "Placing you") : LOCTEXT("PlaceLoad", "Finding your spot");
	}

private:
	enum class EMode : uint8 { None, NewGame, Saved };

	static TSharedRef<FJsonObject> MakeInteriorObject(const FTricityLogicalLocation& Logical, float Yaw)
	{
		TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetStringField(TEXT("building_id"), Logical.BuildingId);
		Object->SetArrayField(TEXT("local"), TricitySaveCompPrivate::Vec3Json(Logical.InteriorLocal));
		Object->SetNumberField(TEXT("yaw"), Yaw);
		return Object;
	}

	ETricityRestoreStatus TickNewGame(UWorld* Live, APawn* Pawn)
	{
		const FTricityStartPoint* Start = Catalog ? Catalog->FindStart(StartId) : nullptr;
		if (!Start && Catalog)
		{
			Start = Catalog->FindStart(TEXT("marbella_home"));
		}
		if (!Start)
		{
			UE_LOG(LogTricitySaveComp, Warning, TEXT("[TricitySave] start %s missing; leaving the PlayerStart"), *StartId);
			return ETricityRestoreStatus::Done;
		}
		if (Start->Kind.Equals(TEXT("interior"), ESearchCase::IgnoreCase))
		{
			return PlaceInterior(Live, Pawn, Start->BuildingId, Start->LocalCm, Start->YawDegrees);
		}
		if (Start->Kind.Equals(TEXT("world"), ESearchCase::IgnoreCase))
		{
			PlaceWorld(Pawn, Start->WorldCm, Start->YawDegrees);
			SuppressStartOnFootIfNeeded(Live, false);
			return ETricityRestoreStatus::Done;
		}
		// m35: ChoosePlayerStart already picked the tagged start
		return ETricityRestoreStatus::Done;
	}

	ETricityRestoreStatus TickSaved(UWorld* Live, APawn* Pawn)
	{
		using namespace TricitySaveCompPrivate;
		if (!SectionJson.IsValid())
		{
			return ETricityRestoreStatus::Done;
		}
		const TSharedPtr<FJsonObject>* InteriorObj = nullptr;
		if (SectionJson->TryGetObjectField(TEXT("interior"), InteriorObj))
		{
			FString BuildingId;
			FVector Local;
			double Yaw = Pawn->GetActorRotation().Yaw;
			(*InteriorObj)->TryGetStringField(TEXT("building_id"), BuildingId);
			ReadVec3(**InteriorObj, TEXT("local"), Local);
			(*InteriorObj)->TryGetNumberField(TEXT("yaw"), Yaw);
			return PlaceInterior(Live, Pawn, BuildingId, Local, static_cast<float>(Yaw));
		}

		FVector PawnLoc = Pawn->GetActorLocation();
		double Yaw = Pawn->GetActorRotation().Yaw;
		ReadVec3(*SectionJson, TEXT("pawn"), PawnLoc);
		SectionJson->TryGetNumberField(TEXT("yaw"), Yaw);
		bool bOnFoot = true;
		SectionJson->TryGetBoolField(TEXT("on_foot"), bOnFoot);
		if (FallbackStep == 0)
		{
			PlaceWorld(Pawn, PawnLoc, static_cast<float>(Yaw));
			SuppressStartOnFootIfNeeded(Live, !bOnFoot);
			++FallbackStep;
			return ETricityRestoreStatus::Pending;
		}
		if (WaitSeconds < 2.f)
		{
			return ETricityRestoreStatus::Pending; // let streaming catch the teleport
		}
		const float Err = FVector::Dist(Pawn->GetActorLocation(), PawnLoc);
		if (Err > 150.f && FallbackStep < 3)
		{
			UE_LOG(LogTricitySaveComp, Warning, TEXT("[TricitySave] placement drifted %.0f cm; retrying"), Err);
			PlaceWorld(Pawn, PawnLoc, static_cast<float>(Yaw));
			++FallbackStep;
			return ETricityRestoreStatus::Pending;
		}
		if (Err > 100.f)
		{
			TricityNotice::Show(LOCTEXT("PlaceApprox", "Loaded nearby"),
				LOCTEXT("PlaceApproxBody", "Your exact spot wasn't ready, so you were placed as close as possible."),
				TricityNotice::EKind::Warning, 5.f);
		}
		return ETricityRestoreStatus::Done;
	}

	ETricityRestoreStatus PlaceInterior(UWorld* Live, APawn* Pawn, const FString& BuildingId, const FVector& LocalCm, float Yaw)
	{
		ATricityBuildingInterior* Found = Interior.Get();
		if (!Found)
		{
			for (TActorIterator<ATricityBuildingInterior> It(Live); It; ++It)
			{
				if (It->BuildingId == BuildingId)
				{
					Found = *It;
					break;
				}
			}
			Interior = Found;
		}
		if (!Found)
		{
			UE_LOG(LogTricitySaveComp, Warning, TEXT("[TricitySave] interior %s isn't in the world"), *BuildingId);
			return WaitSeconds < 12.f ? ETricityRestoreStatus::Pending : ETricityRestoreStatus::Failed;
		}
		if (!Found->IsEntrySafe())
		{
			Found->RequestInteriorNow();
			Found->AddRetainRequest(TEXT("save_restore"));
			return WaitSeconds < 25.f ? ETricityRestoreStatus::Pending : ETricityRestoreStatus::Failed;
		}
		Found->AddRetainRequest(TEXT("save_restore"));
		if (UTricityPortalSubsystem* Portal = Live->GetSubsystem<UTricityPortalSubsystem>())
		{
			Portal->RegisterInteriorOccupant(BuildingId, Pawn, TEXT("save_restore"));
		}
		const FVector WorldPos = Found->GetActorTransform().TransformPosition(LocalCm);
		const FRotator Rot(0.f, Yaw, 0.f);
		Pawn->SetActorLocationAndRotation(WorldPos, Rot, false, nullptr, ETeleportType::TeleportPhysics);
		if (AController* Controller = Pawn->GetController())
		{
			Controller->SetControlRotation(Rot);
		}
		SuppressStartOnFootIfNeeded(Live, false);
		UE_LOG(LogTricitySaveComp, Display, TEXT("[TricitySave] placed inside %s at local %s (world %s)"),
			*BuildingId, *LocalCm.ToCompactString(), *WorldPos.ToCompactString());
		Mode = EMode::None;
		return ETricityRestoreStatus::Done;
	}

	static void PlaceWorld(APawn* Pawn, const FVector& WorldCm, float Yaw)
	{
		const FRotator Rot(0.f, Yaw, 0.f);
		Pawn->SetActorLocationAndRotation(WorldCm, Rot, false, nullptr, ETeleportType::TeleportPhysics);
		if (AController* Controller = Pawn->GetController())
		{
			Controller->SetControlRotation(Rot);
		}
	}

	static void SuppressStartOnFootIfNeeded(UWorld* Live, bool bKeepInVehicle)
	{
		if (!bKeepInVehicle)
		{
			return;
		}
		if (UTricityVehicleEnterExitSubsystem* EnterExit = Live->GetSubsystem<UTricityVehicleEnterExitSubsystem>())
		{
			EnterExit->SuppressStartOnFoot();
		}
	}

	TWeakObjectPtr<UWorld> World;
	const FTricityStartPointsCatalog* Catalog = nullptr;
	EMode Mode = EMode::None;
	FString StartId;
	TSharedPtr<FJsonObject> SectionJson;
	TWeakObjectPtr<ATricityBuildingInterior> Interior;
	float WaitSeconds = 0.f;
	int32 FallbackStep = 0;
};

// ------------------------------------------------------------------------------------------------ hotkeys

class FTricitySaveHotkeyProcessor final : public IInputProcessor
{
public:
	explicit FTricitySaveHotkeyProcessor(UWorld& InWorld) : World(&InWorld) {}

	virtual void Tick(const float, FSlateApplication&, TSharedRef<ICursor>) override {}
	virtual bool HandleMouseMoveEvent(FSlateApplication&, const FPointerEvent&) override { return false; }
	virtual bool HandleMouseButtonDownEvent(FSlateApplication&, const FPointerEvent&) override { return false; }
	virtual bool HandleMouseButtonUpEvent(FSlateApplication&, const FPointerEvent&) override { return false; }
	virtual bool HandleMouseButtonDoubleClickEvent(FSlateApplication&, const FPointerEvent&) override { return false; }
	virtual bool HandleMouseWheelOrGestureEvent(FSlateApplication&, const FPointerEvent&, const FPointerEvent*) override { return false; }
	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& Event) override
	{
		if (Event.IsRepeat() || !World.IsValid())
		{
			return false;
		}
		UTricitySaveSubsystem* Saves = UTricitySaveSubsystem::Get(World.Get());
		if (!Saves)
		{
			return false;
		}
		FText Message;
		if (Event.GetKey() == EKeys::F5)
		{
			const bool bOk = Saves->QuickSave(Message);
			TricityNotice::Show(bOk ? LOCTEXT("QuickSaved", "Quick save") : LOCTEXT("QuickSaveFail", "Couldn't quick save"),
				Message, bOk ? TricityNotice::EKind::Success : TricityNotice::EKind::Warning, 3.f);
			return true;
		}
		if (Event.GetKey() == EKeys::F9)
		{
			const bool bOk = Saves->QuickLoad(Message);
			TricityNotice::Show(bOk ? LOCTEXT("QuickLoad", "Quick load") : LOCTEXT("QuickLoadFail", "Couldn't quick load"),
				Message, bOk ? TricityNotice::EKind::Info : TricityNotice::EKind::Warning, 3.f);
			return true;
		}
		return false;
	}

private:
	TWeakObjectPtr<UWorld> World;
};

// ------------------------------------------------------------------------------------------------ subsystem

bool UTricitySaveCompositionSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UTricitySaveCompositionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	TArray<FString> Problems;
	if (!TricityStartPoints::LoadCatalog(Catalog, Problems))
	{
		for (const FString& Problem : Problems)
		{
			UE_LOG(LogTricitySaveComp, Warning, TEXT("[TricitySave] start points: %s"), *Problem);
		}
	}
	else
	{
		UE_LOG(LogTricitySaveComp, Display, TEXT("[TricitySave] %d starts, %d rest points"), Catalog.Starts.Num(), Catalog.RestPoints.Num());
	}
}

void UTricitySaveCompositionSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	EnsureTravelHandler();

	if (UTricitySaveSubsystem* Saves = UTricitySaveSubsystem::Get(&InWorld))
	{
		EnvironmentProvider = MakeShared<FTricityEnvironmentSaveProvider>(InWorld);
		PlacementProvider = MakeShared<FTricityPlacementSaveProvider>(InWorld, Catalog);
		Saves->RegisterProvider(EnvironmentProvider.ToSharedRef());
		Saves->RegisterProvider(PlacementProvider.ToSharedRef());
	}
	RegisterHotkeys();
	RegisterConsoleCommands();
	SpawnRestPoints();
}

void UTricitySaveCompositionSubsystem::Deinitialize()
{
	UnregisterHotkeys();
	if (UWorld* World = GetWorld())
	{
		if (UTricitySaveSubsystem* Saves = UTricitySaveSubsystem::Get(World))
		{
			Saves->UnregisterProvider(EnvironmentProvider.Get());
			Saves->UnregisterProvider(PlacementProvider.Get());
		}
	}
	EnvironmentProvider.Reset();
	PlacementProvider.Reset();
	for (IConsoleObject* Command : ConsoleCommands)
	{
		IConsoleManager::Get().UnregisterConsoleObject(Command);
	}
	ConsoleCommands.Reset();
	Super::Deinitialize();
}

void UTricitySaveCompositionSubsystem::Tick(float DeltaTime)
{
}

TStatId UTricitySaveCompositionSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTricitySaveCompositionSubsystem, STATGROUP_Tickables);
}

bool UTricitySaveCompositionSubsystem::IsTickable() const
{
	return false;
}

bool UTricitySaveCompositionSubsystem::MakeFreeRoamRequest(const FString& StartId, float Hours, const FString& Weather, FTricityNewGameRequest& OutRequest) const
{
	const FTricityStartPoint* Start = Catalog.FindStart(StartId.IsEmpty() ? TEXT("marbella_home") : StartId);
	if (!Start || !Start->bFreeRoam)
	{
		return false;
	}
	OutRequest = FTricityNewGameRequest();
	OutRequest.PlayMode = ETricityPlayMode::FreeRoam;
	OutRequest.MapPackage = TEXT("/Game/Tricity_UT/MasterWorld/Dev/LV_Tricity_World");
	OutRequest.StartId = Start->Id;
	OutRequest.TimeOfDayHours = Hours;
	OutRequest.Weather = Weather.IsEmpty() ? FString(TEXT("ClearSummerDay")) : Weather;
	OutRequest.DisplayName = Start->DisplayName.ToString();
	OutRequest.TravelOptions.Add(FString::Printf(TEXT("TricityWeather=%s"), *OutRequest.Weather));
	if (!Start->M35Tag.IsEmpty())
	{
		OutRequest.TravelOptions.Add(FString::Printf(TEXT("M35Start=%s"), *Start->M35Tag));
	}
	return true;
}

void UTricitySaveCompositionSubsystem::EnsureTravelHandler()
{
	UGameInstance* GI = GetWorld() ? GetWorld()->GetGameInstance() : nullptr;
	UTricitySaveSubsystem* Saves = GI ? GI->GetSubsystem<UTricitySaveSubsystem>() : nullptr;
	UTricityUIManagerSubsystem* UI = GI ? GI->GetSubsystem<UTricityUIManagerSubsystem>() : nullptr;
	if (!Saves || !UI || bTravelBound)
	{
		return;
	}
	TWeakObjectPtr<UTricityUIManagerSubsystem> WeakUI(UI);
	Saves->SetTravelHandler(FTricityTravelHandler::CreateLambda([WeakUI](const FString& Url, const FString& DisplayName)
	{
		UTricityUIManagerSubsystem* Live = WeakUI.Get();
		return Live && Live->RequestLevelTravel(Url, DisplayName, true);
	}));
	bTravelBound = true;
}

void UTricitySaveCompositionSubsystem::SpawnRestPoints()
{
	UWorld* World = GetWorld();
	if (!World || bRestSpawned)
	{
		return;
	}
	bRestSpawned = true;
	for (const FTricityRestPointDef& Def : Catalog.RestPoints)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ATricityRestPoint* Rest = World->SpawnActor<ATricityRestPoint>(ATricityRestPoint::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
		if (Rest)
		{
			Rest->Configure(Def);
		}
	}
}

void UTricitySaveCompositionSubsystem::RegisterHotkeys()
{
	if (!FSlateApplication::IsInitialized() || HotkeyProcessor.IsValid() || !GetWorld())
	{
		return;
	}
	HotkeyProcessor = MakeShared<FTricitySaveHotkeyProcessor>(*GetWorld());
	FSlateApplication::Get().RegisterInputPreProcessor(HotkeyProcessor, 1);
}

void UTricitySaveCompositionSubsystem::UnregisterHotkeys()
{
	if (HotkeyProcessor.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(HotkeyProcessor);
	}
	HotkeyProcessor.Reset();
}

void UTricitySaveCompositionSubsystem::RegisterConsoleCommands()
{
	if (IConsoleManager::Get().FindConsoleObject(TEXT("tricity.newgame")))
	{
		return;
	}
	TWeakObjectPtr<UTricitySaveCompositionSubsystem> WeakThis(this);
	ConsoleCommands.Add(IConsoleManager::Get().RegisterConsoleCommand(
		TEXT("tricity.newgame"),
		TEXT("tricity.newgame <story|free> [start] [hours] [weather]"),
		FConsoleCommandWithArgsDelegate::CreateLambda([WeakThis](const TArray<FString>& Args)
		{
			UTricitySaveCompositionSubsystem* Self = WeakThis.Get();
			UWorld* World = Self ? Self->GetWorld() : nullptr;
			UTricitySaveSubsystem* Saves = UTricitySaveSubsystem::Get(World);
			if (!Self || !Saves || Args.Num() < 1)
			{
				UE_LOG(LogTricitySaveComp, Display, TEXT("[TricitySave] usage: tricity.newgame <story|free> [start] [hours] [weather]"));
				return;
			}
			FTricityNewGameRequest Request;
			FText Message;
			const FString Mode = Args[0].ToLower();
			if (Mode == TEXT("story"))
			{
				UTricityStorySubsystem* Story = World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<UTricityStorySubsystem>() : nullptr;
				const FName Chapter = Args.Num() > 1 ? FName(*Args[1]) : NAME_None;
				if (!Story || !Story->MakeNewGameRequest(Chapter, Request))
				{
					UE_LOG(LogTricitySaveComp, Warning, TEXT("[TricitySave] story chapter isn't playable"));
					return;
				}
			}
			else
			{
				const FString Start = Args.Num() > 1 ? Args[1] : TEXT("marbella_home");
				const float Hours = Args.Num() > 2 ? FCString::Atof(*Args[2]) : 9.5f;
				const FString Weather = Args.Num() > 3 ? Args[3] : TEXT("ClearSummerDay");
				if (!Self->MakeFreeRoamRequest(Start, Hours, Weather, Request))
				{
					UE_LOG(LogTricitySaveComp, Warning, TEXT("[TricitySave] free-roam start %s isn't available"), *Start);
					return;
				}
			}
			Saves->StartNewGame(Request, Message);
			UE_LOG(LogTricitySaveComp, Display, TEXT("[TricitySave] %s"), *Message.ToString());
		}), ECVF_Default));
}

#undef LOCTEXT_NAMESPACE
