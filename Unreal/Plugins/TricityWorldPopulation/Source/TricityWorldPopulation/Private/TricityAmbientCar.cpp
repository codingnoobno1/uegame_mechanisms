#include "TricityAmbientCar.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputCoreTypes.h"
#include "GameFramework/SpringArmComponent.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

ATricityAmbientCar::ATricityAmbientCar()
{
    PrimaryActorTick.bCanEverTick = true;
    bUseControllerRotationPitch = false;
    bUseControllerRotationYaw = false;
    bUseControllerRotationRoll = false;
    CollisionBody = CreateDefaultSubobject<UBoxComponent>(TEXT("TrafficChassisCollision"));
    RootComponent = CollisionBody;
    CollisionBody->SetCollisionObjectType(ECC_Vehicle);
    CollisionBody->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    CollisionBody->SetCollisionResponseToAllChannels(ECR_Block);
    CollisionBody->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
    CollisionBody->SetSimulatePhysics(false);
    CollisionBody->SetCanEverAffectNavigation(false);
    VisualRoot = CreateDefaultSubobject<USceneComponent>(TEXT("VehicleVisualRoot"));
    VisualRoot->SetupAttachment(RootComponent);
    DriveCameraArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("DriveCameraArm"));
    DriveCameraArm->SetupAttachment(RootComponent);
    DriveCameraArm->TargetArmLength = 550.0f;
    DriveCameraArm->SetRelativeLocation(FVector(0.0f, 0.0f, 40.0f));
    DriveCameraArm->SetRelativeRotation(FRotator(-12.0f, 0.0f, 0.0f));
    DriveCameraArm->bUsePawnControlRotation = false;
    DriveCameraArm->bInheritYaw = true;
    DriveCameraArm->bInheritPitch = false;
    DriveCameraArm->bInheritRoll = false;
    DriveCameraArm->bDoCollisionTest = true;
    DriveCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("DriveCamera"));
    DriveCamera->SetupAttachment(DriveCameraArm, USpringArmComponent::SocketName);
    auto AddVisualPart = [](FTricityAmbientVisualVariant& V, const TCHAR* MeshPath,
        std::initializer_list<const TCHAR*> MaterialPaths, bool bWheel)
    {
        FTricityAmbientVisualPart P;
        ConstructorHelpers::FObjectFinder<UStaticMesh> Mesh(MeshPath);
        P.Mesh = Mesh.Object; P.bWheel = bWheel;
        for (const TCHAR* MaterialPath : MaterialPaths)
        {
            ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(MaterialPath);
            P.Materials.Add(Material.Object);
        }
        V.Parts.Add(MoveTemp(P));
    };
#include "TricityCitySampleVisualCatalog.inl"
    const TCHAR* PaintPaths[] = {
        TEXT("/Game/AutomotiveMaterials/Materials/Exterior/CarPaint/MI_CarPaint_Charcoal.MI_CarPaint_Charcoal"),
        TEXT("/Game/AutomotiveMaterials/Materials/Exterior/CarPaint/MI_CarPaint_DarkBlue.MI_CarPaint_DarkBlue"),
        TEXT("/Game/AutomotiveMaterials/Materials/Exterior/CarPaint/MI_CarPaint_Beige.MI_CarPaint_Beige")
    };
    for (int32 I = 0; I < VisualVariants.Num(); ++I)
    {
        ConstructorHelpers::FObjectFinder<UMaterialInterface> Paint(PaintPaths[I % 3]);
        VisualVariants[I].AutomotivePaint = Paint.Object;
        // Verified against each original frame material's M_veh_carPaint parent.
        VisualVariants[I].PaintMaterialIndex = I == 0 ? 1 : 2;
    }
    // The audited cars all have four wheels, frame, glass, and two brake components.
    for (int32 I = 0; I < 8; ++I)
    {
        UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("VehiclePart%d"), I));
        Part->SetupAttachment(VisualRoot);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
        VisualParts.Add(Part);
    }
    ConfigureVisualVariant(0, false);
}

void ATricityAmbientCar::ConfigureVisualVariant(int32 Seed, bool bUseAutomotivePaint)
{
    if (VisualVariants.IsEmpty()) return;
    VariantIndex = FMath::Abs(Seed % VisualVariants.Num());
    const auto& Variant = VisualVariants[VariantIndex];
    WheelCenters.Reset(); WheelRadii.Reset();
    float LowestZ = TNumericLimits<float>::Max();
    for (int32 I = 0; I < VisualParts.Num(); ++I)
    {
        UStaticMeshComponent* Part = VisualParts[I];
        if (!Variant.Parts.IsValidIndex(I)) { Part->SetVisibility(false); continue; }
        const auto& Definition = Variant.Parts[I];
        Part->SetStaticMesh(Definition.Mesh);
        Part->SetRelativeTransform(FTransform::Identity);
        Part->EmptyOverrideMaterials();
        for (int32 M = 0; M < Definition.Materials.Num(); ++M) Part->SetMaterial(M, Definition.Materials[M]);
        if (I == 4 && bUseAutomotivePaint && Variant.AutomotivePaint)
            Part->SetMaterial(Variant.PaintMaterialIndex, Variant.AutomotivePaint);
        Part->SetVisibility(Definition.Mesh != nullptr); Part->SetHiddenInGame(false);
        if (Definition.Mesh)
        {
            const auto B = Definition.Mesh->GetBounds();
            LowestZ = FMath::Min(LowestZ, float(B.Origin.Z - B.BoxExtent.Z));
            WheelCenters.Add(B.Origin);
            WheelRadii.Add(Definition.bWheel ? FMath::Max(10.0f, float(B.BoxExtent.Z)) : 0.0f);
        }
        else { WheelCenters.Add(FVector::ZeroVector); WheelRadii.Add(0.0f); }
    }
    if (Variant.Parts.IsValidIndex(4) && Variant.Parts[4].Mesh)
    {
        const auto ChassisBounds = Variant.Parts[4].Mesh->GetBounds();
        // Keep the collision primitive at the actual chassis centre, with visuals offset
        // back into the original vehicle coordinate frame. Wheels retain ground clearance.
        CollisionBody->SetBoxExtent(ChassisBounds.BoxExtent);
        VisualRoot->SetRelativeLocation(-ChassisBounds.Origin);
        GroundOffsetCm = ChassisBounds.Origin.Z - LowestZ + 3.0f;
    }
}

void ATricityAmbientCar::ClaimForPlayer()
{
    if (!bClaimedByPlayer)
    {
        DriveSpeedCm = SpeedCmPerSecond;
    }
    bClaimedByPlayer = true;
    Path.Reset();
    TargetIndex = 0;
}

void ATricityAmbientCar::Park()
{
    DriveSpeedCm = 0.0f;
}

float ATricityAmbientCar::GetSpeedKph() const
{
    if (const AActor* Host = GetAttachParentActor())
    {
        return FMath::Abs(FVector::DotProduct(Host->GetVelocity(), Host->GetActorForwardVector())) * 0.036f;
    }
    return FMath::Abs(SpeedCmPerSecond) * 0.036f;
}

bool ATricityAmbientCar::HasVisibleVehicleMesh() const
{
    return VisualVariants.IsValidIndex(VariantIndex) && VisualParts.Num() == 8 &&
        VisualParts.ContainsByPredicate([](const auto& P) { return P && P->GetStaticMesh(); });
}

void ATricityAmbientCar::InitializePath(const TArray<FVector>& Points, float SpeedKmh)
{
    Path = Points; SpeedCmPerSecond = SpeedKmh / 3.6f * 100.0f;
    TargetIndex = Path.Num() > 1 ? 1 : 0; TravelledCm = 0.0f;
    if (Path.Num() > 1 && HasVisibleVehicleMesh())
    {
        SetActorLocation(Path[0] + FVector(0, 0, GroundOffsetCm));
        UE_LOG(LogTemp, Display, TEXT("[TricityTraffic] CitySample visual=%s parts=%d at=%s"),
            *VisualVariants[VariantIndex].SourceVariant, VisualParts.Num(), *GetActorLocation().ToString());
    }
}

void ATricityAmbientCar::SpinWheels()
{
    for (int32 I = 0; I < VisualParts.Num(); ++I)
    {
        if (!WheelRadii.IsValidIndex(I) || WheelRadii[I] <= 0.0f) continue;
        const FQuat Rotation(FVector::RightVector, -FMath::Fmod(TravelledCm / WheelRadii[I], 2.0f * PI));
        VisualParts[I]->SetRelativeRotation(Rotation);
        VisualParts[I]->SetRelativeLocation(WheelCenters[I] - Rotation.RotateVector(WheelCenters[I]));
    }
}

namespace
{
    const UInputAction* DriveAction(const TCHAR* Path)
    {
        static TMap<FString, TWeakObjectPtr<const UInputAction>> Cache;
        if (const TWeakObjectPtr<const UInputAction>* Found = Cache.Find(Path))
        {
            if (Found->IsValid()) { return Found->Get(); }
        }
        const UInputAction* Action = LoadObject<UInputAction>(nullptr, Path);
        Cache.Add(Path, Action);
        return Action;
    }

    float ActionAxis(const APlayerController* PC, const TCHAR* Path)
    {
        const ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
        const UEnhancedInputLocalPlayerSubsystem* Subsystem = LocalPlayer
            ? LocalPlayer->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>() : nullptr;
        const UEnhancedPlayerInput* Input = Subsystem ? Subsystem->GetPlayerInput() : nullptr;
        const UInputAction* Action = Input ? DriveAction(Path) : nullptr;
        return (Input && Action) ? Input->GetActionValue(Action).Get<float>() : 0.0f;
    }
}

void ATricityAmbientCar::DriveTick(float Dt)
{
    APlayerController* PC = Cast<APlayerController>(GetController());
    // The sports-car mapping context owns W/S/A/D, so the pedal actions are the
    // input that actually stays down. Raw keys cover a context that is not applied yet.
    const bool bThrottle = (ActionAxis(PC, TEXT("/Game/VehicleTemplate/Input/Actions/IA_Throttle.IA_Throttle")) > 0.2f)
        || (PC && (PC->IsInputKeyDown(EKeys::W) || PC->IsInputKeyDown(EKeys::Up)));
    const bool bBrake = (ActionAxis(PC, TEXT("/Game/VehicleTemplate/Input/Actions/IA_Brake.IA_Brake")) > 0.2f)
        || (PC && (PC->IsInputKeyDown(EKeys::S) || PC->IsInputKeyDown(EKeys::Down)));
    const float Steer = FMath::Clamp(
        ActionAxis(PC, TEXT("/Game/VehicleTemplate/Input/Actions/IA_Steering.IA_Steering"))
        + (PC && (PC->IsInputKeyDown(EKeys::D) || PC->IsInputKeyDown(EKeys::Right)) ? 1.0f : 0.0f)
        - (PC && (PC->IsInputKeyDown(EKeys::A) || PC->IsInputKeyDown(EKeys::Left)) ? 1.0f : 0.0f),
        -1.0f, 1.0f);
    const bool bHandbrake = (FMath::Abs(ActionAxis(PC, TEXT("/Game/VehicleTemplate/Input/Actions/IA_Handbrake.IA_Handbrake"))) > 0.2f)
        || (PC && PC->IsInputKeyDown(EKeys::SpaceBar));

    const float MaxSpeed = 3600.0f;
    if (bHandbrake)
    {
        DriveSpeedCm = FMath::FInterpTo(DriveSpeedCm, 0.0f, Dt, 6.0f);
    }
    else if (bBrake && DriveSpeedCm > 80.0f)
    {
        DriveSpeedCm = FMath::Max(0.0f, DriveSpeedCm - 1800.0f * Dt);
    }
    else if (bBrake)
    {
        DriveSpeedCm = FMath::Max(-700.0f, DriveSpeedCm - 700.0f * Dt);
    }
    else if (bThrottle)
    {
        DriveSpeedCm = FMath::Min(MaxSpeed, DriveSpeedCm + 900.0f * Dt);
    }
    else
    {
        DriveSpeedCm = FMath::FInterpTo(DriveSpeedCm, 0.0f, Dt, 0.35f);
    }

    FRotator Rot = GetActorRotation();
    const float Turn = FMath::Clamp(FMath::Abs(DriveSpeedCm) / 700.0f, 0.25f, 1.0f);
    Rot.Yaw += Steer * 75.0f * Turn * FMath::Sign(DriveSpeedCm >= 0.0f ? 1.0f : -1.0f) * Dt;
    Rot.Pitch = 0.0f;
    Rot.Roll = 0.0f;

    FVector Pos = GetActorLocation() + Rot.Vector() * DriveSpeedCm * Dt;
    UWorld* World = GetWorld();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(AmbientDriveGround), false, this);
    FHitResult Ground;
    if (World && World->LineTraceSingleByChannel(Ground, Pos + FVector(0, 0, 250), Pos - FVector(0, 0, 500), ECC_Visibility, Query)
        && Ground.ImpactNormal.Z > 0.55f)
    {
        Pos.Z = Ground.ImpactPoint.Z + GroundOffsetCm;
    }
    FHitResult Block;
    SetActorLocationAndRotation(Pos, Rot, true, &Block);
    if (Block.bBlockingHit && (Block.bStartPenetrating || (Block.ImpactNormal.Z >= 0.55f && Block.Time < 0.2f)))
    {
        // Resting on the road was wiping the throttle, so a stopped car could not pull away.
        SetActorLocationAndRotation(Pos, Rot, false, nullptr, ETeleportType::TeleportPhysics);
    }
    else if (Block.bBlockingHit && Block.ImpactNormal.Z < 0.45f)
    {
        DriveSpeedCm *= 0.5f;
    }
    TravelledCm += FMath::Abs(DriveSpeedCm) * Dt;
    SpinWheels();
}

void ATricityAmbientCar::Tick(float Dt)
{
    Super::Tick(Dt);
    if (!HasVisibleVehicleMesh()) return;
    // Sitting in the car mounts this mesh on the Chaos sports-car body. Keep the mesh, spin its wheels.
    if (bClaimedByPlayer)
    {
        if (const AActor* Host = GetAttachParentActor())
        {
            TravelledCm += FVector::DotProduct(Host->GetVelocity(), Host->GetActorForwardVector()) * Dt;
            SpinWheels();
        }
        return;
    }
    if (!Path.IsValidIndex(TargetIndex)) return;
    const FVector Here = GetActorLocation();
    const FVector To = (Path[TargetIndex] - Here) * FVector(1, 1, 0);
    const double Distance = To.Length();
    if (Distance < 50.0) { if (++TargetIndex >= Path.Num()) Destroy(); return; }
    const double StepCm = FMath::Min(double(SpeedCmPerSecond * Dt), Distance);
    FVector Position = Here + To.GetSafeNormal() * StepCm;
    const double Alpha = 1.0 - FMath::Clamp(FVector::Dist2D(Position, Path[TargetIndex]) /
        FMath::Max(1.0, FVector::Dist2D(Path[TargetIndex - 1], Path[TargetIndex])), 0.0, 1.0);
    Position.Z = FMath::Lerp(Path[TargetIndex - 1].Z, Path[TargetIndex].Z, Alpha) + GroundOffsetCm;
    FHitResult BlockingHit;
    SetActorLocationAndRotation(Position, FRotator(0, To.Rotation().Yaw, 0), true, &BlockingHit);
    TravelledCm += FVector::Dist2D(Here, GetActorLocation());
    SpinWheels();
}
