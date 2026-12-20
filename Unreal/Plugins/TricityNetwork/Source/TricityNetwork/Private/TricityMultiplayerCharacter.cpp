#include "TricityMultiplayerCharacter.h"
#include "TricityNetworkModule.h"
#include "TricityNetworkedVehicleComponent.h"
#include "TricityInteractable.h"
#include "TricityInventoryComponent.h"
#include "TricityWorldPickup.h"
#include "TricityEquipmentManagerComponent.h"
#include "TricityHealthComponent.h"
#include "TricityAbilitySystemComponent.h"
#include "TricityGameplayTags.h"
#include "TricityVehicleInteractionComponent.h"
#include "TricityVehicleOccupantComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "WheeledVehiclePawn.h"

ATricityMultiplayerCharacter::ATricityMultiplayerCharacter()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	SetReplicateMovement(true);
	NetUpdateFrequency = 30.0f;
	MinNetUpdateFrequency = 10.0f;
	NetCullDistanceSquared = FMath::Square(45000.0f);

	GetCapsuleComponent()->InitCapsuleSize(42.0f, 96.0f);
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->bOrientRotationToMovement = true;
		Move->RotationRate = FRotator(0.0f, 540.0f, 0.0f);
		Move->JumpZVelocity = 520.0f;
		Move->AirControl = 0.35f;
		Move->MaxWalkSpeed = 420.0f;
		Move->MaxWalkSpeedCrouched = 230.0f;
		Move->NavAgentProps.bCanCrouch = true;
		Move->bEnablePhysicsInteraction = false; // Prevent character capsule from kicking Chaos vehicles during door approach
		Move->NetworkSmoothingMode = ENetworkSmoothingMode::Exponential;
	}

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 340.0f;
	CameraBoom->SocketOffset = FVector(0.0f, 45.0f, 65.0f);
	CameraBoom->bUsePawnControlRotation = true;

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;

	InventoryComponent = CreateDefaultSubobject<UTricityInventoryComponent>(TEXT("TricityInventory"));
	EquipmentComponent = CreateDefaultSubobject<UTricityEquipmentManagerComponent>(TEXT("TricityEquipment"));
	HealthComponent = CreateDefaultSubobject<UTricityHealthComponent>(TEXT("TricityHealth"));
	AbilitySystemComponent = CreateDefaultSubobject<UTricityAbilitySystemComponent>(TEXT("TricityAbilitySystem"));
	VehicleOccupantComponent = CreateDefaultSubobject<UTricityVehicleOccupantComponent>(TEXT("TricityVehicleOccupant"));

	if (USkeletalMeshComponent* MeshComp = GetMesh())
	{
		MeshComp->SetRelativeLocation(FVector(0.0f, 0.0f, -94.0f));
		MeshComp->SetRelativeRotation(FRotator(0.0f, -90.0f, 0.0f));
	}
}

void ATricityMultiplayerCharacter::BeginPlay()
{
	Super::BeginPlay();

	// Load existing Manny mannequin mesh cleanly without hard crash if missing in headless server
	if (!IsRunningDedicatedServer() && GetMesh() && !GetMesh()->GetSkeletalMeshAsset())
	{
		USkeletalMesh* Manny = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny.SKM_Manny"));
		if (!Manny)
		{
			Manny = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
		}
		if (Manny)
		{
			GetMesh()->SetSkeletalMesh(Manny);
		}
	}

	if (HasAuthority())
	{
		if (AbilitySystemComponent)
		{
			AbilitySystemComponent->InitializeTricityGAS(this, this, true);
		}
		if (InventoryComponent)
		{
			InventoryComponent->OnItemConsumed.AddDynamic(this, &ATricityMultiplayerCharacter::HandleItemConsumed);
		}
		if (HealthComponent)
		{
			HealthComponent->OnEliminated.AddDynamic(this, &ATricityMultiplayerCharacter::HandleEliminated);
		}
	}
	if (FollowCamera)
	{
		DefaultCameraFOV = FollowCamera->FieldOfView;
	}
	if (CameraBoom)
	{
		DefaultArmLength = CameraBoom->TargetArmLength;
		DefaultSocketOffset = CameraBoom->SocketOffset;
	}
}

void ATricityMultiplayerCharacter::PossessedBy(AController* NewController)
{
	Super::PossessedBy(NewController);
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->InitializeTricityGAS(this, this, HasAuthority());
	}
}

void ATricityMultiplayerCharacter::OnRep_PlayerState()
{
	Super::OnRep_PlayerState();
	if (AbilitySystemComponent)
	{
		AbilitySystemComponent->InitializeTricityGAS(this, this, false);
	}
}

UAbilitySystemComponent* ATricityMultiplayerCharacter::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

bool ATricityMultiplayerCharacter::TryActivateTricityAbilityByTag(FGameplayTag AbilityTag)
{
	return AbilitySystemComponent ? AbilitySystemComponent->TryActivateAbilityByTag(AbilityTag, true) : false;
}

bool ATricityMultiplayerCharacter::TriggerGasHeal()
{
	return TryActivateTricityAbilityByTag(TricityGameplayTags::Ability_Action_Heal);
}

bool ATricityMultiplayerCharacter::TriggerGasDash()
{
	return TryActivateTricityAbilityByTag(TricityGameplayTags::Ability_Action_Dash);
}

bool ATricityMultiplayerCharacter::TriggerGasShieldRecharge()
{
	return TryActivateTricityAbilityByTag(TricityGameplayTags::Ability_Action_ShieldRecharge);
}

void ATricityMultiplayerCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Normalized aim pitch [-90, +90] replicated via Pawn's RemoteViewPitch for upper-body Aim Offset blendspaces
	float Pitch = GetBaseAimRotation().Pitch;
	if (Pitch > 180.0f)
	{
		Pitch -= 360.0f;
	}
	CachedAimOffsetPitch = FMath::Clamp(Pitch, -90.0f, 90.0f);

	if (EquipmentComponent)
	{
		EquipmentComponent->DecayCrosshairBloom(DeltaSeconds);
	}
	UpdateAdsCameraAndAiming(DeltaSeconds);
	UpdateLocalCrosshairTargetCheck(DeltaSeconds);
}

void ATricityMultiplayerCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATricityMultiplayerCharacter, bIsSprinting);
	DOREPLIFETIME(ATricityMultiplayerCharacter, LastVehicleRejectReason);
}

void ATricityMultiplayerCharacter::GrantStarterLoadoutIfEmpty()
{
	if (!HasAuthority() || !InventoryComponent) return;
	if (InventoryComponent->GetUsedSlots() > 0) return;
	InventoryComponent->AddItem(TEXT("item.weapon.vektor_p9"), 1, TEXT("starter_vektor_p9"));
	InventoryComponent->AddItem(TEXT("item.weapon.tricity_carbine"), 1, TEXT("starter_carbine"));
	InventoryComponent->AddItem(TEXT("item.weapon.tactical_machete"), 1, TEXT("starter_machete"));
	InventoryComponent->AddItem(TEXT("item.ammo.9mm_abstract"), 60, TEXT("starter_ammo"));
	InventoryComponent->AddItem(TEXT("item.medical.first_aid"), 2, TEXT("starter_medkit"));
	InventoryComponent->AddItem(TEXT("item.drink.energy_drink"), 2, TEXT("starter_drink"));
	InventoryComponent->AddItem(TEXT("item.key.pg_room_101"), 1, TEXT("starter_pg_key"));
	InventoryComponent->AddItem(TEXT("item.vehicle.repair_kit"), 1, TEXT("starter_repair"));
}

void ATricityMultiplayerCharacter::RequestSetSprinting(bool bNewSprinting)
{
	if (HasAuthority())
	{
		bIsSprinting = bNewSprinting;
		ApplyMovementSpeedForSprint();
	}
	else
	{
		bIsSprinting = bNewSprinting;
		ApplyMovementSpeedForSprint();
		Server_SetSprinting(bNewSprinting);
	}
}

void ATricityMultiplayerCharacter::Server_SetSprinting_Implementation(bool bNewSprinting)
{
	bIsSprinting = bNewSprinting;
	ApplyMovementSpeedForSprint();
}

void ATricityMultiplayerCharacter::OnRep_Sprinting()
{
	ApplyMovementSpeedForSprint();
}

void ATricityMultiplayerCharacter::ApplyMovementSpeedForSprint()
{
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		Move->MaxWalkSpeed = bIsSprinting ? 680.0f : 420.0f;
	}
}

void ATricityMultiplayerCharacter::ToggleCrouch()
{
	if (bIsCrouched) UnCrouch();
	else Crouch();
}

void ATricityMultiplayerCharacter::RequestSetAiming(bool bNewAiming)
{
	if (!EquipmentComponent)
	{
		return;
	}
	if (bNewAiming && bIsSprinting)
	{
		RequestSetSprinting(false);
	}
	EquipmentComponent->SetAiming(bNewAiming);
	ApplyMovementSpeedForSprint();
}

void ATricityMultiplayerCharacter::ApplyLocalFireRecoil()
{
	if (!IsLocallyControlled() || !EquipmentComponent || !EquipmentComponent->IsRangedWeaponReady())
	{
		return;
	}
	float PitchDeg = 0.0f;
	float YawDeg = 0.0f;
	EquipmentComponent->GetRecoilImpulse(PitchDeg, YawDeg);
	AddControllerPitchInput(-PitchDeg * 0.45f);
	AddControllerYawInput(YawDeg * 0.45f);
}

bool ATricityMultiplayerCharacter::IsAiming() const
{
	return EquipmentComponent && EquipmentComponent->IsAiming();
}

FTricityCrosshairState ATricityMultiplayerCharacter::GetCurrentCrosshairState() const
{
	if (!EquipmentComponent)
	{
		return FTricityCrosshairState{};
	}
	const UCharacterMovementComponent* Move = GetCharacterMovement();
	const float Speed2D = GetVelocity().Size2D();
	const float MaxRefSpeed = (Move && Move->MaxWalkSpeed > 1.0f) ? Move->MaxWalkSpeed : 420.0f;
	const bool bInAir = Move ? Move->IsFalling() : false;
	return EquipmentComponent->ComputeCrosshairState(Speed2D / MaxRefSpeed, bInAir, bCrosshairOverDamageable);
}

void ATricityMultiplayerCharacter::UpdateAdsCameraAndAiming(float DeltaSeconds)
{
	const bool bAimNow = IsAiming();
	if (UCharacterMovementComponent* Move = GetCharacterMovement())
	{
		const bool bFaceAim = bAimNow;
		if (bUseControllerRotationYaw != bFaceAim)
		{
			bUseControllerRotationYaw = bFaceAim;
			Move->bOrientRotationToMovement = !bFaceAim;
		}
		const float TargetWalk = bAimNow ? 260.0f : (bIsSprinting ? 680.0f : 420.0f);
		if (!FMath::IsNearlyEqual(Move->MaxWalkSpeed, TargetWalk, 1.0f))
		{
			Move->MaxWalkSpeed = TargetWalk;
		}
	}

	if (!IsLocallyControlled() || IsRunningDedicatedServer())
	{
		return;
	}
	const float InterpSpeed = EquipmentComponent ? EquipmentComponent->GetZoomInterpSpeed() : 18.0f;
	if (FollowCamera)
	{
		const float TargetFOV = EquipmentComponent ? EquipmentComponent->GetDesiredZoomFOV(DefaultCameraFOV) : DefaultCameraFOV;
		FollowCamera->SetFieldOfView(FMath::FInterpTo(FollowCamera->FieldOfView, TargetFOV, DeltaSeconds, InterpSpeed));
	}
	if (CameraBoom)
	{
		const float TargetArm = bAimNow ? AdsArmLength : DefaultArmLength;
		const FVector TargetOff = bAimNow ? AdsSocketOffset : DefaultSocketOffset;
		CameraBoom->TargetArmLength = FMath::FInterpTo(CameraBoom->TargetArmLength, TargetArm, DeltaSeconds, InterpSpeed);
		CameraBoom->SocketOffset = FMath::VInterpTo(CameraBoom->SocketOffset, TargetOff, DeltaSeconds, InterpSpeed);
	}
}

void ATricityMultiplayerCharacter::UpdateLocalCrosshairTargetCheck(float DeltaSeconds)
{
	if (!IsLocallyControlled() || IsRunningDedicatedServer())
	{
		bCrosshairOverDamageable = false;
		return;
	}
	if (!EquipmentComponent || !EquipmentComponent->IsRangedWeaponReady())
	{
		bCrosshairOverDamageable = false;
		return;
	}
	CrosshairTraceAccumSec += DeltaSeconds;
	if (CrosshairTraceAccumSec < 0.10f)
	{
		return;
	}
	CrosshairTraceAccumSec = 0.0f;

	APlayerController* PC = Cast<APlayerController>(GetController());
	UWorld* World = GetWorld();
	if (!PC || !World)
	{
		bCrosshairOverDamageable = false;
		return;
	}
	FVector ViewLoc;
	FRotator ViewRot;
	PC->GetPlayerViewPoint(ViewLoc, ViewRot);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(TricityCrosshairCheck), false, this);
	FHitResult Hit;
	if (World->LineTraceSingleByChannel(Hit, ViewLoc, ViewLoc + ViewRot.Vector() * 9000.0f, ECC_Visibility, Params) && Hit.GetActor())
	{
		bCrosshairOverDamageable = (Hit.GetActor()->FindComponentByClass<UTricityHealthComponent>() != nullptr);
	}
	else
	{
		bCrosshairOverDamageable = false;
	}
}

AActor* ATricityMultiplayerCharacter::FindBestInteractableActor(float MaxRangeCm) const
{
	UWorld* World = GetWorld();
	if (!World) return nullptr;

	AActor* Best = nullptr;
	float BestDist = MaxRangeCm;
	const FVector MyLoc = GetActorLocation();

	// 1. World pickups (prioritize closest un-claimed pickup)
	for (TActorIterator<ATricityWorldPickup> It(World); It; ++It)
	{
		ATricityWorldPickup* P = *It;
		if (!P || P->bClaimed) continue;
		const float D = FVector::Dist(MyLoc, P->GetActorLocation());
		if (D < BestDist)
		{
			BestDist = D;
			Best = P;
		}
	}
	if (Best) return Best;

	// 2. Chaos vehicles
	for (TActorIterator<AWheeledVehiclePawn> It(World); It; ++It)
	{
		AWheeledVehiclePawn* V = *It;
		if (!V) continue;
		const float D = FVector::Dist(MyLoc, V->GetActorLocation());
		if (D < FMath::Max(MaxRangeCm, 480.0f) && D < BestDist + 160.0f)
		{
			BestDist = D;
			Best = V;
		}
	}
	return Best;
}

FString ATricityMultiplayerCharacter::GetCurrentInteractPrompt() const
{
	if (VehicleOccupantComponent && VehicleOccupantComponent->IsInVehicleOrTransition())
	{
		return TEXT("[E] Exit Vehicle");
	}
	AActor* Target = FindBestInteractableActor();
	if (!Target) return FString();
	if (Target->GetClass()->ImplementsInterface(UTricityInteractable::StaticClass()))
	{
		return ITricityInteractable::Execute_GetInteractionPrompt(Target, const_cast<ATricityMultiplayerCharacter*>(this)).ToString();
	}
	if (AWheeledVehiclePawn* Veh = Cast<AWheeledVehiclePawn>(Target))
	{
		if (UTricityNetworkedVehicleComponent* NetVeh = Veh->FindComponentByClass<UTricityNetworkedVehicleComponent>())
		{
			if (NetVeh->IsDriverSeatOccupied())
			{
				return FString::Printf(TEXT("Driver Seat Occupied (%s) · [G] Passenger"), *NetVeh->GetCurrentDriverPlayerId());
			}
		}
		return TEXT("[E] Enter Vehicle (Driver)");
	}
	return FString();
}

void ATricityMultiplayerCharacter::RequestInteractNearest(bool bPreferPassengerSeat)
{
	if (VehicleOccupantComponent && VehicleOccupantComponent->IsInVehicleOrTransition())
	{
		Server_RequestExitActiveVehicle(false);
		return;
	}
	AActor* Best = FindBestInteractableActor();
	if (Best)
	{
		Server_RequestInteractActor(Best, bPreferPassengerSeat);
	}
}

void ATricityMultiplayerCharacter::Server_RequestInteractActor_Implementation(AActor* TargetActor, bool bPreferPassengerSeat)
{
	if (!HasAuthority() || !TargetActor) return;

	const float Dist = FVector::Dist(GetActorLocation(), TargetActor->GetActorLocation());
	if (Dist > 550.0f)
	{
		UE_LOG(LogTricityNet, Warning, TEXT("Rejected out-of-range interact by %s on %s (dist=%.0fcm)"),
			*GetName(), *TargetActor->GetName(), Dist);
		return;
	}

	if (ATricityWorldPickup* Pickup = Cast<ATricityWorldPickup>(TargetActor))
	{
		Pickup->ServerTryCollect(this);
		return;
	}

	if (AWheeledVehiclePawn* Veh = Cast<AWheeledVehiclePawn>(TargetActor))
	{
		UTricityNetworkedVehicleComponent* NetVeh = UTricityNetworkedVehicleComponent::EnsureAttachedToVehicle(Veh);
		ETricityVehicleEntryRejectReason Reject = ETricityVehicleEntryRejectReason::None;
		if (NetVeh)
		{
			if (bPreferPassengerSeat)
			{
				NetVeh->ServerRequestPassengerEntry(this, Reject);
			}
			else
			{
				NetVeh->ServerRequestDriverEntry(this, Reject);
			}
			LastVehicleRejectReason = Reject;
		}
		return;
	}

	if (TargetActor->GetClass()->ImplementsInterface(UTricityInteractable::StaticClass()))
	{
		if (ITricityInteractable::Execute_CanInteract(TargetActor, this))
		{
			ITricityInteractable::Execute_ExecuteInteraction(TargetActor, this);
		}
	}
}

void ATricityMultiplayerCharacter::Server_RequestExitActiveVehicle_Implementation(bool bAllowHighSpeed)
{
	if (!HasAuthority() || !VehicleOccupantComponent) return;
	ETricityVehicleEntryRejectReason Reject = ETricityVehicleEntryRejectReason::None;
	VehicleOccupantComponent->TryExitVehicle(bAllowHighSpeed, Reject);
	LastVehicleRejectReason = Reject;
}

void ATricityMultiplayerCharacter::HandleItemConsumed(FName ItemId, float HealAmount, int32 RemainingQty)
{
	if (HasAuthority() && HealAmount > 0.0f)
	{
		if (HealthComponent)
		{
			HealthComponent->ServerHeal(HealAmount);
		}
		if (AbilitySystemComponent)
		{
			AbilitySystemComponent->ServerApplyGasHeal(HealAmount);
		}
	}
}

void ATricityMultiplayerCharacter::HandleEliminated(AActor* Victim, AActor* Eliminator)
{
	if (!HasAuthority()) return;
	UE_LOG(LogTricityNet, Log, TEXT("Player %s eliminated by %s — scheduling authoritative respawn."),
		*GetName(), Eliminator ? *Eliminator->GetName() : TEXT("Environment"));
	if (VehicleOccupantComponent && VehicleOccupantComponent->IsInVehicleOrTransition())
	{
		VehicleOccupantComponent->ForceAbortAndRestoreOnFoot();
	}
	// Reset health cleanly after 2.0s in NetworkLab / open-world prototype
	FTimerHandle RespawnTimer;
	GetWorldTimerManager().SetTimer(RespawnTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		if (HealthComponent) HealthComponent->ServerResetHealth();
		if (AbilitySystemComponent)
		{
			AbilitySystemComponent->ServerApplyGasHeal(1000.0f);
			AbilitySystemComponent->ServerApplySpawnImmunity();
		}
	}), 2.0f, false);
}
