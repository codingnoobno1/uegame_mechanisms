#include "TricityWaterV3BuoyancyComponent.h"
#include "TricityWaterV2Controller.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

namespace
{
float SafeWaterValue(float V,float Fallback) { return FMath::IsFinite(V) ? V : Fallback; }
}

UTricityWaterV3BuoyancyComponent::UTricityWaterV3BuoyancyComponent()
{
    PrimaryComponentTick.bCanEverTick=true;
    PrimaryComponentTick.TickGroup=TG_PrePhysics;
    LocalPontoonPoints={FVector(-40,-40,-50),FVector(40,-40,-50),FVector(-40,40,-50),FVector(40,40,-50)};
}

void UTricityWaterV3BuoyancyComponent::BeginPlay()
{
    Super::BeginPlay();
    if (!PhysicsBody && GetOwner()) PhysicsBody=Cast<UPrimitiveComponent>(GetOwner()->GetRootComponent());
    if (!IsValid(WaterBody) || !IsValid(PhysicsBody) || LocalPontoonPoints.Num()==0 || LocalPontoonPoints.Num()>32)
    {
        UE_LOG(LogTemp,Warning,TEXT("[WaterV3] Buoyancy requires explicit body/controller and 1..32 local pontoons"));
        SetComponentTickEnabled(false);
        return;
    }
    AddTickPrerequisiteActor(WaterBody); // Query the current frame's explicit water clock.
    LastRipplePosition=PhysicsBody->GetComponentLocation();
}

float UTricityWaterV3BuoyancyComponent::ComputeBuoyancyForceCm(float Density,float Volume,float Gravity,float Fraction)
{
    if (!FMath::IsFinite(Density) || !FMath::IsFinite(Volume) || !FMath::IsFinite(Gravity) || !FMath::IsFinite(Fraction)) return 0;
    return FMath::Clamp(Density,1.f,1500.f)*FMath::Clamp(Volume,0.f,1000.f)*FMath::Abs(Gravity)*FMath::Clamp(Fraction,0.f,1.f);
}

void UTricityWaterV3BuoyancyComponent::TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime,TickType,ThisTickFunction);
    if (!IsValid(WaterBody) || !IsValid(PhysicsBody) || !GetWorld() || !PhysicsBody->IsSimulatingPhysics() ||
        LocalPontoonPoints.Num()==0 || LocalPontoonPoints.Num()>32) { SubmergedFraction=0; return; }
    const float DT=FMath::Max(0.f,SafeWaterValue(DeltaTime,0.f));
    RippleCooldown=FMath::Max(0.f,RippleCooldown-DT);
    const float Gravity=FMath::Abs(GetWorld()->GetGravityZ());
    const float Mass=PhysicsBody->GetMass();
    if (!FMath::IsFinite(Mass) || Mass<=0 || Gravity<=0) return;
    const float Count=LocalPontoonPoints.Num();
    const float Depth=FMath::Clamp(SafeWaterValue(PontoonDepthCm,50.f),1.f,1000.f);
    const float LinearDrag=FMath::Clamp(SafeWaterValue(LinearDragPerSecond,1.8f),0.f,10.f);
    FVector Current=WaterCurrentCmPerSecond.ContainsNaN() ? FVector::ZeroVector : WaterCurrentCmPerSecond.GetClampedToMaxSize(500.f);
    float Sum=0;
    const FTransform Transform=PhysicsBody->GetComponentTransform();
    for (const FVector& Local: LocalPontoonPoints)
    {
        if (Local.ContainsNaN()) continue;
        const FVector Position=Transform.TransformPosition(Local);
        float WaterZ=0;
        if (!WaterBody->QueryWaterColumnHeightCm(Position,WaterZ)) continue;
        const float Fraction=FMath::Clamp((WaterZ-Position.Z)/Depth,0.f,1.f);
        Sum+=Fraction;
        if (Fraction<=0) continue;
        const float Lift=ComputeBuoyancyForceCm(FluidDensityKgM3,DisplacedVolumeM3/Count,Gravity,Fraction);
        const FVector RelativeVelocity=PhysicsBody->GetPhysicsLinearVelocityAtPoint(Position)-Current;
        FVector Force=FVector(0,0,Lift)-RelativeVelocity*(Mass/Count)*LinearDrag*Fraction;
        // Safety cap; this sampled-volume approximation is not an unlimited fluid solver.
        Force=Force.GetClampedToMaxSize(Mass/Count*Gravity*4.f);
        if (!Force.ContainsNaN()) PhysicsBody->AddForceAtLocation(Force,Position);
    }
    SubmergedFraction=Sum/Count;
    if (SubmergedFraction>0)
    {
        const FVector Omega=PhysicsBody->GetPhysicsAngularVelocityInRadians();
        const FVector LocalOmega=Transform.InverseTransformVectorNoScale(Omega);
        const FVector Inertia=PhysicsBody->GetInertiaTensor();
        const float AngularDrag=FMath::Clamp(SafeWaterValue(AngularDragPerSecond,1.f),0.f,10.f);
        const FVector Torque=Transform.TransformVectorNoScale(-LocalOmega*Inertia*AngularDrag*SubmergedFraction);
        if (!Torque.ContainsNaN()) PhysicsBody->AddTorqueInRadians(Torque);
    }
    const bool bSubmerged=SubmergedFraction>.02f;
    const FVector Position=PhysicsBody->GetComponentLocation();
    const bool bMotionEvent=bEmitMotionRipples && bSubmerged && FVector::DistSquared2D(Position,LastRipplePosition)>10000.f;
    if (RippleCooldown<=0 && ((bEmitEntryRipples && bSubmerged && !bWasSubmerged) || bMotionEvent))
    {
        const float Speed=PhysicsBody->GetPhysicsLinearVelocity().Size();
        if (WaterBody->AddRipple(Position,FMath::Clamp(Speed*.003f,.15f,1.f),3.f))
        {
            RippleCooldown=1.f;
            LastRipplePosition=Position;
        }
    }
    bWasSubmerged=bSubmerged;
}
