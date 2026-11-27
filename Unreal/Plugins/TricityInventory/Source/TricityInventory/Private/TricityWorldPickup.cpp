#include "TricityWorldPickup.h"
#include "TricityInventoryComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

ATricityWorldPickup::ATricityWorldPickup()
{
	bReplicates = true;
	SetReplicateMovement(true);
	NetUpdateFrequency = 10.0f;
	MinNetUpdateFrequency = 2.0f;
	NetDormancy = DORM_Awake;

	TriggerSphere = CreateDefaultSubobject<USphereComponent>(TEXT("TriggerSphere"));
	TriggerSphere->InitSphereRadius(65.0f);
	TriggerSphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	TriggerSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	TriggerSphere->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	TriggerSphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	RootComponent = TriggerSphere;

	VisualMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("VisualMesh"));
	VisualMesh->SetupAttachment(RootComponent);
	VisualMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	VisualMesh->SetRelativeScale3D(FVector(0.38f, 0.38f, 0.38f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeFinder(TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (CubeFinder.Succeeded())
	{
		VisualMesh->SetStaticMesh(CubeFinder.Object);
	}
}

void ATricityWorldPickup::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATricityWorldPickup, ItemId);
	DOREPLIFETIME(ATricityWorldPickup, Quantity);
	DOREPLIFETIME(ATricityWorldPickup, DisplayLabel);
	DOREPLIFETIME(ATricityWorldPickup, bClaimed);
}

void ATricityWorldPickup::OnRep_Claimed()
{
	SetActorHiddenInGame(bClaimed);
	SetActorEnableCollision(!bClaimed);
}

bool ATricityWorldPickup::ServerTryCollect(AActor* Collector, const FString& TxNonce)
{
	if (!HasAuthority() || bClaimed || !Collector || Quantity <= 0 || ItemId.IsNone())
	{
		return false;
	}
	if (FVector::Dist(GetActorLocation(), Collector->GetActorLocation()) > 380.0f)
	{
		return false;
	}
	UTricityInventoryComponent* Inv = Collector->FindComponentByClass<UTricityInventoryComponent>();
	if (!Inv)
	{
		return false;
	}
	// Atomic claim lock BEFORE AddItem so concurrent same-frame calls never double-award.
	bClaimed = true;
	const FString EffectiveNonce = TxNonce.IsEmpty()
		? FString::Printf(TEXT("pickup_%s_%u"), *GetName(), GetUniqueID())
		: TxNonce;
	if (!Inv->AddItem(ItemId, Quantity, EffectiveNonce))
	{
		bClaimed = false;
		return false;
	}
	OnRep_Claimed();
	SetLifeSpan(1.5f);
	return true;
}

FText ATricityWorldPickup::GetInteractionPrompt_Implementation(AActor* Interactor) const
{
	if (bClaimed) return FText::GetEmpty();
	return FText::FromString(FString::Printf(TEXT("[E] Pick up %s (x%d)"), *DisplayLabel, Quantity));
}

bool ATricityWorldPickup::CanInteract_Implementation(AActor* Interactor) const
{
	return !bClaimed && Interactor != nullptr && FVector::Dist(GetActorLocation(), Interactor->GetActorLocation()) <= 380.0f;
}

void ATricityWorldPickup::ExecuteInteraction_Implementation(AActor* Interactor)
{
	if (HasAuthority())
	{
		ServerTryCollect(Interactor);
	}
}
