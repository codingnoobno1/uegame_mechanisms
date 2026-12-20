#include "TricitySignalHeadComponent.h"
#include "TricityJunctionTrafficController.h"
#include "Components/PrimitiveComponent.h"
#include "EngineUtils.h"

UTricitySignalHeadComponent::UTricitySignalHeadComponent()
{
    PrimaryComponentTick.bCanEverTick = false;
}

void UTricitySignalHeadComponent::BeginPlay()
{
    Super::BeginPlay();
    if (!Controller && bAutoFindController)
    {
        for (TActorIterator<ATricityJunctionTrafficController> It(GetWorld()); It; ++It) { Controller = *It; break; }
    }
    if (Controller) Controller->OnSignalStateChanged.AddDynamic(this, &UTricitySignalHeadComponent::HandleSignalChanged);
    RefreshVisuals();
}

ETricitySignalAspect UTricitySignalHeadComponent::GetAspect() const
{
    return Controller ? Controller->GetGroupAspect(SignalGroupId) : ETricitySignalAspect::Red;
}

void UTricitySignalHeadComponent::RefreshVisuals()
{
    const float EncodedAspect = static_cast<float>(GetAspect());
    for (UPrimitiveComponent* Primitive : VisualPrimitives) if (IsValid(Primitive)) Primitive->SetCustomPrimitiveDataFloat(AspectCustomDataIndex, EncodedAspect);
}

void UTricitySignalHeadComponent::HandleSignalChanged(const FTricitySignalRuntimeState& State)
{
    RefreshVisuals();
}
