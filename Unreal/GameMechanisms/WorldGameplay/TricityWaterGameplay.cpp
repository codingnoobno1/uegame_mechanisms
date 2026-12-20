#include "TricityWaterGameplay.h"
#include "TricityWaterV2Controller.h"
#include "TricityWaterV3BuoyancyComponent.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/BoxComponent.h"
#include "Components/BrushComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/Controller.h"

namespace { float SafeWater(float X,float Default=0) { return FMath::IsFinite(X) ? X:Default; } }

ATricityWaterGameplayVolume::ATricityWaterGameplayVolume(const FObjectInitializer& ObjectInitializer):Super(ObjectInitializer)
{
    BasinBox=CreateDefaultSubobject<UBoxComponent>(TEXT("ExplicitWaterBasin"));
    SetRootComponent(BasinBox);
    GetBrushComponent()->SetupAttachment(BasinBox);
    GetBrushComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    GetBrushComponent()->SetGenerateOverlapEvents(false);
    BasinBox->SetCollisionProfileName(TEXT("OverlapAllDynamic"));
    BasinBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    BasinBox->SetGenerateOverlapEvents(true);
    BasinBox->SetBoxExtent(FVector(2000,1500,250));
    bWaterVolume=true;
    Priority=10;
    FluidFriction=.3f;
}

void ATricityWaterGameplayVolume::OnConstruction(const FTransform& Transform) { Super::OnConstruction(Transform); SyncBounds(); }
void ATricityWaterGameplayVolume::SyncBounds()
{
    if (!IsValid(WaterBody)) return;
    const FVector Min=WaterBody->SurfaceBoundsMinCm,Max=WaterBody->SurfaceBoundsMaxCm;
    if (Min.ContainsNaN() || Max.ContainsNaN() || Max.X<=Min.X || Max.Y<=Min.Y) return;
    const float Depth=FMath::Clamp(SafeWater(TestDepthCm,500),100.f,10000.f);
    SetActorLocation(WaterBody->GetActorLocation()+FVector((Min.X+Max.X)*.5,(Min.Y+Max.Y)*.5,-Depth*.5));
    BasinBox->SetBoxExtent(FVector((Max.X-Min.X)*.5,(Max.Y-Min.Y)*.5,Depth*.5));
}
bool ATricityWaterGameplayVolume::ContainsWaterPoint(FVector Point,float Radius) const
{
    float Surface=0;
    const bool bInside=IsValid(WaterBody) && WaterBody->QueryWaterColumnHeightCm(Point,Surface) &&
        Point.Z<=Surface+FMath::Max(Radius,0.f) && Point.Z>=WaterBody->GetActorLocation().Z-FMath::Clamp(SafeWater(TestDepthCm,500),100.f,10000.f)-FMath::Max(Radius,0.f);
    return bInside;
}
bool ATricityWaterGameplayVolume::IsOverlapInVolume(const USceneComponent& Component) const { return ContainsWaterPoint(Component.GetComponentLocation()); }

float UTricityWaterCharacterMovement::ImmersionDepth() const
{
    float Surface=0;
    if (!CharacterOwner || !UpdatedComponent || !IsValid(WaterBody) || !GetPhysicsVolume() || !GetPhysicsVolume()->bWaterVolume ||
        !WaterBody->QueryWaterColumnHeightCm(UpdatedComponent->GetComponentLocation(),Surface)) return 0;
    const float Half=CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    return FMath::Clamp((Surface-(UpdatedComponent->GetComponentLocation().Z-Half))/FMath::Max(2*Half,1.f),0.f,1.f);
}

ATricityWaterGameplayCharacter::ATricityWaterGameplayCharacter(const FObjectInitializer& ObjectInitializer)
    :Super(ObjectInitializer.SetDefaultSubobjectClass<UTricityWaterCharacterMovement>(ACharacter::CharacterMovementComponentName))
{
    PrimaryActorTick.bCanEverTick=true;
    GetCharacterMovement()->NavAgentProps.bCanSwim=true;
    GetCharacterMovement()->MaxSwimSpeed=180;
    GetCharacterMovement()->Buoyancy=1.0f;
    GetCharacterMovement()->BrakingDecelerationSwimming=120;
}
void ATricityWaterGameplayCharacter::BeginPlay()
{
    Super::BeginPlay();
    BreathRemainingSeconds=FMath::Clamp(SafeWater(BreathCapacitySeconds,45),5.f,300.f);
    OriginalWalkSpeed=GetCharacterMovement()->MaxWalkSpeed;
    CastChecked<UTricityWaterCharacterMovement>(GetCharacterMovement())->WaterBody=WaterBody;
    if (IsValid(WaterBody)) AddTickPrerequisiteActor(WaterBody);
}
void ATricityWaterGameplayCharacter::SetWaterMoveInput(FVector2D ForwardRight,float SwimVertical)
{
    MoveInput=ForwardRight.ContainsNaN() ? FVector2D::ZeroVector:ForwardRight.GetSafeNormal()*FMath::Min(ForwardRight.Size(),1.0);
    VerticalInput=FMath::Clamp(SafeWater(SwimVertical),-1.f,1.f);
}
ETricityPersonWaterState ATricityWaterGameplayCharacter::ClassifyPersonWater(float Feet,float Head,bool bSwimming,float Breath)
{
    if (!FMath::IsFinite(Feet) || !FMath::IsFinite(Head) || !FMath::IsFinite(Breath)) return ETricityPersonWaterState::Dry;
    if (Head>0) return Breath<=0 ? ETricityPersonWaterState::OutOfBreath:ETricityPersonWaterState::Submerged;
    if (bSwimming) return ETricityPersonWaterState::Swimming;
    return Feet>3 ? ETricityPersonWaterState::Wading:ETricityPersonWaterState::Dry;
}
void ATricityWaterGameplayCharacter::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    auto* Move=GetCharacterMovement();
    const float DT=FMath::Clamp(SafeWater(DeltaSeconds),0.f,.25f);
    float Surface=0,Feet=-1000,Head=-1000;
    const bool bInBody=IsValid(WaterBody) && WaterBody->QueryWaterColumnHeightCm(GetActorLocation(),Surface);
    if (bInBody && !IsHidden())
    {
        Feet=Surface-(GetActorLocation().Z-GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
        Head=Surface-(GetActorLocation().Z+BaseEyeHeight);
    }
    // A small head threshold prevents breath/UI chatter at the moving surface.
    bHeadUnder=bHeadUnder ? Head>-3.f:Head>3.f;
    const float Capacity=FMath::Clamp(SafeWater(BreathCapacitySeconds,45),5.f,300.f);
    BreathRemainingSeconds=FMath::Clamp(BreathRemainingSeconds+(bHeadUnder ? -DT:DT*3),0.f,Capacity);
    const auto NewState=ClassifyPersonWater(Feet,bHeadUnder ? FMath::Max(Head,.01f):-1.f,Move->IsSwimming(),BreathRemainingSeconds);
    if (NewState!=WaterState)
    {
        WaterState=NewState;
        OnWaterStateChanged.Broadcast(WaterState);
    }
    if (HasAuthority() && WaterState==ETricityPersonWaterState::OutOfBreath)
    {
        DamageClock+=DT;
        if (DamageClock>=1) { DamageClock-=1; OnDrowningDamageRequested.Broadcast(FMath::Clamp(SafeWater(DrowningDamagePerSecond,10),0.f,1000.f)); }
    }
    else DamageClock=0;
    if (WaterState==ETricityPersonWaterState::Wading && !bOwnWadeSpeed)
    {
        OriginalWalkSpeed=Move->MaxWalkSpeed;
        Move->MaxWalkSpeed=OriginalWalkSpeed*.55f;
        bOwnWadeSpeed=true;
    }
    else if (WaterState!=ETricityPersonWaterState::Wading && bOwnWadeSpeed)
    {
        Move->MaxWalkSpeed=OriginalWalkSpeed;
        bOwnWadeSpeed=false;
    }
    if (IsLocallyControlled() && !IsHidden())
    {
        const FRotator Yaw(0,Controller ? Controller->GetControlRotation().Yaw:GetActorRotation().Yaw,0);
        AddMovementInput(Yaw.Vector(),MoveInput.X);
        AddMovementInput(FRotationMatrix(Yaw).GetUnitAxis(EAxis::Y),MoveInput.Y);
        if (Move->IsSwimming()) AddMovementInput(FVector::UpVector,VerticalInput);
    }
    RippleClock=FMath::Max(0.f,RippleClock-DT);
    if (bInBody && Feet>3 && RippleClock<=0 && GetVelocity().SizeSquared()>400)
    {
        WaterBody->AddRipple(GetActorLocation(),.2f,2.f);
        RippleClock=.75f;
    }
}
void ATricityWaterGameplayCharacter::EndPlay(const EEndPlayReason::Type Reason)
{
    if (bOwnWadeSpeed && GetCharacterMovement()) GetCharacterMovement()->MaxWalkSpeed=OriginalWalkSpeed;
    Super::EndPlay(Reason);
}

UTricityVehicleWaterGameplayComponent::UTricityVehicleWaterGameplayComponent()
{
    PrimaryComponentTick.bCanEverTick=true;
    PrimaryComponentTick.TickGroup=TG_PrePhysics;
}
void UTricityVehicleWaterGameplayComponent::BeginPlay()
{
    Super::BeginPlay();
    if (!VehicleBody && GetOwner()) VehicleBody=Cast<UPrimitiveComponent>(GetOwner()->GetRootComponent());
    if (!Buoyancy && GetOwner()) Buoyancy=GetOwner()->FindComponentByClass<UTricityWaterV3BuoyancyComponent>();
    if (Buoyancy && (Buoyancy->GetOwner()!=GetOwner() || Buoyancy->WaterBody!=WaterBody))
    {
        UE_LOG(LogTemp,Warning,TEXT("Water gameplay: buoyancy owner/body mismatch; refusing foreign component"));
        Buoyancy=nullptr;
    }
    if (Buoyancy) AddTickPrerequisiteComponent(Buoyancy);
    ChaosMove=GetOwner() ? GetOwner()->FindComponentByClass<UChaosWheeledVehicleMovementComponent>():nullptr;
    if (Buoyancy) InitialVolume=Buoyancy->DisplacedVolumeM3;
    if (ChaosMove) OriginalTorque=ChaosMove->EngineSetup.MaxTorque;
    if (WaterBody) AddTickPrerequisiteActor(WaterBody);
}
ETricityCarWaterState UTricityVehicleWaterGameplayComponent::ClassifyCarWater(float Fraction,bool RoofUnder)
{
    if (!FMath::IsFinite(Fraction) || Fraction<=.01f) return ETricityCarWaterState::Dry;
    if (RoofUnder) return ETricityCarWaterState::Submerged;
    return Fraction>=.25f ? ETricityCarWaterState::Floating:ETricityCarWaterState::Wading;
}
void UTricityVehicleWaterGameplayComponent::TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* Function)
{
    Super::TickComponent(DeltaTime,TickType,Function);
    if (!GetOwner() || !GetOwner()->HasAuthority() || !IsValid(WaterBody) || !IsValid(VehicleBody)) return;
    const float DT=FMath::Clamp(SafeWater(DeltaTime),0.f,.25f);
    const FTransform Transform=VehicleBody->GetComponentTransform();
    const FVector Intake=Transform.TransformPosition(IntakeLocalCm),Roof=Transform.TransformPosition(RoofLocalCm);
    float Surface=0;
    const bool bWetIntake=WaterBody->QueryWaterColumnHeightCm(Intake,Surface) && Intake.Z<Surface-3;
    const bool bWetRoof=WaterBody->QueryWaterColumnHeightCm(Roof,Surface) && Roof.Z<Surface;
    const float Fraction=Buoyancy ? Buoyancy->GetSubmergedFraction():(bWetRoof ? 1.f:bWetIntake ? .5f:0.f);
    const auto NewState=ClassifyCarWater(Fraction,bWetRoof);
    if (NewState!=WaterState) { WaterState=NewState; OnWaterStateChanged.Broadcast(WaterState); }
    IntakeSeconds=bWetIntake ? IntakeSeconds+DT:FMath::Max(0.f,IntakeSeconds-DT*2);
    if (!bEngineFlooded && IntakeSeconds>=FMath::Clamp(SafeWater(IntakeFloodDelaySeconds,2),.1f,30.f))
    {
        bEngineFlooded=true;
        OnEngineFlooded.Broadcast();
    }
    const bool bDry=WaterState==ETricityCarWaterState::Dry && !bWetIntake;
    DrySeconds=bDry ? DrySeconds+DT:0;
    if (bWetRoof) FloodFraction=FMath::Clamp(FloodFraction+DT/FMath::Clamp(SafeWater(AirLossSeconds,20),1.f,60.f),0.f,1.f);
    if (Buoyancy && InitialVolume>0)
        Buoyancy->DisplacedVolumeM3=FMath::Lerp(InitialVolume,InitialVolume*FMath::Clamp(SafeWater(FloodedVolumeRatio,.35f),0.f,1.f),FloodFraction);
    if (bControlEngineTorque && ChaosMove)
    {
        const float Scale=bEngineFlooded ? 0.f:FMath::Lerp(1.f,.5f,FMath::Clamp(Fraction,0.f,1.f));
        ChaosMove->SetMaxEngineTorque(OriginalTorque*Scale);
        bTorqueOwned=true;
    }
    else if (bTorqueOwned && ChaosMove)
    {
        ChaosMove->SetMaxEngineTorque(OriginalTorque);
        bTorqueOwned=false;
    }
}
bool UTricityVehicleWaterGameplayComponent::TryRepairAfterDry()
{
    if (!GetOwner() || !GetOwner()->HasAuthority() || DrySeconds<5 || WaterState!=ETricityCarWaterState::Dry) return false;
    bEngineFlooded=false; FloodFraction=0; IntakeSeconds=0;
    if (Buoyancy && InitialVolume>0) Buoyancy->DisplacedVolumeM3=InitialVolume;
    // Restores mechanical capability only, not ignition/driver input.
    if (bTorqueOwned && ChaosMove) ChaosMove->SetMaxEngineTorque(OriginalTorque);
    return true;
}
bool UTricityVehicleWaterGameplayComponent::FindSwimmingExit(ACharacter* Occupant,FVector& ExitPositionCm) const
{
    ExitPositionCm=FVector::ZeroVector;
    if (!IsValid(Occupant) || !IsValid(WaterBody) || !IsValid(VehicleBody) || !GetWorld()) return false;
    const float Radius=Occupant->GetCapsuleComponent()->GetScaledCapsuleRadius();
    const float Half=Occupant->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const float Offset=VehicleBody->Bounds.BoxExtent.Size2D()+Radius+30;
    const FVector Center=VehicleBody->GetComponentLocation();
    FCollisionQueryParams Params(SCENE_QUERY_STAT(WaterExit),false);
    Params.AddIgnoredActor(Occupant); Params.AddIgnoredActor(GetOwner());
    for (float Side: {1.f,-1.f})
    {
        FVector Candidate=Center+GetOwner()->GetActorRightVector()*Offset*Side;
        float Surface=0;
        if (!WaterBody->QueryBoundedSurfaceHeightCm(Candidate,Surface)) continue;
        Candidate.Z=Surface-15; // swimming center, not a dry-ground standing pose.
        if (!GetWorld()->OverlapBlockingTestByChannel(Candidate,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(Radius,Half),Params))
        { ExitPositionCm=Candidate; return true; }
    }
    return false;
}
void UTricityVehicleWaterGameplayComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (bTorqueOwned && ChaosMove) ChaosMove->SetMaxEngineTorque(OriginalTorque);
    if (Buoyancy && InitialVolume>0) Buoyancy->DisplacedVolumeM3=InitialVolume;
    Super::EndPlay(Reason);
}
