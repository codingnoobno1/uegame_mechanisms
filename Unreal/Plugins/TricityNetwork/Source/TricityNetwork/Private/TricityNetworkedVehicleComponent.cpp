#include "TricityNetworkedVehicleComponent.h"
#include "TricityNetworkModule.h"
#include "TricityInventoryComponent.h"
#include "TricityVehicleInteractionComponent.h"
#include "TricityVehicleOccupantComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerState.h"
#include "Net/UnrealNetwork.h"
#include "WheeledVehiclePawn.h"

UTricityNetworkedVehicleComponent::UTricityNetworkedVehicleComponent()
{
	SetIsReplicatedByDefault(true);
}

void UTricityNetworkedVehicleComponent::BeginPlay()
{
	Super::BeginPlay();
	if (AWheeledVehiclePawn* Veh = GetVehiclePawn())
	{
		if (Veh->HasAuthority())
		{
			Veh->SetReplicates(true);
			Veh->SetReplicateMovement(true);
			Veh->NetUpdateFrequency = 30.0f;
			Veh->MinNetUpdateFrequency = 10.0f;
		}
		UTricityVehicleInteractionComponent* Interact = GetInteractionComponent();
		if (!Interact && Veh->HasAuthority())
		{
			Interact = NewObject<UTricityVehicleInteractionComponent>(Veh, TEXT("TricityVehicleInteractionAuto"));
			Interact->DefaultProfileHandedness = ETricityDriveHandedness::RightHandDrive;
			Interact->bParkWhenDriverAbsent = true;
			Interact->RegisterComponent();
		}
		if (Interact)
		{
			Interact->EnsureInitialized();
			Interact->OnSeatOccupancyChanged.AddDynamic(this, &UTricityNetworkedVehicleComponent::HandleSeatOccupancyChanged);
		}
	}
}

void UTricityNetworkedVehicleComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UTricityNetworkedVehicleComponent, VehicleNetId);
	DOREPLIFETIME(UTricityNetworkedVehicleComponent, MaxVehicleHealth);
	DOREPLIFETIME(UTricityNetworkedVehicleComponent, VehicleHealth);
	DOREPLIFETIME(UTricityNetworkedVehicleComponent, CurrentDriverPlayerId);
	DOREPLIFETIME(UTricityNetworkedVehicleComponent, FuelNormalized);
}

UTricityNetworkedVehicleComponent* UTricityNetworkedVehicleComponent::EnsureAttachedToVehicle(AWheeledVehiclePawn* VehiclePawn, FName InVehicleNetId)
{
	if (!VehiclePawn) return nullptr;
	UTricityVehicleInteractionComponent* Interact = VehiclePawn->FindComponentByClass<UTricityVehicleInteractionComponent>();
	if (!Interact)
	{
		Interact = NewObject<UTricityVehicleInteractionComponent>(VehiclePawn, TEXT("TricityVehicleInteractionRuntime"));
		Interact->DefaultProfileHandedness = ETricityDriveHandedness::RightHandDrive;
		Interact->bParkWhenDriverAbsent = true;
		Interact->RegisterComponent();
		Interact->EnsureInitialized();
	}
	UTricityNetworkedVehicleComponent* NetComp = VehiclePawn->FindComponentByClass<UTricityNetworkedVehicleComponent>();
	if (!NetComp)
	{
		NetComp = NewObject<UTricityNetworkedVehicleComponent>(VehiclePawn, TEXT("TricityNetworkedVehicleRuntime"));
		NetComp->VehicleNetId = InVehicleNetId;
		NetComp->RegisterComponent();
	}
	return NetComp;
}

UTricityVehicleInteractionComponent* UTricityNetworkedVehicleComponent::GetInteractionComponent() const
{
	return GetOwner() ? GetOwner()->FindComponentByClass<UTricityVehicleInteractionComponent>() : nullptr;
}

AWheeledVehiclePawn* UTricityNetworkedVehicleComponent::GetVehiclePawn() const
{
	return Cast<AWheeledVehiclePawn>(GetOwner());
}

bool UTricityNetworkedVehicleComponent::IsDriverSeatOccupied() const
{
	if (UTricityVehicleInteractionComponent* Interact = GetInteractionComponent())
	{
		return Interact->GetSeatOccupant(0) != nullptr;
	}
	return false;
}

bool UTricityNetworkedVehicleComponent::ServerRequestDriverEntry(ACharacter* Requester, ETricityVehicleEntryRejectReason& OutRejectReason)
{
	OutRejectReason = ETricityVehicleEntryRejectReason::InvalidCharacter;
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		OutRejectReason = ETricityVehicleEntryRejectReason::NotAuthority;
		return false;
	}
	UTricityVehicleInteractionComponent* Interact = GetInteractionComponent();
	if (!Interact || !Requester) return false;
	Interact->EnsureInitialized();

	// Hard single-authority exclusivity: if another player occupies driver seat 0, reject explicitly!
	ACharacter* ExistingDriver = Interact->GetSeatOccupant(0);
	if (ExistingDriver && ExistingDriver != Requester)
	{
		OutRejectReason = ETricityVehicleEntryRejectReason::AlreadyOccupied;
		UE_LOG(LogTricityNet, Warning, TEXT("Vehicle %s REJECTED driver entry for %s: seat 0 occupied by %s"),
			*VehicleNetId.ToString(), *Requester->GetName(), *ExistingDriver->GetName());
		return false;
	}

	UTricityVehicleOccupantComponent* Occ = Requester->FindComponentByClass<UTricityVehicleOccupantComponent>();
	if (!Occ)
	{
		OutRejectReason = ETricityVehicleEntryRejectReason::InvalidCharacter;
		return false;
	}
	Requester->MoveIgnoreActorAdd(GetOwner());
	if (UCapsuleComponent* Cap = Requester->GetCapsuleComponent())
	{
		// Prevent Chaos physics solver overlap impulse against ECC_Vehicle chassis during door approach!
		Cap->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Ignore);
	}
	const bool bEntered = Occ->TryEnterVehicle(Interact, false, OutRejectReason);
	if (!bEntered)
	{
		if (UCapsuleComponent* Cap = Requester->GetCapsuleComponent())
		{
			Cap->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Block);
		}
	}
	if (bEntered)
	{
		if (const APlayerState* PS = Requester->GetPlayerState())
		{
			CurrentDriverPlayerId = PS->GetPlayerName();
		}
		else
		{
			CurrentDriverPlayerId = Requester->GetName();
		}
		OnVehicleStateChanged.Broadcast(VehicleNetId, GetVehicleHealthNormalized(), CurrentDriverPlayerId);
	}
	return bEntered;
}

bool UTricityNetworkedVehicleComponent::ServerRequestPassengerEntry(ACharacter* Requester, ETricityVehicleEntryRejectReason& OutRejectReason)
{
	OutRejectReason = ETricityVehicleEntryRejectReason::InvalidCharacter;
	if (!GetOwner() || !GetOwner()->HasAuthority())
	{
		OutRejectReason = ETricityVehicleEntryRejectReason::NotAuthority;
		return false;
	}
	UTricityVehicleInteractionComponent* Interact = GetInteractionComponent();
	UTricityVehicleOccupantComponent* Occ = Requester ? Requester->FindComponentByClass<UTricityVehicleOccupantComponent>() : nullptr;
	if (!Interact || !Occ) return false;
	Interact->EnsureInitialized();
	return Occ->TryEnterVehicle(Interact, true, OutRejectReason);
}

void UTricityNetworkedVehicleComponent::ServerHandleOccupantDisconnected(ACharacter* DisconnectedChar)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !DisconnectedChar) return;
	if (UTricityVehicleInteractionComponent* Interact = GetInteractionComponent())
	{
		const int32 SeatIdx = Interact->FindSeatIndexForCharacter(DisconnectedChar);
		if (SeatIdx != INDEX_NONE)
		{
			if (UTricityVehicleOccupantComponent* Occ = DisconnectedChar->FindComponentByClass<UTricityVehicleOccupantComponent>())
			{
				Occ->ForceAbortAndRestoreOnFoot();
			}
			Interact->ServerReleaseSeat(SeatIdx, DisconnectedChar);
			if (SeatIdx == 0)
			{
				Interact->ResetVehicleInputs();
				Interact->SetEngineRunning(false);
				Interact->SetVehicleParked(true);
				CurrentDriverPlayerId.Empty();
				UE_LOG(LogTricityNet, Log, TEXT("Vehicle %s safely parked & seat 0 released after driver disconnect."), *VehicleNetId.ToString());
			}
			OnVehicleStateChanged.Broadcast(VehicleNetId, GetVehicleHealthNormalized(), CurrentDriverPlayerId);
		}
	}
}

float UTricityNetworkedVehicleComponent::ServerApplyVehicleDamage(float DamageAmount)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || DamageAmount <= 0.0f) return 0.0f;
	const float Prev = VehicleHealth;
	VehicleHealth = FMath::Clamp(VehicleHealth - DamageAmount, 0.0f, MaxVehicleHealth);
	OnVehicleStateChanged.Broadcast(VehicleNetId, GetVehicleHealthNormalized(), CurrentDriverPlayerId);
	return Prev - VehicleHealth;
}

bool UTricityNetworkedVehicleComponent::ServerRepairVehicle(ACharacter* Repairer)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !Repairer) return false;
	if (VehicleHealth >= MaxVehicleHealth) return false;
	UTricityInventoryComponent* Inv = Repairer->FindComponentByClass<UTricityInventoryComponent>();
	if (!Inv || !Inv->RemoveItemById(TEXT("item.vehicle.repair_kit"), 1))
	{
		return false;
	}
	VehicleHealth = FMath::Clamp(VehicleHealth + 50.0f, 0.0f, MaxVehicleHealth);
	OnVehicleStateChanged.Broadcast(VehicleNetId, GetVehicleHealthNormalized(), CurrentDriverPlayerId);
	return true;
}

bool UTricityNetworkedVehicleComponent::ServerRecoverVehicle()
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return false;
	AWheeledVehiclePawn* Veh = GetVehiclePawn();
	if (!Veh) return false;
	const FVector Loc = Veh->GetActorLocation() + FVector(0.0f, 0.0f, 120.0f);
	const FRotator Upright(0.0f, Veh->GetActorRotation().Yaw, 0.0f);
	Veh->SetActorLocationAndRotation(Loc, Upright, false, nullptr, ETeleportType::ResetPhysics);
	if (UTricityVehicleInteractionComponent* Interact = GetInteractionComponent())
	{
		Interact->ResetVehicleInputs();
		Interact->SetVehicleParked(true);
	}
	UE_LOG(LogTricityNet, Log, TEXT("Vehicle %s recovered upright at %s"), *VehicleNetId.ToString(), *Loc.ToCompactString());
	return true;
}

float UTricityNetworkedVehicleComponent::GetSpeedKmh() const
{
	if (UTricityVehicleInteractionComponent* Interact = GetInteractionComponent())
	{
		return Interact->GetVehicleSpeedCmPerSec() * 0.036f;
	}
	return 0.0f;
}

int32 UTricityNetworkedVehicleComponent::GetCurrentGear() const
{
	if (UTricityVehicleInteractionComponent* Interact = GetInteractionComponent())
	{
		return Interact->GetCurrentGear();
	}
	return 0;
}

int32 UTricityNetworkedVehicleComponent::GetOccupiedSeatCount() const
{
	int32 Count = 0;
	if (UTricityVehicleInteractionComponent* Interact = GetInteractionComponent())
	{
		for (int32 i = 0; i < Interact->GetNumSeats(); ++i)
		{
			if (Interact->GetSeatOccupant(i) != nullptr) Count++;
		}
	}
	return Count;
}

void UTricityNetworkedVehicleComponent::HandleSeatOccupancyChanged(int32 SeatIndex, ACharacter* Occupant, ETricitySeatPhase Phase)
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	if (SeatIndex == 0)
	{
		if (Occupant && Phase != ETricitySeatPhase::Empty)
		{
			CurrentDriverPlayerId = Occupant->GetPlayerState() ? Occupant->GetPlayerState()->GetPlayerName() : Occupant->GetName();
		}
		else
		{
			CurrentDriverPlayerId.Empty();
			if (Occupant && Occupant->GetCapsuleComponent())
			{
				Occupant->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Block);
			}
		}
		OnVehicleStateChanged.Broadcast(VehicleNetId, GetVehicleHealthNormalized(), CurrentDriverPlayerId);
	}
}

void UTricityNetworkedVehicleComponent::OnRep_VehicleState()
{
	OnVehicleStateChanged.Broadcast(VehicleNetId, GetVehicleHealthNormalized(), CurrentDriverPlayerId);
}
