#include "TricityMultiplayerCharacter.h"
#include "TricityNetworkModule.h"
#include "TricityNetworkedVehicleComponent.h"
#include "TricityInteractable.h"
#include "TricityInventoryComponent.h"
#include "TricityWorldPickup.h"
#include "TricityEquipmentManagerComponent.h"
#include "TricityHealthComponent.h"
#include "TricityVehicleInteractionComponent.h"
#include "TricityVehicleOccupantComponent.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "WheeledVehiclePawn.h"

ATricityMultiplayerCharacter::ATricityMultiplayerCharacter()
{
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
		if (InventoryComponent)
		{
			InventoryComponent->OnItemConsumed.AddDynamic(this, &ATricityMultiplayerCharacter::HandleItemConsumed);
		}
		if (HealthComponent)
		{
			HealthComponent->OnEliminated.AddDynamic(this, &ATricityMultiplayerCharacter::HandleEliminated);
		}
	}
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
	if (HasAuthority() && HealthComponent && HealAmount > 0.0f)
	{
		HealthComponent->ServerHeal(HealAmount);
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
	}), 2.0f, false);
}
