#include "TricityVehicleRegistrySubsystem.h"

#include "TricityVehicleDefinition.h"
#include "TricityVehicleFeatureInterface.h"
#include "Components/ActorComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

DEFINE_LOG_CATEGORY_STATIC(LogTricityVehicleModding, Log, All);

void UTricityVehicleRegistrySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    DiscoverPrimaryAssets();
}

void UTricityVehicleRegistrySubsystem::Deinitialize()
{
    Definitions.Reset();
    Super::Deinitialize();
}

bool UTricityVehicleRegistrySubsystem::RegisterVehicle(UTricityVehicleDefinition* Definition, bool bReplaceExisting)
{
    if (!IsValid(Definition) || !Definition->IsDefinitionValid()) return false;
    if (Definitions.Contains(Definition->VehicleId) && !bReplaceExisting) return false;
    Definitions.Add(Definition->VehicleId, Definition);
    OnVehicleRegistered.Broadcast(Definition->VehicleId);
    return true;
}

bool UTricityVehicleRegistrySubsystem::UnregisterVehicle(FName VehicleId)
{
    if (Definitions.Remove(VehicleId) == 0) return false;
    OnVehicleUnregistered.Broadcast(VehicleId);
    return true;
}

UTricityVehicleDefinition* UTricityVehicleRegistrySubsystem::FindVehicle(FName VehicleId) const
{
    const TObjectPtr<UTricityVehicleDefinition>* Found = Definitions.Find(VehicleId);
    return Found ? Found->Get() : nullptr;
}

TArray<FName> UTricityVehicleRegistrySubsystem::GetRegisteredVehicleIds() const
{
    TArray<FName> Result;
    Definitions.GetKeys(Result);
    Result.Sort(FNameLexicalLess());
    return Result;
}

void UTricityVehicleRegistrySubsystem::DiscoverPrimaryAssets()
{
    TArray<FPrimaryAssetId> Ids;
    UAssetManager::Get().GetPrimaryAssetIdList(TEXT("TricityVehicleDefinition"), Ids);
    for (const FPrimaryAssetId& Id : Ids)
    {
        if (UTricityVehicleDefinition* Definition = Cast<UTricityVehicleDefinition>(UAssetManager::Get().GetPrimaryAssetObject(Id)))
        {
            RegisterVehicle(Definition, false);
        }
        else
        {
            UAssetManager::Get().LoadPrimaryAsset(Id, {}, FStreamableDelegate::CreateWeakLambda(this, [this, Id]()
            {
                RegisterVehicle(Cast<UTricityVehicleDefinition>(UAssetManager::Get().GetPrimaryAssetObject(Id)), false);
            }));
        }
    }
}

APawn* UTricityVehicleRegistrySubsystem::SpawnVehicle(const UObject* WorldContextObject, FName VehicleId, const FTransform& Transform, AActor* Owner)
{
    UTricityVehicleDefinition* Definition = FindVehicle(VehicleId);
    UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::ReturnNull) : nullptr;
    UClass* PawnClass = Definition ? Definition->VehiclePawnClass.LoadSynchronous() : nullptr;
    if (!World || !Definition || !PawnClass) return nullptr;

    FActorSpawnParameters Params;
    Params.Owner = Owner;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
    APawn* Pawn = World->SpawnActor<APawn>(PawnClass, Transform, Params);
    if (!Pawn) return nullptr;

    for (const FTricityVehicleFeatureSpec& Feature : Definition->Features)
    {
        if (!Feature.bEnabledByDefault) continue;
        UClass* FeatureClass = Feature.ComponentClass.LoadSynchronous();
        if (!FeatureClass || !FeatureClass->IsChildOf(UActorComponent::StaticClass())) continue;
        UActorComponent* Component = NewObject<UActorComponent>(Pawn, FeatureClass);
        Component->RegisterComponent();
        Pawn->AddInstanceComponent(Component);
        if (Component->GetClass()->ImplementsInterface(UTricityVehicleFeatureInterface::StaticClass()))
        {
            ITricityVehicleFeatureInterface::Execute_ConfigureVehicleFeature(Component, Definition);
            ITricityVehicleFeatureInterface::Execute_SetVehicleFeatureEnabled(Component, true);
        }
    }
    return Pawn;
}
