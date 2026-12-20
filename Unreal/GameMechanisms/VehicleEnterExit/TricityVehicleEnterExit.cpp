#include "TricityVehicleEnterExit.h"

#include "ChaosVehicleMovementComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Controller.h"
#include "TricityTrafficAgentComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Styling/CoreStyle.h"
#include "TricityAmbientCar.h"
#include "WheeledVehiclePawn.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

DEFINE_LOG_CATEGORY_STATIC(LogTricityEnterExit, Log, All);

static TAutoConsoleVariable<int32> CVarTricityEnterExitEnable(
	TEXT("tricity.EnterExit.Enable"), 1, TEXT("E key gets in/out of Chaos cars (Tricity). 0 = off."));
static TAutoConsoleVariable<float> CVarTricityEnterExitRange(
	TEXT("tricity.EnterExit.Range"), 150.f, TEXT("Max distance (cm) from the character's capsule to the car's body to get in."));
static TAutoConsoleVariable<float> CVarTricityEnterExitMaxKph(
	TEXT("tricity.EnterExit.MaxExitKph"), 10.f, TEXT("Highest speed (km/h) at which E gets you out of the car."));
static TAutoConsoleVariable<int32> CVarTricityStartOnFoot(
	TEXT("tricity.EnterExit.StartOnFoot"), 1, TEXT("In Tricity lab maps, start the session on foot beside the car."));

namespace
{
	const TCHAR* WalkerClassPath = TEXT("/Game/ThirdPerson/Blueprints/BP_ThirdPersonCharacter.BP_ThirdPersonCharacter_C");
	const TCHAR* WalkerContextPath = TEXT("/Game/ThirdPerson/Input/IMC_Default.IMC_Default");
	const TCHAR* VehicleContextPath = TEXT("/Game/VehicleTemplate/Input/IMC_Default.IMC_Default");

	UEnhancedInputLocalPlayerSubsystem* GetEIS(const APlayerController* PC)
	{
		const ULocalPlayer* LP = PC ? PC->GetLocalPlayer() : nullptr;
		return LP ? LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
	}

	float SpeedKph(const AWheeledVehiclePawn* Car)
	{
		const UChaosVehicleMovementComponent* Mov = Car ? Car->GetVehicleMovementComponent() : nullptr;
		return Mov ? FMath::Abs(Mov->GetForwardSpeed()) * 0.036f : 0.f;
	}

	bool PedalHeld(const APlayerController* PC, const TCHAR* ActionPath, const FKey& Key, const FKey& AltKey)
	{
		float Axis = 0.f;
		if (const UEnhancedInputLocalPlayerSubsystem* EIS = GetEIS(PC))
		{
			if (const UEnhancedPlayerInput* Input = EIS->GetPlayerInput())
			{
				if (const UInputAction* Action = LoadObject<UInputAction>(nullptr, ActionPath))
				{
					Axis = FMath::Abs(Input->GetActionValue(Action).Get<float>());
				}
			}
		}
		return Axis > 0.2f || (PC && (PC->IsInputKeyDown(Key) || PC->IsInputKeyDown(AltKey)));
	}

	// Chaos keeps the last brake and a pending reverse shift after you come to a stop, so W does nothing
	// until that latch is cleared. Gas also puts a flipped car back on its wheels.
	void ReleaseStuckStop(APlayerController* PC, AWheeledVehiclePawn* Car)
	{
		UChaosVehicleMovementComponent* Mov = Car ? Car->GetVehicleMovementComponent() : nullptr;
		if (!Mov || !PC)
		{
			return;
		}
		const bool bThrottle = PedalHeld(PC, TEXT("/Game/VehicleTemplate/Input/Actions/IA_Throttle.IA_Throttle"), EKeys::W, EKeys::Up);
		const bool bBrake = PedalHeld(PC, TEXT("/Game/VehicleTemplate/Input/Actions/IA_Brake.IA_Brake"), EKeys::S, EKeys::Down);
		const bool bHandbrake = PedalHeld(PC, TEXT("/Game/VehicleTemplate/Input/Actions/IA_Handbrake.IA_Handbrake"), EKeys::SpaceBar, EKeys::SpaceBar);
		const float Kph = SpeedKph(Car);
		USkeletalMeshComponent* Mesh = Car->GetMesh();

		if (Car->GetActorUpVector().Z < 0.35f && Kph < 12.f && (bThrottle || bBrake))
		{
			const FRotator Flat(0.f, Car->GetActorRotation().Yaw, 0.f);
			Car->SetActorLocationAndRotation(Car->GetActorLocation() + FVector(0.f, 0.f, 80.f), Flat, false, nullptr, ETeleportType::TeleportPhysics);
			if (Mesh)
			{
				Mesh->SetPhysicsLinearVelocity(FVector::ZeroVector);
				Mesh->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
				Mesh->WakeAllRigidBodies();
			}
			Mov->SetSleeping(false);
			Mov->SetParked(false);
			Mov->SetHandbrakeInput(false);
			Mov->SetBrakeInput(0.f);
			return;
		}

		if (bThrottle && !bBrake && !bHandbrake && Kph < 8.f)
		{
			Mov->SetParked(false);
			Mov->SetHandbrakeInput(false);
			Mov->SetBrakeInput(0.f);
			Mov->SetSleeping(false);
			if (Mov->GetTargetGear() <= 0)
			{
				Mov->SetTargetGear(1, true);
			}
			if (Mesh && !Mesh->IsAnyRigidBodyAwake())
			{
				Mesh->WakeAllRigidBodies();
			}
		}
	}

	// Chaos sports-car physics and input, with the traffic mesh kept on top so the car you sat in does not change.
	AWheeledVehiclePawn* SpawnSportsCarInPlace(ATricityAmbientCar* Ambient)
	{
		UWorld* World = Ambient ? Ambient->GetWorld() : nullptr;
		if (!World)
		{
			return nullptr;
		}
		UClass* Cls = LoadClass<AWheeledVehiclePawn>(nullptr, TEXT("/Game/VehicleTemplate/Blueprints/SportsCar/SportsCar_Pawn.SportsCar_Pawn_C"));
		if (!Cls)
		{
			return nullptr;
		}
		const float SpeedCm = Ambient->GetSpeedKph() / 0.036f;
		const FRotator Rot(0.f, Ambient->GetActorRotation().Yaw, 0.f);
		const FVector VisualAt = Ambient->GetActorLocation();
		FVector Loc = VisualAt;
		FHitResult Ground;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(SportsCarSwapGround), false, Ambient);
		if (World->LineTraceSingleByChannel(Ground, Loc + FVector(0.f, 0.f, 400.f), Loc - FVector(0.f, 0.f, 1200.f), ECC_Visibility, Query)
			&& Ground.ImpactNormal.Z > 0.55f)
		{
			Loc = Ground.ImpactPoint + FVector(0.f, 0.f, 20.f);
		}
		const float VisualLift = VisualAt.Z - Loc.Z;
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		AWheeledVehiclePawn* Car = World->SpawnActor<AWheeledVehiclePawn>(Cls, Loc, Rot, Params);
		if (!Car)
		{
			return nullptr;
		}
		TInlineComponentArray<UPrimitiveComponent*> Prims;
		Car->GetComponents(Prims);
		for (UPrimitiveComponent* Prim : Prims)
		{
			if (Prim->IsA<USkeletalMeshComponent>() || Prim->IsA<UStaticMeshComponent>())
			{
				Prim->SetVisibility(false, true);
				Prim->SetHiddenInGame(true, true);
			}
		}
		if (USkeletalMeshComponent* Mesh = Car->GetMesh())
		{
			Mesh->SetPhysicsLinearVelocity(Rot.Vector() * SpeedCm);
			Mesh->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
			Mesh->WakeAllRigidBodies();
		}
		Ambient->SetActorEnableCollision(false);
		Ambient->ClaimForPlayer();
		Ambient->AttachToActor(Car, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		Ambient->SetActorRelativeLocation(FVector(0.f, 0.f, VisualLift));
		Ambient->SetActorRelativeRotation(FRotator::ZeroRotator);
		return Car;
	}
}

bool UTricityVehicleEnterExitSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	if (FParse::Param(FCommandLine::Get(), TEXT("NoTricityEnterExit")))
	{
		return false;
	}
	const UWorld* World = Cast<UWorld>(Outer);
	if (World && World->GetMapName().Contains(TEXT("NetworkLab")))
	{
		return false; // Single-authority multiplayer vehicle ownership via TricityVehicleInteraction
	}
	return World && World->IsGameWorld();
}

TStatId UTricityVehicleEnterExitSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UTricityVehicleEnterExitSubsystem, STATGROUP_Tickables);
}

void UTricityVehicleEnterExitSubsystem::SuppressStartOnFoot()
{
	bSuppressStartOnFoot = true;
	bStartOnFootPending = false;
	bStartDecided = true;
	UE_LOG(LogTricityEnterExit, Display, TEXT("[TricityEnterExit] start-on-foot suppressed (save restore)"));
}

void UTricityVehicleEnterExitSubsystem::Deinitialize()
{
	if (PromptWidget.IsValid())
	{
		if (UWorld* World = GetWorld())
		{
			if (UGameViewportClient* VC = World->GetGameViewport())
			{
				VC->RemoveViewportWidgetContent(PromptWidget.ToSharedRef());
			}
		}
		PromptWidget.Reset();
	}
	if (APlayerController* PC = BoundPC.Get())
	{
		if (InputComp)
		{
			PC->PopInputComponent(InputComp);
		}
	}
	Super::Deinitialize();
}

APlayerController* UTricityVehicleEnterExitSubsystem::GetPC() const
{
	UWorld* World = GetWorld();
	return World ? World->GetFirstPlayerController() : nullptr;
}

AWheeledVehiclePawn* UTricityVehicleEnterExitSubsystem::GetVehicle() const
{
	const APlayerController* PC = GetPC();
	if (AWheeledVehiclePawn* Car = PC ? Cast<AWheeledVehiclePawn>(PC->GetPawn()) : nullptr)
	{
		return Car;
	}
	return Vehicle.Get();
}

bool UTricityVehicleEnterExitSubsystem::IsOnFoot() const
{
	const APlayerController* PC = GetPC();
	return PC && PC->GetPawn() && !IsDriveablePawn(PC->GetPawn());
}

bool UTricityVehicleEnterExitSubsystem::IsDriveablePawn(const APawn* Pawn) const
{
	return Pawn && (Pawn->IsA<AWheeledVehiclePawn>() || Pawn->IsA<ATricityAmbientCar>());
}

bool UTricityVehicleEnterExitSubsystem::IsTricityLabWorld() const
{
	const UWorld* World = GetWorld();
	const AGameModeBase* GM = World ? World->GetAuthGameMode() : nullptr;
	return GM && GM->GetClass()->GetPathName().StartsWith(TEXT("/Game/Tricity_UT/"));
}

void UTricityVehicleEnterExitSubsystem::Finish(const FString& Result, const FString& Detail)
{
	LastResult = Result;
	UE_LOG(LogTricityEnterExit, Display, TEXT("[TricityEnterExit] %s %s"), *Result, *Detail);
}

// ------------------------------------------------------------------------------------------------ input

void UTricityVehicleEnterExitSubsystem::SetupInput(APlayerController* PC)
{
	if (!InteractAction)
	{
		InteractAction = NewObject<UInputAction>(this, TEXT("IA_TricityEnterExit"));
		InteractAction->ValueType = EInputActionValueType::Boolean;
		InteractAction->bConsumeInput = false;     // E stays available to Amity's own interactions (lift panel)
	}
	if (!InteractContext)
	{
		InteractContext = NewObject<UInputMappingContext>(this, TEXT("IMC_TricityEnterExit"));
		InteractContext->MapKey(InteractAction, EKeys::E);
	}
	if (APlayerController* Old = BoundPC.Get())
	{
		if (InputComp)
		{
			Old->PopInputComponent(InputComp);
		}
	}
	InputComp = NewObject<UEnhancedInputComponent>(PC, TEXT("TricityEnterExitInput"));
	InputComp->RegisterComponent();
	InputComp->BindAction(InteractAction.Get(), ETriggerEvent::Started, this, &UTricityVehicleEnterExitSubsystem::Interact);
	PC->PushInputComponent(InputComp);
	BoundPC = PC;
	if (UEnhancedInputLocalPlayerSubsystem* EIS = GetEIS(PC))
	{
		EIS->AddMappingContext(InteractContext, 100);
	}
	UE_LOG(LogTricityEnterExit, Display, TEXT("[TricityEnterExit] E bound for %s (map %s)"),
		*PC->GetClass()->GetName(), *GetWorld()->GetOutermost()->GetName());
}

void UTricityVehicleEnterExitSubsystem::CollectWalkerContexts(APawn* InWalker)
{
	WalkerContexts.Reset();
	if (!InWalker)
	{
		return;
	}
	// a C++-style character keeps its context in a property (e.g. DefaultMappingContext)
	for (TFieldIterator<FObjectProperty> It(InWalker->GetClass()); It; ++It)
	{
		if (It->PropertyClass && It->PropertyClass->IsChildOf(UInputMappingContext::StaticClass()))
		{
			if (UInputMappingContext* IMC = Cast<UInputMappingContext>(It->GetObjectPropertyValue_InContainer(InWalker)))
			{
				WalkerContexts.AddUnique(IMC);
			}
		}
	}
	// the template BP_ThirdPersonCharacter adds IMC_Default from a literal pin in BeginPlay instead
	if (WalkerContexts.Num() == 0 && InWalker->GetClass()->GetPathName().StartsWith(TEXT("/Game/ThirdPerson/")))
	{
		if (UInputMappingContext* IMC = LoadObject<UInputMappingContext>(nullptr, WalkerContextPath))
		{
			WalkerContexts.Add(IMC);
		}
	}
}

void UTricityVehicleEnterExitSubsystem::EnsureMappingContexts(APlayerController* PC)
{
	UEnhancedInputLocalPlayerSubsystem* EIS = GetEIS(PC);
	if (!EIS)
	{
		return;
	}
	if (InteractContext && !EIS->HasMappingContext(InteractContext))
	{
		EIS->AddMappingContext(InteractContext, 100);
	}
	if (!bManaged)
	{
		return;
	}
	if (!VehicleContext)
	{
		VehicleContext = LoadObject<UInputMappingContext>(nullptr, VehicleContextPath);
	}
	const bool bInCar = IsDriveablePawn(PC->GetPawn());
	for (UInputMappingContext* IMC : WalkerContexts)
	{
		if (!IMC) { continue; }
		const bool bHas = EIS->HasMappingContext(IMC);
		if (bInCar && bHas) { EIS->RemoveMappingContext(IMC); }
		if (!bInCar && !bHas) { EIS->AddMappingContext(IMC, 0); }
	}
	if (VehicleContext)
	{
		const bool bHas = EIS->HasMappingContext(VehicleContext);
		if (!bInCar && bHas) { EIS->RemoveMappingContext(VehicleContext); }
		if (bInCar && !bHas) { EIS->AddMappingContext(VehicleContext, 0); }
	}
}

// ------------------------------------------------------------------------------------------------ prompt

void UTricityVehicleEnterExitSubsystem::CreatePromptWidget()
{
	UWorld* World = GetWorld();
	UGameViewportClient* VC = World ? World->GetGameViewport() : nullptr;
	if (!VC || PromptWidget.IsValid())
	{
		return;
	}
	TWeakObjectPtr<UTricityVehicleEnterExitSubsystem> Weak(this);
	PromptWidget = SNew(SBox)
		.HAlign(HAlign_Center)
		.VAlign(VAlign_Bottom)
		.Padding(FMargin(0.f, 0.f, 0.f, 140.f))
		.Visibility_Lambda([Weak]()
		{
			return Weak.IsValid() && !Weak->PromptText.IsEmpty() ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
		})
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
			.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.55f))
			.Padding(FMargin(16.f, 6.f))
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 18))
				.ColorAndOpacity(FLinearColor::White)
				.Text_Lambda([Weak]() { return Weak.IsValid() ? Weak->PromptText : FText::GetEmpty(); })
			]
		];
	VC->AddViewportWidgetContent(PromptWidget.ToSharedRef(), 40);
}

void UTricityVehicleEnterExitSubsystem::SetPrompt(const FString& Text, double HoldS)
{
	PromptText = FText::FromString(Text);
	PromptHoldUntil = Now + HoldS;
}

void UTricityVehicleEnterExitSubsystem::UpdatePrompt()
{
	if (Now < PromptHoldUntil)
	{
		return;
	}
	FString T;
	const APlayerController* PC = GetPC();
	const APawn* P = PC ? PC->GetPawn() : nullptr;
	if (P && CVarTricityEnterExitEnable.GetValueOnGameThread() != 0)
	{
		if (IsDriveablePawn(P))
		{
			const float Kph = P->IsA<AWheeledVehiclePawn>()
				? SpeedKph(Cast<AWheeledVehiclePawn>(P))
				: Cast<ATricityAmbientCar>(P)->GetSpeedKph();
			if (Kph <= CVarTricityEnterExitMaxKph.GetValueOnGameThread())
			{
				T = TEXT("Press E to exit");
			}
		}
		else if (FindVehicleInRange(P) || FindAmbientInRange(P))
		{
			T = TEXT("Press E to enter");
		}
	}
	PromptText = FText::FromString(T);
}

// ------------------------------------------------------------------------------------------------ enter / exit

UClass* UTricityVehicleEnterExitSubsystem::ResolveWalkerClass() const
{
	if (UClass* C = LoadClass<ACharacter>(nullptr, WalkerClassPath))
	{
		return C;
	}
	FString GM;
	if (GConfig->GetString(TEXT("/Script/EngineSettings.GameMapsSettings"), TEXT("GlobalDefaultGameMode"), GM, GEngineIni))
	{
		if (UClass* G = LoadClass<AGameModeBase>(nullptr, *GM))
		{
			UClass* P = G->GetDefaultObject<AGameModeBase>()->DefaultPawnClass;
			if (P && P->IsChildOf(ACharacter::StaticClass()))
			{
				return P;
			}
		}
	}
	return nullptr;
}

AWheeledVehiclePawn* UTricityVehicleEnterExitSubsystem::FindVehicleInRange(const APawn* From, float* OutDist) const
{
	if (OutDist) { *OutDist = -1.f; }
	UWorld* World = GetWorld();
	if (!World || !From)
	{
		return nullptr;
	}
	const APlayerController* PC = GetPC();
	const FVector P = From->GetActorLocation();
	float Radius = 0.f;
	if (const ACharacter* Ch = Cast<ACharacter>(From))
	{
		Radius = Ch->GetCapsuleComponent() ? Ch->GetCapsuleComponent()->GetScaledCapsuleRadius() : 0.f;
	}
	const float Range = CVarTricityEnterExitRange.GetValueOnGameThread();
	AWheeledVehiclePawn* Best = nullptr;
	float BestD = TNumericLimits<float>::Max();
	for (TActorIterator<AWheeledVehiclePawn> It(World); It; ++It)
	{
		AWheeledVehiclePawn* Car = *It;
		if (!IsValid(Car) || Car->IsHidden())
		{
			continue;
		}
		if (const AController* C = Car->GetController(); C && C != PC && C->IsPlayerController())
		{
			continue;    // another player is driving it (Drivable_Car: CanInteract is false once taken)
		}
		if (FVector::DistSquared(P, Car->GetActorLocation()) > FMath::Square(2000.f))
		{
			continue;
		}
		const FBox LB = Car->CalculateComponentsBoundingBoxInLocalSpace(false, false);
		if (!LB.IsValid)
		{
			continue;
		}
		const FVector L = Car->GetActorTransform().InverseTransformPosition(P);
		if (L.Z < LB.Min.Z - 250.f || L.Z > LB.Max.Z + 250.f)
		{
			continue;    // different floor / bridge level
		}
		const double DX = L.X - FMath::Clamp(L.X, LB.Min.X, LB.Max.X);
		const double DY = L.Y - FMath::Clamp(L.Y, LB.Min.Y, LB.Max.Y);
		const float D = FMath::Max(0.f, float(FMath::Sqrt(DX * DX + DY * DY)) - Radius);
		if (D < BestD)
		{
			Best = Car;
			BestD = D;
		}
	}
	if (OutDist && Best) { *OutDist = BestD; }
	return Best && BestD <= Range ? Best : nullptr;
}

ATricityAmbientCar* UTricityVehicleEnterExitSubsystem::FindAmbientInRange(const APawn* From, float* OutDist) const
{
	if (OutDist) { *OutDist = -1.f; }
	UWorld* World = GetWorld();
	if (!World || !From)
	{
		return nullptr;
	}
	const APlayerController* PC = GetPC();
	const FVector P = From->GetActorLocation();
	float Radius = 0.f;
	if (const ACharacter* Ch = Cast<ACharacter>(From))
	{
		Radius = Ch->GetCapsuleComponent() ? Ch->GetCapsuleComponent()->GetScaledCapsuleRadius() : 0.f;
	}
	const float Range = CVarTricityEnterExitRange.GetValueOnGameThread();
	ATricityAmbientCar* Best = nullptr;
	float BestD = TNumericLimits<float>::Max();
	for (TActorIterator<ATricityAmbientCar> It(World); It; ++It)
	{
		ATricityAmbientCar* Car = *It;
		if (!IsValid(Car) || Car->IsHidden() || !Car->HasVisibleVehicleMesh() || Car->WasClaimedByPlayer())
		{
			continue;
		}
		if (const AController* C = Car->GetController(); C && C != PC && C->IsPlayerController())
		{
			continue;
		}
		if (FVector::DistSquared(P, Car->GetActorLocation()) > FMath::Square(2000.f))
		{
			continue;
		}
		const UBoxComponent* Box = Car->GetTrafficCollider();
		const FVector Ext = Box ? FVector(Box->GetScaledBoxExtent()) : FVector(220.f, 90.f, 70.f);
		const FVector L = Car->GetActorTransform().InverseTransformPosition(P);
		if (L.Z < -Ext.Z - 250.f || L.Z > Ext.Z + 250.f)
		{
			continue;
		}
		const double DX = L.X - FMath::Clamp(L.X, -Ext.X, Ext.X);
		const double DY = L.Y - FMath::Clamp(L.Y, -Ext.Y, Ext.Y);
		const float D = FMath::Max(0.f, float(FMath::Sqrt(DX * DX + DY * DY)) - Radius);
		if (D < BestD)
		{
			Best = Car;
			BestD = D;
		}
	}
	if (OutDist && Best) { *OutDist = BestD; }
	return Best && BestD <= Range ? Best : nullptr;
}

void UTricityVehicleEnterExitSubsystem::ReleaseAutomatedDriver(AWheeledVehiclePawn* Car) const
{
	if (!Car)
	{
		return;
	}
	// Traffic keeps writing throttle after we possess unless the agent is taken off the road.
	if (UTricityTrafficAgentComponent* Agent = Car->FindComponentByClass<UTricityTrafficAgentComponent>())
	{
		Agent->ClearRoute();
		Agent->DeactivateAgent();
	}
	if (AController* C = Car->GetController())
	{
		if (!C->IsPlayerController())
		{
			C->UnPossess();
		}
	}
}

bool UTricityVehicleEnterExitSubsystem::FindExitSpot(AActor* Car, float Radius, float HalfHeight, FVector& Out, FString& OutSide) const
{
	UWorld* World = GetWorld();
	FBox LB = Car->CalculateComponentsBoundingBoxInLocalSpace(false, false);
	if (!LB.IsValid)
	{
		LB = FBox(FVector(-230.f, -95.f, 0.f), FVector(230.f, 95.f, 140.f));
	}
	const FVector Origin = Car->GetActorLocation();
	const FRotator Yaw(0.f, Car->GetActorRotation().Yaw, 0.f);
	const FVector C = LB.GetCenter();
	const double DoorX = C.X + LB.GetExtent().X * 0.1;
	struct FCand { double X, Y; const TCHAR* Name; };
	// India drives on the left and cars are right-hand drive, so the driver's door is on the right (+Y).
	const FCand Cands[] = {
		{DoorX, LB.Max.Y + Radius + 25.0, TEXT("right")},
		{DoorX, LB.Min.Y - Radius - 25.0, TEXT("left")},
		{LB.Min.X - Radius - 40.0, C.Y, TEXT("rear")},
		{LB.Max.X + Radius + 40.0, C.Y, TEXT("front")},
	};
	FCollisionQueryParams Q(SCENE_QUERY_STAT(TricityEnterExit), false, Car);
	if (Walker.IsValid())
	{
		Q.AddIgnoredActor(Walker.Get());
	}
	const FVector Cabin = Car->GetActorTransform().TransformPosition(FVector(C.X, C.Y, FMath::Max(60.0, C.Z)));
	const FCollisionShape Capsule = FCollisionShape::MakeCapsule(Radius, HalfHeight);
	for (const FCand& Cd : Cands)
	{
		const FVector Flat = Origin + Yaw.RotateVector(FVector(Cd.X, Cd.Y, 0.0));
		FHitResult G;
		if (!World->LineTraceSingleByChannel(G, Flat + FVector(0, 0, 150), Flat - FVector(0, 0, 400), ECC_Visibility, Q) || G.ImpactNormal.Z < 0.7f)
		{
			continue;    // no walkable ground there
		}
		const FVector Spot = G.ImpactPoint + FVector(0, 0, HalfHeight + 5.0);
		if (World->OverlapBlockingTestByChannel(Spot, FQuat::Identity, ECC_Pawn, Capsule, Q))
		{
			continue;    // wall, pole, another car
		}
		FHitResult B;
		if (World->LineTraceSingleByChannel(B, Cabin, Spot, ECC_Visibility, Q))
		{
			continue;    // something solid between the seat and the spot
		}
		Out = Spot;
		OutSide = Cd.Name;
		return true;
	}
	const FVector Roof = Car->GetActorTransform().TransformPosition(FVector(C.X, C.Y, LB.Max.Z)) + FVector(0, 0, HalfHeight + 20.0);
	if (!World->OverlapBlockingTestByChannel(Roof, FQuat::Identity, ECC_Pawn, Capsule, Q))
	{
		Out = Roof;
		OutSide = TEXT("roof");
		return true;
	}
	return false;
}

void UTricityVehicleEnterExitSubsystem::Interact()
{
	UWorld* World = GetWorld();
	if (!World || World->IsPaused() || Now - LastInteract < 0.35)
	{
		return;
	}
	if (CVarTricityEnterExitEnable.GetValueOnGameThread() == 0)
	{
		Finish(TEXT("disabled"));
		return;
	}
	LastInteract = Now;
	++InteractCount;
	const APlayerController* PC = GetPC();
	if (!PC || !PC->GetPawn())
	{
		return;
	}
	if (IsDriveablePawn(PC->GetPawn()))
	{
		ExitVehicle(false);
	}
	else
	{
		EnterNearestVehicle();
	}
}

bool UTricityVehicleEnterExitSubsystem::EnterNearestVehicle()
{
	APlayerController* PC = GetPC();
	APawn* P = PC ? PC->GetPawn() : nullptr;
	if (!P)
	{
		Finish(TEXT("no_pawn"));
		return false;
	}
	float WheeledDist = -1.f;
	float AmbientDist = -1.f;
	AWheeledVehiclePawn* Car = FindVehicleInRange(P, &WheeledDist);
	ATricityAmbientCar* Ambient = FindAmbientInRange(P, &AmbientDist);
	const bool bAmbient = Ambient && (!Car || AmbientDist <= WheeledDist);
	if (!Car && !Ambient)
	{
		const float Dist = (WheeledDist >= 0.f && AmbientDist >= 0.f) ? FMath::Min(WheeledDist, AmbientDist)
			: FMath::Max(WheeledDist, AmbientDist);
		// stay silent in maps without cars nearby, so E keeps meaning "use" elsewhere (Amity lift panel)
		if (Dist >= 0.f && Dist < 2000.f)
		{
			SetPrompt(TEXT("Walk up to the car"), 1.5);
		}
		Finish(TEXT("no_vehicle_in_range"), FString::Printf(TEXT("nearest=%.0fcm range=%.0fcm"), Dist, CVarTricityEnterExitRange.GetValueOnGameThread()));
		return false;
	}
	const float Dist = bAmbient ? AmbientDist : WheeledDist;
	if (ACharacter* Ch = Cast<ACharacter>(P))
	{
		Walker = Ch;
		CollectWalkerContexts(Ch);
		if (UCharacterMovementComponent* CM = Ch->GetCharacterMovement())
		{
			CM->StopMovementImmediately();
			CM->DisableMovement();
		}
		Ch->SetActorEnableCollision(false);
		Ch->SetActorHiddenInGame(true);
	}
	if (bAmbient)
	{
		AWheeledVehiclePawn* Spawned = SpawnSportsCarInPlace(Ambient);
		if (!Spawned)
		{
			if (ACharacter* Ch = Cast<ACharacter>(P))
			{
				Ch->SetActorHiddenInGame(false);
				Ch->SetActorEnableCollision(true);
				if (UCharacterMovementComponent* CM = Ch->GetCharacterMovement())
				{
					CM->SetMovementMode(MOVE_Walking);
				}
			}
			Finish(TEXT("sports_car_spawn_failed"));
			return false;
		}
		Car = Spawned;
	}
	ReleaseAutomatedDriver(Car);
	if (UChaosVehicleMovementComponent* Mov = Car->GetVehicleMovementComponent())
	{
		Mov->SetParked(false);
		Mov->SetHandbrakeInput(false);
		Mov->SetThrottleInput(0.f);
		Mov->SetBrakeInput(0.f);
		Mov->SetRequiresControllerForInputs(true);
	}
	PC->Possess(Car);
	bManaged = true;
	Vehicle = Car;
	InVehicleSince = Now;
	EnsureMappingContexts(PC);
	SetPrompt(FString(), 0.0);
	Finish(TEXT("entered"), FString::Printf(TEXT("%s dist=%.0fcm"), *Car->GetName(), Dist));
	return true;
}

bool UTricityVehicleEnterExitSubsystem::ExitVehicle(bool bForce)
{
	APlayerController* PC = GetPC();
	APawn* Driven = PC ? PC->GetPawn() : nullptr;
	AWheeledVehiclePawn* Car = Cast<AWheeledVehiclePawn>(Driven);
	ATricityAmbientCar* Ambient = Cast<ATricityAmbientCar>(Driven);
	if (!Car && !Ambient)
	{
		Finish(TEXT("not_in_vehicle"));
		return false;
	}
	UChaosVehicleMovementComponent* Mov = Car ? Car->GetVehicleMovementComponent() : nullptr;
	const float Kph = Car ? SpeedKph(Car) : Ambient->GetSpeedKph();
	const float MaxKph = CVarTricityEnterExitMaxKph.GetValueOnGameThread();
	if (!bForce && Kph > MaxKph)
	{
		SetPrompt(TEXT("Slow down to get out"), 1.5);
		Finish(TEXT("too_fast"), FString::Printf(TEXT("kph=%.1f max=%.1f"), Kph, MaxKph));
		return false;
	}
	ACharacter* Ch = Walker.Get();
	UClass* Cls = Ch ? Ch->GetClass() : ResolveWalkerClass();
	if (!Cls)
	{
		Finish(TEXT("no_walker_class"), WalkerClassPath);
		return false;
	}
	const ACharacter* Def = Ch ? Ch : Cls->GetDefaultObject<ACharacter>();
	float R = 42.f, HH = 96.f;
	if (const UCapsuleComponent* Cap = Def->GetCapsuleComponent())
	{
		R = Cap->GetScaledCapsuleRadius();
		HH = Cap->GetScaledCapsuleHalfHeight();
	}
	FVector Spot;
	FString Side;
	if (!FindExitSpot(Driven, R, HH, Spot, Side))
	{
		SetPrompt(TEXT("No room to get out"), 1.5);
		Finish(TEXT("no_exit_space"));
		return false;
	}
	const FRotator Rot(0.f, Driven->GetActorRotation().Yaw, 0.f);
	if (!Ch)
	{
		FActorSpawnParameters SP;
		SP.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		Ch = GetWorld()->SpawnActor<ACharacter>(Cls, Spot, Rot, SP);
		if (!Ch)
		{
			Finish(TEXT("walker_spawn_failed"), Cls->GetPathName());
			return false;
		}
		Walker = Ch;
		CollectWalkerContexts(Ch);
	}
	else
	{
		Ch->SetActorLocationAndRotation(Spot, Rot, false, nullptr, ETeleportType::TeleportPhysics);
	}
	Ch->SetActorHiddenInGame(false);
	Ch->SetActorEnableCollision(true);
	if (UCharacterMovementComponent* CM = Ch->GetCharacterMovement())
	{
		CM->StopMovementImmediately();
		CM->SetMovementMode(MOVE_Walking);
	}
	// Park the car. Without a controller Chaos replays the last replicated inputs (a held throttle would
	// drive it away), so let it take inputs without one and set them to "handbrake on, nothing else".
	if (Mov)
	{
		Mov->SetRequiresControllerForInputs(false);
		Mov->SetThrottleInput(0.f);
		Mov->SetBrakeInput(0.f);
		Mov->SetSteeringInput(0.f);
		Mov->SetHandbrakeInput(true);
		Mov->SetParked(true);
	}
	if (Ambient)
	{
		Ambient->Park();
	}
	PC->Possess(Ch);
	PC->SetControlRotation(Rot);
	bManaged = true;
	if (Car)
	{
		Vehicle = Car;
	}
	InVehicleSince = -1.0;
	EnsureMappingContexts(PC);
	Finish(TEXT("exited"), FString::Printf(TEXT("side=%s kph=%.1f walker=%s"), *Side, Kph, *Cls->GetName()));
	return true;
}

// ------------------------------------------------------------------------------------------------ tick

void UTricityVehicleEnterExitSubsystem::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	Now += DeltaTime;
	APlayerController* PC = GetPC();
	if (!PC || !PC->IsLocalController())
	{
		return;
	}
	if (!PromptWidget.IsValid())
	{
		CreatePromptWidget();
	}
	if (BoundPC.Get() != PC)
	{
		SetupInput(PC);
	}
	if (Now >= NextContextCheck)
	{
		EnsureMappingContexts(PC);
		NextContextCheck = Now + 0.5;
	}
	APawn* P = PC->GetPawn();
	if (AWheeledVehiclePawn* Car = Cast<AWheeledVehiclePawn>(P))
	{
		Vehicle = Car;
		if (InVehicleSince < 0.0) { InVehicleSince = Now; }
		ReleaseStuckStop(PC, Car);
	}
	else
	{
		InVehicleSince = -1.0;
	}

	if (!bStartDecided && P)
	{
		bStartDecided = true;
		const TCHAR* Cmd = FCommandLine::Get();
		const bool bHarness = FString(Cmd).Contains(TEXT("TricityDriveTest="));
		bStartOnFootPending = !bSuppressStartOnFoot
			&& CVarTricityStartOnFoot.GetValueOnGameThread() != 0
			&& CVarTricityEnterExitEnable.GetValueOnGameThread() != 0
			&& P->IsA<AWheeledVehiclePawn>() && IsTricityLabWorld()
			&& !FParse::Param(Cmd, TEXT("TricityStartInCar"))
			&& (!bHarness || FParse::Param(Cmd, TEXT("TricityStartOnFoot")));
		UE_LOG(LogTricityEnterExit, Display, TEXT("[TricityEnterExit] first pawn %s, start on foot: %s"),
			*P->GetClass()->GetName(), bStartOnFootPending ? TEXT("yes") : TEXT("no"));
	}
	if (bStartOnFootPending && InVehicleSince >= 0.0 && Now - InVehicleSince > 1.0)
	{
		// let the car settle on its wheels first (or give up waiting after a few seconds)
		if (SpeedKph(Cast<AWheeledVehiclePawn>(P)) < 2.f || Now - InVehicleSince > 6.0)
		{
			bStartOnFootPending = false;
			ExitVehicle(true);
		}
	}
	UpdatePrompt();
}
