// Copyright Amity Horror / Tricity Project. All Rights Reserved.

#include "TricityVehicleBase.h"
#include "TricityVehicleInteractionComponent.h"
#include "TricityVehicleSeatProfile.h"
#include "Camera/CameraComponent.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/AudioComponent.h"
#include "Components/InputComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/WorldPartitionStreamingSourceComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

ATricityVehicleBase::ATricityVehicleBase()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(true);

	VehicleInteractionComp = CreateDefaultSubobject<UTricityVehicleInteractionComponent>(TEXT("TricityVehicleInteraction"));
	VehicleInteractionComp->DefaultProfileHandedness = ETricityDriveHandedness::RightHandDrive;

	static ConstructorHelpers::FObjectFinder<USoundBase> DoorOpenSfx(TEXT("/Game/Tricity_UT/Audio/Vehicles/Doors/SW_Veh_Door_Open.SW_Veh_Door_Open"));
	static ConstructorHelpers::FObjectFinder<USoundBase> DoorCloseSfx(TEXT("/Game/Tricity_UT/Audio/Vehicles/Doors/SW_Veh_Door_Close.SW_Veh_Door_Close"));
	static ConstructorHelpers::FObjectFinder<USoundBase> EngineIdleSfx(TEXT("/Game/Tricity_UT/Audio/Vehicles/Engines/SW_Veh_Engine_Idle_Loop.SW_Veh_Engine_Idle_Loop"));
	static ConstructorHelpers::FObjectFinder<USoundBase> EngineStarterSfx(TEXT("/Game/Tricity_UT/Audio/Vehicles/Engines/SW_Veh_Engine_Starter_Crank.SW_Veh_Engine_Starter_Crank"));
	static ConstructorHelpers::FObjectFinder<USoundBase> EngineShutoffSfx(TEXT("/Game/Tricity_UT/Audio/Vehicles/Engines/SW_Veh_Engine_Shutoff.SW_Veh_Engine_Shutoff"));
	if (DoorOpenSfx.Succeeded()) DoorOpenSound = DoorOpenSfx.Object;
	if (DoorCloseSfx.Succeeded()) DoorCloseSound = DoorCloseSfx.Object;
	if (EngineIdleSfx.Succeeded()) EngineIdleLoopSound = EngineIdleSfx.Object;
	if (EngineStarterSfx.Succeeded()) EngineStarterSound = EngineStarterSfx.Object;
	if (EngineShutoffSfx.Succeeded()) EngineShutoffSound = EngineShutoffSfx.Object;

	ExteriorRetentionStreamingSource = CreateDefaultSubobject<UWorldPartitionStreamingSourceComponent>(TEXT("ExteriorRetentionStreamingSource"));
	ExteriorRetentionStreamingSource->DisableStreamingSource(); // Enabled automatically on MODE A/B interior entry or high-speed driving

	// 1. Third-Person Chase / Near SpringArm (anti-clip probe prevents interior/wall clipping)
	ChaseSpringArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("ChaseSpringArm"));
	ChaseSpringArm->SetupAttachment(GetMesh());
	ChaseSpringArm->SetRelativeLocation(FVector(0.0f, 0.0f, 125.0f));
	ChaseSpringArm->TargetArmLength = 540.0f;
	ChaseSpringArm->SocketOffset = FVector(0.0f, 0.0f, 45.0f);
	ChaseSpringArm->bDoCollisionTest = true;
	ChaseSpringArm->ProbeSize = 16.0f;
	ChaseSpringArm->ProbeChannel = ECC_Camera;
	ChaseSpringArm->bEnableCameraLag = true;
	ChaseSpringArm->CameraLagSpeed = 9.0f;
	ChaseSpringArm->bEnableCameraRotationLag = true;
	ChaseSpringArm->CameraRotationLagSpeed = 8.0f;
	ChaseSpringArm->bInheritPitch = false;
	ChaseSpringArm->bInheritRoll = false;
	ChaseSpringArm->bUsePawnControlRotation = false;

	ChaseCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("ChaseCamera"));
	ChaseCamera->SetupAttachment(ChaseSpringArm, USpringArmComponent::SocketName);
	ChaseCamera->FieldOfView = 78.0f;
	ChaseCamera->bAutoActivate = true;

	// 2. First-Person Indian RHD Cockpit Camera (+Y = Right Driver Seat eye position, cleared from roof/headrest/dash!)
	CockpitCameraRHD = CreateDefaultSubobject<UCameraComponent>(TEXT("CockpitCameraRHD"));
	CockpitCameraRHD->SetupAttachment(GetMesh());
	CockpitCameraRHD->SetRelativeLocation(FVector(4.0f, 42.0f, 114.0f));
	CockpitCameraRHD->SetRelativeRotation(FRotator(-3.0f, 0.0f, 0.0f));
	CockpitCameraRHD->FieldOfView = 74.0f;
	CockpitCameraRHD->bAutoActivate = false;

	// 3. Top-Down / Angled Parking Camera (helps align inside Sukhna Lake parking bays & driveways)
	ParkingSpringArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("ParkingSpringArm"));
	ParkingSpringArm->SetupAttachment(GetMesh());
	ParkingSpringArm->SetRelativeLocation(FVector(0.0f, 0.0f, 180.0f));
	ParkingSpringArm->SetRelativeRotation(FRotator(-48.0f, 0.0f, 0.0f));
	ParkingSpringArm->TargetArmLength = 680.0f;
	ParkingSpringArm->bDoCollisionTest = true;
	ParkingSpringArm->ProbeSize = 18.0f;

	ParkingCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("ParkingCamera"));
	ParkingCamera->SetupAttachment(ParkingSpringArm, USpringArmComponent::SocketName);
	ParkingCamera->FieldOfView = 68.0f;
	ParkingCamera->bAutoActivate = false;

	// 4. Real Headlight Spotlights (visible live through Claude's MODE B ATricityPortalWindow!)
	HeadlightLeft = CreateDefaultSubobject<USpotLightComponent>(TEXT("HeadlightLeft"));
	HeadlightLeft->SetupAttachment(GetMesh());
	HeadlightLeft->SetRelativeLocation(FVector(226.0f, -66.0f, 68.0f));
	HeadlightLeft->SetRelativeRotation(FRotator(-4.0f, 0.0f, 0.0f));
	HeadlightLeft->SetIntensity(0.0f);
	HeadlightLeft->SetAttenuationRadius(4500.0f);
	HeadlightLeft->SetOuterConeAngle(42.0f);
	HeadlightLeft->SetLightColor(FLinearColor(1.0f, 0.95f, 0.84f));
	HeadlightLeft->SetCastShadows(false);

	HeadlightRight = CreateDefaultSubobject<USpotLightComponent>(TEXT("HeadlightRight"));
	HeadlightRight->SetupAttachment(GetMesh());
	HeadlightRight->SetRelativeLocation(FVector(226.0f, 66.0f, 68.0f));
	HeadlightRight->SetRelativeRotation(FRotator(-4.0f, 0.0f, 0.0f));
	HeadlightRight->SetIntensity(0.0f);
	HeadlightRight->SetAttenuationRadius(4500.0f);
	HeadlightRight->SetOuterConeAngle(42.0f);
	HeadlightRight->SetLightColor(FLinearColor(1.0f, 0.95f, 0.84f));
	HeadlightRight->SetCastShadows(false);

	// 5. Procedural Engine Audio Component
	EngineAudioComp = CreateDefaultSubobject<UAudioComponent>(TEXT("EngineAudioComp"));
	EngineAudioComp->SetupAttachment(GetMesh());
	EngineAudioComp->SetRelativeLocation(FVector(150.0f, 0.0f, 60.0f));
	EngineAudioComp->bAutoActivate = false;
	EngineAudioComp->SetSound(EngineIdleLoopSound);
}

void ATricityVehicleBase::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATricityVehicleBase, HeadlightMode);
	DOREPLIFETIME(ATricityVehicleBase, IndicatorMode);
	DOREPLIFETIME(ATricityVehicleBase, bBrakeLightsOn);
	DOREPLIFETIME(ATricityVehicleBase, FuelNormalized);
	DOREPLIFETIME(ATricityVehicleBase, VehicleHealthNormalized);
	DOREPLIFETIME(ATricityVehicleBase, bIsDestroyed);
}

void ATricityVehicleBase::BeginPlay()
{
	Super::BeginPlay();
	if (VehicleInteractionComp)
	{
		VehicleInteractionComp->EnsureInitialized();
		VehicleInteractionComp->OnDoorStateChanged.AddDynamic(this, &ATricityVehicleBase::HandleDoorAudioStateChanged);
		VehicleInteractionComp->OnIgnitionChanged.AddDynamic(this, &ATricityVehicleBase::HandleIgnitionAudioChanged);
	}
	if (UWorld* World = GetWorld())
	{
		if (UTricityPersistentVehicleRegistrySubsystem* Reg = World->GetSubsystem<UTricityPersistentVehicleRegistrySubsystem>())
		{
			PersistentVehicleId = Reg->RegisterVehicleActor(this, PreferredVehicleTagId);
		}
	}
	ApplyCameraProfile();
	ApplyLightingVisuals();
}

void ATricityVehicleBase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (VehicleInteractionComp)
	{
		VehicleInteractionComp->OnDoorStateChanged.RemoveDynamic(this, &ATricityVehicleBase::HandleDoorAudioStateChanged);
		VehicleInteractionComp->OnIgnitionChanged.RemoveDynamic(this, &ATricityVehicleBase::HandleIgnitionAudioChanged);
	}
	if (UWorld* World = GetWorld())
	{
		if (UTricityPersistentVehicleRegistrySubsystem* Reg = World->GetSubsystem<UTricityPersistentVehicleRegistrySubsystem>())
		{
			if (PersistentVehicleId.IsValid())
			{
				Reg->UnregisterVehicle(PersistentVehicleId);
			}
		}
	}
	Super::EndPlay(EndPlayReason);
}

void ATricityVehicleBase::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// 1.8 Hz Indicator flasher
	if (IndicatorMode != ETricityIndicatorMode::Off)
	{
		IndicatorBlinkAccumSec += DeltaSeconds;
		if (IndicatorBlinkAccumSec >= 0.28f)
		{
			IndicatorBlinkAccumSec = 0.0f;
			bIndicatorBlinkOn = !bIndicatorBlinkOn;
		}
	}
	else
	{
		bIndicatorBlinkOn = false;
		IndicatorBlinkAccumSec = 0.0f;
	}

	// Update brake light & fuel state on authority
	if (HasAuthority())
	{
		if (UChaosVehicleMovementComponent* Move = GetVehicleMovementComponent())
		{
			bBrakeLightsOn = (Move->GetBrakeInput() > 0.08f) || Move->GetHandbrakeInput();
			if (VehicleInteractionComp && VehicleInteractionComp->IsEngineRunning() && !bIsDestroyed)
			{
				const float ThrottleLoad = FMath::Max(0.15f, Move->GetThrottleInput());
				FuelNormalized = FMath::Max(0.0f, FuelNormalized - DeltaSeconds * 0.00018f * ThrottleLoad);
			}
		}
	}

	UpdateEngineAudioAndTraction(DeltaSeconds);

	// Sync persistent vehicle registry state for Claude MODE A/B Interior Engine every 0.25 s
	RegistrySyncAccumSec += DeltaSeconds;
	if (RegistrySyncAccumSec >= 0.25f)
	{
		RegistrySyncAccumSec = 0.0f;
		if (UWorld* World = GetWorld(); World && PersistentVehicleId.IsValid())
		{
			if (UTricityPersistentVehicleRegistrySubsystem* Reg = World->GetSubsystem<UTricityPersistentVehicleRegistrySubsystem>())
			{
				const bool bParked = GetVelocity().Size2D() < 25.0f && !(VehicleInteractionComp && VehicleInteractionComp->HasSeatedDriver());
				Reg->UpdateVehicleRuntimeState(
					PersistentVehicleId,
					GetActorTransform(),
					bParked,
					VehicleInteractionComp ? VehicleInteractionComp->IsEngineRunning() : false,
					HeadlightMode,
					IndicatorMode,
					FuelNormalized,
					VehicleHealthNormalized,
					bIsDestroyed);
			}
		}
	}
}

void ATricityVehicleBase::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	if (!PlayerInputComponent) return;

	PlayerInputComponent->BindAxis(TEXT("MoveForward"), this, &ATricityVehicleBase::InputThrottle);
	PlayerInputComponent->BindAxis(TEXT("MoveRight"), this, &ATricityVehicleBase::InputSteer);
	PlayerInputComponent->BindAxis(TEXT("Turn"), this, &ATricityVehicleBase::InputLookYaw);
	PlayerInputComponent->BindAxis(TEXT("LookUp"), this, &ATricityVehicleBase::InputLookPitch);
	PlayerInputComponent->BindKey(EKeys::SpaceBar, IE_Pressed, this, &ATricityVehicleBase::InputHandbrakePressed);
	PlayerInputComponent->BindKey(EKeys::SpaceBar, IE_Released, this, &ATricityVehicleBase::InputHandbrakeReleased);
	PlayerInputComponent->BindKey(EKeys::C, IE_Pressed, this, &ATricityVehicleBase::CycleCameraMode);
	PlayerInputComponent->BindKey(EKeys::L, IE_Pressed, this, &ATricityVehicleBase::CycleHeadlightMode);
}

void ATricityVehicleBase::InputThrottle(float Value)
{
	if (bIsDestroyed || FuelNormalized <= 0.0f) return;
	if (UChaosVehicleMovementComponent* Move = GetVehicleMovementComponent())
	{
		if (Value >= 0.0f)
		{
			Move->SetThrottleInput(Value);
			Move->SetBrakeInput(0.0f);
		}
		else
		{
			Move->SetThrottleInput(0.0f);
			Move->SetBrakeInput(-Value);
		}
	}
}

void ATricityVehicleBase::InputBrakeReverse(float Value)
{
	if (UChaosVehicleMovementComponent* Move = GetVehicleMovementComponent())
	{
		Move->SetBrakeInput(FMath::Clamp(Value, 0.0f, 1.0f));
	}
}

void ATricityVehicleBase::InputSteer(float Value)
{
	if (UChaosVehicleMovementComponent* Move = GetVehicleMovementComponent())
	{
		Move->SetSteeringInput(FMath::Clamp(Value, -1.0f, 1.0f));
	}
}

void ATricityVehicleBase::InputHandbrakePressed()
{
	if (UChaosVehicleMovementComponent* Move = GetVehicleMovementComponent())
	{
		Move->SetHandbrakeInput(true);
	}
}

void ATricityVehicleBase::InputHandbrakeReleased()
{
	if (UChaosVehicleMovementComponent* Move = GetVehicleMovementComponent())
	{
		Move->SetHandbrakeInput(false);
	}
}

void ATricityVehicleBase::InputLookYaw(float Value)
{
	if (FMath::Abs(Value) < 1e-4f) return;
	if (ActiveCameraMode == ETricityVehicleCameraMode::FirstPersonCockpit && CockpitCameraRHD)
	{
		FRotator R = CockpitCameraRHD->GetRelativeRotation();
		R.Yaw = FMath::Clamp(R.Yaw + Value * 1.8f, -75.0f, 75.0f);
		CockpitCameraRHD->SetRelativeRotation(R);
	}
	else if (ChaseSpringArm)
	{
		FRotator R = ChaseSpringArm->GetRelativeRotation();
		R.Yaw = FRotator::NormalizeAxis(R.Yaw + Value * 2.0f);
		ChaseSpringArm->SetRelativeRotation(R);
	}
}

void ATricityVehicleBase::InputLookPitch(float Value)
{
	if (FMath::Abs(Value) < 1e-4f) return;
	if (ActiveCameraMode == ETricityVehicleCameraMode::FirstPersonCockpit && CockpitCameraRHD)
	{
		FRotator R = CockpitCameraRHD->GetRelativeRotation();
		R.Pitch = FMath::Clamp(R.Pitch - Value * 1.4f, -20.0f, 22.0f);
		CockpitCameraRHD->SetRelativeRotation(R);
	}
}

void ATricityVehicleBase::SetCameraMode(ETricityVehicleCameraMode NewMode)
{
	ActiveCameraMode = NewMode;
	ApplyCameraProfile();
}

void ATricityVehicleBase::CycleCameraMode()
{
	const uint8 Next = (static_cast<uint8>(ActiveCameraMode) + 1) % 4;
	SetCameraMode(static_cast<ETricityVehicleCameraMode>(Next));
}

void ATricityVehicleBase::ApplyCameraProfile()
{
	if (!ChaseCamera || !CockpitCameraRHD || !ParkingCamera || !ChaseSpringArm) return;

	ChaseCamera->SetActive(false);
	CockpitCameraRHD->SetActive(false);
	ParkingCamera->SetActive(false);

	switch (ActiveCameraMode)
	{
	case ETricityVehicleCameraMode::ChaseThirdPerson:
		ChaseSpringArm->TargetArmLength = 540.0f;
		ChaseSpringArm->SocketOffset = FVector(0.0f, 0.0f, 48.0f);
		ChaseSpringArm->SetRelativeRotation(FRotator(-10.0f, 0.0f, 0.0f));
		ChaseCamera->FieldOfView = 78.0f;
		ChaseCamera->SetActive(true);
		break;
	case ETricityVehicleCameraMode::NearThirdPerson:
		ChaseSpringArm->TargetArmLength = 355.0f;
		ChaseSpringArm->SocketOffset = FVector(0.0f, 0.0f, 34.0f);
		ChaseSpringArm->SetRelativeRotation(FRotator(-6.0f, 0.0f, 0.0f));
		ChaseCamera->FieldOfView = 74.0f;
		ChaseCamera->SetActive(true);
		break;
	case ETricityVehicleCameraMode::FirstPersonCockpit:
		// Calibrated to RHD driver eye (+Y right seat) with safe forward/upward clearance to prevent headrest/roof clipping
		CockpitCameraRHD->SetRelativeLocation(FVector(8.0f, 42.0f, 114.0f));
		CockpitCameraRHD->SetRelativeRotation(FRotator(-3.0f, 0.0f, 0.0f));
		CockpitCameraRHD->SetActive(true);
		break;
	case ETricityVehicleCameraMode::ParkingTopDown:
		ParkingCamera->SetActive(true);
		break;
	}
}

void ATricityVehicleBase::CycleHeadlightMode()
{
	const uint8 Next = (static_cast<uint8>(HeadlightMode) + 1) % 3;
	SetHeadlightMode(static_cast<ETricityHeadlightMode>(Next));
}

void ATricityVehicleBase::SetHeadlightMode(ETricityHeadlightMode NewMode)
{
	if (!HasAuthority())
	{
		Server_SetHeadlightMode(NewMode);
		return;
	}
	HeadlightMode = NewMode;
	ApplyLightingVisuals();
}

void ATricityVehicleBase::SetIndicatorMode(ETricityIndicatorMode NewMode)
{
	if (!HasAuthority())
	{
		Server_SetIndicatorMode(NewMode);
		return;
	}
	IndicatorMode = NewMode;
	ApplyLightingVisuals();
}

void ATricityVehicleBase::Server_SetHeadlightMode_Implementation(ETricityHeadlightMode NewMode)
{
	SetHeadlightMode(NewMode);
}

void ATricityVehicleBase::Server_SetIndicatorMode_Implementation(ETricityIndicatorMode NewMode)
{
	SetIndicatorMode(NewMode);
}

void ATricityVehicleBase::ApplyLightingVisuals()
{
	if (IsRunningDedicatedServer()) return;
	float Intensity = 0.0f;
	float Range = 4500.0f;
	float PitchDeg = -5.0f;
	if (HeadlightMode == ETricityHeadlightMode::LowBeam)
	{
		Intensity = 85000.0f;
		Range = 4500.0f;
		PitchDeg = -5.0f;
	}
	else if (HeadlightMode == ETricityHeadlightMode::HighBeam)
	{
		Intensity = 185000.0f;
		Range = 8500.0f;
		PitchDeg = -1.5f;
	}
	for (USpotLightComponent* L : { HeadlightLeft.Get(), HeadlightRight.Get() })
	{
		if (L)
		{
			L->SetIntensity(Intensity);
			L->SetAttenuationRadius(Range);
			L->SetRelativeRotation(FRotator(PitchDeg, 0.0f, 0.0f));
		}
	}
}

void ATricityVehicleBase::ApplyRoadWetnessTraction(float Wetness01)
{
	WetTractionMultiplier = FMath::Lerp(1.0f, 0.72f, FMath::Clamp(Wetness01, 0.0f, 1.0f));
}

void ATricityVehicleBase::UpdateEngineAudioAndTraction(float DeltaSeconds)
{
	if (IsRunningDedicatedServer() || !EngineAudioComp) return;
	const bool bRun = VehicleInteractionComp && VehicleInteractionComp->IsEngineRunning() && !bIsDestroyed;
	if (bRun)
	{
		const float SpeedKph = static_cast<float>(GetVelocity().Size2D() * 0.036);
		const float Pitch = FMath::Clamp(0.75f + (SpeedKph / 160.0f) * 1.25f, 0.75f, 2.2f);
		EngineAudioComp->SetPitchMultiplier(Pitch);
		EngineAudioComp->SetVolumeMultiplier(FMath::Clamp(0.35f + (SpeedKph / 180.0f) * 0.55f, 0.35f, 0.95f));
		if (EngineAudioComp->Sound && !EngineAudioComp->IsPlaying())
		{
			EngineAudioComp->Play();
		}
	}
	else if (EngineAudioComp->IsPlaying())
	{
		EngineAudioComp->Stop();
	}
}

void ATricityVehicleBase::HandleDoorAudioStateChanged(FName DoorId, ETricityDoorState NewState)
{
	(void)DoorId;
	if (IsRunningDedicatedServer()) return;
	USoundBase* Sound = NewState == ETricityDoorState::Opening ? DoorOpenSound.Get()
		: NewState == ETricityDoorState::Closing ? DoorCloseSound.Get() : nullptr;
	if (Sound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, GetActorLocation());
	}
}

void ATricityVehicleBase::HandleIgnitionAudioChanged(bool bEngineRunning)
{
	if (IsRunningDedicatedServer()) return;
	USoundBase* Sound = bEngineRunning ? EngineStarterSound.Get() : EngineShutoffSound.Get();
	if (Sound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, GetActorLocation());
	}
}

void ATricityVehicleBase::ApplyVehicleDamage(float DamageAmount)
{
	if (!HasAuthority() || bIsDestroyed || DamageAmount <= 0.0f) return;
	VehicleHealthNormalized = FMath::Clamp(VehicleHealthNormalized - DamageAmount * 0.01f, 0.0f, 1.0f);
	if (VehicleHealthNormalized <= 0.0f)
	{
		bIsDestroyed = true;
		HandleVehicleDestruction();
	}
}

void ATricityVehicleBase::HandleVehicleDestruction()
{
	HeadlightMode = ETricityHeadlightMode::Off;
	IndicatorMode = ETricityIndicatorMode::Hazard;
	ApplyLightingVisuals();
	if (VehicleInteractionComp)
	{
		VehicleInteractionComp->SetEngineRunning(false);
		VehicleInteractionComp->ResetVehicleInputs();
		VehicleInteractionComp->SetVehicleParked(true);
		VehicleInteractionComp->ForceEjectAllOccupants();
	}
}

void ATricityVehicleBase::OnRep_Lights()
{
	ApplyLightingVisuals();
}

void ATricityVehicleBase::OnRep_Destroyed()
{
	if (bIsDestroyed)
	{
		ApplyLightingVisuals();
	}
}

FTricityVehicleHudTelemetry ATricityVehicleBase::GetVehicleHudTelemetry() const
{
	FTricityVehicleHudTelemetry T;
	T.SpeedKph = static_cast<float>(GetVelocity().Size2D() * 0.036);
	if (const UChaosWheeledVehicleMovementComponent* Wheeled = Cast<UChaosWheeledVehicleMovementComponent>(GetVehicleMovementComponent()))
	{
		T.Gear = Wheeled->GetCurrentGear();
		T.EngineRpm = Wheeled->GetEngineRotationSpeed();
		T.MaxEngineRpm = FMath::Max(1000.0f, Wheeled->GetEngineMaxRotationSpeed());
	}
	else if (VehicleInteractionComp)
	{
		T.Gear = VehicleInteractionComp->GetCurrentGear();
		T.EngineRpm = VehicleInteractionComp->IsEngineRunning() ? FMath::Clamp(850.0f + T.SpeedKph * 36.0f, 850.0f, 6800.0f) : 0.0f;
	}
	T.FuelNormalized = FuelNormalized;
	T.HealthNormalized = VehicleHealthNormalized;
	T.bEngineRunning = VehicleInteractionComp ? VehicleInteractionComp->IsEngineRunning() : false;
	T.bBrakeLightsOn = bBrakeLightsOn;
	T.bIndicatorBlinkPhase = bIndicatorBlinkOn;
	T.HeadlightMode = HeadlightMode;
	T.IndicatorMode = IndicatorMode;
	T.CameraMode = ActiveCameraMode;
	T.WetTractionMultiplier = WetTractionMultiplier;
	return T;
}
