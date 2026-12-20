#include "TricityM35.h"

#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Kismet/GameplayStatics.h"
#include "EnhancedInputSubsystems.h"
#include "InputMappingContext.h"
#include "Engine/LocalPlayer.h"
#include "Components/SpotLightComponent.h"
#include "WheeledVehiclePawn.h"
#include "Components/PointLightComponent.h"
#include "TricityGameSave.h"
#include "TricityMapDataSubsystem.h"
#include "TricitySaveSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogTricityArrival, Log, All);

ATricityArrivalZone::ATricityArrivalZone()
{
	Zone = CreateDefaultSubobject<UBoxComponent>(TEXT("Zone"));
	RootComponent = Zone;
	Zone->SetCollisionEnabled(ECollisionEnabled::NoCollision);   // pure query volume: never blocks or traps the vehicle
	Zone->SetHiddenInGame(true);
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.2f;
}

void ATricityArrivalZone::BeginPlay()
{
	Super::BeginPlay();
	Zone->SetBoxExtent(ZoneExtentCm);
	UE_LOG(LogTricityArrival, Display, TEXT("[TricityArrival] zone %s ready at %s extent %s (dest %s, autoSelect=%d)"), *DisplayName,
		*GetActorLocation().ToString(), *ZoneExtentCm.ToString(), *DestinationId.ToString(), bAutoSelectDestination ? 1 : 0);
}

void ATricityArrivalZone::TrySelectDestination(APawn* Pawn)
{
	UGameInstance* GI = GetGameInstance();
	UTricityMapDataSubsystem* Map = GI ? GI->GetSubsystem<UTricityMapDataSubsystem>() : nullptr;
	if (!Map)
	{
		return;
	}
	++SelectAttempts;
	const bool bOk = Map->SelectDestinationById(DestinationId, Pawn->GetActorLocation(), ETricityNavMode::Vehicle);
	const FTricityGpsLiveState& S = Map->GetGpsLiveState();
	if (bOk || SelectAttempts >= 30)
	{
		bDestinationSelected = true;
		UE_LOG(LogTricityArrival, Display, TEXT("[TricityArrival] GPS destination %s %s (route %.0f m, remaining %.0f m, corridor graph loaded=%d, attempts=%d)"),
			*DestinationId.ToString(), bOk ? TEXT("SELECTED") : TEXT("FAILED"), S.TotalRouteDistanceM, S.RemainingDistanceM,
			Map->IsCorridorGraphLoaded() ? 1 : 0, SelectAttempts);
	}
}

void ATricityArrivalZone::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UWorld* World = GetWorld();
	APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn || bArrived)
	{
		return;
	}
	const FVector Loc = Pawn->GetActorLocation();
	if (TripStart < 0.0)
	{
		TripStart = World->GetTimeSeconds();
	}
	if (bHaveLast)
	{
		const double Step = FVector::Dist(Loc, LastPawnLoc);
		if (Step < 5000.0) { TravelledCm += Step; }      // ignore teleports (> 50 m in one 0.2 s tick)
	}
	LastPawnLoc = Loc;
	bHaveLast = true;

	if (ArmState == 0)
	{
		const double StartDistM = FVector::Dist2D(Loc, GetActorLocation()) / 100.0;
		ArmState = StartDistM > MinTripStartDistanceM ? 1 : -1;
		UE_LOG(LogTricityArrival, Display, TEXT("[TricityArrival] zone %s %s (player starts %.0f m away)"), *DisplayName,
			ArmState > 0 ? TEXT("ARMED as trip destination") : TEXT("is the trip origin (idle)"), StartDistM);
	}
	if (ArmState < 0)
	{
		SetActorTickEnabled(false);
		return;
	}

	if (bAutoSelectDestination && !bDestinationSelected)
	{
		SinceSelectTry += DeltaSeconds;
		if (SinceSelectTry >= 1.f) { SinceSelectTry = 0.f; TrySelectDestination(Pawn); }
	}

	SinceProgressLog += DeltaSeconds;
	if (SinceProgressLog >= 10.f)
	{
		SinceProgressLog = 0.f;
		UE_LOG(LogTricityArrival, Display, TEXT("[TricityArrival] progress t=%.1f s travelled=%.0f m dist_to_zone=%.0f m speed=%.1f km/h"),
			World->GetTimeSeconds() - TripStart, TravelledCm / 100.0, FVector::Dist2D(Loc, GetActorLocation()) / 100.0, Pawn->GetVelocity().Size() * 0.036);
	}

	const bool bInside = Zone->Bounds.GetBox().IsInside(Loc);
	const float Kph = Pawn->GetVelocity().Size() * 0.036f;
	SlowInsideSeconds = (bInside && Kph <= ArrivalSpeedKph) ? SlowInsideSeconds + DeltaSeconds : 0.f;
	if (SlowInsideSeconds >= HoldSeconds)
	{
		bArrived = true;
		const double T = World->GetTimeSeconds() - TripStart;
		UE_LOG(LogTricityArrival, Display, TEXT("[TricityArrival] ARRIVED dest=%s name=\"%s\" trip_s=%.1f travelled_m=%.1f pawn=%s at %s"),
			*DestinationId.ToString(), *DisplayName, T, TravelledCm / 100.0, *Pawn->GetName(), *Loc.ToString());
		if (GEngine)
		{
			GEngine->AddOnScreenDebugMessage(-1, 15.f, FColor::Green,
				FString::Printf(TEXT("Arrived: %s  (%.1f km in %d:%02d)"), *DisplayName, TravelledCm / 100000.0, int32(T) / 60, int32(T) % 60));
		}
	}
}

AActor* ATricityM35GameMode::ChoosePlayerStart_Implementation(AController* Player)
{
	// start tag: travel URL option ?M35Start=<tag> (pause-menu entries) > -TricityM35Start=<tag> (launchers) > DefaultStartTag
	FString Tag = DefaultStartTag.ToString();
	FParse::Value(FCommandLine::Get(), TEXT("TricityM35Start="), Tag);
	const FString UrlTag = UGameplayStatics::ParseOption(OptionsString, TEXT("M35Start"));
	if (!UrlTag.IsEmpty())
	{
		Tag = UrlTag;
	}

	// A restore payload already knows where the player goes; pick the tagged start nearest the saved spot so streaming
	// begins close by. The placement provider then teleports to the exact position.
	UWorld* World = GetWorld();
	if (World && World->URL.HasOption(TEXT("TricityRestore")))
	{
		if (const UTricitySaveSubsystem* Saves = UTricitySaveSubsystem::Get(World))
		{
			if (const UTricityGameSave* Payload = Saves->GetPendingPayload())
			{
				for (const FString& Option : Payload->Header.TravelOptions)
				{
					if (Option.StartsWith(TEXT("M35Start=")))
					{
						Tag = Option.Mid(9);
						break;
					}
				}
			}
		}
	}

	for (TActorIterator<APlayerStart> It(World); World && It; ++It)
	{
		if (It->PlayerStartTag.ToString().Equals(Tag, ESearchCase::IgnoreCase))
		{
			UE_LOG(LogTricityArrival, Display, TEXT("[TricityArrival] start %s -> %s at %s"), *Tag, *It->GetName(), *It->GetActorLocation().ToString());
			return *It;
		}
	}
	UE_LOG(LogTricityArrival, Warning, TEXT("[TricityArrival] start tag %s not found, using default PlayerStart choice"), *Tag);
	return Super::ChoosePlayerStart_Implementation(Player);
}

void ATricityM35GameMode::RestartPlayer(AController* NewPlayer)
{
	Super::RestartPlayer(NewPlayer);
	APlayerController* PC = Cast<APlayerController>(NewPlayer);
	ULocalPlayer* LP = PC ? PC->GetLocalPlayer() : nullptr;
	UEnhancedInputLocalPlayerSubsystem* EIS = LP ? LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	UInputMappingContext* IMC = VehicleInputContext ? VehicleInputContext.Get()
		: LoadObject<UInputMappingContext>(nullptr, TEXT("/Game/VehicleTemplate/Input/IMC_Default.IMC_Default"));
	if (EIS && IMC && !EIS->HasMappingContext(IMC))
	{
		EIS->AddMappingContext(IMC, 0);
	}
	UE_LOG(LogTricityArrival, Display, TEXT("[TricityArrival] vehicle input context %s for %s"),
		(EIS && IMC && EIS->HasMappingContext(IMC)) ? TEXT("ACTIVE") : TEXT("MISSING"), PC && PC->GetPawn() ? *PC->GetPawn()->GetName() : TEXT("(no pawn)"));
}

ATricityM35GameMode::ATricityM35GameMode()
{
	PrimaryActorTick.bCanEverTick = true;
}

void ATricityM35GameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (PC && PC->IsLocalController() && PC->WasInputKeyJustPressed(EKeys::L))
	{
		ToggleHeadlights();
	}
	if (LitPawn.IsValid() && PC && PC->GetPawn() != LitPawn.Get() && bHeadlightsOn)
	{
		ToggleHeadlights();   // left the car: switch off (lights stay on the parked car otherwise)
	}
}

void ATricityM35GameMode::EnsureLights(APawn* Pawn)
{
	if (LitPawn.Get() == Pawn && CarLights.Num() > 0)
	{
		return;
	}
	for (ULocalLightComponent* L : CarLights)
	{
		if (L) { L->DestroyComponent(); }
	}
	CarLights.Reset();
	LitPawn = Pawn;
	USceneComponent* Root = Pawn->GetRootComponent();
	FVector Origin, Extent;
	Pawn->GetActorBounds(true, Origin, Extent);
	const float Fx = FMath::Max(150.f, Extent.X - 10.f), Wy = FMath::Max(50.f, Extent.Y - 25.f);
	for (int32 Side = -1; Side <= 1; Side += 2)
	{
		USpotLightComponent* S = NewObject<USpotLightComponent>(Pawn);
		S->SetupAttachment(Root);
		S->SetRelativeLocation(FVector(Fx, Side * Wy, 70.f));
		S->SetRelativeRotation(FRotator(-6.f, 0.f, 0.f));
		S->SetIntensityUnits(ELightUnits::Lumens);
		S->SetIntensity(12000.f);
		S->SetAttenuationRadius(6000.f);
		S->SetInnerConeAngle(14.f);
		S->SetOuterConeAngle(32.f);
		S->SetLightColor(FLinearColor(1.f, 0.95f, 0.85f));
		S->SetCastShadows(false);
		S->RegisterComponent();
		CarLights.Add(S);

		UPointLightComponent* R = NewObject<UPointLightComponent>(Pawn);
		R->SetupAttachment(Root);
		R->SetRelativeLocation(FVector(-Fx, Side * Wy, 75.f));
		R->SetIntensityUnits(ELightUnits::Lumens);
		R->SetIntensity(400.f);
		R->SetAttenuationRadius(350.f);
		R->SetLightColor(FLinearColor(1.f, 0.05f, 0.02f));
		R->SetCastShadows(false);
		R->RegisterComponent();
		CarLights.Add(R);
	}
}

void ATricityM35GameMode::ToggleHeadlights()
{
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	const bool bWant = !bHeadlightsOn && Pawn && Pawn->IsA<AWheeledVehiclePawn>();
	if (bWant)
	{
		EnsureLights(Pawn);
	}
	bHeadlightsOn = bWant;
	for (ULocalLightComponent* L : CarLights)
	{
		if (L) { L->SetVisibility(bHeadlightsOn); }
	}
	if (GEngine)
	{
		GEngine->AddOnScreenDebugMessage(9101, 2.f, FColor::Yellow, bHeadlightsOn ? TEXT("Headlights ON  [L]") : TEXT("Headlights OFF  [L]"));
	}
	UE_LOG(LogTricityArrival, Display, TEXT("[TricityArrival] headlights %s"), bHeadlightsOn ? TEXT("ON") : TEXT("OFF"));
}
