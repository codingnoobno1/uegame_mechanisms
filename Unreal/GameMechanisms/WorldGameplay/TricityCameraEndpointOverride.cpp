#include "TricityCameraEndpointOverride.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Character.h"
#include "GameFramework/SpringArmComponent.h"
#include "Engine/World.h"

ATricityCameraEndpointOverride::ATricityCameraEndpointOverride()
{
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("CameraOverrideRoot")));
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.25f;
}

void ATricityCameraEndpointOverride::RestoreCamera()
{
	if (UCameraComponent* Camera = AdjustedCamera.Get())
	{
		Camera->SetRelativeLocation(OriginalLocation);
	}
	AdjustedCamera.Reset();
}

void ATricityCameraEndpointOverride::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Cast<ACharacter>(Pawn))
	{
		RestoreCamera();
		return;
	}
	if (Pawn && ActivationRadiusCm > 0.0f && FVector::DistSquared(Pawn->GetActorLocation(), GetActorLocation()) > FMath::Square(ActivationRadiusCm))
	{
		RestoreCamera();
		return;
	}
	UCameraComponent* Camera = Pawn ? Pawn->FindComponentByClass<UCameraComponent>() : nullptr;
	USpringArmComponent* Arm = Pawn ? Pawn->FindComponentByClass<USpringArmComponent>() : nullptr;
	if (Camera == AdjustedCamera.Get()) { return; }
	RestoreCamera();
	if (Camera && Arm && Camera->GetAttachParent() == Arm && Camera->GetAttachSocketName() == USpringArmComponent::SocketName)
	{
		OriginalLocation = Camera->GetRelativeLocation();
		AdjustedCamera = Camera;
		Camera->SetRelativeLocation(FVector::ZeroVector);
		UE_LOG(LogTemp, Display, TEXT("[CameraEndpointOverride] Applied to %s, old offset %s"), *Camera->GetName(), *OriginalLocation.ToCompactString());
	}
}

void ATricityCameraEndpointOverride::EndPlay(const EEndPlayReason::Type Reason)
{
	RestoreCamera();
	Super::EndPlay(Reason);
}
