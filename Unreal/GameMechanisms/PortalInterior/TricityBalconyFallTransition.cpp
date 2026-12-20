#include "TricityBalconyFallTransition.h"
#include "TricityBuildingInterior.h"
#include "TricityPortal.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

ATricityBalconyFallTransition::ATricityBalconyFallTransition()
{
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.02f;
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> PortalMaterial(
		TEXT("/Game/Tricity_UT/GameplayLabs/Materials/M_TricityPortal.M_TricityPortal"));
	BalconyViewMaterial = PortalMaterial.Object;
}

void ATricityBalconyFallTransition::BeginPlay()
{
	Super::BeginPlay();
	UE_LOG(LogTemp, Display, TEXT("[BalconyFall] controller active %s authority=%d"), *BuildingId, HasAuthority());
}

void ATricityBalconyFallTransition::EndPlay(const EEndPlayReason::Type Reason)
{
	if (IsValid(BalconyView)) BalconyView->Destroy();
	Super::EndPlay(Reason);
}

void ATricityBalconyFallTransition::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UWorld* W = GetWorld();
	UTricityPortalSubsystem* Sub = W ? W->GetSubsystem<UTricityPortalSubsystem>() : nullptr;
	ATricityBuildingInterior* Interior = Sub ? Sub->FindInterior(BuildingId) : nullptr;
	ATricityExteriorStreamingSource* Source = Sub ? Sub->FindExteriorSource(BuildingId) : nullptr;
	if (!W || !Sub || !Interior || !Source) return;
	// Local render-only actor. The server's lift and fall authority are unchanged.
	if (bEnableBalconyView && !IsValid(BalconyView) && BalconyViewMaterial
		&& GEngine && GEngine->GameViewport && GEngine->GetFirstLocalPlayerController(W))
	{
		const FTransform Unit = Interior->GetActorTransform();
		const FVector PlaneLocal(InteriorAnchor.X, InteriorAnchor.Y + 550.f, 425.f);
		const FQuat Front(FVector::UpVector, HALF_PI);
		const FTransform Plane(Unit.GetRotation() * Front, Unit.TransformPosition(PlaneLocal));
		BalconyView = W->SpawnActorDeferred<ATricityPortalWindow>(ATricityPortalWindow::StaticClass(), Plane,
			this, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (BalconyView)
		{
			const FQuat ExteriorFrame = Source->GetActorQuat() * FQuat(FVector::UpVector, PI);
			FVector Facade = Source->GetActorTransform().TransformPosition(ExteriorOffset);
			Facade.Z = ExteriorFloorZ + PlaneLocal.Z;
			BalconyView->ExteriorAnchor = FTransform(ExteriorFrame * Front, Facade);
			BalconyView->BuildingId = BuildingId;
			BalconyView->WindowId = TEXT("MarbellaBalconyBackdrop");
			BalconyView->PortalMaterial = BalconyViewMaterial;
			BalconyView->bBalconyBackdrop = true;
			BalconyView->ApertureCm = FVector2D(2400.f, 940.f);
			BalconyView->ResolutionScale = 0.85f;
			BalconyView->MaxResolution = 1600;
			BalconyView->UpdateHz = 30.f;
			BalconyView->FinishSpawning(Plane);
		}
	}
	if (!HasAuthority()) return;
	ACharacter* Ch = PendingPawn.Get();
	if (!Ch)
	{
		for (APawn* Occupant : Interior->GetAuthoritativeOccupants())
		{
			ACharacter* C = Cast<ACharacter>(Occupant);
			if (!C) continue;
			const FVector Local = Interior->GetActorTransform().InverseTransformPosition(C->GetActorLocation());
			const FVector Vel = C->GetVelocity();
			if (Local.Z < TriggerBelowFloor && Local.Z > -1200.f && Local.Y > BalconyMinY && Local.Y < 2400.f && Local.X > -500.f && Local.X < 2200.f && Vel.Z < -20.f)
			{
				Ch = C; PendingPawn = C; SavedLocal = Local; SavedVelocity = Vel; PendingSeconds = 0.f;
				Source->SetRetain(TEXT("BalconyFall"), true);
				C->GetCharacterMovement()->DisableMovement();
				UE_LOG(LogTemp, Display, TEXT("[BalconyFall] waiting for exterior %s local=%s velocity=%s"), *BuildingId, *Local.ToString(), *Vel.ToString());
				break;
			}
		}
	}
	if (!Ch) return;
	PendingSeconds += DeltaSeconds;
	bool bPlaced = false;
	if (Source->IsExteriorStreamingCompleted())
	{
		const FQuat Q = Source->GetActorQuat() * FQuat(FVector::UpVector, PI);
		const FVector Lateral = Q.RotateVector(FVector(SavedLocal.X - InteriorAnchor.X, 0.f, 0.f));
		const FVector Outward = Source->GetActorQuat().RotateVector(FVector(0.f, -1.f, 0.f));
		const FVector Base = Source->GetActorLocation() + Source->GetActorQuat().RotateVector(ExteriorOffset) + Lateral;
		const UCapsuleComponent* Capsule = Ch->GetCapsuleComponent();
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BalconyFall), false, Ch);
		const FCollisionShape Shape = FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight());
		for (int32 Step = 0; Step <= 8; ++Step)
		{
			FVector Target = Base + Outward * (Step * 200.f);
			Target.Z = ExteriorFloorZ + SavedLocal.Z + Capsule->GetScaledCapsuleHalfHeight() + 100.f;
			if (W->OverlapBlockingTestByChannel(Target, FQuat::Identity, ECC_Pawn, Shape, Params)) continue;
			if (!Ch->SetActorLocation(Target, false, nullptr, ETeleportType::TeleportPhysics)) continue;
			UCharacterMovementComponent* Move = Ch->GetCharacterMovement();
			Move->SetMovementMode(MOVE_Falling); Move->Velocity = Q.RotateVector(SavedVelocity);
			if (APlayerController* PC = Cast<APlayerController>(Ch->GetController()))
			{
				FRotator R = PC->GetControlRotation(); R.Yaw += Q.Rotator().Yaw; PC->SetControlRotation(R);
			}
			Sub->ReleaseInteriorOccupant(BuildingId, Ch, TEXT("balcony_fall"));
			UE_LOG(LogTemp, Display, TEXT("[BalconyFall] mapped to exterior %s velocity=%s"), *Target.ToString(), *Move->Velocity.ToString());
			bPlaced = true; break;
		}
	}
	if (bPlaced || PendingSeconds > 15.f)
	{
		if (!bPlaced)
		{
			// Do not strand the player in the remote void if the exterior never becomes safe.
			const FVector Safe = Interior->GetActorTransform().TransformPosition(FVector(824.f, 700.f, 120.f));
			Ch->SetActorLocation(Safe, false, nullptr, ETeleportType::TeleportPhysics);
			Ch->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
			UE_LOG(LogTemp, Warning, TEXT("[BalconyFall] exterior unavailable; returned to interior"));
		}
		Source->SetRetain(TEXT("BalconyFall"), false); PendingPawn.Reset();
	}
}
