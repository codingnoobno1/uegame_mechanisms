#include "TricityAmbientNpc.h"
#include "TricityPopulationDirectorSubsystem.h"
#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"
#include "TimerManager.h"
#include "Widgets/Notifications/SProgressBar.h"

namespace
{
    constexpr float HealthBarRange = 2500.f;        // bars beyond this are clutter
    constexpr float HarmlessKmh = 5.f;              // brushing past at walking pace does nothing
    constexpr float DamagePerKmh = 3.f;             // 10 km/h = 15, 20 km/h = 45, about 38 km/h kills
    const TCHAR* NearMissLine = TEXT("/Game/Tricity_UT/Audio/Characters/Dialogue/Gangster/SW_VO_Gangster_Gedi_Taunt.SW_VO_Gangster_Gedi_Taunt");
}

ATricityAmbientNpc::ATricityAmbientNpc()
{
    PrimaryActorTick.bCanEverTick = true;
    bUseControllerRotationYaw = false;
    GetCharacterMovement()->bOrientRotationToMovement = true;          // face where they walk
    GetCharacterMovement()->RotationRate = FRotator(0.f, 270.f, 0.f);
    GetCharacterMovement()->MaxWalkSpeed = 150.f;
    GetCharacterMovement()->MaxAcceleration = 600.f;                   // ease into and out of a walk
    GetCharacterMovement()->bCanWalkOffLedges = false;
    // Cars pass through the capsule (a solid one stops a car dead); hits are detected in CheckCarHit.
    GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Ignore);
    AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned; AIControllerClass = AAIController::StaticClass();
    static ConstructorHelpers::FObjectFinder<USkeletalMesh> Manny(TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple"));
    static ConstructorHelpers::FClassFinder<UAnimInstance> Anim(TEXT("/Game/Characters/Mannequins/Animations/ABP_Manny"));
    if (Manny.Succeeded()) { GetMesh()->SetSkeletalMesh(Manny.Object); GetMesh()->SetRelativeLocation(FVector(0, 0, -90)); GetMesh()->SetRelativeRotation(FRotator(0, -90, 0)); }
    if (Anim.Succeeded()) GetMesh()->SetAnimInstanceClass(Anim.Class);

    HealthBar = CreateDefaultSubobject<UWidgetComponent>(TEXT("HealthBar"));
    HealthBar->SetupAttachment(GetCapsuleComponent());
    HealthBar->SetRelativeLocation(FVector(0, 0, 112));
    HealthBar->SetWidgetSpace(EWidgetSpace::Screen);
    HealthBar->SetDrawSize(FVector2D(56.f, 7.f));
    HealthBar->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    HealthBar->SetVisibility(false);
}

void ATricityAmbientNpc::BeginPlay()
{
    Super::BeginPlay();
    SpawnDefaultController();
    const TWeakObjectPtr<ATricityAmbientNpc> Weak(this);
    HealthBar->SetSlateWidget(SNew(SProgressBar)
        .Percent_Lambda([Weak]() -> TOptional<float> { return Weak.IsValid() ? Weak->Health / 100.f : 0.f; })
        .FillColorAndOpacity_Lambda([Weak]() -> FSlateColor
        {
            const float F = Weak.IsValid() ? Weak->Health / 100.f : 0.f;
            return FSlateColor(F > 0.6f ? FLinearColor(0.1f, 0.65f, 0.12f) : F > 0.3f ? FLinearColor(0.9f, 0.6f, 0.05f) : FLinearColor(0.85f, 0.08f, 0.05f));
        }));
}

void ATricityAmbientNpc::InitializeAmbientNpc(int32 Seed)
{
    Random.Initialize(Seed);
    Heading = Random.FRandRange(0.f, 360.f);
    GetCharacterMovement()->MaxWalkSpeed = Random.FRandRange(125.f, 175.f);       // each person keeps their own pace
    GetWorldTimerManager().SetTimer(MoveTimer, this, &ATricityAmbientNpc::ChooseNextDestination, Random.FRandRange(0.5f, 3.0f), false);
}

void ATricityAmbientNpc::SetVendor()
{
    bVendor = true;
    HoldStill();
}

void ATricityAmbientNpc::SetSidewalkRoute(const TArray<FVector>& Points)
{
    RoutePoints = Points;
    RouteCursor = Points.Num() > 1 ? 1 : 0;
    bRouteForward = true;
    bGroundWalk = true;
    GetWorldTimerManager().ClearTimer(MoveTimer);
    if (Points.Num() < 2)
    {
        bHasTarget = false;
        return;
    }
    WalkTarget = Points[1];
    bHasTarget = true;
    StuckSeconds = 0.f;
    NextGroundCheck = 0.f;
    Heading = (Points[1] - Points[0]).GetSafeNormal2D().Rotation().Yaw;
}

void ATricityAmbientNpc::HoldStill()
{
    bHasTarget = false;
    RoutePoints.Reset();
    GetWorldTimerManager().ClearTimer(MoveTimer);
}

void ATricityAmbientNpc::AdvanceRoute()
{
    if (RoutePoints.Num() < 2)
    {
        bHasTarget = false;
        return;
    }
    if (bRouteForward)
    {
        ++RouteCursor;
        if (RouteCursor >= RoutePoints.Num())
        {
            bRouteForward = false;
            RouteCursor = RoutePoints.Num() - 2;
        }
    }
    else
    {
        --RouteCursor;
        if (RouteCursor < 0)
        {
            bRouteForward = true;
            RouteCursor = 1;
        }
    }
    WalkTarget = RoutePoints[RouteCursor];
    bHasTarget = true;
    StuckSeconds = 0.f;
    NextGroundCheck = 0.f;
}

bool ATricityAmbientNpc::HasGroundAhead(const FVector& Direction) const
{
    const float Feet = GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const FVector Ahead = GetActorLocation() + Direction * 90.f;
    FHitResult Hit;
    return GetWorld()->LineTraceSingleByObjectType(Hit, FVector(Ahead.X, Ahead.Y, Feet + 60.f), FVector(Ahead.X, Ahead.Y, Feet - 60.f),
        FCollisionObjectQueryParams(ECC_WorldStatic)) && Hit.ImpactNormal.Z > 0.8f;
}

void ATricityAmbientNpc::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!IsAlive()) return;
    HitImmuneSeconds -= DeltaSeconds;
    CheckCarHit();
    NextSenseTime -= DeltaSeconds;
    if (NextSenseTime <= 0.f)
    {
        NextSenseTime = 0.25f;
        const APlayerController* PC = GetWorld()->GetFirstPlayerController();
        const APawn* Player = PC ? PC->GetPawn() : nullptr;
        HealthBar->SetVisibility(Player && FVector::DistSquared(Player->GetActorLocation(), GetActorLocation()) < FMath::Square(HealthBarRange));
    }
    if (!bGroundWalk || !bHasTarget) return;
    const FVector To = WalkTarget - GetActorLocation();
    if (To.Size2D() < 80.f)
    {
        if (RoutePoints.Num() >= 2) AdvanceRoute();
        else bHasTarget = false;
        return;
    }
    const FVector Direction = To.GetSafeNormal2D();
    NextGroundCheck -= DeltaSeconds;
    if (NextGroundCheck <= 0.f)
    {
        NextGroundCheck = 0.2f;
        if (!HasGroundAhead(Direction)) { bHasTarget = false; Heading += 180.f; return; }
    }
    StuckSeconds = GetVelocity().Size2D() < 15.f ? StuckSeconds + DeltaSeconds : 0.f;
    if (StuckSeconds > 1.5f)
    {
        StuckSeconds = 0.f;
        if (RoutePoints.Num() >= 2) { bRouteForward = !bRouteForward; AdvanceRoute(); }
        else { bHasTarget = false; Heading += 180.f; }
        return;
    }
    AddMovementInput(Direction, 1.f);
}

void ATricityAmbientNpc::ChooseNextDestination()
{
    if (bVendor || !IsAlive() || RoutePoints.Num() >= 2) return;
    float Next = Random.FRandRange(8.f, 16.f);
    if (Random.FRand() < 0.2f)
    {
        bHasTarget = false;                                     // stand for a moment, as people do
        Next = Random.FRandRange(2.f, 6.f);
    }
    else
    {
        Heading += Random.FRandRange(-35.f, 35.f);              // a stroll bends; it does not zig-zag
        const FVector Leg = FRotator(0.f, Heading, 0.f).Vector() * Random.FRandRange(900.f, 2200.f);
        if (bGroundWalk)
        {
            WalkTarget = GetActorLocation() + Leg;
            bHasTarget = true; StuckSeconds = 0.f; NextGroundCheck = 0.f;
        }
        else
        {
            FNavLocation P;
            UNavigationSystemV1* Nav = UNavigationSystemV1::GetCurrent(GetWorld());
            if (Nav && Nav->ProjectPointToNavigation(GetActorLocation() + Leg, P, FVector(500.f, 500.f, 500.f)))
                if (AAIController* AI = Cast<AAIController>(GetController())) AI->MoveToLocation(P.Location, 80.0f, true);
        }
    }
    GetWorldTimerManager().SetTimer(MoveTimer, this, &ATricityAmbientNpc::ChooseNextDestination, Next, false);
}

void ATricityAmbientNpc::CheckCarHit()
{
    if (HitImmuneSeconds > 0.f) return;
    const APlayerController* PC = GetWorld()->GetFirstPlayerController();
    APawn* Car = PC ? PC->GetPawn() : nullptr;
    // only the player's car counts: ambient traffic does not follow roads yet and would mow the crowd down
    if (!Car || Car->IsA<ACharacter>() || FVector::DistSquared(Car->GetActorLocation(), GetActorLocation()) > FMath::Square(600.f)) return;
    const float Speed = Car->GetVelocity().Size2D();
    if (Speed * 0.036f < HarmlessKmh) return;
    TArray<FOverlapResult> Overlaps;
    FCollisionObjectQueryParams Types;
    Types.AddObjectTypesToQuery(ECC_Vehicle); Types.AddObjectTypesToQuery(ECC_PhysicsBody); Types.AddObjectTypesToQuery(ECC_WorldDynamic);
    GetWorld()->OverlapMultiByObjectType(Overlaps, GetActorLocation(), FQuat::Identity, Types,
        FCollisionShape::MakeCapsule(GetCapsuleComponent()->GetScaledCapsuleRadius() + 10.f, GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
    for (const FOverlapResult& O : Overlaps)
    {
        if (O.GetActor() == Car) { TakeCarHit(Speed * 0.036f, Car->GetVelocity()); return; }
    }
}

void ATricityAmbientNpc::TakeCarHit(float SpeedKmh, const FVector& CarVelocity)
{
    HitImmuneSeconds = 1.2f;
    Health = FMath::Max(0.f, Health - (SpeedKmh - HarmlessKmh) * DamagePerKmh);
    UE_LOG(LogTemp, Log, TEXT("[TricityPopulation] car hit at %.0f km/h: health %.0f"), SpeedKmh, Health);
    if (Health > 0.f)
    {
        bHasTarget = false;
        LaunchCharacter(CarVelocity.GetSafeNormal2D() * 300.f + FVector(0.f, 0.f, 200.f), true, true);
        Say(NearMissLine);
        return;
    }
    HealthBar->SetVisibility(false);
    GetWorldTimerManager().ClearTimer(MoveTimer);
    GetCharacterMovement()->DisableMovement();
    GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    GetMesh()->SetCollisionProfileName(TEXT("Ragdoll"));
    GetMesh()->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Ignore);
    GetMesh()->SetSimulatePhysics(true);
    GetMesh()->SetPhysicsLinearVelocity(CarVelocity * 0.6f + FVector(0.f, 0.f, 150.f));
    SetLifeSpan(4.f);
    if (UTricityPopulationDirectorSubsystem* Director = GetWorld()->GetSubsystem<UTricityPopulationDirectorSubsystem>()) Director->NotifyCasualty(this);
}

void ATricityAmbientNpc::Say(const TCHAR* SoundPath)
{
    USoundBase* Sound = LoadObject<USoundBase>(nullptr, SoundPath);
    if (!Sound)
    {
        UE_LOG(LogTemp, Warning, TEXT("[TricityPopulation] NPC voice asset failed to load: %s"), SoundPath);
        return;
    }
    // The voice assets carry no attenuation of their own: without these every line is heard at full volume across the map.
    static TWeakObjectPtr<USoundAttenuation> Attenuation;
    static TWeakObjectPtr<USoundConcurrency> Concurrency;
    if (!Attenuation.IsValid())
    {
        USoundAttenuation* A = NewObject<USoundAttenuation>(GetTransientPackage());
        A->Attenuation.bAttenuate = true;
        A->Attenuation.bSpatialize = true;
        A->Attenuation.AttenuationShapeExtents = FVector(200.f, 0.f, 0.f);  // full volume within 2 m
        A->Attenuation.FalloffDistance = 1600.f;                            // silent beyond 18 m
        A->AddToRoot();
        Attenuation = A;
    }
    if (!Concurrency.IsValid())
    {
        USoundConcurrency* C = NewObject<USoundConcurrency>(GetTransientPackage());
        C->Concurrency.MaxCount = 2;
        C->Concurrency.ResolutionRule = EMaxConcurrentResolutionRule::StopFarthestThenPreventNew;
        C->AddToRoot();
        Concurrency = C;
    }
    UGameplayStatics::PlaySoundAtLocation(this, Sound, GetActorLocation(), FRotator::ZeroRotator, 0.85f, 1.0f, 0.0f, Attenuation.Get(), Concurrency.Get());
    UE_LOG(LogTemp, Log, TEXT("[TricityPopulation] NPC voice playing: %s"), *Sound->GetName());
}
