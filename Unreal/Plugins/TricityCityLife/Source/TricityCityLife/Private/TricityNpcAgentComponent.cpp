#include "TricityNpcAgentComponent.h"
#include "TricityNpcProfile.h"
#include "TricityCityLifeSubsystem.h"

namespace
{
    template<typename TEnum>
    TEnum WeightedPick(const TMap<TEnum, float>& Weights, FRandomStream& Random, TEnum Fallback)
    {
        float Total = 0.0f;
        for (const TPair<TEnum, float>& P : Weights) Total += FMath::Max(0.0f, P.Value);
        if (Total <= 0.0f) return Fallback;
        float Pick = Random.FRandRange(0.0f, Total);
        for (const TPair<TEnum, float>& P : Weights) { Pick -= FMath::Max(0.0f, P.Value); if (Pick <= 0.0f) return P.Key; }
        return Fallback;
    }
}

UTricityNpcAgentComponent::UTricityNpcAgentComponent() { PrimaryComponentTick.bCanEverTick = false; }

void UTricityNpcAgentComponent::BeginPlay()
{
    Super::BeginPlay();
    if (Profile && !Identity.PersistentId.IsValid()) InitializeFromProfile(Profile, GetOwner() ? GetOwner()->GetUniqueID() : FMath::Rand());
    if (bAutoRegister) ActivateNpc();
}

void UTricityNpcAgentComponent::EndPlay(const EEndPlayReason::Type Reason) { DeactivateNpc(); Super::EndPlay(Reason); }

bool UTricityNpcAgentComponent::InitializeFromProfile(UTricityNpcProfile* NewProfile, int32 Seed)
{
    if (!IsValid(NewProfile) || !NewProfile->ValidateProfile().IsEmpty()) return false;
    Profile = NewProfile; Needs = Profile->InitialNeeds; RuntimeTags = Profile->TraitTags;
    GenerateIdentity(Seed); LifeState = ETricityNpcLifeState::FollowingSchedule; return true;
}

void UTricityNpcAgentComponent::GenerateIdentity(int32 Seed)
{
    FRandomStream Random(Seed);
    Identity.PersistentId = FGuid::NewGuid(); Identity.ProfileId = Profile->ProfileId; Identity.Archetype = Profile->Archetype; Identity.RandomSeed = Seed;
    Identity.AgeBand = Profile->AllowedAgeBands[Random.RandRange(0, Profile->AllowedAgeBands.Num() - 1)];
    Identity.Presentation = WeightedPick(Profile->Demographics.PresentationWeights, Random, ETricityNpcPresentation::Masculine);
    Identity.FaithPresentation = WeightedPick(Profile->Demographics.FaithWeights, Random, ETricityFaithPresentation::Unspecified);
    Identity.Clothing = WeightedPick(Profile->Demographics.ClothingWeights, Random, ETricityClothingStyle::Everyday);
    if (Identity.AgeBand == ETricityAgeBand::Child || Identity.AgeBand == ETricityAgeBand::Teen)
    {
        if (Identity.Clothing == ETricityClothingStyle::Nightlife) Identity.Clothing = ETricityClothingStyle::Everyday;
    }
}

void UTricityNpcAgentComponent::ActivateNpc()
{
    if (UWorld* W = GetWorld()) if (UTricityCityLifeSubsystem* S = W->GetSubsystem<UTricityCityLifeSubsystem>()) S->RegisterNpc(this);
}

void UTricityNpcAgentComponent::DeactivateNpc()
{
    if (UWorld* W = GetWorld()) if (UTricityCityLifeSubsystem* S = W->GetSubsystem<UTricityCityLifeSubsystem>()) S->UnregisterNpc(this);
    LifeState = ETricityNpcLifeState::Inactive;
}

float UTricityNpcAgentComponent::GetNeed(ETricityNpcNeed Need) const
{
    for (const FTricityNpcNeedValue& N : Needs) if (N.Need == Need) return N.Value01;
    return 0.0f;
}

void UTricityNpcAgentComponent::ModifyNeed(ETricityNpcNeed Need, float Delta)
{
    for (FTricityNpcNeedValue& N : Needs) if (N.Need == Need) { N.Value01 = FMath::Clamp(N.Value01 + Delta, 0.0f, 1.0f); return; }
    FTricityNpcNeedValue& N = Needs.AddDefaulted_GetRef(); N.Need = Need; N.Value01 = FMath::Clamp(Delta, 0.0f, 1.0f);
}

bool UTricityNpcAgentComponent::CanPerformAction(ETricityNpcAction Action) const
{
    if (!Profile) return false;
    const bool bMinor = Identity.AgeBand == ETricityAgeBand::Child || Identity.AgeBand == ETricityAgeBand::Teen;
    for (const FTricityNpcUtilityBehavior& B : Profile->Behaviors)
        if (B.Action == Action) return !(bMinor && B.bAdultOnly) && (!B.bIllegal || Profile->bAllowsIllegalBehavior) && RuntimeTags.HasAll(B.RequiredTags) && !RuntimeTags.HasAny(B.BlockedTags);
    return true;
}

void UTricityNpcAgentComponent::SetAction(ETricityNpcAction NewAction)
{
    if (CurrentAction == NewAction || !CanPerformAction(NewAction)) return;
    const ETricityNpcAction Previous = CurrentAction; CurrentAction = NewAction;
    switch (NewAction)
    {
        case ETricityNpcAction::Work: LifeState = ETricityNpcLifeState::Working; break;
        case ETricityNpcAction::Study: case ETricityNpcAction::Teach: LifeState = ETricityNpcLifeState::Studying; break;
        case ETricityNpcAction::Shop: case ETricityNpcAction::Browse: LifeState = ETricityNpcLifeState::Shopping; break;
        case ETricityNpcAction::Talk: LifeState = ETricityNpcLifeState::Socializing; break;
        case ETricityNpcAction::Eat: case ETricityNpcAction::Drink: LifeState = ETricityNpcLifeState::Eating; break;
        case ETricityNpcAction::Sleep: LifeState = ETricityNpcLifeState::Sleeping; break;
        case ETricityNpcAction::Flee: LifeState = ETricityNpcLifeState::Fleeing; break;
        case ETricityNpcAction::Investigate: LifeState = ETricityNpcLifeState::Investigating; break;
        case ETricityNpcAction::Pickpocket: case ETricityNpcAction::ExchangeContraband: case ETricityNpcAction::LaunderMoney: LifeState = ETricityNpcLifeState::CommittingCrime; break;
        default: LifeState = ETricityNpcLifeState::FollowingSchedule; break;
    }
    OnActionChanged.Broadcast(Previous, NewAction);
}

ETricityNpcAction UTricityNpcAgentComponent::SelectScheduledAction(float Hour) const
{
    if (!Profile) return ETricityNpcAction::Idle;
    for (const FTricityNpcScheduleEntry& E : Profile->WeeklySchedule)
    {
        const bool bInside = E.StartHour <= E.EndHour ? Hour >= E.StartHour && Hour < E.EndHour : Hour >= E.StartHour || Hour < E.EndHour;
        if (bInside) return E.Action;
    }
    return ETricityNpcAction::ReturnHome;
}

ETricityNpcAction UTricityNpcAgentComponent::SelectUtilityAction(float CurrentHour) const
{
    if (!Profile) return ETricityNpcAction::Idle;
    float Best = -1.0f; ETricityNpcAction Result = ETricityNpcAction::Idle;
    for (const FTricityNpcUtilityBehavior& B : Profile->Behaviors)
    {
        if (!CanPerformAction(B.Action)) continue;
        if (const float* Until = CooldownUntilHour.Find(B.Action)) if (CurrentHour < *Until) continue;
        const float Score = B.BaseScore + GetNeed(B.SatisfiesNeed) * B.NeedWeight;
        if (Score > Best) { Best = Score; Result = B.Action; }
    }
    return Result;
}

void UTricityNpcAgentComponent::SimulateLifeStep(float HoursDelta, float CurrentHour)
{
    if (!Profile || LifeState == ETricityNpcLifeState::Inactive) return;
    for (FTricityNpcNeedValue& N : Needs) N.Value01 = FMath::Clamp(N.Value01 + N.GrowthPerGameHour * HoursDelta, 0.0f, 1.0f);
    const ETricityNpcAction Utility = SelectUtilityAction(CurrentHour);
    float HighestNeed = 0.0f;
    for (const FTricityNpcNeedValue& N : Needs) HighestNeed = FMath::Max(HighestNeed, N.Value01);
    SetAction(HighestNeed > 0.72f ? Utility : SelectScheduledAction(CurrentHour));
}
